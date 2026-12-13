#ifndef MODEL_KDTREE_H_
#define MODEL_KDTREE_H_

#include <model/mat4.h>  // for TransformPoint
#include <model/mesh_shape.h>
#include <model/object.h>
#include <model/primitives.h>
#include <model/ray.h>
#include <model/vec3.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>

namespace ec::model {

// Forward declare the detail namespace function
namespace detail {
template <typename ShapeT>
bool TraceEntityShape(ShapeT& shape, const ObjectProperties& entity,
                      const Ray& ray, Hit& hit);
}

// Axis-aligned bounding box
struct AABB {
  Vec3D min{std::numeric_limits<float>::infinity(),
            std::numeric_limits<float>::infinity(),
            std::numeric_limits<float>::infinity()};
  Vec3D max{std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::lowest()};

  bool valid() const {
    return min.x <= max.x && min.y <= max.y && min.z <= max.z;
  }

  void expand(const Vec3D& p) {
    min.x = std::min(min.x, p.x);
    min.y = std::min(min.y, p.y);
    min.z = std::min(min.z, p.z);
    max.x = std::max(max.x, p.x);
    max.y = std::max(max.y, p.y);
    max.z = std::max(max.z, p.z);
  }

  void expand(const AABB& other) {
    if (other.valid()) {
      expand(other.min);
      expand(other.max);
    }
  }

  float surface_area() const {
    Vec3D d = max - min;
    return 2.0f * (d.x * d.y + d.y * d.z + d.z * d.x);
  }

  // Ray-AABB intersection (slab method)
  bool intersect(const Ray& ray, float& t_min, float& t_max) const {
    t_min = -std::numeric_limits<float>::infinity();
    t_max = std::numeric_limits<float>::infinity();

    auto get_axis = [](const Vec3D& v, int i) {
      return i == 0 ? v.x : (i == 1 ? v.y : v.z);
    };
    for (int i = 0; i < 3; ++i) {
      float inv_d = 1.0f / get_axis(ray.direction, i);
      float t0 = (get_axis(min, i) - get_axis(ray.origin, i)) * inv_d;
      float t1 = (get_axis(max, i) - get_axis(ray.origin, i)) * inv_d;
      if (inv_d < 0.0f) std::swap(t0, t1);
      t_min = std::max(t_min, t0);
      t_max = std::min(t_max, t1);
      if (t_max < t_min) return false;
    }
    return t_max >= 1e-4f;
  }

  Vec3D center() const { return (min + max) * 0.5f; }
  Vec3D extents() const { return max - min; }
};

// Forward declaration
struct KDNode;

// Entity reference for KD-tree (stores pointer to scene entity)
struct EntityRef {
  const ObjectProperties* entity = nullptr;
  AABB bounds;
};

// KD-tree node
struct KDNode {
  AABB bounds;
  bool is_leaf = false;
  Vector<EntityRef> entities;  // Only valid for leaf nodes
  std::unique_ptr<KDNode> left;
  std::unique_ptr<KDNode> right;
  int split_axis = -1;  // 0=x, 1=y, 2=z
  float split_pos = 0.0f;

  ~KDNode() = default;
};

class KDTree {
 public:
  static constexpr int kMaxEntitiesPerLeaf = 4;
  static constexpr int kMaxDepth = 32;

  KDTree() = default;
  ~KDTree() = default;

  void Build(const Vector<EntityRef>& entities) {
    if (entities.empty()) {
      root_ = nullptr;
      return;
    }
    Vector<EntityRef> ents = entities;
    root_ = BuildRecursive(ents, 0);
  }

  // Traverse tree and find closest hit
  bool Intersect(const Ray& world_ray, Hit& hit) const {
    if (!root_) return false;
    float t_min, t_max;
    if (!root_->bounds.intersect(world_ray, t_min, t_max)) return false;
    return IntersectRecursive(root_.get(), world_ray, hit, t_min, t_max);
  }

 private:
  std::unique_ptr<KDNode> root_;

