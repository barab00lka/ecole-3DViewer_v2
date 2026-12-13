#ifndef MODEL_OBJECT_H_
#define MODEL_OBJECT_H_

#include <model/color.h>
#include <model/mat4.h>
#include <model/material.h>
#include <model/texture.h>
#include <model/vec3.h>
#include <model/wireframe_mesh.h>

#include <cstdint>

namespace ec::model {

enum class EdgeStyle { Solid, Dashed };
enum class VertexStyle { None, Circles, Squares };
enum class ShadingStyle { None, Flat, Smooth };

// Analytically described stereometric primitives from the standard pool.
// The same PrimitiveSpec drives both representations of an entity:
// a polygonal Mesh approximation for the viewer and the analytic Shape
// (model/primitives.h) for ray tracing. Local-space conventions match the
// analytic classes exactly: sphere/cylinder/cube are centred on the origin
// (cylinder axis along Y), cone and pyramid sit on the y=0 base plane with
// their apex at y=height.
enum class PrimitiveKind { None, Sphere, Cylinder, Cone, Cube, Pyramid };

struct PrimitiveSpec {
  PrimitiveKind kind = PrimitiveKind::None;
  float radius = 1.0f;              // Sphere, Cylinder, Cone (base)
  float height = 2.0f;              // Cylinder (centred), Cone, Pyramid
  float base_half = 0.5f;           // Pyramid (square base half-extent)
  Vec3D half = {0.5f, 0.5f, 0.5f};  // Cube half-extents

  bool operator==(const PrimitiveSpec& o) const {
    return kind == o.kind && radius == o.radius && height == o.height &&
           base_half == o.base_half && half == o.half;
  }
};

struct Appearance {
  MaterialProperties material_;
  ColorRGBA col_vt = {1.0f, 0.2f, 0.2f, 1.0f};
  ColorRGBA col_edge = {0.2f, 0.3f, 1.0f, 1.0f};

  float line_size = 1.0f;
  float vertex_size = 5.0f;

  EdgeStyle style_lines = EdgeStyle::Solid;
  VertexStyle style_vt = VertexStyle::None;
  ShadingStyle obj_shading = ShadingStyle::Flat;
};

class ObjectProperties {
 public:
  // Identity — stable across Vector reorderings / removals
  uint32_t id() const noexcept { return id_; }
  void id(uint32_t v) noexcept { id_ = v; }

  // Geometry / texture
  Mesh& mesh() { return mesh_; }
  const Mesh& mesh() const { return mesh_; }

  Texture& texture() { return texture_; }
  const Texture& texture() const { return texture_; }

  // Legacy API for raytracer
  MaterialProperties& material() { return style_.material_; }
  const MaterialProperties& material() const { return style_.material_; }

  // Analytic primitive descriptor (PrimitiveKind::None for OBJ meshes).
  // When set, mesh() holds the polygonal approximation used by the viewer
  // and ray tracing intersects the analytic description instead.
  PrimitiveSpec& primitive() { return primitive_; }
  const PrimitiveSpec& primitive() const { return primitive_; }
  void primitive(const PrimitiveSpec& spec) { primitive_ = spec; }
  bool is_primitive() const noexcept {
    return primitive_.kind != PrimitiveKind::None;
  }

  // Appearance
  Appearance& style() { return style_; }
  const Appearance& style() const { return style_; }

  // Affine setters
  void pitch(float radians);
  void yaw(float radians);
  void roll(float radians);
  void offset_x(float v);
  void offset_y(float v);
  void offset_z(float v);
  void offset(const Vec3D& v);
  void scale(float v);
  void pivot(const Vec3D& p);

  // Affine getters
  float pitch() const { return affine_.pitch; }
  float yaw() const { return affine_.yaw; }
  float roll() const { return affine_.roll; }
  float offset_x() const { return affine_.offset.x; }
  float offset_y() const { return affine_.offset.y; }
  float offset_z() const { return affine_.offset.z; }
  Vec3D offset() const { return affine_.offset; }
  float scale() const { return affine_.scale; }
  Vec3D pivot() const { return affine_.pivot; }

  // Derived matrices (lazily recomputed when transform changes)
  MyMat4 model() const;
  const float* model_mat4() const;
  const float* normal_mat4() const;

  bool operator==(const ObjectProperties& o) const;

 private:
  void refresh_cache() const;

  Mesh mesh_;
  Appearance style_;
  Texture texture_;
  PrimitiveSpec primitive_;
  struct {
    Vec3D pivot = {};
    Vec3D offset = {};
    float pitch = 0, yaw = 0, roll = 0, scale = 1;

    MyMat4 to_world_space() const {
      return MyMat4::Translation(offset.x, offset.y, offset.z) *
             MyMat4::RotationX(pitch) * MyMat4::RotationY(yaw) *
             MyMat4::RotationZ(roll) * MyMat4::ScaleUniform(scale) *
             MyMat4::Translation(-pivot.x, -pivot.y, -pivot.z);
    }
  } affine_;

  uint32_t id_ = 0;

  mutable bool dirty_ = true;
  mutable MyMat4 cur_model_{};
  mutable MyMat4 cur_normal_{};
};

}  // namespace ec::model
#endif
