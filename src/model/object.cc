#include <model/object.h>

namespace ec::model {

void ObjectProperties::pitch(float radians) {
  affine_.pitch = radians;
  dirty_ = true;
}
void ObjectProperties::yaw(float radians) {
  affine_.yaw = radians;
  dirty_ = true;
}
void ObjectProperties::roll(float radians) {
  affine_.roll = radians;
  dirty_ = true;
}

void ObjectProperties::offset_x(float v) {
  affine_.offset.x = v;
  dirty_ = true;
}
void ObjectProperties::offset_y(float v) {
  affine_.offset.y = v;
  dirty_ = true;
}
void ObjectProperties::offset_z(float v) {
  affine_.offset.z = v;
  dirty_ = true;
}

void ObjectProperties::offset(const Vec3D& v) {
  affine_.offset = v;
  dirty_ = true;
}
void ObjectProperties::scale(float v) {
  affine_.scale = v;
  dirty_ = true;
}
void ObjectProperties::pivot(const Vec3D& p) {
  affine_.pivot = p;
  dirty_ = true;
}

void ObjectProperties::refresh_cache() const {
  if (!dirty_) return;
  cur_model_ = affine_.to_world_space();
  cur_normal_ = static_cast<MyMat4>(cur_model_.InverseMatrix().Transposed());
  dirty_ = false;
}

MyMat4 ObjectProperties::model() const {
  refresh_cache();
  return cur_model_;
}

const float* ObjectProperties::model_mat4() const {
  refresh_cache();
  return cur_model_.data();
}

const float* ObjectProperties::normal_mat4() const {
  refresh_cache();
  return cur_normal_.data();
}

bool ObjectProperties::operator==(const ObjectProperties& o) const {
  return primitive_ == o.primitive_ &&
         style_.style_lines == o.style_.style_lines &&
         style_.style_vt == o.style_.style_vt &&
         style_.obj_shading == o.style_.obj_shading &&
         style_.col_edge == o.style_.col_edge &&
         style_.col_vt == o.style_.col_vt &&
         style_.material_.base_color == o.style_.material_.base_color &&
         style_.vertex_size == o.style_.vertex_size &&
         style_.line_size == o.style_.line_size;
}

}  // namespace ec::model
