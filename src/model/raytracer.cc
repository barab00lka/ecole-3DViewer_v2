#include <model/raytracer.h>
#include <model/scene_intersect.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <mutex>
#include <thread>

namespace ec::model {

namespace {

inline float Clamp01(float v) {
  if (v < 0.0f) return 0.0f;
  if (v > 1.0f) return 1.0f;
  return v;
}

inline uint8_t ToByte(float c) {
  return static_cast<uint8_t>(Clamp01(c) * 255.0f + 0.5f);
}

// Infinite floor plane at y = 0, facing +Y.
bool IntersectFloorPlane(const Ray& ray, Hit& hit) {
  constexpr float kEps = 1e-4f;
  if (std::fabs(ray.direction.y) < 1e-6f) return false;
  const float t = (0.0f - ray.origin.y) / ray.direction.y;
  if (t < kEps) return false;
  hit.distance = t;
  hit.position = ray.at(t);
  hit.normal = {0.0f, 1.0f, 0.0f};
  hit.shape = nullptr;
  return true;
}

}  // namespace

RayTracer::RayTracer(const SceneSettings& scene) : scene_(&scene) {}

Ray RayTracer::PrimaryRay(int x, int y, int w, int h,
                          const MyMat4& inv_vp) const {
  const float nx = 2.0f * (x + 0.5f) / static_cast<float>(w) - 1.0f;
  const float ny = 1.0f - 2.0f * (y + 0.5f) / static_cast<float>(h);
  // NDC near/far plane corners (z = -1 / +1) mapped back to world space.
  const Vec3D near_p = TransformPoint(inv_vp, {nx, ny, -1.0f});
  const Vec3D far_p = TransformPoint(inv_vp, {nx, ny, 1.0f});
  Ray ray;
  ray.origin = near_p;
  ray.direction = far_p - near_p;
  if (ray.direction.length() < 1e-6f) ray.direction = {0.0f, 0.0f, 1.0f};
  ray.direction = ray.direction * (1.0f / ray.direction.length());
  return ray;
}

ColorRGBA RayTracer::TraceRay(const Ray& ray, int depth) const {
  Hit hit;
  if (!Intersect(ray, hit)) {
    return BackgroundColor(ray);
  }

  const MaterialProperties& mat = hit.material;
  ColorRGBA color = Shade(hit, ray, depth, mat);

  // Recursive reflections / refractions / transparency
  if (depth > 0) {
    const float R = mat.reflection;
    const float T = mat.transparency();

    if (R > 1e-4f) {
      ColorRGBA refl = ComputeReflection(hit, ray, mat, depth - 1);
      color.r = color.r * (1.0f - R) + refl.r * R;
      color.g = color.g * (1.0f - R) + refl.g * R;
      color.b = color.b * (1.0f - R) + refl.b * R;
    }
    if (T > 1e-4f) {
      ColorRGBA refr = ComputeRefraction(hit, ray, mat, depth - 1);
      color.r = color.r * (1.0f - T) + refr.r * T;
      color.g = color.g * (1.0f - T) + refr.g * T;
      color.b = color.b * (1.0f - T) + refr.b * T;
    }
  }

  // Alpha is forced to 1.0: this tracer produces opaque samples, and forcing
  // it here keeps every recursive TraceRay() return homogeneous.
  color.a = 1.0f;
  return color;
}

bool RayTracer::Intersect(const Ray& ray, Hit& hit) const {
  Hit best{};
  bool found = IntersectScene(*scene_, ray, best);

  if (scene_->is_floor_enabled()) {
    Hit floor_hit{};
    if (IntersectFloorPlane(ray, floor_hit) &&
        (!found || floor_hit.distance < best.distance)) {
      best = floor_hit;
      found = true;
    }
  }

  hit = best;
  return found;
}

bool RayTracer::IntersectFloor(const Ray& ray, Hit& hit) const {
  return IntersectFloorPlane(ray, hit);
}

ColorRGBA RayTracer::BackgroundColor(const Ray& /*ray*/) const {
  return scene_->col_bg();
}
ColorRGBA RayTracer::Shade(const Hit& hit, const Ray& ray, int depth,
                           const MaterialProperties& mat) const {
  (void)depth;
  const ColorRGBA base = mat.base_color;

  Vec3D view_dir = ray.origin - hit.position;
  view_dir = view_dir * (1.0f / view_dir.length());

  Vec3D normal = hit.normal;
  if (normal.dot(view_dir) < 0.0f) normal = normal * (-1.0f);

  return ComputeLighting(hit, normal, view_dir, base, mat);
}

ColorRGBA RayTracer::ComputeLighting(const Hit& hit, const Vec3D& normal,
                                     const Vec3D& view_dir,
                                     const ColorRGBA& base,
                                     const MaterialProperties& mat) const {
  const SceneSettings& scene = *scene_;

  // Ambient term.
  const ColorRGBA ambient_col = scene.ambient_col();
  const float ambient_i = scene.ambient_intens();
  ColorRGBA result{
      ambient_col.r * ambient_i * base.r,
      ambient_col.g * ambient_i * base.g,
      ambient_col.b * ambient_i * base.b,
      base.a,
  };

  // Iterate over all enabled point lights.
  for (const auto& light : scene.point_lights()) {
    if (!light.enabled) continue;

    const ColorRGBA light_col = light.col;
    const float light_i = light.intensity;
    const Vec3D light_pos = light.pos;
    const Vec3D to_light = light_pos - hit.position;
    const float dist_to_light = to_light.length();
    if (dist_to_light < 1e-6f) continue;
    const Vec3D light_dir = to_light * (1.0f / dist_to_light);

    const bool in_shadow =
        Shadowed(hit.position, normal, light_dir, dist_to_light);

    if (!in_shadow) {
      // Diffuse (Lambert).
      const float diff = std::max(0.0f, normal.dot(light_dir));
      result.r += light_i * light_col.r * diff * base.r;
      result.g += light_i * light_col.g * diff * base.g;
      result.b += light_i * light_col.b * diff * base.b;

      // Specular (Blinn-Phong). Roughness makes the highlight broader.
      const Vec3D h = (light_dir + view_dir);
      const float h_len = h.length();
      const Vec3D h_norm = h_len > 1e-6f ? h * (1.0f / h_len) : Vec3D{};
      const float spec_exp = 32.0f * std::max(0.1f, 1.0f - mat.roughness);
      const float spec = std::pow(std::max(0.0f, normal.dot(h_norm)), spec_exp);
      result.r += light_i * light_col.r * spec;
      result.g += light_i * light_col.g * spec;
      result.b += light_i * light_col.b * spec;
    }
  }

  return result;
}

bool RayTracer::Shadowed(const Vec3D& point, const Vec3D& normal,
                         const Vec3D& light_dir, float max_dist) const {
  constexpr float kBias = 1e-3f;
  // Orient normal towards the light so the bias pushes the ray away from
  // the surface in the direction of the light.
  Vec3D shadow_normal = normal;
  if (shadow_normal.dot(light_dir) < 0.0f) {
    shadow_normal = shadow_normal * (-1.0f);
  }
  Ray shadow_ray{point + shadow_normal * kBias, light_dir};
  Hit shadow_hit{};
  if (!Intersect(shadow_ray, shadow_hit)) return false;
  return shadow_hit.distance < max_dist - kBias;
}

Vector<uint8_t> RayTracer::Render(size_t width, size_t height) const {
  const size_t w = std::clamp(width, static_cast<size_t>(1), kMaxWidth);
  const size_t h = std::clamp(height, static_cast<size_t>(1), kMaxHeight);
  Vector<uint8_t> buf(w * h * 4u);

  const Camera& cam = scene_->camera();
  const MyMat4 vp = cam.projection() * cam.view();
  const MyMat4 inv_vp = static_cast<MyMat4>(vp.InverseMatrix());

  scene_->ensure_kd_tree();  // build once, workers only read

  progress_.store(0u, std::memory_order_relaxed);
  rendering_.store(true, std::memory_order_release);

  // Clears the flag on every exit path, including exceptions.
  struct RenderingGuard {
    std::atomic<bool>& flag;
    ~RenderingGuard() { flag.store(false, std::memory_order_release); }
  } guard{rendering_};

  std::atomic<size_t> next_row{0};
  std::atomic<size_t> rows_done{0};
  std::atomic<bool> failed{false};
  std::exception_ptr error;
  std::mutex error_mutex;

  auto worker = [&] {
    try {
      for (size_t y = next_row.fetch_add(1, std::memory_order_relaxed);
           y < h && !failed.load(std::memory_order_relaxed);
           y = next_row.fetch_add(1, std::memory_order_relaxed)) {
        for (size_t x = 0; x < w; ++x) {
          const Ray ray = PrimaryRay(x, y, w, h, inv_vp);
          const ColorRGBA color = TraceRay(ray, kMaxRayBounces);

          const size_t idx = (y * w + x) * 4u;
          buf[idx] = ToByte(color.r);
          buf[idx + 1] = ToByte(color.g);
          buf[idx + 2] = ToByte(color.b);
          buf[idx + 3] = 255;
        }

        // Row finished. Cap at 99 here; 100 is set only after join.
        const size_t done =
            rows_done.fetch_add(1, std::memory_order_relaxed) + 1;
        const uint16_t pct =
            static_cast<uint16_t>(std::min<size_t>(99, done * 100 / h));
        uint16_t cur = progress_.load(std::memory_order_relaxed);
        while (pct > cur && !progress_.compare_exchange_weak(
                                cur, pct, std::memory_order_relaxed)) {
        }
      }
    } catch (...) {
      std::lock_guard<std::mutex> lock(error_mutex);
      if (!error) error = std::current_exception();
      failed.store(true, std::memory_order_relaxed);
    }
  };

  const size_t hw = std::max<size_t>(1, std::thread::hardware_concurrency());
  const size_t n_threads = std::min(hw, h);
  const size_t n_extra = n_threads - 1;

  {
    auto pool = std::make_unique<std::jthread[]>(n_extra);
    for (size_t t = 0; t < n_extra; ++t) pool[t] = std::jthread(worker);
    worker();
  }  // all workers joined here

  if (error) std::rethrow_exception(error);  // guard clears rendering_

  progress_.store(100u, std::memory_order_release);
  rendering_.store(false, std::memory_order_release);
  return buf;
}

Vec3D RayTracer::ReflectDirection(const Vec3D& incident,
                                  const Vec3D& normal) const {
  // r = d - 2 * (d . n) * n
  return incident - normal * (2.0f * incident.dot(normal));
}

bool RayTracer::RefractDirection(const Vec3D& incident, const Vec3D& normal,
                                 float eta, Vec3D& refracted) const {
  const float cos_i = -incident.dot(normal);
  const float sin_t2 = eta * eta * (1.0f - cos_i * cos_i);
  if (sin_t2 > 1.0f) {
    return false;  // total internal reflection
  }
  const float cos_t = std::sqrt(1.0f - sin_t2);
  refracted = incident * eta + normal * (eta * cos_i - cos_t);
  return true;
}

ColorRGBA RayTracer::ComputeReflection(const Hit& hit, const Ray& ray,
                                       const MaterialProperties& mat,
                                       int depth) const {
  (void)mat;  // reserved for fresnel-based reflection weighting
  constexpr float kBias = 1e-3f;
  Vec3D normal = hit.normal;
  if (normal.dot(ray.direction) > 0.0f) {
    normal = normal * (-1.0f);
  }
  const Vec3D refl_dir = ReflectDirection(ray.direction * (-1.0f), normal);
  Ray refl_ray{hit.position + refl_dir * kBias, refl_dir};
  return TraceRay(refl_ray, depth);
}

ColorRGBA RayTracer::ComputeRefraction(const Hit& hit, const Ray& ray,
                                       const MaterialProperties& mat,
                                       int depth) const {
  constexpr float kBias = 1e-3f;
  Vec3D normal = hit.normal;
  float eta = 1.0f / mat.refractive_index;  // air -> object
  bool entering = ray.direction.dot(normal) < 0.0f;
  if (!entering) {
    // exiting object
    normal = normal * (-1.0f);
    eta = mat.refractive_index;
  }
  Vec3D refr_dir{};
  if (!RefractDirection(ray.direction, normal, eta, refr_dir)) {
    return BackgroundColor(ray);  // total internal reflection
  }
  Ray refr_ray{hit.position + refr_dir * kBias, refr_dir};
  return TraceRay(refr_ray, depth);
}

}  // namespace ec::model
