#include <model/primitive_factory.h>
#include <model/primitives.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace ec::model {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;

float PositiveOr(float v, float fallback) {
  return (std::isfinite(v) && v > 0.0f) ? v : fallback;
}

Vec3D Normalized(const Vec3D& v, const Vec3D& fallback = {0.0f, 1.0f, 0.0f}) {
  const float len = v.length();
  return len > 1e-6f ? v * (1.0f / len) : fallback;
}

// Replaces non-positive/non-finite dimensions with the defaults for kind so
// a tampered config can never produce a degenerate primitive.
PrimitiveSpec Sanitized(const PrimitiveSpec& spec) {
  PrimitiveSpec out = DefaultPrimitiveSpec(spec.kind);
  out.radius = PositiveOr(spec.radius, out.radius);
  out.height = PositiveOr(spec.height, out.height);
  out.base_half = PositiveOr(spec.base_half, out.base_half);
  out.half = {PositiveOr(spec.half.x, out.half.x),
              PositiveOr(spec.half.y, out.half.y),
              PositiveOr(spec.half.z, out.half.z)};
  return out;
}

uint32_t AddVertex(Mesh& mesh, const Vec3D& pos, const Vec3D& normal) {
  const auto index = static_cast<uint32_t>(mesh.vertices.size());
  VertexAttributes v{};
  v.Position = pos;
  v.Normal = normal;
  mesh.vertices.push_back(v);
  return index;
}

void AddTri(Mesh& mesh, uint32_t a, uint32_t b, uint32_t c) {
  mesh.facets.push_back(a);
  mesh.facets.push_back(b);
  mesh.facets.push_back(c);
}

// Triangles (a, b, c) and (a, c, d); winding is the caller's responsibility.
void AddQuad(Mesh& mesh, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
  AddTri(mesh, a, b, c);
  AddTri(mesh, a, c, d);
}

void FinishMesh(Mesh& mesh, PrimitiveKind kind) {
  mesh.fname = PrimitiveName(kind);
  mesh.vertex_count = mesh.vertices.size();
  mesh.polygon_count = mesh.facets.size() / 3;
  mesh.compute_metadata(0.0);
}

void BuildSphere(Mesh& mesh, float radius, int segments) {
  const int lon = segments;
  const int lat = std::max(3, segments / 2);
  const auto at = [lon](int row, int col) {
    return static_cast<uint32_t>(row * (lon + 1) + col);
  };

  for (int i = 0; i <= lat; ++i) {
    const float phi = kPi * static_cast<float>(i) / static_cast<float>(lat);
    const float ring = radius * std::sin(phi);
    const float y = radius * std::cos(phi);
    for (int j = 0; j <= lon; ++j) {
      const float theta =
          2.0f * kPi * static_cast<float>(j) / static_cast<float>(lon);
      const Vec3D pos{ring * std::cos(theta), y, ring * std::sin(theta)};
      const Vec3D fallback =
          y >= 0.0f ? Vec3D{0.0f, 1.0f, 0.0f} : Vec3D{0.0f, -1.0f, 0.0f};
      AddVertex(mesh, pos, Normalized(pos, fallback));
    }
  }
  for (int i = 0; i < lat; ++i) {
    for (int j = 0; j < lon; ++j) {
      AddQuad(mesh, at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j));
    }
  }
}

void BuildCylinder(Mesh& mesh, float radius, float height, int segments) {
  const int n = segments;
  const float half_h = height * 0.5f;
  const auto next = [n](int i) { return (i + 1) % n; };
  const auto ring_point = [radius](int i, int count, float y) {
    const float theta =
        2.0f * kPi * static_cast<float>(i) / static_cast<float>(count);
    return Vec3D{radius * std::cos(theta), y, radius * std::sin(theta)};
  };
  const auto radial = [n](int i) {
    const float theta =
        2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
    return Vec3D{std::cos(theta), 0.0f, std::sin(theta)};
  };

  Vector<uint32_t> bottom, top;
  for (int i = 0; i < n; ++i) {
    bottom.push_back(AddVertex(mesh, ring_point(i, n, -half_h), radial(i)));
    top.push_back(AddVertex(mesh, ring_point(i, n, half_h), radial(i)));
  }
  for (int i = 0; i < n; ++i) {
    const int j = next(i);
    AddQuad(mesh, bottom[i], top[i], top[j], bottom[j]);
  }

  // Caps use duplicated rim vertices so edge normals stay sharp.
  const uint32_t bottom_center =
      AddVertex(mesh, {0.0f, -half_h, 0.0f}, {0.0f, -1.0f, 0.0f});
  const uint32_t top_center =
      AddVertex(mesh, {0.0f, half_h, 0.0f}, {0.0f, 1.0f, 0.0f});
  Vector<uint32_t> bottom_rim, top_rim;
  for (int i = 0; i < n; ++i) {
    bottom_rim.push_back(
        AddVertex(mesh, ring_point(i, n, -half_h), {0.0f, -1.0f, 0.0f}));
    top_rim.push_back(
        AddVertex(mesh, ring_point(i, n, half_h), {0.0f, 1.0f, 0.0f}));
  }
  for (int i = 0; i < n; ++i) {
    const int j = next(i);
    AddTri(mesh, bottom_center, bottom_rim[i], bottom_rim[j]);
    AddTri(mesh, top_center, top_rim[j], top_rim[i]);
  }
}

