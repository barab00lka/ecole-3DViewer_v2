#ifndef MODEL_RAYTRACER_H_
#define MODEL_RAYTRACER_H_

#include <containers/ec_vector.h>
#include <model/color.h>
#include <model/hit.h>
#include <model/material.h>
#include <model/ray.h>
#include <model/scene.h>

#include <atomic>
#include <cstdint>

namespace ec::model {

using ec::Vector;

// Ray tracer producing an image from the current scene settings.
//
// Responsibilities:
//   * primary rays from the camera (perspective / orthographic),
//   * closest-hit search over OBJ triangle meshes (world-transformed),
//   * an optional infinite floor plane,
//   * Phong-like lighting (ambient + directional/point light + shadows),
//   * recursive reflections, refractions and transparency per object material,
//   * output as an RGBA pixel buffer.
class RayTracer {
 public:
  static constexpr size_t kMaxWidth = 1920;
  static constexpr size_t kMaxHeight = 1440;
  static constexpr int kMaxRayBounces =
      3;  // recursion depth for reflection / refraction

  explicit RayTracer(const SceneSettings& scene);

  void set_scene(const SceneSettings& scene) { scene_ = &scene; }
  const SceneSettings& scene() const { return *scene_; }

  // Traces one ray through the scene and returns the surface color.
  ColorRGBA TraceRay(const Ray& ray, int depth) const;

  // Finds the closest intersection of `ray` with any object in the scene
  // (OBJ meshes, optional floor). Returns true on hit; `hit` holds the
  // closest hit in world space.
  bool Intersect(const Ray& ray, Hit& hit) const;

  // Renders the full image into an RGBA buffer (width*height*4 bytes).
  Vector<uint8_t> Render(size_t width, size_t height) const;
  uint16_t Progress() const noexcept {
    return progress_.load(std::memory_order_acquire);
  }
  bool IsRendering() const noexcept {
    return rendering_.load(std::memory_order_acquire);
  }

 private:
  ColorRGBA Shade(const Hit& hit, const Ray& ray, int depth,
                  const MaterialProperties& mat) const;
  ColorRGBA ComputeLighting(const Hit& hit, const Vec3D& normal,
                            const Vec3D& view_dir, const ColorRGBA& base,
                            const MaterialProperties& mat) const;
  ColorRGBA ComputeReflection(const Hit& hit, const Ray& ray,
                              const MaterialProperties& mat, int depth) const;
  ColorRGBA ComputeRefraction(const Hit& hit, const Ray& ray,
                              const MaterialProperties& mat, int depth) const;
  Vec3D ReflectDirection(const Vec3D& incident, const Vec3D& normal) const;
  bool RefractDirection(const Vec3D& incident, const Vec3D& normal, float eta,
                        Vec3D& refracted) const;
  bool Shadowed(const Vec3D& point, const Vec3D& normal, const Vec3D& light_dir,
                float max_dist) const;
  bool IntersectFloor(const Ray& ray, Hit& hit) const;
  Ray PrimaryRay(int x, int y, int w, int h, const MyMat4& inv_vp) const;
  ColorRGBA BackgroundColor(const Ray& ray) const;
  const SceneSettings* scene_ = nullptr;
  mutable std::atomic<uint16_t> progress_{0u};
  mutable std::atomic<bool> rendering_{false};
};

}  // namespace ec::model

#endif  // MODEL_RAYTRACER_H_
