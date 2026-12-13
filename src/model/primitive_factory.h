#ifndef MODEL_PRIMITIVE_FACTORY_H_
#define MODEL_PRIMITIVE_FACTORY_H_

#include <model/object.h>
#include <model/shape.h>
#include <model/wireframe_mesh.h>

#include <memory>
#include <string>

namespace ec::model {

// Default number of segments for polygonal approximations of curved
// primitives (sphere / cylinder / cone) in the viewer.
constexpr int kDefaultPrimitiveSegments = 32;

// Spec with the standard-pool default dimensions for `kind`.
PrimitiveSpec DefaultPrimitiveSpec(PrimitiveKind kind);

// Stable display/config name: "None", "Sphere", "Cylinder", "Cone", "Cube",
// "Pyramid". PrimitiveKindFromName is its case-insensitive inverse.
std::string PrimitiveName(PrimitiveKind kind);
PrimitiveKind PrimitiveKindFromName(const std::string& name);

// Builds the polygonal approximation of a primitive for the viewer, in the
// same local coordinates as its analytic Shape (see PrimitiveSpec). Curved
// primitives are approximated with `segments` sides (clamped to [3, 256]);
// cube and pyramid are exact polyhedra. Non-positive dimensions in `spec`
// fall back to the defaults for `kind`. The returned mesh has metadata
// (center / radius / counts) computed. Throws std::invalid_argument when
// kind is PrimitiveKind::None.
Mesh MakePrimitiveMesh(PrimitiveKind kind, const PrimitiveSpec& spec,
                       int segments = kDefaultPrimitiveSegments);
Mesh MakePrimitiveMesh(PrimitiveKind kind,
                       int segments = kDefaultPrimitiveSegments);

// Builds the analytic Shape (model/primitives.h) implementing ray
// intersection for `spec`, or nullptr for PrimitiveKind::None. The returned
// shape is untransformed; callers set transform()/material() themselves.
std::unique_ptr<Shape> MakeAnalyticPrimitive(const PrimitiveSpec& spec);

}  // namespace ec::model

#endif  // MODEL_PRIMITIVE_FACTORY_H_