void BuildCone(Mesh& mesh, float radius, float height, int segments) {
  const int n = segments;
  const auto next = [n](int i) { return (i + 1) % n; };
  const auto ring_point = [radius](int i, int count) {
    const float theta =
        2.0f * kPi * static_cast<float>(i) / static_cast<float>(count);
    return Vec3D{radius * std::cos(theta), 0.0f, radius * std::sin(theta)};
  };
  // Normal perpendicular to the slant generator, as in Cone::normal_at_local.
  const auto slant_normal = [radius, height](int i, int count) {
    const float theta =
        2.0f * kPi * static_cast<float>(i) / static_cast<float>(count);
    return Normalized(
        Vec3D{height * std::cos(theta), radius, height * std::sin(theta)});
  };

  Vector<uint32_t> base, apex;
  for (int i = 0; i < n; ++i) {
    base.push_back(AddVertex(mesh, ring_point(i, n), slant_normal(i, n)));
    apex.push_back(AddVertex(mesh, {0.0f, height, 0.0f}, slant_normal(i, n)));
  }
  for (int i = 0; i < n; ++i) {
    AddTri(mesh, base[i], apex[i], base[next(i)]);
  }

  const uint32_t center =
      AddVertex(mesh, {0.0f, 0.0f, 0.0f}, {0.0f, -1.0f, 0.0f});
  Vector<uint32_t> rim;
  for (int i = 0; i < n; ++i) {
    rim.push_back(AddVertex(mesh, ring_point(i, n), {0.0f, -1.0f, 0.0f}));
  }
  for (int i = 0; i < n; ++i) {
    AddTri(mesh, center, rim[i], rim[next(i)]);
  }
}

