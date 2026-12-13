#ifndef GUI_CONFIG_H_
#define GUI_CONFIG_H_

#include <containers/ec_vector.h>
#include <model/scene.h>

#include <cstdint>
#include <string>

namespace ec::view {
using ec::Vector;

// Pure-data snapshot of everything that needs to survive app restarts.
// Deliberately excludes mesh vertices / texture pixels — only their paths.
struct SceneSnapshot {
  struct ObjectEntry {
    uint32_t id = 0;
    std::string mesh_path;          // Mesh::fname
    std::string texture_path;       // Texture::path
    model::ObjectProperties props;  // transform + style only
  };

  model::Vec3D cam_target = model::Camera::kDefaultTarget;
  float cam_distance = model::Camera::kDefaultDistanceFactor, cam_pitch = .0f,
        cam_yaw = .0f;
  float cam_radius = 1.0f;
  bool cam_perspective = true;

  // Point lights (replaces single light_pos/light_col/light_intensity)
  struct PointLightEntry {
    model::Vec3D pos = {};
    float intensity = 0.5f;
    model::ColorRGBA col = {1.0f, 1.0f, 1.0f, 1.0f};
    bool enabled = true;

    bool operator==(const PointLightEntry& o) const {
      return pos == o.pos && intensity == o.intensity && col == o.col &&
             enabled == o.enabled;
    }
  };
  Vector<PointLightEntry> point_lights;

  // Kept for backward compatibility
  model::Vec3D light_pos = {};
  model::ColorRGBA light_col = {};
  float light_intensity = 0.5f;

  model::ColorRGBA ambient_col = {};
  float ambient_intensity = 0.15f;
  model::ColorRGBA background = {0.2f, 0.3f, 0.3f, 1.0f};  // green ?
  Vector<ObjectEntry> objects;
};

class SceneSerializer {
 public:
  static std::string ToJson(const SceneSnapshot& snap);
  static SceneSnapshot FromJson(const std::string& json);  // defaults on error
  static std::string ReadFile(const std::string& path);    // "" on error
  static bool WriteToFile(const std::string& json, const std::string& path);
};

}  // namespace ec::view
#endif
