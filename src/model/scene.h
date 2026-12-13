#ifndef MODEL_SCENE_H_
#define MODEL_SCENE_H_

#include <containers/ec_list.h>
#include <model/camera.h>
#include <model/color.h>
#include <model/kdtree.h>
#include <model/mat4.h>
#include <model/object.h>
#include <model/vec3.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace ec::model {
using ec::List;

struct Lightsource {
  Vec3D pos = {};
  float intensity = 0.5f;
  ColorRGBA col = {1.0f, 1.0f, 1.0f, 1.0f};
  bool enabled = true;
};

struct SceneSettings {
  // ── Entities ────────────────────────────────────────────────────────
  List<ObjectProperties>& entities() { return entities_; }
  const List<ObjectProperties>& entities() const { return entities_; }

  ObjectProperties* find_by_id(uint32_t id) {
    for (auto& e : entities_)
      if (e.id() == id) return &e;
    return nullptr;
  }
  const ObjectProperties* find_by_id(uint32_t id) const {
    for (const auto& e : entities_)
      if (e.id() == id) return &e;
    return nullptr;
  }

  void push_entity(ObjectProperties obj) {
    entities_.push_back(std::move(obj));
    scene_changed_ = true;
    invalidate_kd_tree();
  }

  void remove_entity(uint32_t id) {
    for (auto it = entities_.begin(); it != entities_.end(); ++it) {
      if (it->id() == id) {
        entities_.erase(it);
        scene_changed_ = true;
        invalidate_kd_tree();
        return;
      }
    }
  }
  void clear_entities() {
    entities_.clear();
    scene_changed_ = true;
    invalidate_kd_tree();
  }

  // background ─────────────────────────────────────────────
  ColorRGBA col_bg() const { return col_bg_; }
  void col_bg(ColorRGBA c) { col_bg_ = c; }

  // ── Lighting ────────────────────────────────────────────────────────
  // Main light (kept for backward compatibility; also acts as point light 0)
  Vec3D light_offset() const {
    return point_lights_.empty() ? Vec3D{} : point_lights_.front().pos;
  }
  void light_offset(Vec3D p) {
    ensure_main_light();
    point_lights_.front().pos = p;
  }
  ColorRGBA light_col() const {
    return point_lights_.empty() ? ColorRGBA{} : point_lights_.front().col;
  }
  void light_col(ColorRGBA c) {
    ensure_main_light();
    point_lights_.front().col = c;
  }
  void light_intens(float i) {
    ensure_main_light();
    point_lights_.front().intensity = i;
  }
  float light_intens() const {
    return point_lights_.empty() ? 0.0f : point_lights_.front().intensity;
  }

  // Point lights (up to 5 additional, plus the main one = 6 total)
  static constexpr size_t kMaxPointLights = 6;
  struct PointLight {
    Vec3D pos = {};
    float intensity = 0.5f;
    ColorRGBA col = {1.0f, 1.0f, 1.0f, 1.0f};
    bool enabled = true;

    bool operator==(const PointLight& o) const {
      return pos == o.pos && intensity == o.intensity && col == o.col &&
             enabled == o.enabled;
    }
  };

  const List<PointLight>& point_lights() const { return point_lights_; }
  List<PointLight>& point_lights() { return point_lights_; }

  void add_point_light(const PointLight& light) {
    if (point_lights_.size() < kMaxPointLights) {
      point_lights_.push_back(light);
      scene_changed_ = true;
    }
  }

  void remove_point_light(size_t index) {
    if (index < point_lights_.size()) {
      auto it = point_lights_.begin();
      for (size_t i = 0; i < index; ++i) ++it;
      point_lights_.erase(it);
      scene_changed_ = true;
    }
  }

  void clear_point_lights() {
    point_lights_.clear();
    scene_changed_ = true;
  }

  // Ensure at least one light exists (the main light)
  void ensure_main_light() {
    if (point_lights_.empty()) {
      point_lights_.push_back(PointLight{});
      scene_changed_ = true;
    }
  }