void BuildCube(Mesh& mesh, const Vec3D& half) {
  // One duplicated quad per face; vertex normals equal the face normal
  // (u x v), corners ordered (-u-v, +u-v, +u+v, -u+v) for outward winding.
  const auto add_face = [&mesh](const Vec3D& center, const Vec3D& u, float eu,
                                const Vec3D& v, float ev) {
    const Vec3D normal = Normalized(u.cross(v));
    const Vec3D corners[4] = {
        center - u * eu - v * ev, center + u * eu - v * ev,
        center + u * eu + v * ev, center - u * eu + v * ev};
    uint32_t idx[4];
    for (int i = 0; i < 4; ++i) idx[i] = AddVertex(mesh, corners[i], normal);
    AddQuad(mesh, idx[0], idx[1], idx[2], idx[3]);
  };

  add_face({half.x, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, half.z,
           {0.0f, 1.0f, 0.0f}, half.y);  // +X
  add_face({-half.x, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, half.z,
           {0.0f, 1.0f, 0.0f}, half.y);  // -X
  add_face({0.0f, half.y, 0.0f}, {1.0f, 0.0f, 0.0f}, half.x,
           {0.0f, 0.0f, -1.0f}, half.z);  // +Y
  add_face({0.0f, -half.y, 0.0f}, {1.0f, 0.0f, 0.0f}, half.x,
           {0.0f, 0.0f, 1.0f}, half.z);  // -Y
  add_face({0.0f, 0.0f, half.z}, {1.0f, 0.0f, 0.0f}, half.x, {0.0f, 1.0f, 0.0f},
           half.y);  // +Z
  add_face({0.0f, 0.0f, -half.z}, {-1.0f, 0.0f, 0.0f}, half.x,
           {0.0f, 1.0f, 0.0f}, half.y);  // -Z
}

void AddFlatTri(Mesh& mesh, const Vec3D& p1, const Vec3D& p2, const Vec3D& p3) {
  const Vec3D normal = Normalized((p2 - p1).cross(p3 - p1));
  const uint32_t a = AddVertex(mesh, p1, normal);
  const uint32_t b = AddVertex(mesh, p2, normal);
  const uint32_t c = AddVertex(mesh, p3, normal);
  AddTri(mesh, a, b, c);
}

void BuildPyramid(Mesh& mesh, float base_half, float height) {
  const Vec3D a{-base_half, 0.0f, -base_half};
  const Vec3D b{base_half, 0.0f, -base_half};
  const Vec3D c{base_half, 0.0f, base_half};
  const Vec3D d{-base_half, 0.0f, base_half};
  const Vec3D apex{0.0f, height, 0.0f};

  AddFlatTri(mesh, a, b, c);     // base, -Y
  AddFlatTri(mesh, a, c, d);     // base, -Y
  AddFlatTri(mesh, d, c, apex);  // +Z side
  AddFlatTri(mesh, b, a, apex);  // -Z side
  AddFlatTri(mesh, c, b, apex);  // +X side
  AddFlatTri(mesh, a, d, apex);  // -X side
}

}  // namespace

PrimitiveSpec DefaultPrimitiveSpec(PrimitiveKind kind) {
  PrimitiveSpec spec{};
  spec.kind = kind;
  switch (kind) {
    case PrimitiveKind::Sphere:
      spec.radius = 1.0f;
      break;
    case PrimitiveKind::Cylinder:
      spec.radius = 1.0f;
      spec.height = 2.0f;
      break;
    case PrimitiveKind::Cone:
      spec.radius = 1.0f;
      spec.height = 1.0f;
      break;
    case PrimitiveKind::Cube:
      spec.half = {0.5f, 0.5f, 0.5f};
      break;
    case PrimitiveKind::Pyramid:
      spec.base_half = 0.5f;
      spec.height = 1.0f;
      break;
    case PrimitiveKind::None:
      break;
  }
  return spec;
}

std::string PrimitiveName(PrimitiveKind kind) {
  switch (kind) {
    case PrimitiveKind::Sphere:
      return "Sphere";
    case PrimitiveKind::Cylinder:
      return "Cylinder";
    case PrimitiveKind::Cone:
      return "Cone";
    case PrimitiveKind::Cube:
      return "Cube";
    case PrimitiveKind::Pyramid:
      return "Pyramid";
    case PrimitiveKind::None:
      return "None";
  }
  return "None";
}

PrimitiveKind PrimitiveKindFromName(const std::string& name) {
  std::string lowered = name;
  std::transform(
      lowered.begin(), lowered.end(), lowered.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (lowered == "sphere") return PrimitiveKind::Sphere;
  if (lowered == "cylinder") return PrimitiveKind::Cylinder;
  if (lowered == "cone") return PrimitiveKind::Cone;
  if (lowered == "cube") return PrimitiveKind::Cube;
  if (lowered == "pyramid") return PrimitiveKind::Pyramid;
  return PrimitiveKind::None;
}

Mesh MakePrimitiveMesh(PrimitiveKind kind, const PrimitiveSpec& spec,
                       int segments) {
  if (kind == PrimitiveKind::None) {
    throw std::invalid_argument(
        "MakePrimitiveMesh: PrimitiveKind::None has no approximation");
  }
  const PrimitiveSpec s = Sanitized(spec);
  const int segs = std::clamp(segments, 3, 256);

  Mesh mesh;
  switch (kind) {
    case PrimitiveKind::Sphere:
      BuildSphere(mesh, s.radius, segs);
      break;
    case PrimitiveKind::Cylinder:
      BuildCylinder(mesh, s.radius, s.height, segs);
      break;
    case PrimitiveKind::Cone:
      BuildCone(mesh, s.radius, s.height, segs);
      break;
    case PrimitiveKind::Cube:
      BuildCube(mesh, s.half);
      break;
    case PrimitiveKind::Pyramid:
      BuildPyramid(mesh, s.base_half, s.height);
      break;
    case PrimitiveKind::None:
      break;
  }
  FinishMesh(mesh, kind);
  return mesh;
}

Mesh MakePrimitiveMesh(PrimitiveKind kind, int segments) {
  return MakePrimitiveMesh(kind, DefaultPrimitiveSpec(kind), segments);
}

std::unique_ptr<Shape> MakeAnalyticPrimitive(const PrimitiveSpec& spec) {
  const PrimitiveSpec s = Sanitized(spec);
  switch (s.kind) {
    case PrimitiveKind::Sphere: {
      auto shape = std::make_unique<Sphere>();
      shape->radius = s.radius;
      return shape;
    }
    case PrimitiveKind::Cylinder: {
      auto shape = std::make_unique<Cylinder>();
      shape->radius = s.radius;
      shape->height = s.height;
      return shape;
    }
    case PrimitiveKind::Cone: {
      auto shape = std::make_unique<Cone>();
      shape->radius = s.radius;
      shape->height = s.height;
      return shape;
    }
    case PrimitiveKind::Cube: {
      auto shape = std::make_unique<Cube>();
      shape->half = s.half;
      return shape;
    }
    case PrimitiveKind::Pyramid: {
      auto shape = std::make_unique<Pyramid>();
      shape->base_half = s.base_half;
      shape->height = s.height;
      return shape;
    }
    case PrimitiveKind::None:
      return nullptr;
  }
  return nullptr;
}

}  // namespace ec::model
