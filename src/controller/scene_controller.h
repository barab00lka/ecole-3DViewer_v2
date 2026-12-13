#ifndef CONTROLLER_SCENE_CONTROLLER_H_
#define CONTROLLER_SCENE_CONTROLLER_H_

#include <containers/ec_vector.h>
#include <gui/config.h>
#include <misc/logger.h>
#include <model/object.h>
#include <model/raytracer.h>
#include <model/scene.h>
#include <model/texture.h>

#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>

namespace ec::ctl {

using ec::Vector;

enum class Axis { X, Y, Z, NAxis };
enum class ColorTarget { Background, Vertex, Edge, Base, Light, Ambient };

class SceneController {
 public:
  static constexpr float kScaleMin = 0.1f, kScaleBase = 1.0f, kScaleMax = 70.0f;
  static constexpr float kZoomIn = 1.1f, kZoomOut = 0.9f;
  static constexpr float kOffsetMin = -1e4, kOffsetMax = 1e4;
  static constexpr std::size_t kMaxObjects = 5;
  static constexpr float kCamDistanceMin = 0.1f;  // × scene_radius_
  static constexpr float kCamDistanceMax = std::numeric_limits<float>::max();

  using Callback = std::function<void()>;
  using MeshCallback = std::function<void(const model::Mesh&, uint32_t id)>;
  using ObjectCallback = std::function<void(uint32_t id)>;
  using TextureCallback =
      std::function<void(const model::Texture*, uint32_t id)>;

  Vector<Callback> on_scene_changed;
  Vector<Callback> on_transform_changed;
  Vector<MeshCallback> on_model_imported;
  Vector<ObjectCallback> on_object_removed;
  Vector<TextureCallback> on_texture_changed;

  explicit SceneController(std::string config_path)
      : config_path_(std::move(config_path)) {
    scene_.init_default_lights();
  }

  struct ImageData {
    Vector<uint8_t> rgba;
    int w, h;
  };

  // ---- lifecycle / persistence
  void LoadSettings();
  bool SaveSettings();

  // ---- object management
  void LoadModel(const std::string& path);  // throws on file error
  // Adds an analytic primitive (sphere/cylinder/cone/cube/pyramid) with
  // default dimensions: polygonal approximation for the viewer, analytic
  // description for ray tracing. Returns the new object id, or 0 when the
  // kind is None or the object limit (kMaxObjects) is reached.
  uint32_t AddPrimitive(model::PrimitiveKind kind);
  void RemoveSelected();
  void SelectOnly(uint32_t id);
  void ToggleSelection(uint32_t id);
  void ClearSelection();

  std::size_t ObjectCount() const noexcept { return scene_.entities().size(); }
  bool HasSelection() const noexcept { return !selected_ids_.empty(); }
  uint32_t PrimaryId() const noexcept {
    return selected_ids_.empty() ? 0 : selected_ids_.back();
  }
  bool IsSelected(uint32_t id) const { return is_selected(id); }

  const model::ObjectProperties* Primary() const {
    return scene_.find_by_id(PrimaryId());
  }

  std::string GetModelInfo(const model::Mesh& m) const;

  // ---- texture (all selected)
  void LoadTexture(const std::string& path);
  bool IsLoadedTexture() const noexcept;

  // ---- UV export (primary selection)
  std::optional<ImageData> SaveUVMap();

  model::SceneSettings* scene() noexcept { return &scene_; }

  // ---- viewport / camera projection
  void SetViewport(float w, float h);
  void SetPerspective(bool on = true);
  bool IsPerspective();
  bool IsFloorEnabled() const { return scene_.is_floor_enabled(); }
  void SetFloorEnabled(bool on = true) {
    scene_.set_floor_enabled(on);
    notifyTransform();
  }
  void PanCamera(float dx = 0, float dy = 0);
  void OrbitCamera(float pitch_delta_rad = 0, float yaw_delta_rad = 0);
  void SetCamDistance(float d);
  float GetCamDistance() const { return scene_.camera().distance_; }
  void ApplyZoom(float scroll_dy);