  // Call this during initialization to set up default main light
  void init_default_lights() {
    if (point_lights_.empty()) {
      PointLight main_light;
      main_light.pos = {0.0f, 2.0f, 0.0f};
      main_light.intensity = 0.5f;
      main_light.col = {1.0f, 1.0f, 1.0f, 1.0f};
      main_light.enabled = true;
      point_lights_.push_back(main_light);
      scene_changed_ = true;
    }
  }

  ColorRGBA ambient_col() const { return ambient_.col; }
  void ambient_col(ColorRGBA c) { ambient_.col = c; }
  void ambient_intens(float i) { ambient_.intensity = i; }
  float ambient_intens() const { return ambient_.intensity; }

  // ── Camera and view ────────────────────────────────────────────────
  Camera& camera() {
    scene_changed_ = true;
    return camera_;
  }
  const Camera& camera() const { return camera_; }
  const float* mvp_mat4(const MyMat4& model_matrix) {
    if (scene_changed_) {
      cur_view_proj_ = camera_.projection() * camera_.view();
      scene_changed_ = false;
    }
    cur_mvp_ = cur_view_proj_ * model_matrix;
    return cur_mvp_.data();
  }

  Vec3D cam_target() const { return camera_.target_; }
  Vec3D cam_pos() const { return camera_.cam_pos(); }
  float radius() const { return camera_.scene_radius_; }
  bool is_perspective() const { return camera_.perspective_; }

  void set_perspective(bool v = true) {
    camera_.perspective_ = v;
    scene_changed_ = true;
  }
  void set_viewport(float w, float h) {
    camera_.view_w_ = w;
    camera_.view_h_ = h;
    scene_changed_ = true;
  }
  bool is_floor_enabled() const { return draw_floor; }
  void set_floor_enabled(bool v = true) {
    draw_floor = v;
    scene_changed_ = true;
  }

  // Note: entities_ is intentionally NOT compared — mesh/texture data is
  // runtime-only and not persisted, so entity-diffing never corresponds to
  // a real cfg change. If you ever serialize mesh paths, add the comparison.
  bool operator==(const SceneSettings& o) const {
    return col_bg_ == o.col_bg_ && point_lights_ == o.point_lights_ &&
           ambient_.col == o.ambient_.col &&
           ambient_.intensity == o.ambient_.intensity &&
           camera_.perspective_ == o.camera_.perspective_ &&
           camera_.projection() == o.camera_.projection() &&
           camera_.distance_ == o.camera_.distance_ &&
           camera_.scene_radius_ == o.camera_.scene_radius_ &&
           camera_.target_ == o.camera_.target_ && draw_floor == o.draw_floor;
  }

 private:
  List<ObjectProperties> entities_;
  Camera camera_;
  List<PointLight> point_lights_;
  struct {
    float intensity = 0.15f;
    ColorRGBA col = {1.0f, 1.0f, 1.0f, 1.0f};
  } ambient_;
  ColorRGBA col_bg_ = {0.2f, 0.3f, 0.3f, 1.0f};
  bool draw_floor = true;

  MyMat4 cur_view_proj_{};
  MyMat4 cur_mvp_{};
  bool scene_changed_ = true;

 public:
  // KD-tree for ray acceleration (built lazily on first intersect)
  mutable std::unique_ptr<KDTree> kd_tree_;
  mutable bool kd_tree_dirty_ = true;

  // Public accessors for KD-tree (used by IntersectScene)
  const KDTree* kd_tree() const { return kd_tree_.get(); }
  void ensure_kd_tree() const {
    if (!kd_tree_dirty_) {
      return;
    } else {
      Vector<EntityRef> entities;
      entities.reserve(entities_.size());
      for (const auto& entity : entities_) {
        EntityRef ref;
        ref.entity = &entity;
        ref.bounds = ComputeEntityBounds(entity);
        if (ref.bounds.valid()) {
          entities.push_back(ref);
        }
      }
      kd_tree_ = std::make_unique<KDTree>();
      kd_tree_->Build(entities);
      kd_tree_dirty_ = false;
    }
  }

  // Invalidate KD-tree when entities change
  void invalidate_kd_tree() const { kd_tree_dirty_ = true; }
};

}  // namespace ec::model
#endif
