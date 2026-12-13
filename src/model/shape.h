#ifndef MODEL_SHAPE_H_
#define MODEL_SHAPE_H_

#include <model/hit.h>
#include <model/mat4.h>
#include <model/material.h>
#include <model/ray.h>

namespace ec::model {

class Shape {
 public:
  virtual ~Shape() = default;

  bool intersect(const Ray& world_ray, Hit& hit) const {
    const Ray local_ray = world_ray.transformed(inverse_transform_);
    Hit local_hit;
    if (!intersect_local(local_ray, local_hit)) return false;

    hit = local_hit;
    hit.position = world_ray.at(local_hit.distance);
    hit.normal = normalize(
        transform_normal(normal_at_local(local_ray.at(local_hit.distance))));
    hit.shape = this;
    hit.material = material_;
    return true;
  }

  void transform(const MyMat4& value) {
    transform_ = value;
    inverse_transform_ = static_cast<MyMat4>(transform_.InverseMatrix());
    inverse_transpose_ = static_cast<MyMat4>(inverse_transform_.Transposed());
  }
  const MyMat4& transform() const { return transform_; }

  MaterialProperties& material() { return material_; }
  const MaterialProperties& material() const { return material_; }

 protected:
  virtual bool intersect_local(const Ray& local_ray, Hit& hit) const = 0;
  virtual Vec3D normal_at_local(const Vec3D& local_point) const = 0;

 private:
  Vec3D transform_normal(const Vec3D& normal) const {
    return {inverse_transpose_(0, 0) * normal.x +
                inverse_transpose_(0, 1) * normal.y +
                inverse_transpose_(0, 2) * normal.z,
            inverse_transpose_(1, 0) * normal.x +
                inverse_transpose_(1, 1) * normal.y +
                inverse_transpose_(1, 2) * normal.z,
            inverse_transpose_(2, 0) * normal.x +
                inverse_transpose_(2, 1) * normal.y +
                inverse_transpose_(2, 2) * normal.z};
  }

 protected:
  static Vec3D normalize(const Vec3D& vector) {
    const float length = vector.length();
    return length > 1e-6f ? vector * (1.0f / length) : Vec3D{};
  }

 private:
  MyMat4 transform_{};
  MyMat4 inverse_transform_{};
  MyMat4 inverse_transpose_{};
  MaterialProperties material_{};
};

}  // namespace ec::model

#endif
