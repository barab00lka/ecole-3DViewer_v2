#include <gui/config.h>
#include <model/primitive_factory.h>

#include <fstream>
#include <iostream>
#include <sstream>
#include <thirdparty/nlohmann/json.hpp>

namespace ec::view {

namespace {

// ── enum <-> string ───────────────────────────────────────────────────
const char* to_str(model::EdgeStyle s) {
  switch (s) {
    case model::EdgeStyle::Solid:
      return "solid";
    case model::EdgeStyle::Dashed:
      return "dashed";
  }
  return "solid";
}

model::EdgeStyle edge_style_from(const std::string& s) {
  if (s == "dashed") return model::EdgeStyle::Dashed;
  return model::EdgeStyle::Solid;
}

const char* to_str(model::VertexStyle s) {
  switch (s) {
    case model::VertexStyle::None:
      return "none";
    case model::VertexStyle::Circles:
      return "circles";
    case model::VertexStyle::Squares:
      return "squares";
  }
  return "none";
}

model::VertexStyle vertex_style_from(const std::string& s) {
  if (s == "circles") return model::VertexStyle::Circles;
  if (s == "squares") return model::VertexStyle::Squares;
  return model::VertexStyle::None;
}

const char* to_str(model::ShadingStyle s) {
  switch (s) {
    case model::ShadingStyle::None:
      return "none";
    case model::ShadingStyle::Flat:
      return "flat";
    case model::ShadingStyle::Smooth:
      return "smooth";
  }
  return "flat";
}

model::ShadingStyle shading_style_from(const std::string& s) {
  if (s == "none") return model::ShadingStyle::None;
  if (s == "smooth") return model::ShadingStyle::Smooth;
  return model::ShadingStyle::Flat;
}

// ── vec / color helpers ───────────────────────────────────────────────
nlohmann::json vec3_to_json(const model::Vec3D& v) { return {v.x, v.y, v.z}; }
model::Vec3D vec3_from_json(const nlohmann::json& j) {
  return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()};
}

nlohmann::json rgba_to_json(const model::ColorRGBA& c) {
  return {c.hexstring()};
}
model::ColorRGBA rgba_from_json(const nlohmann::json& j) {
  return {model::ColorRGBA{j.at(0).get<std::string>()}};
}

// ── ObjectProperties <-> JSON (transform + style + primitive) ─────────
nlohmann::json props_to_json(const model::ObjectProperties& p) {
  nlohmann::json j;
  const auto& spec = p.primitive();
  j["primitive"] = {
      {"kind", model::PrimitiveName(spec.kind)},
      {"radius", spec.radius},
      {"height", spec.height},
      {"base_half", spec.base_half},
      {"half", vec3_to_json(spec.half)},
  };
  j["transform"] = {
      {"pivot", vec3_to_json(p.pivot())},
      {"offset", vec3_to_json(p.offset())},
      {"pitch", p.pitch()},
      {"yaw", p.yaw()},
      {"roll", p.roll()},
      {"scale", p.scale()},
  };
  j["style"] = {
      {"col_vt", rgba_to_json(p.style().col_vt)},
      {"col_edge", rgba_to_json(p.style().col_edge)},
      {"col_obj", rgba_to_json(p.style().material_.base_color)},
      {"mat_roughness", p.style().material_.roughness},
      {"mat_reflection", p.style().material_.reflection},
      {"mat_refract_idx", p.style().material_.refractive_index},
      {"line_size", p.style().line_size},
      {"vertex_size", p.style().vertex_size},
      {"style_lines", to_str(p.style().style_lines)},
      {"style_vt", to_str(p.style().style_vt)},
      {"obj_shading", to_str(p.style().obj_shading)},
  };
  return j;
}

model::ObjectProperties props_from_json(const nlohmann::json& j) {
  model::ObjectProperties p{};

  // Primitive: optional, defaults seeded from current spec.
  if (j.contains("primitive")) {
    const auto& pr = j.at("primitive");
    model::PrimitiveSpec spec = p.primitive();
    spec.kind = model::PrimitiveKindFromName(
        pr.value("kind", std::string(model::PrimitiveName(spec.kind))));
    spec.radius = pr.value("radius", spec.radius);
    spec.height = pr.value("height", spec.height);
    spec.base_half = pr.value("base_half", spec.base_half);
    if (pr.contains("half")) spec.half = vec3_from_json(pr.at("half"));
    p.primitive(spec);
  }

  // Transform: every key optional. Set after primitive (setter order kept).
  if (j.contains("transform")) {
    const auto& t = j.at("transform");
    if (t.contains("pivot")) p.pivot(vec3_from_json(t.at("pivot")));
    if (t.contains("offset")) p.offset(vec3_from_json(t.at("offset")));
    p.pitch(t.value("pitch", p.pitch()));
    p.yaw(t.value("yaw", p.yaw()));
    p.roll(t.value("roll", p.roll()));
    p.scale(t.value("scale", p.scale()));
  }

  // Style: every key optional, defaults from current members.
  if (j.contains("style")) {
    const auto& s = j.at("style");
    auto& st = p.style();
    auto& m = st.material_;

    if (s.contains("col_vt")) st.col_vt = rgba_from_json(s.at("col_vt"));
    if (s.contains("col_edge")) st.col_edge = rgba_from_json(s.at("col_edge"));
    if (s.contains("col_obj")) m.base_color = rgba_from_json(s.at("col_obj"));

    m.roughness = s.value("mat_roughness", m.roughness);
    m.reflection = s.value("mat_reflection", m.reflection);
    m.refractive_index = s.value("mat_refract_idx", m.refractive_index);

    st.line_size = s.value("line_size", st.line_size);
    st.vertex_size = s.value("vertex_size", st.vertex_size);

    st.style_lines = edge_style_from(
        s.value("style_lines", std::string(to_str(st.style_lines))));
    st.style_vt = vertex_style_from(
        s.value("style_vt", std::string(to_str(st.style_vt))));
    st.obj_shading = shading_style_from(
        s.value("obj_shading", std::string(to_str(st.obj_shading))));
  }
  return p;
}

}  // namespace

