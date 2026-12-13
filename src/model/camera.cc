#include <model/camera.h>

#include <algorithm>
#include <cmath>

namespace ec::model {

MyMat4 Camera::projection() const {
  const float aspect = view_h_ > 1e-6f ? view_w_ / view_h_ : 1.0f;
  auto c = clip_planes();
  if (perspective_) {
    const float fovY = 45.0f * static_cast<float>(M_PI) / 180.0f;
    return MyMat4::Perspective(fovY, aspect, c.near, c.far);
  } else {
    const float half = 1.5f * scene_radius_;
    return MyMat4::Ortho(-half * aspect, half * aspect, -half, half, c.near,
                         c.far);
  }
}

void Camera::fit_to_scene(const Vec3D& center, float radius) {
  scene_radius_ = (radius > 1e-6f) ? radius : 1.0f;
  distance_ = kDefaultDistanceFactor * scene_radius_;
  target_ = center;
  // pitch_ / yaw_ intentionally untouched — user's orbit survives loads.
}

MyMat4 Camera::view() const {
  // Orbit view:
  //   p_view = T(0,0,-d) · Rx(pitch) · Ry(-yaw) · T(-target) · p_world
  //
  // Reading it right-to-left: move world so target sits at origin, rotate
  // back by yaw/pitch so the camera's orbit angle becomes the world's, then
  // slide the camera back by d along the (now camera-aligned) -Z.
  return MyMat4::Translation(0, 0, -distance_) * MyMat4::RotationX(pitch_) *
         MyMat4::RotationY(-yaw_) *
         MyMat4::Translation(-target_.x, -target_.y, -target_.z);
}

Vec3D Camera::cam_pos() const {
  // eye = target + d · (sin(yaw)cos(pitch), sin(pitch), cos(yaw)cos(pitch))
  // Sanity: pitch=yaw=0 → eye = target + (0,0,d), matches the pre-orbit code.
  const float cp = std::cos(pitch_), sp = std::sin(pitch_);
  const float cy = std::cos(yaw_), sy = std::sin(yaw_);
  return {
      target_.x + distance_ * sy * cp,
      target_.y + distance_ * sp,
      target_.z + distance_ * cy * cp,
  };
}

Camera::planes Camera::clip_planes() const {
  return {.near = std::max(1e-5f, distance_ * kNearPlaneFactor),
          .far = std::max(distance_ * kFarPlaneFactor,
                          scene_radius_ * 2.0f + distance_)};
}

}  // namespace ec::model