  std::unique_ptr<KDNode> BuildRecursive(Vector<EntityRef>& entities,
                                         int depth) {
    auto node = std::make_unique<KDNode>();

    // Compute bounding box
    for (const auto& e : entities) {
      node->bounds.expand(e.bounds);
    }

    // Check if we should make this a leaf
    if (static_cast<int>(entities.size()) <= kMaxEntitiesPerLeaf ||
        depth >= kMaxDepth) {
      node->is_leaf = true;
      node->entities = std::move(entities);
      return node;
    }

    // Choose split axis (longest extent)
    Vec3D extents = node->bounds.extents();
    int axis = 0;
    if (extents.y > extents.x && extents.y > extents.z)
      axis = 1;
    else if (extents.z > extents.x && extents.z > extents.y)
      axis = 2;
    node->split_axis = axis;

    // Sort by center along split axis
    auto get_axis = [](const Vec3D& v, int a) {
      return a == 0 ? v.x : (a == 1 ? v.y : v.z);
    };
    float split_pos = get_axis(node->bounds.center(), axis);
    std::sort(entities.begin(), entities.end(),
              [axis, get_axis](const EntityRef& a, const EntityRef& b) {
                return get_axis(a.bounds.center(), axis) <
                       get_axis(b.bounds.center(), axis);
              });

    // Split at median
    size_t mid = entities.size() / 2;
    split_pos = get_axis(entities[mid].bounds.center(), axis);
    node->split_pos = split_pos;

    Vector<EntityRef> left_entities(entities.begin(), entities.begin() + mid);
    Vector<EntityRef> right_entities(entities.begin() + mid, entities.end());

    // Avoid degenerate splits
    if (left_entities.empty() || right_entities.empty()) {
      node->is_leaf = true;
      node->entities = std::move(entities);
      return node;
    }

    node->left = BuildRecursive(left_entities, depth + 1);
    node->right = BuildRecursive(right_entities, depth + 1);
    return node;
  }

  bool IntersectRecursive(const KDNode* node, const Ray& world_ray, Hit& hit,
                          float /*t_min*/, float /*t_max*/) const {
    if (node->is_leaf) {
      return IntersectLeaf(node, world_ray, hit);
    }

    // Traverse children in order (front to back)
    int axis = node->split_axis;
    auto get_axis = [](const Vec3D& v, int a) {
      return a == 0 ? v.x : (a == 1 ? v.y : v.z);
    };
    float ray_dir = get_axis(world_ray.direction, axis);

    const KDNode* first = ray_dir >= 0 ? node->left.get() : node->right.get();
    const KDNode* second = ray_dir >= 0 ? node->right.get() : node->left.get();

    bool hit_found = false;
    float best_t = hit.distance;

    if (first && first->bounds.valid()) {
      float child_tmin, child_tmax;
      if (first->bounds.intersect(world_ray, child_tmin, child_tmax)) {
        if (child_tmin < best_t) {
          if (IntersectRecursive(first, world_ray, hit, child_tmin,
                                 child_tmax)) {
            hit_found = true;
            best_t = hit.distance;
          }
        }
      }
    }

    if (second && second->bounds.valid()) {
      float child_tmin, child_tmax;
      if (second->bounds.intersect(world_ray, child_tmin, child_tmax)) {
        if (child_tmin < best_t) {
          if (IntersectRecursive(second, world_ray, hit, child_tmin,
                                 child_tmax)) {
            hit_found = true;
            best_t = hit.distance;
          }
        }
      }
    }

    return hit_found;
  }

