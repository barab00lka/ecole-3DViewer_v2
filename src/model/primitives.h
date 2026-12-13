#ifndef MODEL_PRIMITIVES_H_
#define MODEL_PRIMITIVES_H_

#include <model/shape.h>

#include <cmath>

namespace ec::model {

class Sphere final : public Shape {
 public:
  float radius = 1.0f;

 protected:
  bool intersect_local(const Ray& ray, Hit& hit) const override {
    const Vec3D o = ray.origin;
    const Vec3D d = ray.direction;
    const float a = d.dot(d);
    if (a < 1e-12f) return false;
    const float b = 2.0f * o.dot(d);
    const float c = o.dot(o) - radius * radius;
    const float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) return false;
    const float sq = std::sqrt(disc);
    float t = (-b - sq) / (2.0f * a);
    if (t < 1e-4f) {
      t = (-b + sq) / (2.0f * a);
      if (t < 1e-4f) return false;
    }
    hit.distance = t;
    return true;
  }

  Vec3D normal_at_local(const Vec3D& p) const override {
    return normalize(Vec3D{p.x, p.y, p.z} * (1.0f / radius));
  }
};

class Cylinder final : public Shape {
 public:
  float radius = 1.0f;
  float height = 2.0f;
  bool limited = true;

 protected:
  bool intersect_local(const Ray& ray, Hit& hit) const override {
    const Vec3D o = ray.origin;
    const Vec3D d = ray.direction;
    float best = std::numeric_limits<float>::infinity();
    bool found = false;

    // Side surface: x^2 + z^2 = radius^2
    const float a = d.x * d.x + d.z * d.z;
    if (a > 1e-12f) {
      const float b = 2.0f * (o.x * d.x + o.z * d.z);
      const float c = o.x * o.x + o.z * o.z - radius * radius;
      const float disc = b * b - 4.0f * a * c;
      if (disc >= 0.0f) {
        const float sq = std::sqrt(disc);
        float ts[2] = {(-b - sq) / (2.0f * a), (-b + sq) / (2.0f * a)};
        const float half = height * 0.5f;
        for (float t : ts) {
          if (t < 1e-4f) continue;
          const float y = o.y + t * d.y;
          if (limited && (y < -half - 1e-4f || y > half + 1e-4f)) continue;
          if (t < best) {
            best = t;
            found = true;
          }
        }
      }
    }

    // Caps
    if (limited && std::fabs(d.y) > 1e-12f) {
      const float half = height * 0.5f;
      float levels[2] = {-half, half};
      for (float y_level : levels) {
        const float t = (y_level - o.y) / d.y;
        if (t < 1e-4f) continue;
        const float x = o.x + t * d.x;
        const float z = o.z + t * d.z;
        if (x * x + z * z > radius * radius + 1e-4f) continue;
        if (t < best) {
          best = t;
          found = true;
        }
      }
    }

    if (!found) return false;
    hit.distance = best;
    return true;
  }

  Vec3D normal_at_local(const Vec3D& p) const override {
    const float half = height * 0.5f;
    if (limited && std::fabs(std::fabs(p.y) - half) < 1e-3f &&
        p.x * p.x + p.z * p.z <= radius * radius + 1e-3f) {
      return {0.0f, p.y > 0.0f ? 1.0f : -1.0f, 0.0f};
    }
    return normalize(Vec3D{p.x, 0.0f, p.z} * (1.0f / radius));
  }
};

class Cone final : public Shape {
 public:
  float radius = 1.0f;
  float height = 1.0f;

 protected:
  bool intersect_local(const Ray& ray, Hit& hit) const override {
    const Vec3D o = ray.origin;
    const Vec3D d = ray.direction;
    const float k = radius / height;
    const float k2 = k * k;
    const float a0 = height - o.y;

    const float A = d.x * d.x + d.z * d.z - k2 * d.y * d.y;
    const float B = 2.0f * (o.x * d.x + o.z * d.z + k2 * a0 * d.y);
    const float C = o.x * o.x + o.z * o.z - k2 * a0 * a0;

    auto consider = [&](float t) {
      if (t < 1e-4f) return false;
      const float y = o.y + t * d.y;
      return y >= -1e-4f && y <= height + 1e-4f;
    };

    float best = std::numeric_limits<float>::infinity();
    bool found = false;

    if (std::fabs(A) > 1e-12f) {
      const float disc = B * B - 4.0f * A * C;
      if (disc >= 0.0f) {
        const float sq = std::sqrt(disc);
        float ts[2] = {(-B - sq) / (2.0f * A), (-B + sq) / (2.0f * A)};
        for (float t : ts) {
          if (consider(t) && t < best) {
            best = t;
            found = true;
          }
        }
      }
    } else if (std::fabs(B) > 1e-12f) {
      const float t = -C / B;
      if (consider(t) && t < best) {
        best = t;
        found = true;
      }
    }

    // Base cap at y = 0
    if (std::fabs(d.y) > 1e-12f) {
      const float t = (0.0f - o.y) / d.y;
      if (consider(t)) {
        const float x = o.x + t * d.x;
        const float z = o.z + t * d.z;
        if (x * x + z * z <= radius * radius + 1e-4f && t < best) {
          best = t;
          found = true;
        }
      }
    }

    if (!found) return false;
    hit.distance = best;
    return true;
  }