// ── public API ────────────────────────────────────────────────────────

std::string SceneSerializer::ToJson(const SceneSnapshot& snap) {
  nlohmann::json root;
  root["version"] = 1;

  root["camera"] = {
      {"target", vec3_to_json(snap.cam_target)},
      {"distance", snap.cam_distance},
      {"scene_radius", snap.cam_radius},
      {"pitch", snap.cam_pitch},
      {"yaw", snap.cam_yaw},
      {"perspective", snap.cam_perspective},
  };

  root["ambient"] = {
      {"color", rgba_to_json(snap.ambient_col)},
      {"intensity", snap.ambient_intensity},
  };

  nlohmann::json pl_array = nlohmann::json::array();
  for (const auto& pl : snap.point_lights) {
    nlohmann::json pl_json;
    pl_json["pos"] = vec3_to_json(pl.pos);
    pl_json["intensity"] = pl.intensity;
    pl_json["color"] = rgba_to_json(pl.col);
    pl_json["enabled"] = pl.enabled;
    pl_array.push_back(std::move(pl_json));
  }
  root["point_lights"] = std::move(pl_array);

  root["background"] = rgba_to_json(snap.background);

  nlohmann::json objs = nlohmann::json::array();
  for (const auto& e : snap.objects) {
    nlohmann::json j;
    j["id"] = e.id;
    j["mesh_path"] = e.mesh_path;
    j["texture_path"] = e.texture_path;
    j["props"] = props_to_json(e.props);
    objs.push_back(std::move(j));
  }
  root["objects"] = std::move(objs);

  return root.dump(2);  // pretty-printed
}

SceneSnapshot SceneSerializer::FromJson(const std::string& json) {
  SceneSnapshot snap;  // defaults
  if (json.empty()) return snap;

  nlohmann::json root;
  try {
    root = nlohmann::json::parse(json);
  } catch (const std::exception& e) {
    std::cerr << "config: parse failed: " << e.what() << '\n';
    return snap;
  }

  const int version = root.value("version", 1);
  if (version > 1) {
    std::cerr << "config: version " << version
              << " newer than supported (1), loading best-effort\n";
  }

  // Camera
  try {
    if (root.contains("camera")) {
      const auto& c = root.at("camera");
      if (c.contains("target")) {
        snap.cam_target = vec3_from_json(c.at("target"));
      }
      snap.cam_distance = c.value("distance", snap.cam_distance);
      snap.cam_radius = c.value("scene_radius", snap.cam_radius);
      snap.cam_perspective = c.value("perspective", snap.cam_perspective);
      snap.cam_pitch = c.value("pitch", snap.cam_pitch);
      snap.cam_yaw = c.value("yaw", snap.cam_yaw);
    }
  } catch (const std::exception& e) {
    std::cerr << "config: camera read failed: " << e.what() << '\n';
  }

  // Ambient
  try {
    if (root.contains("ambient")) {
      const auto& a = root.at("ambient");
      if (a.contains("color")) snap.ambient_col = rgba_from_json(a.at("color"));
      snap.ambient_intensity = a.value("intensity", snap.ambient_intensity);
    }
  } catch (const std::exception& e) {
    std::cerr << "config: ambient read failed: " << e.what() << '\n';
  }

  // Point lights
  if (root.contains("point_lights") && root.at("point_lights").is_array()) {
    for (const auto& pl : root.at("point_lights")) {
      try {
        SceneSnapshot::PointLightEntry ple;
        if (pl.contains("pos")) ple.pos = vec3_from_json(pl.at("pos"));
        ple.intensity = pl.value("intensity", ple.intensity);
        if (pl.contains("color")) ple.col = rgba_from_json(pl.at("color"));
        ple.enabled = pl.value("enabled", ple.enabled);
        snap.point_lights.push_back(std::move(ple));
      } catch (const std::exception& e) {
        std::cerr << "config: point light skipped: " << e.what() << '\n';
      }
    }
  }

  // Background
  try {
    if (root.contains("background")) {
      snap.background = rgba_from_json(root.at("background"));
    }
  } catch (const std::exception& e) {
    std::cerr << "config: background read failed: " << e.what() << '\n';
  }

  // Objects: one bad object does not drop the rest.
  if (root.contains("objects") && root.at("objects").is_array()) {
    for (const auto& j : root.at("objects")) {
      try {
        snap.objects.push_back(SceneSnapshot::ObjectEntry{
            .id = j.value("id", 0u),
            .mesh_path = j.value("mesh_path", std::string{}),
            .texture_path = j.value("texture_path", std::string{}),
            .props = j.contains("props") ? props_from_json(j.at("props"))
                                         : model::ObjectProperties{},
        });
      } catch (const std::exception& e) {
        std::cerr << "config: object skipped: " << e.what() << '\n';
      }
    }
  }
  return snap;
}

std::string SceneSerializer::ReadFile(const std::string& path) {
  std::ifstream f(path);
  if (!f) return {};
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

bool SceneSerializer::WriteToFile(const std::string& json,
                                  const std::string& path) {
  std::ofstream f(path);
  if (!f) {
    std::cerr << "config: cannot open " << path << " for write\n";
    return false;
  }
  f << json;
  return f.good();
}

}  // namespace ec::view