  bool IntersectLeaf(const KDNode* node, const Ray& world_ray, Hit& hit) const {
    bool found = false;
    float best_t = std::numeric_limits<float>::infinity();
    Hit best_hit{};

    for (const auto& ref : node->entities) {
      Hit candidate{};
      bool hit_found = false;

      if (ref.entity->is_primitive()) {
        const PrimitiveSpec& spec = ref.entity->primitive();
        switch (spec.kind) {
          case PrimitiveKind::Sphere: {
            Sphere shape;
            shape.radius = spec.radius;
            hit_found = detail::TraceEntityShape(shape, *ref.entity, world_ray,
                                                 candidate);
            break;
          }
          case PrimitiveKind::Cylinder: {
            Cylinder shape;
            shape.radius = spec.radius;
            shape.height = spec.height;
            hit_found = detail::TraceEntityShape(shape, *ref.entity, world_ray,
                                                 candidate);
            break;
          }
          case PrimitiveKind::Cone: {
            Cone shape;
            shape.radius = spec.radius;
            shape.height = spec.height;
            hit_found = detail::TraceEntityShape(shape, *ref.entity, world_ray,
                                                 candidate);
            break;
          }
          case PrimitiveKind::Cube: {
            Cube shape;
            shape.half = spec.half;
            hit_found = detail::TraceEntityShape(shape, *ref.entity, world_ray,
                                                 candidate);
            break;
          }
          case PrimitiveKind::Pyramid: {
            Pyramid shape;
            shape.base_half = spec.base_half;
            shape.height = spec.height;
            hit_found = detail::TraceEntityShape(shape, *ref.entity, world_ray,
                                                 candidate);
            break;
          }
          case PrimitiveKind::None:
            break;
        }
      } else {
        const Mesh& mesh = ref.entity->mesh();
        if (!mesh.vertices.empty() && mesh.facets.size() >= 3) {
          MeshShape shape(&mesh);
          hit_found = detail::TraceEntityShape(shape, *ref.entity, world_ray,
                                               candidate);
        }
      }

      if (hit_found && candidate.distance < best_t) {
        best_t = candidate.distance;
        best_hit = candidate;
        found = true;
      }
    }

    if (found) {
      hit = best_hit;
    }
    return found;
  }
};

// Helper to compute entity bounds in world space
inline AABB ComputeEntityBounds(const ObjectProperties& entity) {
  AABB bounds;
  if (entity.is_primitive()) {
    const PrimitiveSpec& spec = entity.primitive();
    // Analytic primitive bounds in local space
    float radius = 1.0f;
    switch (spec.kind) {
      case PrimitiveKind::Sphere:
        radius = spec.radius;
        break;
      case PrimitiveKind::Cylinder:
        radius = std::max(spec.radius, spec.height * 0.5f);
        break;
      case PrimitiveKind::Cone:
        radius = std::max(spec.radius, spec.height);
        break;
      case PrimitiveKind::Cube: {
        // half is Vec3D for Cube
        radius = std::max({spec.half.x, spec.half.y, spec.half.z}) *
                 1.732f;  // sqrt(3)
        break;
      }
      case PrimitiveKind::Pyramid:
        radius = std::max(spec.base_half * 1.414f, spec.height);  // sqrt(2)
        break;
      case PrimitiveKind::None:
        radius = 1.0f;
        break;
    }
    bounds.min = {-radius, -radius, -radius};
    bounds.max = {radius, radius, radius};
  } else {
    const Mesh& mesh = entity.mesh();
    for (const auto& v : mesh.vertices) {
      bounds.expand(v.Position);
    }
  }

  // Transform to world space using entity model matrix
  AABB world_bounds;
  if (bounds.valid()) {
    MyMat4 model = entity.model();
    // Transform all 8 corners
    Vec3D corners[8] = {
        {bounds.min.x, bounds.min.y, bounds.min.z},
        {bounds.max.x, bounds.min.y, bounds.min.z},
        {bounds.min.x, bounds.max.y, bounds.min.z},
        {bounds.max.x, bounds.max.y, bounds.min.z},
        {bounds.min.x, bounds.min.y, bounds.max.z},
        {bounds.max.x, bounds.min.y, bounds.max.z},
        {bounds.min.x, bounds.max.y, bounds.max.z},
        {bounds.max.x, bounds.max.y, bounds.max.z},
    };
    for (int i = 0; i < 8; ++i) {
      Vec3D w = TransformPoint(model, corners[i]);
      world_bounds.expand(w);
    }
  }
  return world_bounds;
}

}  // namespace ec::model

#endif  // MODEL_KDTREE_H_
