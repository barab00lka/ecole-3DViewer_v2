#ifndef MODEL_RAY_H_
#define MODEL_RAY_H_

#include <model/mat4.h>
#include <model/vec3.h>

namespace ec::model {

struct Ray {
  Vec3D origin{};
  Vec3D direction{};

  Vec3D at(float distance) const { return origin + direction * distance; }

  Ray transformed(const MyMat4& matrix) const {
    return {transform_point(matrix, origin),
            transform_direction(matrix, direction)};
  }

 private:
  static Vec3D transform_point(const MyMat4& matrix, const Vec3D& point) {
    const float x = matrix(0, 0) * point.x + matrix(0, 1) * point.y +
                    matrix(0, 2) * point.z + matrix(0, 3);
    const float y = matrix(1, 0) * point.x + matrix(1, 1) * point.y +
                    matrix(1, 2) * point.z + matrix(1, 3);
    const float z = matrix(2, 0) * point.x + matrix(2, 1) * point.y +
                    matrix(2, 2) * point.z + matrix(2, 3);
    const float w = matrix(3, 0) * point.x + matrix(3, 1) * point.y +
                    matrix(3, 2) * point.z + matrix(3, 3);
    return w == 0.0f ? Vec3D{x, y, z} : Vec3D{x / w, y / w, z / w};
  }

  static Vec3D transform_direction(const MyMat4& matrix,
                                   const Vec3D& direction) {
    return {matrix(0, 0) * direction.x + matrix(0, 1) * direction.y +
                matrix(0, 2) * direction.z,
            matrix(1, 0) * direction.x + matrix(1, 1) * direction.y +
                matrix(1, 2) * direction.z,
            matrix(2, 0) * direction.x + matrix(2, 1) * direction.y +
                matrix(2, 2) * direction.z};
  }
};

}  // namespace ec::model

#endif