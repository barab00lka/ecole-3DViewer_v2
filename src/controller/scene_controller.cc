#include <controller/scene_controller.h>
#include <gui/config.h>
#include <misc/logger.h>
#include <model/primitive_factory.h>
#include <model/raytracer.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <utility>

#ifndef NDEBUG
#include <chrono>
#endif

namespace ec::ctl {
using std::clamp;

namespace {
inline constexpr double DegToRad(double d) { return d * M_PI / 180.0; }
inline constexpr double RadToDeg(double r) { return r * 180.0 / M_PI; }
}  // namespace

// ── Snapshot capture ──────────────────────────────────────────────────
view::SceneSnapshot SceneController::CaptureSnapshot() const {
  view::SceneSnapshot snap;
  snap.cam_target = scene_.cam_target();
  snap.cam_distance = scene_.camera().distance_;
  snap.cam_radius = scene_.camera().scene_radius_;
  snap.cam_perspective = scene_.is_perspective();
  snap.cam_pitch = scene_.camera().pitch_;
  snap.cam_yaw = scene_.camera().yaw_;

  // Capture point lights
  snap.point_lights.clear();
  for (const auto& pl : scene_.point_lights()) {
    view::SceneSnapshot::PointLightEntry ple;
    ple.pos = pl.pos;
    ple.intensity = pl.intensity;
    ple.col = pl.col;
    ple.enabled = pl.enabled;
    snap.point_lights.push_back(std::move(ple));
  }

  // Legacy single light (first point light or defaults)
  if (!snap.point_lights.empty()) {
    snap.light_pos = snap.point_lights.front().pos;
    snap.light_col = snap.point_lights.front().col;
    snap.light_intensity = snap.point_lights.front().intensity;
  } else {
    snap.light_pos = scene_.light_offset();
    snap.light_col = scene_.light_col();
    snap.light_intensity = scene_.light_intens();
  }

  snap.ambient_col = scene_.ambient_col();
  snap.ambient_intensity = scene_.ambient_intens();
  snap.background = scene_.col_bg();

  for (const auto& e : scene_.entities()) {
    view::SceneSnapshot::ObjectEntry entry;
    entry.id = e.id();
    entry.mesh_path = e.mesh().fname;
    entry.texture_path = e.texture().path;

    entry.props.primitive(e.primitive());
    entry.props.pivot(e.pivot());
    entry.props.offset(e.offset());
    entry.props.pitch(e.pitch());
    entry.props.yaw(e.yaw());
    entry.props.roll(e.roll());
    entry.props.scale(e.scale());

    entry.props.style().col_vt = e.style().col_vt;
    entry.props.style().col_edge = e.style().col_edge;
    entry.props.style().line_size = e.style().line_size;
    entry.props.style().vertex_size = e.style().vertex_size;
    entry.props.style().style_lines = e.style().style_lines;
    entry.props.style().style_vt = e.style().style_vt;
    entry.props.style().obj_shading = e.style().obj_shading;
    entry.props.style().material_.base_color = e.style().material_.base_color;
    entry.props.style().material_.reflection = e.style().material_.reflection;
    entry.props.style().material_.roughness = e.style().material_.roughness;
    entry.props.style().material_.refractive_index =
        e.style().material_.refractive_index;

    snap.objects.push_back(std::move(entry));
  }
  return snap;
}

// ── Snapshot restore ──────────────────────────────────────────────────
void SceneController::RestoreSnapshot(const view::SceneSnapshot& snap) {
  // Scene-wide first — so even if every object fails to reload, the user
  // still sees their camera / light / background as they left it.
  auto& cam = scene_.camera();
  cam.target_ = snap.cam_target;
  cam.distance_ = snap.cam_distance;
  cam.scene_radius_ = snap.cam_radius;
  cam.pitch_ = snap.cam_pitch;
  cam.yaw_ = snap.cam_yaw;
  cam.perspective_ = snap.cam_perspective;
  scene_.set_perspective(snap.cam_perspective);

  // Restore point lights from snapshot
  scene_.clear_point_lights();
  for (const auto& pl : snap.point_lights) {
    model::SceneSettings::PointLight light;
    light.pos = pl.pos;
    light.intensity = pl.intensity;
    light.col = pl.col;
    light.enabled = pl.enabled;
    scene_.add_point_light(light);
  }

  scene_.ambient_col(snap.ambient_col);
  scene_.ambient_intens(snap.ambient_intensity);
  scene_.col_bg(snap.background);

  uint32_t max_id = 0;
  for (const auto& entry : snap.objects) {
    model::Mesh m;
    if (entry.props.is_primitive()) {
      // Analytic primitive: regenerate the polygonal approximation from the
      // stored spec instead of loading a mesh file that does not exist.
      m = model::MakePrimitiveMesh(entry.props.primitive().kind,
                                   entry.props.primitive());
      m.compute_metadata(0.0);
    } else {
      try {
        m = model::Mesh::load_from_obj(entry.mesh_path);
      } catch (const std::exception& e) {
        LOG_WARN("ctl", std::format("Restore: mesh failed {}: {}",
                                    entry.mesh_path, e.what()));
        continue;
      }

      m.compute_metadata(
          static_cast<double>(std::filesystem::file_size(entry.mesh_path)) /
          1024.0);
    }

    model::ObjectProperties obj;
    obj.id(entry.id);
    obj.mesh() = std::move(m);
    if (entry.props.is_primitive()) obj.primitive(entry.props.primitive());

    obj.pivot(entry.props.pivot());
    obj.offset(entry.props.offset());
    obj.pitch(entry.props.pitch());
    obj.yaw(entry.props.yaw());
    obj.roll(entry.props.roll());
    obj.scale(entry.props.scale());

    obj.style().col_vt = entry.props.style().col_vt;
    obj.style().col_edge = entry.props.style().col_edge;
    obj.style().line_size = entry.props.style().line_size;
    obj.style().vertex_size = entry.props.style().vertex_size;
    obj.style().style_lines = entry.props.style().style_lines;
    obj.style().style_vt = entry.props.style().style_vt;
    obj.style().obj_shading = entry.props.style().obj_shading;
    obj.style().material_.base_color = entry.props.style().material_.base_color;
    obj.style().material_.reflection = entry.props.style().material_.reflection;
    obj.style().material_.roughness = entry.props.style().material_.roughness;
    obj.style().material_.refractive_index =
        entry.props.style().material_.refractive_index;

    if (!entry.texture_path.empty()) {
      try {
        obj.texture() = model::Texture::load_from_bmp(entry.texture_path);
      } catch (const std::exception& e) {
        LOG_WARN("ctl", std::format("Restore: texture failed {}: {}",
                                    entry.texture_path, e.what()));
      }
    }

    const uint32_t id = obj.id();
    max_id = std::max(max_id, id);
    scene_.push_entity(std::move(obj));
  }
  next_id_ = max_id + 1;
  notifyScene();
}

// ── Persistence ───────────────────────────────────────────────────────
void SceneController::LoadSettings() {
  std::string raw = view::SceneSerializer::ReadFile(config_path_);
  if (!raw.empty()) {
    auto snap = view::SceneSerializer::FromJson(raw);
    RestoreSnapshot(snap);
  }
  last_saved_json_ = view::SceneSerializer::ToJson(CaptureSnapshot());
}

bool SceneController::SaveSettings() {
  std::string json = view::SceneSerializer::ToJson(CaptureSnapshot());
  if (json == last_saved_json_) return false;
  last_saved_json_ = std::move(json);
  return view::SceneSerializer::WriteToFile(last_saved_json_, config_path_);
}

// ── Object management ─────────────────────────────────────────────────
void SceneController::LoadModel(const std::string& path) {
  if (scene_.entities().size() >= kMaxObjects) {
    LOG_WARN("ctl", std::format("Cannot load: max {} objects", kMaxObjects));
    return;
  }

#ifndef NDEBUG
  auto start = std::chrono::high_resolution_clock::now();
#endif
  model::Mesh m = model::Mesh::load_from_obj(path);
#ifndef NDEBUG
  auto end = std::chrono::high_resolution_clock::now();
  auto d = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
  LOG_WARN("ctl", std::format("OBJ import of {} took {} ms", path, d.count()));
#endif

  m.compute_metadata(static_cast<double>(std::filesystem::file_size(path)) /
                     1024.0);

  model::ObjectProperties obj;
  obj.id(next_id_++);
  obj.mesh() = std::move(m);
  obj.pivot(obj.mesh().center);

  AdoptEntity(std::move(obj));
}

uint32_t SceneController::AddPrimitive(model::PrimitiveKind kind) {
  if (kind == model::PrimitiveKind::None) return 0;
  if (scene_.entities().size() >= kMaxObjects) {
    LOG_WARN("ctl",
             std::format("Cannot add primitive: max {} objects", kMaxObjects));
    return 0;
  }

  const model::PrimitiveSpec spec = model::DefaultPrimitiveSpec(kind);
  // Polygonal approximation for the viewer; `spec` carries the analytic
  // description used by ray tracing (scene_intersect.h).
  model::Mesh m = model::MakePrimitiveMesh(kind, spec);

  model::ObjectProperties obj;
  obj.id(next_id_++);
  obj.mesh() = std::move(m);
  obj.primitive(spec);
  obj.pivot(obj.mesh().center);
  obj.material().base_color = obj.style().material_.base_color;

  // Position primitive so it sits on the floor (y=0 plane)
  float y_offset = 0.0f;
  switch (kind) {
    case model::PrimitiveKind::Sphere:
      y_offset = spec.radius;
      break;
    case model::PrimitiveKind::Cylinder:
      y_offset = spec.height * 0.5f;
      break;
    case model::PrimitiveKind::Cone:
      y_offset = spec.height;
      break;
    case model::PrimitiveKind::Cube:
      y_offset = spec.half.y;
      break;
    case model::PrimitiveKind::Pyramid:
      y_offset = spec.height;
      break;
    default:
      break;
  }
  obj.offset_y(y_offset);

  return AdoptEntity(std::move(obj));
}

uint32_t SceneController::AdoptEntity(model::ObjectProperties obj) {
  const bool first = scene_.entities().empty();
  const uint32_t new_id = obj.id();
  scene_.push_entity(std::move(obj));

  if (first) {
    scene_.camera().fit_to_scene({0, 0, 0},
                                 scene_.find_by_id(new_id)->mesh().radius);
  }

  selected_ids_.clear();
  selected_ids_.push_back(new_id);

  if (!on_model_imported.empty()) {
    for (auto& cbk : on_model_imported) {
      cbk(scene_.find_by_id(new_id)->mesh(), new_id);
    }
  }
  notifyTransform();
  return new_id;
}

void SceneController::RemoveSelected() {
  if (selected_ids_.empty()) return;
  Vector<uint32_t> ids = selected_ids_;
  for (auto id : ids) {
    scene_.remove_entity(id);
    if (!on_object_removed.empty()) {
      for (auto& cbk : on_object_removed) cbk(id);
    }
  }
  selected_ids_.clear();
  notifyTransform();
}

void SceneController::SelectOnly(uint32_t id) {
  selected_ids_.clear();
  if (scene_.find_by_id(id)) selected_ids_.push_back(id);
  notifyTransform();
}

void SceneController::ToggleSelection(uint32_t id) {
  if (!scene_.find_by_id(id)) return;
  for (std::size_t i = 0; i < selected_ids_.size(); ++i) {
    if (selected_ids_[i] == id) {
      for (std::size_t j = i; j + 1 < selected_ids_.size(); ++j) {
        selected_ids_[j] = selected_ids_[j + 1];
      }
      selected_ids_.pop_back();
      notifyTransform();
      return;
    }
  }
  selected_ids_.push_back(id);
  notifyTransform();
}

void SceneController::ClearSelection() {
  selected_ids_.clear();
  notifyTransform();
}

std::string SceneController::GetModelInfo(const model::Mesh& m) const {
  std::string s;
  s += "File:      " + m.fname + '\n';
  s += std::format("Size:      {:.2f} KiB\n", m.size_kib);
  s += "Vertices:  " + std::to_string(m.vertex_count) + '\n';
  s += "Polygons:  " + std::to_string(m.polygon_count) + '\n';
  s += "Edges:     " + std::to_string(m.uniq_edge_count);
  return s;
}

// ── Texture (all selected) ────────────────────────────────────────────
bool SceneController::IsLoadedTexture() const noexcept {
  const auto* p = Primary();
  return p && !p->texture().pixels.empty();
}

void SceneController::LoadTexture(const std::string& path) {
  if (selected_ids_.empty()) return;

  if (path.empty()) {
    for_each_selected([](model::ObjectProperties& o) { o.texture() = {}; });
    for (auto id : selected_ids_) {
      if (!on_texture_changed.empty()) {
        for (auto& cbk : on_texture_changed) cbk(nullptr, id);
      }
    }
    notifyScene();
    return;
  }

  model::Texture t = model::Texture::load_from_bmp(path);
  for_each_selected([&t](model::ObjectProperties& o) { o.texture() = t; });
  for (auto id : selected_ids_) {
    const auto* p = scene_.find_by_id(id);
    if (p && !on_texture_changed.empty()) {
      for (auto& cbk : on_texture_changed) cbk(&p->texture(), id);
    }
  }
  notifyScene();
}
std::optional<SceneController::ImageData> SceneController::SaveUVMap() {
  const auto* p = Primary();
  if (!p) {
    LOG_WARN("ctl", "No selection");
    return std::nullopt;
  }
  if (p->texture().pixels.empty()) {
    LOG_WARN("ctl", "No texture on selected object");
    return std::nullopt;
  }

  const auto& edge_color = p->style().col_edge;
  const auto& uv_tex =
      model::Texture::with_uv_mapping(p->texture(), p->mesh(), edge_color);
  return {{std::move(uv_tex.pixels), uv_tex.width, uv_tex.height}};
}

// ── Viewport / projection ─────────────────────────────────────────────
void SceneController::SetViewport(float w, float h) {
  scene_.set_viewport(w, h);
}
bool SceneController::IsPerspective() { return scene_.is_perspective(); }
void SceneController::SetPerspective(bool on) {
  scene_.set_perspective(on);
  notifyTransform();
}

void SceneController::OrbitCamera(float pitch_delta_rad, float yaw_delta_rad) {
  auto& cam = scene_.camera();
  cam.pitch_ += pitch_delta_rad;
  cam.yaw_ += yaw_delta_rad;

  constexpr float kPoleLimit = static_cast<float>(DegToRad(89.0));
  cam.pitch_ = clamp(cam.pitch_, -kPoleLimit, kPoleLimit);

  constexpr float kTwoPi = 2 * M_PI;
  cam.yaw_ = std::fmod(cam.yaw_, kTwoPi);
  if (cam.yaw_ < 0) cam.yaw_ += kTwoPi;

  notifyTransform();
}

void SceneController::PanCamera(float dx, float dy) {
  auto& cam = scene_.camera();
  const float cp = std::cos(cam.pitch_), sp = std::sin(cam.pitch_);
  const float cy = std::cos(cam.yaw_), sy = std::sin(cam.yaw_);

  // Columns of R_cam = Ry(yaw) · Rx(-pitch):
  const model::Vec3D right{cy, 0.0f, -sy};
  const model::Vec3D up{-sp * sy, cp, -sp * cy};

  const float scale = cam.distance_;
  model::Vec3D t = cam.target_;
  t.x += (right.x * dx + up.x * dy) * scale;
  t.y += (right.y * dx + up.y * dy) * scale;
  t.z += (right.z * dx + up.z * dy) * scale;
  cam.target_ = t;

  notifyTransform();
}

void SceneController::SetCamDistance(float d) {
  scene_.camera().distance_ = clamp(d, kCamDistanceMin, kCamDistanceMax);
  notifyTransform();
}

void SceneController::ApplyZoom(float scroll_dy) {
  const float factor = scroll_dy > 0 ? (1.0f / kZoomIn) : (1.0f / kZoomOut);
  SetCamDistance(scene_.camera().distance_ * factor);
}
// ── Transform (all selected) ──────────────────────────────────────────
void SceneController::SetRotationDeg(Axis a, double deg) {
  const float rad = static_cast<float>(DegToRad(deg));
  for_each_selected([a, rad](model::ObjectProperties& o) {
    switch (a) {
      case Axis::X:
        o.pitch(rad);
        break;
      case Axis::Y:
        o.yaw(rad);
        break;
      case Axis::Z:
        o.roll(rad);
        break;
      default:
        break;
    }
  });
  notifyTransform();
}

void SceneController::SetOffset(Axis a, float v) {
  for_each_selected([a, v](model::ObjectProperties& o) {
    switch (a) {
      default:
        break;
      case Axis::X:
        o.offset_x(v);
        break;
      case Axis::Y:
        o.offset_y(v);
        break;
      case Axis::Z:
        o.offset_z(v);
        break;
    }
  });
  notifyTransform();
}

void SceneController::SetScale(float s) {
  const float v = clamp(s, kScaleMin, kScaleMax);
  for_each_selected([v](model::ObjectProperties& o) { o.scale(v); });
  notifyTransform();
}

void SceneController::ResetAffine() {
  for_each_selected([](model::ObjectProperties& o) {
    o.scale(1.0f);
    o.offset_x(0.0f);
    o.offset_y(0.0f);
    o.offset_z(0.0f);
    o.pitch(0.0f);
    o.yaw(0.0f);
    o.roll(0.0f);
  });
  notifyTransform();
}

void SceneController::ApplyScale(float scroll_dy) {
  const float f = scroll_dy > 0 ? kZoomIn : kZoomOut;
  for_each_selected([f](model::ObjectProperties& o) {
    o.scale(clamp(o.scale() * f, kScaleMin, kScaleMax));
  });
  notifyTransform();
}

// ── Getters (primary) ─────────────────────────────────────────────────
double SceneController::GetRotationDeg(Axis a) {
  const auto* p = Primary();
  if (!p) return 0.0;
  switch (a) {
    default:
      break;
    case Axis::X:
      return RadToDeg(p->pitch());
    case Axis::Y:
      return RadToDeg(p->yaw());
    case Axis::Z:
      return RadToDeg(p->roll());
  }
  return 0.0;
}

float SceneController::GetOffset(Axis a) {
  const auto* p = Primary();
  if (!p) return 0.0f;
  switch (a) {
    default:
      break;
    case Axis::X:
      return p->offset_x();
    case Axis::Y:
      return p->offset_y();
    case Axis::Z:
      return p->offset_z();
  }
  return 0.0f;
}

model::Vec3D SceneController::GetObjPos() {
  const auto* p = Primary();
  if (!p) return {};
  return {p->offset_x(), p->offset_y(), p->offset_z()};
}

float SceneController::GetScale() {
  const auto* p = Primary();
  return p ? p->scale() : 1.0f;
}

// ── Appearance ────────────────────────────────────────────────────────
void SceneController::SetEdgeStyle(model::EdgeStyle s) {
  for_each_selected(
      [s](model::ObjectProperties& o) { o.style().style_lines = s; });
  notifyScene();
}

void SceneController::SetVertexStyle(model::VertexStyle s) {
  for_each_selected(
      [s](model::ObjectProperties& o) { o.style().style_vt = s; });
  notifyScene();
}

void SceneController::SetLineSize(float v) {
  for_each_selected(
      [v](model::ObjectProperties& o) { o.style().line_size = v; });
  notifyScene();
}

void SceneController::SetVertexSize(float v) {
  for_each_selected(
      [v](model::ObjectProperties& o) { o.style().vertex_size = v; });
  notifyScene();
}

void SceneController::SetDisplayType(model::ShadingStyle e) {
  for_each_selected(
      [e](model::ObjectProperties& o) { o.style().obj_shading = e; });
  notifyScene();
}

model::EdgeStyle SceneController::GetEdgeStyle() {
  const auto* p = Primary();
  return p ? p->style().style_lines : model::EdgeStyle::Solid;
}

model::VertexStyle SceneController::GetVertexStyle() {
  const auto* p = Primary();
  return p ? p->style().style_vt : model::VertexStyle::None;
}

model::ShadingStyle SceneController::GetDisplayType() {
  const auto* p = Primary();
  return p ? p->style().obj_shading : model::ShadingStyle::Flat;
}

float SceneController::GetEdgeWidth() {
  const auto* p = Primary();
  return p ? p->style().line_size : 1.0f;
}

float SceneController::GetVertexSize() {
  const auto* p = Primary();
  return p ? p->style().vertex_size : 5.0f;
}

void SceneController::SetReflection(float v) {
  for_each_selected(
      [v](model::ObjectProperties& o) { o.style().material_.reflection = v; });
  notifyScene();
}

void SceneController::SetRoughness(float v) {
  for_each_selected(
      [v](model::ObjectProperties& o) { o.style().material_.roughness = v; });
  notifyScene();
}

void SceneController::SetRefractiveIndex(float v) {
  for_each_selected([v](model::ObjectProperties& o) {
    o.style().material_.refractive_index = v;
  });
  notifyScene();
}

float SceneController::GetReflection() {
  const auto* p = Primary();
  return p ? p->style().material_.reflection : 0.0f;
}

float SceneController::GetRoughness() {
  const auto* p = Primary();
  return p ? p->style().material_.roughness : 0.0f;
}

float SceneController::GetRefractiveIndex() {
  const auto* p = Primary();
  return p ? p->style().material_.refractive_index : 1.0f;
}
void SceneController::SetColor(ColorTarget t, model::ColorRGBA c) {
  switch (t) {
    case ColorTarget::Background:
      scene_.col_bg(c);
      break;
    case ColorTarget::Vertex:
      for_each_selected(
          [c](model::ObjectProperties& o) { o.style().col_vt = c; });
      break;
    case ColorTarget::Edge:
      for_each_selected(
          [c](model::ObjectProperties& o) { o.style().col_edge = c; });
      break;
    case ColorTarget::Base:
      for_each_selected([c](model::ObjectProperties& o) {
        o.style().material_.base_color = c;
      });
      break;
    case ColorTarget::Light:
      scene_.light_col(c);
      break;
    case ColorTarget::Ambient:
      scene_.ambient_col(c);
      break;
  }
  notifyScene();
}

model::ColorRGBA SceneController::GetColor(ColorTarget t) {
  const auto* p = Primary();
  switch (t) {
    case ColorTarget::Background:
      return scene_.col_bg();
    case ColorTarget::Vertex:
      return p ? p->style().col_vt : model::ColorRGBA{};
    case ColorTarget::Edge:
      return p ? p->style().col_edge : model::ColorRGBA{};
    case ColorTarget::Base:
      return p ? p->style().material_.base_color : model::ColorRGBA{};
    case ColorTarget::Light:
      return scene_.light_col();
    case ColorTarget::Ambient:
      return scene_.ambient_col();
  }
  return {};
}

// ── Lighting (scene-wide) ─────────────────────────────────────────────
std::optional<SceneController::ImageData> SceneController::RenderRayTraced(
    int width, int height) {
  raytracer_.set_scene(scene_);
  const auto result = raytracer_.Render(width, height);
  if (result.empty()) return std::nullopt;
  return {{result, width, height}};
}

uint16_t SceneController::RaytraceProgress() const {
  return raytracer_.Progress();
}

// ── Point lights ───────────────────────────────────────────────────────
model::SceneSettings::PointLight SceneController::GetPointLight(
    size_t index) const {
  const auto& lights = scene_.point_lights();
  if (index < lights.size()) {
    auto it = lights.begin();
    for (size_t i = 0; i < index; ++i) ++it;
    return *it;
  }
  return {};
}

void SceneController::SetPointLight(
    size_t index, const model::SceneSettings::PointLight& light) {
  auto& lights = scene_.point_lights();
  if (index < lights.size()) {
    auto it = lights.begin();
    for (size_t i = 0; i < index; ++i) ++it;
    *it = light;
    notifyScene();
  }
}

void SceneController::AddPointLight(
    const model::SceneSettings::PointLight& light) {
  scene_.add_point_light(light);
  notifyScene();
}

void SceneController::RemovePointLight(size_t index) {
  scene_.remove_point_light(index);
  notifyScene();
}

void SceneController::SetPointLightEnabled(size_t index, bool enabled) {
  auto& lights = scene_.point_lights();
  if (index < lights.size()) {
    auto it = lights.begin();
    for (size_t i = 0; i < index; ++i) ++it;
    it->enabled = enabled;
    notifyScene();
  }
}

void SceneController::SetPointLightPos(size_t index, Axis a, float v) {
  auto& lights = scene_.point_lights();
  if (index < lights.size()) {
    auto it = lights.begin();
    for (size_t i = 0; i < index; ++i) ++it;
    auto pos = it->pos;
    switch (a) {
      default:
        break;
      case Axis::X:
        pos.x = v;
        break;
      case Axis::Y:
        pos.y = v;
        break;
      case Axis::Z:
        pos.z = v;
        break;
    }
    it->pos = pos;
    notifyScene();
  }
}

void SceneController::SetPointLightColor(size_t index, model::ColorRGBA c) {
  auto& lights = scene_.point_lights();
  if (index < lights.size()) {
    auto it = lights.begin();
    for (size_t i = 0; i < index; ++i) ++it;
    it->col = c;
    notifyScene();
  }
}

void SceneController::SetPointLightIntensity(size_t index, float i) {
  auto& lights = scene_.point_lights();
  if (index < lights.size()) {
    auto it = lights.begin();
    for (size_t i = 0; i < index; ++i) ++it;
    it->intensity = i;
    notifyScene();
  }
}

}  // namespace ec::ctl
