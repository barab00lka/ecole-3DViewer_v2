#ifndef MODEL_MESH_SHAPE_H_
#define MODEL_MESH_SHAPE_H_

#include <model/shape.h>
#include <model/wireframe_mesh.h>

#include <cmath>

namespace ec::model {

class MeshShape final : public Shape {
 public:
  explicit MeshShape(const Mesh* mesh) : mesh_(mesh) {}

  const Mesh* mesh() const { return mesh_; }

 protected:
  bool intersect_local(const Ray& ray, Hit& hit) const override {
    if (!mesh_ || mesh_->vertices.empty() || mesh_->facets.size() < 3) {
      return false;
    }

    constexpr float kEps = 1e-6f;
    float best_t = std::numeric_limits<float>::infinity();
    Vec3D best_normal{};
    bool found = false;

    for (std::size_t i = 0; i + 2 < mesh_->facets.size(); i += 3) {
      const Vec3D& v0 = mesh_->vertices[mesh_->facets[i]].Position;
      const Vec3D& v1 = mesh_->vertices[mesh_->facets[i + 1]].Position;
      const Vec3D& v2 = mesh_->vertices[mesh_->facets[i + 2]].Position;

      const Vec3D edge1 = v1 - v0;
      const Vec3D edge2 = v2 - v0;
      const Vec3D h = ray.direction.cross(edge2);
      const float a = edge1.dot(h);
      if (std::fabs(a) < kEps) {
        continue;
      }

      const float f = 1.0f / a;
      const Vec3D s = ray.origin - v0;
      const float u = f * s.dot(h);
      if (u < 0.0f || u > 1.0f) {
        continue;
      }

      const Vec3D q = s.cross(edge1);
      const float v = f * ray.direction.dot(q);
      if (v < 0.0f || u + v > 1.0f) {
        continue;
      }

      const float t = f * edge2.dot(q);
      if (t < kEps) {
        continue;
      }

      if (t < best_t) {
        best_t = t;
        found = true;

        Vec3D face_normal = edge1.cross(edge2);
        const Vec3D& n0 = mesh_->vertices[mesh_->facets[i]].Normal;
        const Vec3D& n1 = mesh_->vertices[mesh_->facets[i + 1]].Normal;
        const Vec3D& n2 = mesh_->vertices[mesh_->facets[i + 2]].Normal;
        const float w = 1.0f - u - v;
        Vec3D normal = n0 * w + n1 * u + n2 * v;
        best_normal = (normal.length() > 1e-6f) ? normal : face_normal;
      }
    }

    if (!found) {
      return false;
    }

    hit.distance = best_t;
    last_normal_ = best_normal;
    return true;
  }

  Vec3D normal_at_local(const Vec3D&) const override { return last_normal_; }

 private:
  const Mesh* mesh_ = nullptr;
  mutable Vec3D last_normal_{};
};

}  // namespace ec::model

#endif