  Vec3D normal_at_local(const Vec3D& p) const override {
    const float k2 = (radius / height) * (radius / height);
    if (std::fabs(p.y) < 1e-3f &&
        p.x * p.x + p.z * p.z <= radius * radius + 1e-3f) {
      return {0.0f, -1.0f, 0.0f};
    }
    return normalize(Vec3D{p.x, k2 * (height - p.y), p.z});
  }
};

class Cube final : public Shape {
 public:
  Vec3D half = {0.5f, 0.5f, 0.5f};

 protected:
  bool intersect_local(const Ray& ray, Hit& hit) const override {
    const Vec3D o = ray.origin;
    const Vec3D d = ray.direction;

    struct Plane {
      Vec3D n;
      float c;
    };
    const Plane planes[6] = {
        {{1.0f, 0.0f, 0.0f}, half.x}, {{-1.0f, 0.0f, 0.0f}, half.x},
        {{0.0f, 1.0f, 0.0f}, half.y}, {{0.0f, -1.0f, 0.0f}, half.y},
        {{0.0f, 0.0f, 1.0f}, half.z}, {{0.0f, 0.0f, -1.0f}, half.z},
    };

    float t_enter = -std::numeric_limits<float>::infinity();
    float t_exit = std::numeric_limits<float>::infinity();

    for (const Plane& p : planes) {
      const float denom = p.n.dot(d);
      const float t = (p.c - p.n.dot(o)) / denom;
      if (denom > 1e-12f) {
        if (t < t_exit) t_exit = t;
      } else if (denom < -1e-12f) {
        if (t > t_enter) t_enter = t;
      } else if (p.n.dot(o) > p.c + 1e-6f) {
        return false;
      }
    }

    if (t_enter > t_exit + 1e-6f) return false;

    float t = (t_enter > 1e-4f) ? t_enter : t_exit;
    if (t < 1e-4f) return false;
    hit.distance = t;
    return true;
  }

  Vec3D normal_at_local(const Vec3D& p) const override {
    const float ax = std::fabs(p.x), ay = std::fabs(p.y), az = std::fabs(p.z);
    if (ax >= ay && ax >= az) return {p.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f};
    if (ay >= az) return {0.0f, p.y > 0.0f ? 1.0f : -1.0f, 0.0f};
    return {0.0f, 0.0f, p.z > 0.0f ? 1.0f : -1.0f};
  }
};

class Pyramid final : public Shape {
 public:
  float base_half = 0.5f;
  float height = 1.0f;

 protected:
  bool intersect_local(const Ray& ray, Hit& hit) const override {
    const Vec3D o = ray.origin;
    const Vec3D d = ray.direction;
    const float b = base_half;
    const float h = height;

    struct Plane {
      Vec3D n;
      float c;
    };
    const Plane planes[5] = {
        {{h, b, 0.0f}, h * b},       {{-h, b, 0.0f}, h * b},
        {{0.0f, b, h}, h * b},       {{0.0f, b, -h}, h * b},
        {{0.0f, -1.0f, 0.0f}, 0.0f},
    };

    float t_enter = -std::numeric_limits<float>::infinity();
    float t_exit = std::numeric_limits<float>::infinity();

    for (const Plane& p : planes) {
      const float denom = p.n.dot(d);
      if (std::fabs(denom) <= 1e-12f) {
        if (p.n.dot(o) > p.c + 1e-6f) return false;
        continue;
      }
      const float t = (p.c - p.n.dot(o)) / denom;
      if (denom > 0.0f) {
        if (t < t_exit) t_exit = t;
      } else {
        if (t > t_enter) t_enter = t;
      }
    }

    if (t_enter > t_exit + 1e-6f) return false;

    float t = (t_enter > 1e-4f) ? t_enter : t_exit;
    if (t < 1e-4f) return false;
    hit.distance = t;
    return true;
  }

  Vec3D normal_at_local(const Vec3D& p) const override {
    const float b = base_half;
    const float h = height;
    const struct {
      Vec3D n;
      float c;
    } planes[5] = {
        {{h, b, 0.0f}, h * b},       {{-h, b, 0.0f}, h * b},
        {{0.0f, b, h}, h * b},       {{0.0f, b, -h}, h * b},
        {{0.0f, -1.0f, 0.0f}, 0.0f},
    };

    int best = -1;
    float best_err = 1e-3f;
    for (int i = 0; i < 5; ++i) {
      const float err = std::fabs(planes[i].n.dot(p) - planes[i].c);
      if (err < best_err) {
        best_err = err;
        best = i;
      }
    }
    if (best < 0) return {0.0f, 1.0f, 0.0f};
    return normalize(planes[best].n);
  }
};

}  // namespace ec::model

#endif