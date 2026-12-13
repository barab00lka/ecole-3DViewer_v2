#ifndef MODEL_HIT_H_
#define MODEL_HIT_H_

#include <model/material.h>
#include <model/vec3.h>

#include <cmath>
#include <limits>

namespace ec::model {

class Shape;

struct Hit {
  float distance = std::numeric_limits<float>::infinity();
  Vec3D position{};
  Vec3D normal{};
  // MaterialProperties of the hit surface, captured by value at intersection
  // time. Scene-level tracing uses transient Shape objects, so `shape` below
  // may already be destroyed when the hit is shaded; `material` stays valid.
  MaterialProperties material{};
  // Non-owning pointer to the hit shape (diagnostics/tests only, may dangle
  // for scene-level hits). Do not dereference after IntersectScene returns.
  const Shape* shape = nullptr;

  bool is_valid() const {
    return shape != nullptr && std::isfinite(distance) && distance >= 0.0f;
  }
};

}  // namespace ec::model

#endif
