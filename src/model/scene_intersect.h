#ifndef MODEL_SCENE_INTERSECT_H_
#define MODEL_SCENE_INTERSECT_H_

#include <model/mesh_shape.h>
#include <model/primitives.h>
#include <model/scene.h>
#include <model/shape.h>

namespace ec::model {

namespace detail {

// Applies the entity world transform/material to a transient shape and
// traces `ray` against it. The hit copies the material by value (see
// Hit::material), so the shape may be destroyed right after this call.
template <typename ShapeT>
bool TraceEntityShape(ShapeT& shape, const ObjectProperties& entity,
                      const Ray& ray, Hit& hit) {
  shape.transform(entity.model());
  shape.material() = entity.material();
  return shape.intersect(ray, hit);
}

}  // namespace detail

// Traces a ray against every entity in the scene and returns the closest hit
// (smallest positive distance) in world space.
//
// OBJ entities are tested against their triangle mesh (MeshShape); analytic
// primitive entities (ObjectProperties::is_primitive) are tested against
// their analytic Shape description (model/primitives.h) built from the
// entity PrimitiveSpec — NOT against their polygonal viewer approximation.
// Both use the entity affine model matrix (translation / rotation / uniform
// scale), so the test runs in local space and reports a world-space hit.
//
// Returns true if at least one entity was hit; `hit` holds the closest hit.
// Returns false when the scene is empty or no entity intersects the ray.
inline bool IntersectScene(const SceneSettings& scene, const Ray& world_ray,
                           Hit& hit) {
  // Use cached KD-tree from scene
  scene.ensure_kd_tree();
  const KDTree* tree = scene.kd_tree();
  if (!tree) return false;
  return tree->Intersect(world_ray, hit);
}

}  // namespace ec::model

#endif  // MODEL_SCENE_INTERSECT_H_