  // ---- transform (all selected)
  void ApplyScale(float scroll_dy = 0.0);
  void SetRotationDeg(Axis a, double deg);
  void SetOffset(Axis a, float v);
  void SetScale(float s);
  void ResetAffine();

  // ---- getters (primary selection; defaults when none)
  double GetRotationDeg(Axis a);
  float GetOffset(Axis a);
  model::Vec3D GetObjPos();
  float GetScale();

  // ---- appearance (all selected, except Background which is scene-wide)
  void SetEdgeStyle(model::EdgeStyle s);
  void SetVertexStyle(model::VertexStyle s);
  void SetLineSize(float v);
  void SetVertexSize(float v);
  void SetDisplayType(model::ShadingStyle e);
  // ---- material properties
  void SetReflection(float v);
  void SetRoughness(float v);
  void SetRefractiveIndex(float v);

  float GetReflection();
  float GetRoughness();
  float GetRefractiveIndex();
  model::EdgeStyle GetEdgeStyle();
  model::VertexStyle GetVertexStyle();
  model::ShadingStyle GetDisplayType();
  float GetEdgeWidth();
  float GetVertexSize();

  void SetColor(ColorTarget t, model::ColorRGBA c);
  model::ColorRGBA GetColor(ColorTarget t);

  // ---- Ambient lighting (scene-wide)
  float GetAmbientIntensity() const { return scene_.ambient_intens(); }
  void SetAmbientIntensity(float i) {
    scene_.ambient_intens(i);
    notifyScene();
  }

  // Point lights (up to 5 additional = 6 total including main)
  size_t GetPointLightCount() const { return scene_.point_lights().size(); }
  model::SceneSettings::PointLight GetPointLight(size_t index) const;
  void SetPointLight(size_t index,
                     const model::SceneSettings::PointLight& light);
  void AddPointLight(const model::SceneSettings::PointLight& light);
  void RemovePointLight(size_t index);
  void SetPointLightEnabled(size_t index, bool enabled);
  void SetPointLightPos(size_t index, Axis a, float v);
  void SetPointLightColor(size_t index, model::ColorRGBA c);
  void SetPointLightIntensity(size_t index, float i);

  // ---- ray tracing render
  static constexpr size_t kRaytraceRenderMaxW = model::RayTracer::kMaxWidth;
  static constexpr size_t kRaytraceRenderMaxH = model::RayTracer::kMaxHeight;
  std::optional<ImageData> RenderRayTraced(int width, int height);
  uint16_t RaytraceProgress() const;

 private:
  void notifyScene() const {
    if (!on_scene_changed.empty()) {
      for (auto& cbk : on_scene_changed) cbk();
    }
  }
  void notifyTransform() const {
    if (!on_transform_changed.empty()) {
      for (auto& cbk : on_transform_changed) cbk();
    }
    notifyScene();
  }

  bool is_selected(uint32_t id) const {
    for (auto s : selected_ids_)
      if (s == id) return true;
    return false;
  }

  template <typename F>
  void for_each_selected(F&& f) {
    for (auto& e : scene_.entities())
      if (is_selected(e.id())) f(e);
  }

  view::SceneSnapshot CaptureSnapshot() const;
  void RestoreSnapshot(const view::SceneSnapshot& snap);

  // Shared tail of LoadModel/AddPrimitive: pushes the entity, fits the
  // camera on the first object, selects it and fires the notifications.
  // Returns the pushed entity id (already assigned in `obj`).
  uint32_t AdoptEntity(model::ObjectProperties obj);

 private:
  model::SceneSettings scene_;
  model::RayTracer raytracer_{scene_};
  Vector<uint32_t> selected_ids_;
  std::string config_path_;
  std::string last_saved_json_;
  uint32_t next_id_ = 1;
};

}  // namespace ec::ctl
#endif
