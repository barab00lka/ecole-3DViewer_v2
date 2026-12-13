#ifndef MODEL_CAMERA_H_
#define MODEL_CAMERA_H_

#include <model/mat4.h>
#include <model/vec3.h>

namespace ec::model {

struct Camera {
  // Framing: how many "radii back" the camera sits by default.
  static constexpr float kDefaultDistanceFactor = 3.f;

  // Near/far scale with scene radius — works for any model size.
  static constexpr float kNearPlaneFactor = 0.01f;  // near = 0.01 × radius
  static constexpr float kFarPlaneFactor = 100.f;   // far  = 100  × radius
  static constexpr Vec3D kDefaultTarget = {-5, 5, 5};

  struct planes {
    float near, far;
  };
  // Near/far scale with distance so they work at every zoom level and every
  // model size. The 1e-5 floor protects against denormal distances when the
  // user zooms into a tiny model. max() against scene_radius * 2 ensures the
  // whole model is inside [near, far] even when zoomed close.
  struct planes clip_planes() const;
  MyMat4 view() const;
  MyMat4 projection() const;
  Vec3D cam_pos() const;
  void fit_to_scene(const Vec3D& center, float radius);

  Vec3D target_ = kDefaultTarget;
  float distance_ = kDefaultDistanceFactor;  // sensible until first fit
  float pitch_ = .0f;
  float yaw_ = .0f;
  float scene_radius_ = 1.0f;
  float view_w_ = 1.0f;
  float view_h_ = 1.0f;
  bool perspective_ = true;
};

}  // namespace ec::model
#endif
