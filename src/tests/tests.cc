#include <gtest/gtest.h>
#include <model/camera.h>
#include <model/color.h>
#include <model/hit.h>
#include <model/mat4.h>
#include <model/material.h>
#include <model/mesh_shape.h>
#include <model/primitive_factory.h>
#include <model/primitives.h>
#include <model/ray.h>
#include <model/raytracer.h>
#include <model/scene.h>
#include <model/scene_intersect.h>
#include <model/shape.h>
#include <model/wireframe_mesh.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace ec::model {
namespace {

namespace fs = std::filesystem;

// RAII-хелпер: создаёт временный .obj файл, удаляет его в деструкторе.
class TempObj {
 public:
  explicit TempObj(const std::string& content,
                   const std::string& name = "test.obj") {
    path_ = fs::temp_directory_path() /
            (name + "_" + std::to_string(::getpid()) + ".obj");
    std::ofstream out(path_);
    out << content;
  }
  ~TempObj() {
    std::error_code ec;
    fs::remove(path_, ec);
  }
  TempObj(const TempObj&) = delete;
  TempObj& operator=(const TempObj&) = delete;

  std::string path() const { return path_.string(); }

 private:
  fs::path path_;
};

constexpr float kEps = 1e-4f;
bool Near(float a, float b) { return std::fabs(a - b) < kEps; }

class TestShape final : public Shape {
 public:
  mutable Ray received_ray{};
  float hit_distance = 1.0f;

 protected:
  bool intersect_local(const Ray& local_ray, Hit& hit) const override {
    received_ray = local_ray;
    hit.distance = hit_distance;
    return true;
  }

  Vec3D normal_at_local(const Vec3D&) const override {
    return {0.0f, 0.0f, 1.0f};
  }
};

// ============================================================
//  Ray tracing foundation
// ============================================================

TEST(Ray, AtReturnsPointAtDistance) {
  Ray ray{{1.0f, 2.0f, 3.0f}, {0.0f, 1.0f, -2.0f}};

  const Vec3D point = ray.at(2.5f);
  EXPECT_TRUE(Near(point.x, 1.0f));
  EXPECT_TRUE(Near(point.y, 4.5f));
  EXPECT_TRUE(Near(point.z, -2.0f));
}

TEST(Ray, TransformMovesOriginButNotDirectionForTranslation) {
  Ray ray{{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}};

  const Ray transformed =
      ray.transformed(MyMat4::Translation(10.0f, -2.0f, 1.0f));
  EXPECT_TRUE(Near(transformed.origin.x, 11.0f));
  EXPECT_TRUE(Near(transformed.origin.y, 0.0f));
  EXPECT_TRUE(Near(transformed.origin.z, 4.0f));
  EXPECT_TRUE(Near(transformed.direction.x, 4.0f));
  EXPECT_TRUE(Near(transformed.direction.y, 5.0f));
  EXPECT_TRUE(Near(transformed.direction.z, 6.0f));
}

TEST(Hit, DefaultHitIsInvalid) { EXPECT_FALSE(Hit{}.is_valid()); }

TEST(Shape, IntersectTransformsRayToLocalSpaceAndReturnsWorldHit) {
  TestShape shape;
  shape.transform(MyMat4::Translation(2.0f, 0.0f, 0.0f) *
                  MyMat4::ScaleUniform(2.0f));
  shape.hit_distance = 5.0f;
  const Ray world_ray{{2.0f, 0.0f, -5.0f}, {0.0f, 0.0f, 1.0f}};

  Hit hit;
  ASSERT_TRUE(shape.intersect(world_ray, hit));
  EXPECT_TRUE(Near(shape.received_ray.origin.x, 0.0f));
  EXPECT_TRUE(Near(shape.received_ray.origin.y, 0.0f));
  EXPECT_TRUE(Near(shape.received_ray.origin.z, -2.5f));
  EXPECT_TRUE(Near(shape.received_ray.direction.x, 0.0f));
  EXPECT_TRUE(Near(shape.received_ray.direction.y, 0.0f));
  EXPECT_TRUE(Near(shape.received_ray.direction.z, 0.5f));
  EXPECT_TRUE(Near(hit.distance, 5.0f));
  EXPECT_TRUE(Near(hit.position.x, 2.0f));
  EXPECT_TRUE(Near(hit.position.y, 0.0f));
  EXPECT_TRUE(Near(hit.position.z, 0.0f));
  EXPECT_TRUE(Near(hit.normal.x, 0.0f));
  EXPECT_TRUE(Near(hit.normal.y, 0.0f));
  EXPECT_TRUE(Near(hit.normal.z, 1.0f));
  EXPECT_EQ(hit.shape, &shape);
  EXPECT_TRUE(hit.is_valid());
}

// Tests for wireframe_mesh.cc
//
//  ============================================================
//   calc_center_and_radius
//  ============================================================

TEST(MeshCalcCenterRadius, EmptyVerticesReturnsZero) {
  Mesh m;
  auto [c, r] = m.calc_center_and_radius();
  EXPECT_TRUE(Near(c.x, 0.f));
  EXPECT_TRUE(Near(c.y, 0.f));
  EXPECT_TRUE(Near(c.z, 0.f));
  EXPECT_TRUE(Near(r, 0.f));
}

TEST(MeshCalcCenterRadius, SymmetricCube) {
  Mesh m;
  m.vertices = {
      {{-1.f, -1.f, -1.f}, {}, {}}, {{1.f, -1.f, -1.f}, {}, {}},
      {{-1.f, 1.f, -1.f}, {}, {}},  {{1.f, 1.f, -1.f}, {}, {}},
      {{-1.f, -1.f, 1.f}, {}, {}},  {{1.f, -1.f, 1.f}, {}, {}},
      {{-1.f, 1.f, 1.f}, {}, {}},   {{1.f, 1.f, 1.f}, {}, {}},
  };

  auto [c, r] = m.calc_center_and_radius();
  EXPECT_TRUE(Near(c.x, 0.f));
  EXPECT_TRUE(Near(c.y, 0.f));
  EXPECT_TRUE(Near(c.z, 0.f));
  // Диагональ = 2*sqrt(3), радиус = sqrt(3)
  EXPECT_TRUE(Near(r, std::sqrt(3.f)));
}

TEST(MeshCalcCenterRadius, AsymmetricBox) {
  Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{2.f, 0.f, 0.f}, {}, {}},
      {{0.f, 2.f, 0.f}, {}, {}},
      {{0.f, 0.f, 2.f}, {}, {}},
  };

  auto [c, r] = m.calc_center_and_radius();
  EXPECT_TRUE(Near(c.x, 1.f));
  EXPECT_TRUE(Near(c.y, 1.f));
  EXPECT_TRUE(Near(c.z, 1.f));
  // Диагональ = 2*sqrt(3), радиус = sqrt(3)
  EXPECT_TRUE(Near(r, std::sqrt(3.f)));
}

TEST(MeshCalcCenterRadius, AllNegativeCoordinates) {
  Mesh m;
  m.vertices = {
      {{-10.f, -10.f, -10.f}, {}, {}},
      {{-2.f, -2.f, -2.f}, {}, {}},
  };

  auto [c, r] = m.calc_center_and_radius();
  EXPECT_TRUE(Near(c.x, -6.f));
  EXPECT_TRUE(Near(c.y, -6.f));
  EXPECT_TRUE(Near(c.z, -6.f));
  // Диагональ = 8*sqrt(3), радиус = 4*sqrt(3)
  EXPECT_TRUE(Near(r, 4.f * std::sqrt(3.f)));
}

// ============================================================
//  load_from_obj
// ============================================================

TEST(MeshLoadFromObj, EmptyFilenameThrows) {
  EXPECT_THROW(Mesh::load_from_obj(""), std::invalid_argument);
}

TEST(MeshLoadFromObj, NonExistentFileThrows) {
  EXPECT_THROW(Mesh::load_from_obj("/nonexistent/path/xyz.obj"),
               std::invalid_argument);
}

TEST(MeshLoadFromObj, SimpleTriangle) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 1 2 3\n");

  Mesh m = Mesh::load_from_obj(f.path());

  EXPECT_EQ(m.vertices.size(), 3u);
  EXPECT_EQ(m.facets.size(), 3u);
  EXPECT_EQ(m.facets[0], 0u);
  EXPECT_EQ(m.facets[1], 1u);
  EXPECT_EQ(m.facets[2], 2u);
}

TEST(MeshLoadFromObj, VertexCoordinatesAreCorrect) {
  TempObj f(
      "v 1.5 -2.25 3.75\n"
      "v -1 -1 -1\n"
      "v 0 0 0\n"
      "f 1 2 3\n");

  Mesh m = Mesh::load_from_obj(f.path());

  ASSERT_EQ(m.vertices.size(), 3u);
  EXPECT_TRUE(Near(m.vertices[0].Position.x, 1.5f));
  EXPECT_TRUE(Near(m.vertices[0].Position.y, -2.25f));
  EXPECT_TRUE(Near(m.vertices[0].Position.z, 3.75f));
  EXPECT_TRUE(Near(m.vertices[1].Position.x, -1.f));
}

TEST(MeshLoadFromObj, QuadIsTriangulated) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 1 1 0\n"
      "v 0 1 0\n"
      "f 1 2 3 4\n");

  Mesh m = Mesh::load_from_obj(f.path());

  EXPECT_EQ(m.vertices.size(), 4u);
  // Четырёхугольник → 2 треугольника → 6 индексов
  EXPECT_EQ(m.facets.size(), 6u);
  // Первый треугольник: 0 1 2
  EXPECT_EQ(m.facets[0], 0u);
  EXPECT_EQ(m.facets[1], 1u);
  EXPECT_EQ(m.facets[2], 2u);
  // Второй треугольник: 0 2 3 (fan triangulation)
  EXPECT_EQ(m.facets[3], 0u);
  EXPECT_EQ(m.facets[4], 2u);
  EXPECT_EQ(m.facets[5], 3u);
}

TEST(MeshLoadFromObj, SetsFilename) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 1 2 3\n");

  Mesh m = Mesh::load_from_obj(f.path());
  EXPECT_EQ(m.fname, f.path());
}

TEST(MeshLoadFromObj, CubeCenterAndRadius) {
  TempObj f(
      "v -1 -1 -1\n"
      "v  1 -1 -1\n"
      "v  1  1 -1\n"
      "v -1  1 -1\n"
      "v -1 -1  1\n"
      "v  1 -1  1\n"
      "v  1  1  1\n"
      "v -1  1  1\n"
      "f 1 2 3 4\n"
      "f 5 6 7 8\n"
      "f 1 2 6 5\n"
      "f 2 3 7 6\n"
      "f 3 4 8 7\n"
      "f 4 1 5 8\n");

  Mesh m = Mesh::load_from_obj(f.path());
  auto [c, r] = m.calc_center_and_radius();

  EXPECT_TRUE(Near(c.x, 0.f));
  EXPECT_TRUE(Near(c.y, 0.f));
  EXPECT_TRUE(Near(c.z, 0.f));
  EXPECT_TRUE(Near(r, std::sqrt(3.f)));
}

TEST(MeshLoadFromObj, RadiusFallbackForDegenerateModel) {
  // Все три вершины в одной точке → radius == 0 → fallback на 1.0
  TempObj f(
      "v 5 5 5\n"
      "v 5 5 5\n"
      "v 5 5 5\n"
      "f 1 2 3\n");

  Mesh m = Mesh::load_from_obj(f.path());
  auto [_, r] = m.calc_center_and_radius();
  EXPECT_NEAR(r, 1.0f, kEps) << "Mismatch at (" << r << "," << 1.0f << ")";
}

// ============================================================
//  Покрытие защитных веток в load_from_obj
// ============================================================

// Ветка `n < 3`: грань с 2 вершинами не должна триангулироваться
TEST(MeshLoadFromObj, FaceWithTwoVerticesIsSkipped) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 1 2\n");  // ← всего 2 вершины

  Mesh m = Mesh::load_from_obj(f.path());

  EXPECT_EQ(m.vertices.size(), 3u);
  EXPECT_EQ(m.facets.size(), 0u);  // грань пропущена, треугольников нет
}

// Ветка `n < 3`: грань с 1 вершиной
TEST(MeshLoadFromObj, FaceWithOneVertexIsSkipped) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 1\n");

  Mesh m = Mesh::load_from_obj(f.path());

  EXPECT_EQ(m.vertices.size(), 3u);
  EXPECT_EQ(m.facets.size(), 0u);
}

// Ветка `n < 3`: валидная грань, потом битая — обе должны обработаться
TEST(MeshLoadFromObj, MixedValidAndTwoVertexFaces) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "v 1 1 0\n"
      "f 1 2 3\n"    // валидная
      "f 2 4\n"      // 2 вершины → пропуск
      "f 1 3 4\n");  // валидная

  Mesh m = Mesh::load_from_obj(f.path());

  EXPECT_EQ(m.vertices.size(), 4u);
  EXPECT_EQ(m.facets.size(), 6u);  // два треугольника по 3 индекса
}

// Ветка `p0 == 0`: грань, у которой первый индекс = 0
TEST(MeshLoadFromObj, FaceWithZeroFirstIndexIsSkipped) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 0 1 2\n");  // ← p0 = 0

  Mesh m = Mesh::load_from_obj(f.path());

  EXPECT_EQ(m.vertices.size(), 3u);
  EXPECT_EQ(m.facets.size(), 0u);  // грань пропущена
}

// Ветка `p0 != 0`, но pa/pb == 0 (проверка `pa == 0 || pb == 0`)
TEST(MeshLoadFromObj, FaceWithZeroMiddleIndexSkipsTriangle) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "v 1 1 0\n"
      "f 1 0 3 4\n");  // p0=1 (ок), pa=0 → continue, треугольник пропущен

  Mesh m = Mesh::load_from_obj(f.path());

  EXPECT_EQ(m.vertices.size(), 4u);
  // p0 != 0, но во внутреннем цикле pa==0 → оба треугольника пропущены
  EXPECT_EQ(m.facets.size(), 0u);
}

// ============================================================
//  Грани с < 3 вершинами → continue
// ============================================================

TEST(MeshLoadFromObj, TwoVertexFaceIsSkipped) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 1 2\n");  // 2 вершины

  Mesh m = Mesh::load_from_obj(f.path());
  EXPECT_EQ(m.vertices.size(), 3u);
  EXPECT_EQ(m.facets.size(), 0u);
}

TEST(MeshLoadFromObj, OneVertexFaceIsSkipped) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 1\n");

  Mesh m = Mesh::load_from_obj(f.path());
  EXPECT_EQ(m.facets.size(), 0u);
}

// ============================================================
//  Грани с p0 == 0 → continue
// ============================================================

TEST(MeshLoadFromObj, FaceStartingWithZeroIsSkipped) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 0 1 2\n");  // p0 == 0

  Mesh m = Mesh::load_from_obj(f.path());
  EXPECT_EQ(m.vertices.size(), 3u);
  EXPECT_EQ(m.facets.size(), 0u);
}

// ============================================================
//  Грани со средним/последним индексом 0 → continue во внутреннем цикле
// ============================================================

TEST(MeshLoadFromObj, FaceWithZeroMiddleIndexProducesNoTriangles) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "v 1 1 0\n"
      "f 1 0 3 4\n");  // p0=1 (ок), но pa=0

  Mesh m = Mesh::load_from_obj(f.path());
  // p0 != 0, но в fan-триангуляции pa==0 → все треугольники пропущены
  EXPECT_EQ(m.facets.size(), 0u);
}

TEST(MeshLoadFromObj, FaceWithZeroLastIndexIsRejected) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "v 1 1 0\n"
      "f 1 2 3 0\n");

  Mesh m = Mesh::load_from_obj(f.path());

  // fast_obj отбрасывает грани с индексом 0 на этапе парсинга
  EXPECT_EQ(m.vertices.size(), 4u);
  EXPECT_EQ(m.facets.size(), 0u);  // ← было 6u, стало 0u
}

// ============================================================
//  Смешанный OBJ: валидные + мусорные грани
// ============================================================

TEST(MeshLoadFromObj, MixOfValidAndInvalidFaces) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "v 1 1 0\n"
      "f 1 2 3\n"    // валидный треугольник
      "f 1 2\n"      // n < 3 → skip
      "f 0 3 4\n"    // p0 == 0 → skip
      "f 2 3 4\n");  // валидный треугольник

  Mesh m = Mesh::load_from_obj(f.path());
  EXPECT_EQ(m.vertices.size(), 4u);
  EXPECT_EQ(m.facets.size(), 6u);  // два треугольника по 3 индекса
}

// ============================================================
//  Нормали (vn) при загрузке OBJ
// ============================================================

TEST(MeshLoadFromObj, NormalsAreLoaded) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "vn 0 0 1\n"
      "vn 0 0 1\n"
      "vn 0 0 1\n"
      "f 1//1 2//2 3//3\n");

  Mesh m = Mesh::load_from_obj(f.path());

  ASSERT_EQ(m.vertices.size(), 3u);
  for (size_t i = 0; i < m.vertices.size(); ++i) {
    EXPECT_TRUE(Near(m.vertices[i].Normal.x, 0.f));
    EXPECT_TRUE(Near(m.vertices[i].Normal.y, 0.f));
    EXPECT_TRUE(Near(m.vertices[i].Normal.z, 1.f));
  }
}

TEST(MeshLoadFromObj, NormalsHaveSpecificValues) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "vn 1 0 0\n"
      "vn 0 1 0\n"
      "vn 0 0 1\n"
      "f 1//1 2//2 3//3\n");

  Mesh m = Mesh::load_from_obj(f.path());

  ASSERT_EQ(m.vertices.size(), 3u);
  EXPECT_TRUE(Near(m.vertices[0].Normal.x, 1.f));
  EXPECT_TRUE(Near(m.vertices[0].Normal.y, 0.f));
  EXPECT_TRUE(Near(m.vertices[0].Normal.z, 0.f));
  EXPECT_TRUE(Near(m.vertices[1].Normal.x, 0.f));
  EXPECT_TRUE(Near(m.vertices[1].Normal.y, 1.f));
  EXPECT_TRUE(Near(m.vertices[1].Normal.z, 0.f));
  EXPECT_TRUE(Near(m.vertices[2].Normal.x, 0.f));
  EXPECT_TRUE(Near(m.vertices[2].Normal.y, 0.f));
  EXPECT_TRUE(Near(m.vertices[2].Normal.z, 1.f));
}

TEST(MeshLoadFromObj, NormalsAreComputedWhenMissing) {
  TempObj f(
      "v 0 0 0\n"
      "v 1 0 0\n"
      "v 0 1 0\n"
      "f 1 2 3\n");

  Mesh m = Mesh::load_from_obj(f.path());

  ASSERT_EQ(m.vertices.size(), 3u);
  // Triangle in the XY-plane → face (and vertex) normal points to +Z.
  for (size_t i = 0; i < m.vertices.size(); ++i) {
    EXPECT_TRUE(Near(m.vertices[i].Normal.x, 0.f));
    EXPECT_TRUE(Near(m.vertices[i].Normal.y, 0.f));
    EXPECT_TRUE(Near(m.vertices[i].Normal.z, 1.f));
  }
}

// Tests for camera.cc
//
//  constexpr float kEps = 1e-4f;
//  bool Near(float a, float b, float eps = kEps) {
//    return std::fabs(a - b) < eps;
//  }

// ============================================================
//  Camera::fit_to_scene
// ============================================================

TEST(CameraFitToScene, SetsTargetRadiusAndDistance) {
  SceneSettings sc;
  sc.camera().fit_to_scene({1.f, 2.f, 3.f}, 5.f);

  EXPECT_TRUE(Near(sc.cam_target().x, 1.f));
  EXPECT_TRUE(Near(sc.cam_target().y, 2.f));
  EXPECT_TRUE(Near(sc.cam_target().z, 3.f));
  EXPECT_TRUE(Near(sc.radius(), 5.f));
}

TEST(CameraFitToScene, ZeroRadiusFallsBackToOne) {
  SceneSettings sc;
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 0.f);
  EXPECT_TRUE(Near(sc.radius(), 1.f));
}

TEST(CameraFitToScene, NegativeRadiusFallsBackToOne) {
  SceneSettings sc;
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, -3.f);
  EXPECT_TRUE(Near(sc.radius(), 1.f));
}

TEST(CameraFitToScene, TinyRadiusBelowThresholdFallsBack) {
  SceneSettings sc;
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 1e-7f);
  EXPECT_TRUE(Near(sc.radius(), 1.f));
}

TEST(CameraFitToScene, RadiusAboveThresholdIsPreserved) {
  SceneSettings sc;
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 3.f);
  EXPECT_TRUE(Near(sc.radius(), 3.f));
}

TEST(CameraFitToScene, BoundaryRadiusExactlyThresholdFallsBack) {
  SceneSettings sc;
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 1e-6f);  // условие `> 1e-6f` ложно
  EXPECT_TRUE(Near(sc.radius(), 1.f));
}

TEST(CameraFitToScene, OverridesPreviousCall) {
  SceneSettings sc;
  sc.camera().fit_to_scene({10.f, 10.f, 10.f}, 5.f);
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 2.f);

  EXPECT_TRUE(Near(sc.cam_target().x, 0.f));
  EXPECT_TRUE(Near(sc.radius(), 2.f));
}

// ============================================================
//  Camera::view_matrix / projection_matrix
// ============================================================

TEST(CameraViewMatrix, TranslationMatchesTargetAndDistance) {
  Camera cam;
  const auto radius = 2.f;
  cam.fit_to_scene({1.f, 2.f, 3.f},
                   radius);  // distance = radius * kDefaultDistanceFactor == 6

  MyMat4 v = cam.view();
  MyMat4 expected = MyMat4::Translation(
      -1.f, -2.f, -3.f - radius * model::Camera::kDefaultDistanceFactor);
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) EXPECT_NEAR(v(i, j), expected(i, j), 1e-4f);
  }
}

TEST(CameraViewMatrix, ZeroTargetHasOnlyNegativeDistanceZ) {
  Camera cam;
  const auto radius = 2.f;
  cam.fit_to_scene({0.f, 0.f, 0.f}, radius);

  MyMat4 v = cam.view();
  EXPECT_NEAR(v(0, 3), 0.f, 1e-4f);
  EXPECT_NEAR(v(1, 3), 0.f, 1e-4f);
  EXPECT_NEAR(v(2, 3), -(radius * model::Camera::kDefaultDistanceFactor),
              1e-4f);
}

TEST(CameraProjection, OrthoDiagonalScalesWithRadius) {
  SceneSettings sc;
  sc.set_perspective(false);
  sc.set_viewport(400, 400);                       // aspect = 1
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 2.f);  // half = 3, aspect = 1

  MyMat4 p = sc.camera().projection();
  EXPECT_NEAR(p(0, 0), 1.f / 3.f, 1e-4f);
  EXPECT_NEAR(p(1, 1), 1.f / 3.f, 1e-4f);
}

// ============================================================
//  projection_matrix — perspective
// ============================================================

TEST(CameraProjection, PerspectiveDiagonalElements) {
  SceneSettings sc;
  sc.set_perspective(true);
  sc.set_viewport(800, 400);
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 1.f);

  MyMat4 p = sc.camera().projection();

  const float fovY = 45.0f * static_cast<float>(M_PI) / 180.0f;
  const float f = 1.0f / std::tan(fovY * 0.5f);
  const float aspect = 2.0f;

  EXPECT_NEAR(p(0, 0), f / aspect, 1e-4f);
  EXPECT_NEAR(p(1, 1), f, 1e-4f);
  EXPECT_NEAR(p(3, 2), -1.f, 1e-4f);
  EXPECT_NEAR(p(3, 3), 0.f, 1e-4f);
}

TEST(CameraProjection, PerspectiveAspectDependsOnViewport) {
  SceneSettings sc;
  sc.set_perspective(true);
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 1.f);

  sc.set_viewport(1600, 400);  // aspect = 4
  MyMat4 p_wide = sc.camera().projection();

  sc.set_viewport(400, 400);  // aspect = 1
  MyMat4 p_square = sc.camera().projection();

  // (1,1) не зависит от aspect
  EXPECT_NEAR(p_wide(1, 1), p_square(1, 1), 1e-4f);

  // (0,0) обратно пропорционален aspect: p_square / p_wide = 4
  EXPECT_NEAR(p_square(0, 0) / p_wide(0, 0), 4.f, 1e-4f);
}

// ============================================================
//  projection_matrix — ortho
// ============================================================

// Для ортопроекции:
//   half = 1.5 * get_scene_radius
//   l = -half*aspect, r = half*aspect, b = -half, t = half
//   m[0][0] = 2 / (r - l) = 1 / (half * aspect)
//   m[1][1] = 2 / (t - b) = 1 / half
//   m[3][3] = 1

TEST(CameraProjection, OrthoScalesBySceneRadius) {
  SceneSettings sc;
  sc.set_perspective(false);
  sc.set_viewport(400, 400);                       // aspect = 1
  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 2.f);  // half = 3

  MyMat4 p = sc.camera().projection();

  // m[1][1] = 1 / half = 1/3
  EXPECT_TRUE(Near(p(1, 1), 1.f / 3.f));
}

TEST(CameraProjection, OrthoRadiusFallbackAffectsMatrix) {
  SceneSettings sc;
  sc.set_perspective(false);
  sc.set_viewport(400, 400);  // aspect = 1

  sc.camera().fit_to_scene({0.f, 0.f, 0.f},
                           0.f);  // fallback → radius = 1 → half = 1.5
  MyMat4 p_fallback = sc.camera().projection();

  sc.camera().fit_to_scene({0.f, 0.f, 0.f}, 1.f);  // half = 1.5
  MyMat4 p_normal = sc.camera().projection();

  // Оба должны быть равны
  EXPECT_TRUE(Near(p_fallback(1, 1), p_normal(1, 1)));
}

// Tests color.cc

TEST(ColorCtorFromHex, FullEightDigitLowercase) {
  ColorRGBA c("#ff800080");  // r=255, g=128, b=0, a=128
  EXPECT_TRUE(Near(c.r, 1.0f));
  EXPECT_TRUE(Near(c.g, 128.0f / 255.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 128.0f / 255.0f));
}

TEST(ColorCtorFromHex, SixDigitSetsAlphaToOne) {
  ColorRGBA c("#ff8000");  // без alpha
  EXPECT_TRUE(Near(c.r, 1.0f));
  EXPECT_TRUE(Near(c.g, 128.0f / 255.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));
}

TEST(ColorCtorFromHex, UppercaseHex) {
  ColorRGBA c("#FF8000FF");
  EXPECT_TRUE(Near(c.r, 1.0f));
  EXPECT_TRUE(Near(c.g, 128.0f / 255.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));
}

TEST(ColorCtorFromHex, MixedCaseHex) {
  ColorRGBA c("#Ff8000aA");
  EXPECT_TRUE(Near(c.r, 1.0f));
  EXPECT_TRUE(Near(c.g, 128.0f / 255.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 170.0f / 255.0f));
}

TEST(ColorCtorFromHex, Black) {
  ColorRGBA c("#00000000");
  EXPECT_TRUE(Near(c.r, 0.0f));
  EXPECT_TRUE(Near(c.g, 0.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 0.0f));
}

TEST(ColorCtorFromHex, White) {
  ColorRGBA c("#ffffffff");
  EXPECT_TRUE(Near(c.r, 1.0f));
  EXPECT_TRUE(Near(c.g, 1.0f));
  EXPECT_TRUE(Near(c.b, 1.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));
}

TEST(ColorCtorFromHex, SixDigitBlackOpaque) {
  ColorRGBA c("#000000");
  EXPECT_TRUE(Near(c.r, 0.0f));
  EXPECT_TRUE(Near(c.g, 0.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));  // важное поведение: 6-значный = непрозрачный
}

// ============================================================
//  ColorRGBA(const std::string&) — некорректные / крайние
// ============================================================

TEST(ColorCtorFromHex, EmptyStringDoesNotChangeFields) {
  ColorRGBA c("#ff8000ff");
  c = ColorRGBA("");
  EXPECT_TRUE(Near(c.r, 0.0f));
  EXPECT_TRUE(Near(c.g, 0.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));
}

TEST(ColorCtorFromHex, NoHashParsesNothing) {
  ColorRGBA c("ff8000ff");
  EXPECT_TRUE(Near(c.r, 0.0f));
  EXPECT_TRUE(Near(c.g, 0.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));
}

TEST(ColorCtorFromHex, OnlyHash) {
  ColorRGBA c("#");
  EXPECT_TRUE(Near(c.r, 0.0f));
  EXPECT_TRUE(Near(c.g, 0.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));
}

TEST(ColorCtorFromHex, InvalidHexChars) {
  ColorRGBA c("#gggggg");
  EXPECT_TRUE(Near(c.r, 0.0f));
  EXPECT_TRUE(Near(c.g, 0.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 1.0f));
}

TEST(ColorCtorFromHex, TooShort) {
  ColorRGBA c("#ff");
  EXPECT_TRUE(Near(c.r, 0.0f));  // дефолты
}

TEST(ColorCtorFromHex, ExtraTrailingCharsIgnored) {
  ColorRGBA c("#ff800080zzzz");  // лишние символы после 8 hex
  // sscanf прочитает 4 значения, `parsed == 4`
  EXPECT_TRUE(Near(c.r, 1.0f));
  EXPECT_TRUE(Near(c.g, 128.0f / 255.0f));
  EXPECT_TRUE(Near(c.b, 0.0f));
  EXPECT_TRUE(Near(c.a, 128.0f / 255.0f));
}

// ============================================================
//  hexstring()
// ============================================================

TEST(ColorHexstring, White) {
  ColorRGBA c;
  c.r = c.g = c.b = c.a = 1.0f;
  EXPECT_EQ(c.hexstring(), "#ffffffff");
}

TEST(ColorHexstring, BlackOpaque) {
  ColorRGBA c;
  c.r = c.g = c.b = 0.0f;
  c.a = 1.0f;
  EXPECT_EQ(c.hexstring(), "#000000ff");
}

TEST(ColorHexstring, BlackTransparent) {
  ColorRGBA c;
  c.r = c.g = c.b = c.a = 0.0f;
  EXPECT_EQ(c.hexstring(), "#00000000");
}

TEST(ColorHexstring, HalfGray) {
  ColorRGBA c;
  c.r = c.g = c.b = 0.5f;
  c.a = 1.0f;
  // 0.5 * 255 + 0.5 = 128.0 → 128 = 0x80
  EXPECT_EQ(c.hexstring(), "#808080ff");
}

TEST(ColorHexstring, ClampsAboveOne) {
  ColorRGBA c;
  c.r = 2.0f;
  c.g = 1.5f;
  c.b = 1.0f;
  c.a = 1.5f;
  EXPECT_EQ(c.hexstring(), "#ffffffff");
}

TEST(ColorHexstring, ClampsBelowZero) {
  ColorRGBA c;
  c.r = -1.0f;
  c.g = -0.5f;
  c.b = 0.0f;
  c.a = -0.1f;
  EXPECT_EQ(c.hexstring(), "#00000000");
}

TEST(ColorHexstring, LowercaseLettersCorrect) {
  ColorRGBA c;
  c.r = static_cast<float>(0xAB) / 255.0f;
  c.g = static_cast<float>(0xCD) / 255.0f;
  c.b = static_cast<float>(0xEF) / 255.0f;
  c.a = 1.0f;
  EXPECT_EQ(c.hexstring(), "#abcdefff");
}

// ============================================================
//  Round-trip: hex → Color → hex
// ============================================================

TEST(ColorRoundTrip, FullOpaque) {
  const std::string src = "#123456ff";
  ColorRGBA c(src);
  EXPECT_EQ(c.hexstring(), src);
}

TEST(ColorRoundTrip, FullTransparent) {
  const std::string src = "#abcdef00";
  ColorRGBA c(src);
  EXPECT_EQ(c.hexstring(), src);
}

TEST(ColorRoundTrip, SixDigitBecomesEightDigit) {
  ColorRGBA c("#123456");  // alpha не задана → 1.0
  EXPECT_EQ(c.hexstring(), "#123456ff");
}

TEST(ColorRoundTrip, ZeroAlpha) {
  const std::string src = "#00000000";
  ColorRGBA c(src);
  EXPECT_EQ(c.hexstring(), src);
}

// ============================================================
//  Границы округления
// ============================================================

TEST(ColorHexstring, RoundingNearHalf) {
  ColorRGBA c;
  c.a = 1.0f;
  c.r = c.g = c.b = 127.0f / 255.0f;  // ≈ 0.4980
  // 0.4980 * 255 + 0.5 = 127.49 → 127 = 0x7f
  EXPECT_EQ(c.hexstring(), "#7f7f7fff");
}

TEST(ColorHexstring, RoundingAtZeroPointFive) {
  ColorRGBA c;
  c.a = 1.0f;
  c.r = c.g = c.b = 0.5f;
  // 0.5 * 255 + 0.5 = 128.0 → 128 = 0x80
  EXPECT_EQ(c.hexstring(), "#808080ff");
}

// Tests for mat4
//

constexpr float kPi = 3.14159265358979323846f;

// ============================================================
//  Хелперы
// ============================================================

void ExpectMat4Near(const MyMat4& m, const MyMat4& expected, float eps = kEps) {
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      EXPECT_NEAR(m(i, j), expected(i, j), eps)
          << "Mismatch at (" << i << "," << j << ")";
    }
  }
}

void ExpectIdentity(const MyMat4& m, float eps = kEps) {
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      const float want = (i == j) ? 1.0f : 0.0f;
      EXPECT_NEAR(m(i, j), want, eps)
          << "Mismatch at (" << i << "," << j << ")";
    }
  }
}

// Проверить, что элемент (i,j) близок к want, и что остальные — нули.
// void ExpectSingleElement(const MyMat4& m, int ri, int rj, float want,
//                          float eps = kEps) {
//   for (int i = 0; i < 4; ++i) {
//     for (int j = 0; j < 4; ++j) {
//       const float exp = (i == ri && j == rj) ? want : 0.0f;
//       EXPECT_NEAR(m(i, j), exp, eps) << "Mismatch at (" << i << "," << j <<
//       ")";
//     }
//   }
// }

// ============================================================
//  Конструкторы
// ============================================================

TEST(MyMat4Ctor, DefaultIsIdentity) {
  MyMat4 m;
  ExpectIdentity(m);
}

TEST(MyMat4Ctor, FromMatrix4x4) {
  Matrix src(4, 4);
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) src(i, j) = static_cast<float>(i * 4 + j);
  }

  MyMat4 m(src);
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      EXPECT_NEAR(m(i, j), static_cast<float>(i * 4 + j), kEps);
    }
  }
}

// ============================================================
//  Translation
// ============================================================

TEST(MyMat4Translation, BasicValues) {
  constexpr float x = 1.5f;
  constexpr float y = -2.5f;
  constexpr float z = 3.5f;

  MyMat4 t = MyMat4::Translation(x, y, z);

  MyMat4 expected;
  expected(0, 3) = x;
  expected(1, 3) = y;
  expected(2, 3) = z;

  ExpectMat4Near(t, expected);
}

TEST(MyMat4Translation, ZeroIsIdentity) {
  MyMat4 t = MyMat4::Translation(0.f, 0.f, 0.f);
  ExpectIdentity(t);
}

TEST(MyMat4Translation, FromVec3D) {
  Vec3D v{1.f, 2.f, 3.f};
  MyMat4 t = MyMat4::Translation(v);
  MyMat4 expected = MyMat4::Translation(1.f, 2.f, 3.f);
  ExpectMat4Near(t, expected);
}

// ============================================================
//  Scale / ScaleUniform
// ============================================================

TEST(MyMat4ScaleUniform, SetsDiagonal) {
  MyMat4 s = MyMat4::ScaleUniform(2.5f);
  EXPECT_NEAR(s(0, 0), 2.5f, kEps);
  EXPECT_NEAR(s(1, 1), 2.5f, kEps);
  EXPECT_NEAR(s(2, 2), 2.5f, kEps);
  EXPECT_NEAR(s(3, 3), 1.0f, kEps);  // гомогенная координата не трогается
  EXPECT_NEAR(s(0, 1), 0.0f, kEps);
  EXPECT_NEAR(s(1, 0), 0.0f, kEps);
}

TEST(MyMat4ScaleUniform, OneIsIdentity) {
  ExpectIdentity(MyMat4::ScaleUniform(1.0f));
}

TEST(MyMat4Scale, SetsDifferentScales) {
  MyMat4 s = MyMat4::Scale(2.f, 3.f, 4.f);
  EXPECT_NEAR(s(0, 0), 2.f, kEps);
  EXPECT_NEAR(s(1, 1), 3.f, kEps);
  EXPECT_NEAR(s(2, 2), 4.f, kEps);
  EXPECT_NEAR(s(3, 3), 1.f, kEps);
  EXPECT_NEAR(s(0, 1), 0.f, kEps);
}

// ============================================================
//  RotationX
// ============================================================

TEST(MyMat4RotationX, ZeroIsIdentity) {
  ExpectIdentity(MyMat4::RotationX(0.f));
}

TEST(MyMat4RotationX, PiOverTwo) {
  MyMat4 r = MyMat4::RotationX(kPi * 0.5f);
  EXPECT_NEAR(r(1, 1), 0.f, kEps);
  EXPECT_NEAR(r(1, 2), -1.f, kEps);
  EXPECT_NEAR(r(2, 1), 1.f, kEps);
  EXPECT_NEAR(r(2, 2), 0.f, kEps);
  EXPECT_NEAR(r(0, 0), 1.f, kEps);
  EXPECT_NEAR(r(3, 3), 1.f, kEps);
}

TEST(MyMat4RotationX, PiFlipsYAndZ) {
  MyMat4 r = MyMat4::RotationX(kPi);
  EXPECT_NEAR(r(1, 1), -1.f, 1e-3f);  // cos(π) ≈ -1
  EXPECT_NEAR(r(2, 2), -1.f, 1e-3f);
  EXPECT_NEAR(r(1, 2), 0.f, 1e-3f);
  EXPECT_NEAR(r(2, 1), 0.f, 1e-3f);
}

TEST(MyMat4RotationX, TwoPiIsIdentity) {
  ExpectIdentity(MyMat4::RotationX(2.f * kPi), 1e-3f);
}

// ============================================================
//  RotationY
// ============================================================

TEST(MyMat4RotationY, ZeroIsIdentity) {
  ExpectIdentity(MyMat4::RotationY(0.f));
}

TEST(MyMat4RotationY, PiOverTwo) {
  MyMat4 r = MyMat4::RotationY(kPi * 0.5f);
  EXPECT_NEAR(r(0, 0), 0.f, kEps);
  EXPECT_NEAR(r(0, 2), 1.f, kEps);
  EXPECT_NEAR(r(2, 0), -1.f, kEps);
  EXPECT_NEAR(r(2, 2), 0.f, kEps);
  EXPECT_NEAR(r(1, 1), 1.f, kEps);
  EXPECT_NEAR(r(3, 3), 1.f, kEps);
}

TEST(MyMat4RotationY, PiFlipsXAndZ) {
  MyMat4 r = MyMat4::RotationY(kPi);
  EXPECT_NEAR(r(0, 0), -1.f, 1e-3f);
  EXPECT_NEAR(r(2, 2), -1.f, 1e-3f);
  EXPECT_NEAR(r(0, 2), 0.f, 1e-3f);
}

// ============================================================
//  RotationZ
// ============================================================

TEST(MyMat4RotationZ, ZeroIsIdentity) {
  ExpectIdentity(MyMat4::RotationZ(0.f));
}

TEST(MyMat4RotationZ, PiOverTwo) {
  MyMat4 r = MyMat4::RotationZ(kPi * 0.5f);
  EXPECT_NEAR(r(0, 0), 0.f, kEps);
  EXPECT_NEAR(r(0, 1), -1.f, kEps);
  EXPECT_NEAR(r(1, 0), 1.f, kEps);
  EXPECT_NEAR(r(1, 1), 0.f, kEps);
  EXPECT_NEAR(r(2, 2), 1.f, kEps);
  EXPECT_NEAR(r(3, 3), 1.f, kEps);
}

TEST(MyMat4RotationZ, PiFlipsXAndY) {
  MyMat4 r = MyMat4::RotationZ(kPi);
  EXPECT_NEAR(r(0, 0), -1.f, 1e-3f);
  EXPECT_NEAR(r(1, 1), -1.f, 1e-3f);
}

// ============================================================
//  Perspective
// ============================================================

TEST(MyMat4Perspective, KnownValues) {
  // fovY = π/2 → tan(π/4) = 1; aspect = 1; near = 1; far = 10
  MyMat4 p = MyMat4::Perspective(kPi * 0.5f, 1.f, 1.f, 10.f);

  EXPECT_NEAR(p(0, 0), 1.f, kEps);          // 1/(aspect*t)
  EXPECT_NEAR(p(1, 1), 1.f, kEps);          // 1/t
  EXPECT_NEAR(p(2, 2), 11.f / -9.f, kEps);  // (f+n)/(n-f)
  EXPECT_NEAR(p(2, 3), 20.f / -9.f, kEps);  // 2*f*n/(n-f)
  EXPECT_NEAR(p(3, 2), -1.f, kEps);
  EXPECT_NEAR(p(3, 3), 0.f, kEps);
}

TEST(MyMat4Perspective, AspectAffectsXOnly) {
  MyMat4 p1 = MyMat4::Perspective(kPi * 0.5f, 1.f, 1.f, 10.f);
  MyMat4 p2 = MyMat4::Perspective(kPi * 0.5f, 2.f, 1.f, 10.f);

  EXPECT_NEAR(p2(0, 0), p1(0, 0) / 2.f, kEps);
  EXPECT_NEAR(p2(1, 1), p1(1, 1), kEps);
  EXPECT_NEAR(p2(2, 2), p1(2, 2), kEps);
}

TEST(MyMat4Perspective, CornerIsZeroExcept32) {
  MyMat4 p = MyMat4::Perspective(kPi * 0.5f, 1.f, 1.f, 10.f);
  // Всё, кроме диагонали и (2,3),(3,2), должно быть нулём
  EXPECT_NEAR(p(0, 1), 0.f, kEps);
  EXPECT_NEAR(p(0, 2), 0.f, kEps);
  EXPECT_NEAR(p(0, 3), 0.f, kEps);
  EXPECT_NEAR(p(1, 0), 0.f, kEps);
  EXPECT_NEAR(p(1, 2), 0.f, kEps);
  EXPECT_NEAR(p(1, 3), 0.f, kEps);
  EXPECT_NEAR(p(3, 0), 0.f, kEps);
  EXPECT_NEAR(p(3, 1), 0.f, kEps);
}

// ============================================================
//  Ortho
// ============================================================

TEST(MyMat4Ortho, SymmetricBoxHasNoTranslation) {
  // l = -r, b = -t → m(0,3) = m(1,3) = 0
  MyMat4 o = MyMat4::Ortho(-1.f, 1.f, -1.f, 1.f, 1.f, 10.f);

  EXPECT_NEAR(o(0, 0), 1.f, kEps);         // 2/(r-l)
  EXPECT_NEAR(o(1, 1), 1.f, kEps);         // 2/(t-b)
  EXPECT_NEAR(o(2, 2), -2.f / 9.f, kEps);  // -2/(f-n)
  EXPECT_NEAR(o(0, 3), 0.f, kEps);
  EXPECT_NEAR(o(1, 3), 0.f, kEps);
  EXPECT_NEAR(o(2, 3), -11.f / 9.f, kEps);  // -(f+n)/(f-n)
  EXPECT_NEAR(o(3, 3), 1.f, kEps);
}

TEST(MyMat4Ortho, AsymmetricBoxHasTranslation) {
  MyMat4 o = MyMat4::Ortho(0.f, 2.f, 0.f, 4.f, 1.f, 10.f);

  EXPECT_NEAR(o(0, 0), 1.f, kEps);   // 2/(2-0)
  EXPECT_NEAR(o(1, 1), 0.5f, kEps);  // 2/(4-0)
  EXPECT_NEAR(o(2, 2), -2.f / 9.f, kEps);
  EXPECT_NEAR(o(0, 3), -1.f, kEps);  // -(2+0)/(2-0)
  EXPECT_NEAR(o(1, 3), -1.f, kEps);  // -(4+0)/(4-0)
  EXPECT_NEAR(o(2, 3), -11.f / 9.f, kEps);
  EXPECT_NEAR(o(3, 3), 1.f, kEps);
}

// ============================================================
//  operator*
// ============================================================

TEST(MyMat4OperatorMul, IdentityIsNeutralLeft) {
  MyMat4 i;
  MyMat4 t = MyMat4::Translation(1.f, 2.f, 3.f);

  ExpectMat4Near(i * t, t);
}

TEST(MyMat4OperatorMul, IdentityIsNeutralRight) {
  MyMat4 i;
  MyMat4 t = MyMat4::Translation(1.f, 2.f, 3.f);

  ExpectMat4Near(t * i, t);
}

TEST(MyMat4OperatorMul, TranslationsCompose) {
  MyMat4 a = MyMat4::Translation(1.f, 2.f, 3.f);
  MyMat4 b = MyMat4::Translation(4.f, 5.f, 6.f);

  MyMat4 expected = MyMat4::Translation(5.f, 7.f, 9.f);
  ExpectMat4Near(a * b, expected);
}

TEST(MyMat4OperatorMul, TranslationsComposeReverseOrder) {
  // T(a) * T(b) == T(b) * T(a) — трансляции коммутируют
  MyMat4 a = MyMat4::Translation(1.f, 2.f, 3.f);
  MyMat4 b = MyMat4::Translation(4.f, 5.f, 6.f);

  ExpectMat4Near(a * b, b * a);
}

TEST(MyMat4OperatorMul, ScaleUniformCompose) {
  MyMat4 s1 = MyMat4::ScaleUniform(2.f);
  MyMat4 s2 = MyMat4::ScaleUniform(3.f);

  MyMat4 expected = MyMat4::ScaleUniform(6.f);
  ExpectMat4Near(s1 * s2, expected);
}

TEST(MyMat4OperatorMul, RotationNinetyTwiceIsPi) {
  MyMat4 r90 = MyMat4::RotationZ(kPi * 0.5f);
  MyMat4 r180 = r90 * r90;

  // cos(π) = -1, sin(π) = 0
  EXPECT_NEAR(r180(0, 0), -1.f, 1e-3f);
  EXPECT_NEAR(r180(1, 1), -1.f, 1e-3f);
  EXPECT_NEAR(r180(0, 1), 0.f, 1e-3f);
  EXPECT_NEAR(r180(1, 0), 0.f, 1e-3f);
}

TEST(MyMat4OperatorMul, RotationByAngleThenNegatedIsIdentity) {
  const float a = 0.7f;
  MyMat4 r1 = MyMat4::RotationZ(a);
  MyMat4 r2 = MyMat4::RotationZ(-a);

  ExpectMat4Near(r1 * r2, MyMat4{}, 1e-4f);
}

// ============================================================
//  operator*=
// ============================================================

TEST(MyMat4OperatorMulAssign, MatchesOperatorMul) {
  MyMat4 a = MyMat4::Translation(1.f, 2.f, 3.f);
  MyMat4 b = MyMat4::Translation(4.f, 5.f, 6.f);

  MyMat4 copy = a;
  copy *= b;
  ExpectMat4Near(copy, a * b);
}

TEST(MyMat4OperatorMulAssign, ReturnsSelfReference) {
  MyMat4 a;
  MyMat4 b;
  MyMat4& ref = (a *= b);
  EXPECT_EQ(&ref, &a);
}

TEST(MyMat4OperatorMulAssign, IdentityDoesNotChange) {
  MyMat4 a = MyMat4::Translation(1.f, 2.f, 3.f);
  MyMat4 before = a;
  a *= MyMat4{};
  ExpectMat4Near(a, before);
}

// ============================================================
//  Композиция: T * R * S применяется к точке — проверяем через матрицы
// ============================================================

TEST(MyMat4Composition, TranslateAfterScale) {
  // T(10,0,0) * S(2) — сначала масштаб, потом перенос
  MyMat4 ts = MyMat4::Translation(10.f, 0.f, 0.f) * MyMat4::ScaleUniform(2.f);

  // Ожидаемая матрица: диагональ 2,2,2,1 и translation (10,0,0)
  EXPECT_NEAR(ts(0, 0), 2.f, kEps);
  EXPECT_NEAR(ts(1, 1), 2.f, kEps);
  EXPECT_NEAR(ts(2, 2), 2.f, kEps);
  EXPECT_NEAR(ts(3, 3), 1.f, kEps);
  EXPECT_NEAR(ts(0, 3), 10.f, kEps);
  EXPECT_NEAR(ts(1, 3), 0.f, kEps);
  EXPECT_NEAR(ts(2, 3), 0.f, kEps);
}

TEST(MyMat4Composition, ScaleAfterTranslate) {
  // S(2) * T(10,0,0) — сначала перенос, потом масштаб
  MyMat4 st = MyMat4::ScaleUniform(2.f) * MyMat4::Translation(10.f, 0.f, 0.f);

  // Масштаб умножает и компоненту переноса: translation = (20, 0, 0)
  EXPECT_NEAR(st(0, 0), 2.f, kEps);
  EXPECT_NEAR(st(1, 1), 2.f, kEps);
  EXPECT_NEAR(st(2, 2), 2.f, kEps);
  EXPECT_NEAR(st(0, 3), 20.f, kEps);
  EXPECT_NEAR(st(1, 3), 0.f, kEps);
  EXPECT_NEAR(st(2, 3), 0.f, kEps);
}

// ============================================================
//  Analytical primitives
// ============================================================

TEST(Sphere, UnitSphereFrontHit) {
  Sphere s;
  Ray ray{{0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(s.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 2.0f));
  EXPECT_TRUE(Near(hit.position.x, 0.0f));
  EXPECT_TRUE(Near(hit.position.y, 0.0f));
  EXPECT_TRUE(Near(hit.position.z, -1.0f));
  EXPECT_TRUE(Near(hit.normal.x, 0.0f));
  EXPECT_TRUE(Near(hit.normal.y, 0.0f));
  EXPECT_TRUE(Near(hit.normal.z, -1.0f));
}

TEST(Sphere, UnitSphereMiss) {
  Sphere s;
  Ray ray{{0.0f, 0.0f, -3.0f}, {1.0f, 0.0f, 0.0f}};
  Hit hit;
  EXPECT_FALSE(s.intersect(ray, hit));
}

TEST(Sphere, ScaledSphereHit) {
  Sphere s;
  s.transform(MyMat4::ScaleUniform(2.0f));
  Ray ray{{0.0f, 0.0f, -5.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(s.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 3.0f));
  EXPECT_TRUE(Near(hit.position.z, -2.0f));
}

TEST(Cylinder, SideHit) {
  Cylinder c;
  Ray ray{{0.5f, 0.0f, -2.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(c.intersect(ray, hit));
  const float kSqrt3Over2 = 0.8660254f;
  EXPECT_TRUE(Near(hit.distance, 2.0f - kSqrt3Over2));
  EXPECT_TRUE(Near(hit.position.y, 0.0f));
  EXPECT_TRUE(Near(hit.position.z, -kSqrt3Over2));
  EXPECT_TRUE(Near(hit.normal.x, 0.5f));
  EXPECT_TRUE(Near(hit.normal.y, 0.0f));
  EXPECT_TRUE(Near(hit.normal.z, -kSqrt3Over2));
}

TEST(Cylinder, BottomCapHit) {
  Cylinder c;
  Ray ray{{0.0f, -3.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
  Hit hit;
  ASSERT_TRUE(c.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 2.0f));
  EXPECT_TRUE(Near(hit.normal.x, 0.0f));
  EXPECT_TRUE(Near(hit.normal.y, -1.0f));
  EXPECT_TRUE(Near(hit.normal.z, 0.0f));
}

TEST(Cylinder, ParallelAxisMiss) {
  Cylinder c;
  Ray ray{{2.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
  Hit hit;
  EXPECT_FALSE(c.intersect(ray, hit));
}

TEST(Cone, SideHit) {
  Cone c;
  Ray ray{{0.0f, 0.5f, -2.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(c.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 1.5f));
  EXPECT_TRUE(Near(hit.position.x, 0.0f));
  EXPECT_TRUE(Near(hit.position.y, 0.5f));
  EXPECT_TRUE(Near(hit.position.z, -0.5f));
  EXPECT_TRUE(Near(hit.normal.x, 0.0f));
  EXPECT_TRUE(Near(hit.normal.y, 0.70710678f));
  EXPECT_TRUE(Near(hit.normal.z, -0.70710678f));
}

TEST(Cone, BaseHit) {
  Cone c;
  Ray ray{{0.0f, -1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
  Hit hit;
  ASSERT_TRUE(c.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.normal.y, -1.0f));
}

TEST(Cube, FaceHit) {
  Cube c;
  Ray ray{{-3.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
  Hit hit;
  ASSERT_TRUE(c.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 2.5f));
  EXPECT_TRUE(Near(hit.normal.x, -1.0f));
  EXPECT_TRUE(Near(hit.normal.y, 0.0f));
  EXPECT_TRUE(Near(hit.normal.z, 0.0f));
}

TEST(Cube, Miss) {
  Cube c;
  Ray ray{{0.0f, 2.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
  Hit hit;
  EXPECT_FALSE(c.intersect(ray, hit));
}

TEST(Pyramid, BaseHit) {
  Pyramid p;
  Ray ray{{0.0f, -1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
  Hit hit;
  ASSERT_TRUE(p.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.normal.y, -1.0f));
}

TEST(Pyramid, SideHit) {
  Pyramid p;
  Ray ray{{0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(p.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 2.5f));
  EXPECT_TRUE(Near(hit.position.z, -0.5f));
}

// ============================================================
//  OBJ mesh triangle intersection
// ============================================================

TEST(MeshShape, FrontFaceHit) {
  Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  MeshShape shape(&m);
  Ray ray{{0.25f, 0.25f, -1.f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(shape.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.position.x, 0.25f));
  EXPECT_TRUE(Near(hit.position.y, 0.25f));
  EXPECT_TRUE(Near(hit.position.z, 0.0f));
  EXPECT_TRUE(Near(hit.normal.x, 0.0f));
  EXPECT_TRUE(Near(hit.normal.y, 0.0f));
  EXPECT_TRUE(Near(hit.normal.z, 1.0f));
}

TEST(MeshShape, Miss) {
  Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  MeshShape shape(&m);
  Ray ray{{2.f, 2.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  EXPECT_FALSE(shape.intersect(ray, hit));
}

TEST(MeshShape, BackFaceHit) {
  Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  MeshShape shape(&m);
  Ray ray{{0.25f, 0.25f, 1.f}, {0.0f, 0.0f, -1.0f}};
  Hit hit;
  ASSERT_TRUE(shape.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.position.z, 0.0f));
}

TEST(MeshShape, TransformedMeshHit) {
  Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  MeshShape shape(&m);
  shape.transform(MyMat4::Translation(2.0f, 0.0f, 0.0f));
  Ray ray{{2.25f, 0.25f, -1.f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(shape.intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.position.x, 2.25f));
  EXPECT_TRUE(Near(hit.position.y, 0.25f));
  EXPECT_TRUE(Near(hit.position.z, 0.0f));
}

// ============================================================
//  Scene-level ray–OBJ-triangle intersection (Part 4)
// ============================================================

TEST(IntersectScene, SingleMeshHit) {
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.id(1u);

  model::SceneSettings scene;
  scene.push_entity(std::move(obj));

  model::Ray ray{{0.25f, 0.25f, -1.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(hit.is_valid());
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.position.x, 0.25f));
  EXPECT_TRUE(Near(hit.position.y, 0.25f));
  EXPECT_TRUE(Near(hit.position.z, 0.0f));
  EXPECT_TRUE(Near(hit.normal.x, 0.0f));
  EXPECT_TRUE(Near(hit.normal.y, 0.0f));
  EXPECT_TRUE(Near(hit.normal.z, 1.0f));
  EXPECT_NE(hit.shape, nullptr);
}

TEST(IntersectScene, SingleMeshMiss) {
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.id(1u);

  model::SceneSettings scene;
  scene.push_entity(std::move(obj));

  model::Ray ray{{2.f, 2.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  EXPECT_FALSE(IntersectScene(scene, ray, hit));
  EXPECT_FALSE(hit.is_valid());
}

TEST(IntersectScene, ClosestOfTwoWins) {
  // Entity A: identity, triangle at z = 0.
  // Entity B: translated by (0, 0, -3), triangle at z = -3 (closer).
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties a;
  a.mesh() = m;
  a.id(1u);

  model::ObjectProperties b;
  b.mesh() = m;
  b.id(2u);
  b.offset_z(-3.0f);

  model::SceneSettings scene;
  scene.push_entity(std::move(a));
  scene.push_entity(std::move(b));

  model::Ray ray{{0.25f, 0.25f, -5.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(hit.is_valid());
  EXPECT_TRUE(Near(hit.distance, 2.0f));
  EXPECT_TRUE(Near(hit.position.x, 0.25f));
  EXPECT_TRUE(Near(hit.position.y, 0.25f));
  EXPECT_TRUE(Near(hit.position.z, -3.0f));
}

TEST(IntersectScene, TransformedMeshHitInWorldSpace) {
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.id(1u);
  obj.offset_x(2.0f);

  model::SceneSettings scene;
  scene.push_entity(std::move(obj));

  model::Ray ray{{2.25f, 0.25f, -1.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(hit.is_valid());
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.position.x, 2.25f));
  EXPECT_TRUE(Near(hit.position.y, 0.25f));
  EXPECT_TRUE(Near(hit.position.z, 0.0f));
}

TEST(IntersectScene, EmptySceneReturnsFalse) {
  model::SceneSettings scene;
  model::Ray ray{{0.f, 0.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  EXPECT_FALSE(IntersectScene(scene, ray, hit));
  EXPECT_FALSE(hit.is_valid());
}

TEST(IntersectScene, MeshWithoutFacetsIsSkipped) {
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  // No facets → nothing to intersect.
  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.id(1u);

  model::SceneSettings scene;
  scene.push_entity(std::move(obj));

  model::Ray ray{{0.25f, 0.25f, -1.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  EXPECT_FALSE(IntersectScene(scene, ray, hit));
}

// ============================================================
//  Ray tracer
// ============================================================

TEST(RayTracer, RenderHasCorrectBufferSize) {
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.id(1u);

  model::SceneSettings scene;
  scene.push_entity(std::move(obj));
  scene.camera().fit_to_scene({0.f, 0.f, 0.f}, 1.0f);

  model::RayTracer rt(scene);
  auto w = 8, h = 8;
  const auto buf = rt.Render(w, h);
  EXPECT_EQ(buf.size(), 8 * 8 * 4u);
}

TEST(RayTracer, IntersectHitsMesh) {
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.id(1u);

  model::SceneSettings scene;
  scene.push_entity(std::move(obj));

  model::RayTracer rt(scene);
  model::Ray ray{{0.25f, 0.25f, -1.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  ASSERT_TRUE(rt.Intersect(ray, hit));
  EXPECT_TRUE(hit.is_valid());
  EXPECT_TRUE(Near(hit.distance, 1.0f));
  EXPECT_TRUE(Near(hit.position.x, 0.25f));
  EXPECT_TRUE(Near(hit.position.y, 0.25f));
  EXPECT_TRUE(Near(hit.position.z, 0.0f));
}

TEST(RayTracer, IntersectMissReturnsFalse) {
  model::Mesh m;
  m.vertices = {
      {{0.f, 0.f, 0.f}, {}, {}},
      {{1.f, 0.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.id(1u);

  model::SceneSettings scene;
  scene.push_entity(std::move(obj));

  model::RayTracer rt(scene);
  model::Ray ray{{2.f, 2.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  model::Hit hit;
  EXPECT_FALSE(rt.Intersect(ray, hit));
}

TEST(RayTracer, IntersectHitsFloor) {
  model::SceneSettings scene;
  scene.set_floor_enabled(true);

  model::RayTracer rt(scene);
  model::Ray ray{{0.f, 5.f, 0.f}, {0.f, -1.f, 0.f}};
  model::Hit hit;
  ASSERT_TRUE(rt.Intersect(ray, hit));
  // Floor has no Shape pointer, so is_valid() is false by design; check the
  // hit data directly instead.
  EXPECT_TRUE(Near(hit.distance, 5.0f));
  EXPECT_TRUE(Near(hit.position.y, 0.0f));
  EXPECT_TRUE(Near(hit.normal.x, 0.0f));
  EXPECT_TRUE(Near(hit.normal.y, 1.0f));
  EXPECT_TRUE(Near(hit.normal.z, 0.0f));
}

TEST(RayTracer, IntersectFloorMissWhenDisabled) {
  model::SceneSettings scene;
  scene.set_floor_enabled(false);

  model::RayTracer rt(scene);
  model::Ray ray{{0.f, 5.f, 0.f}, {0.f, -1.f, 0.f}};
  model::Hit hit;
  EXPECT_FALSE(rt.Intersect(ray, hit));
}

TEST(RayTracer, TraceRayBackgroundOnMiss) {
  model::SceneSettings scene;
  scene.camera().fit_to_scene({0.f, 0.f, 0.f}, 1.0f);
  model::RayTracer rt(scene);
  model::Ray ray{{0.f, 0.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  const ColorRGBA color = rt.TraceRay(ray, 0);
  EXPECT_EQ(color, scene.col_bg());
}

// ============================================================
//  Materials: reflection, refraction, transparency, roughness
// ============================================================

TEST(RayTracer, MaterialReflectionShowsBackground) {
  // Triangle facing +Z; ray comes from below. Perfect reflection sends the
  // secondary ray back upward toward the background.
  model::Mesh m;
  m.vertices = {
      {{-1.f, -1.f, 0.f}, {}, {}},
      {{1.f, -1.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.material().reflection = 1.0f;
  obj.material().base_color = {1.f, 0.f, 0.f, 1.f};  // hidden by reflection

  model::SceneSettings scene;
  scene.col_bg({0.f, 1.f, 0.f, 1.f});
  scene.push_entity(std::move(obj));

  model::RayTracer rt(scene);
  model::Ray ray{{0.f, 0.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  const model::ColorRGBA color = rt.TraceRay(ray, 3);
  EXPECT_EQ(color, scene.col_bg());
}

TEST(RayTracer, MaterialTransmissionPassesThrough) {
  // Fully transparent triangle with refractive_index 1.0 (no bending).
  // The refracted ray continues straight into the background.
  model::Mesh m;
  m.vertices = {
      {{-1.f, -1.f, 0.f}, {}, {}},
      {{1.f, -1.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.material().base_color.a = .0f;
  obj.material().refractive_index = 1.0f;

  model::SceneSettings scene;
  scene.col_bg({0.f, 1.f, 0.f, 1.f});
  scene.push_entity(std::move(obj));

  model::RayTracer rt(scene);
  model::Ray ray{{0.f, 0.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  const model::ColorRGBA color = rt.TraceRay(ray, 3);
  EXPECT_EQ(color, scene.col_bg());
}

TEST(RayTracer, MaterialOpacityBlocksTransmission) {
  // Opaque object: transparency = 0 → color comes from direct lighting only.
  model::Mesh m;
  m.vertices = {
      {{-1.f, -1.f, 0.f}, {}, {}},
      {{1.f, -1.f, 0.f}, {}, {}},
      {{0.f, 1.f, 0.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};

  model::ObjectProperties obj;
  obj.mesh() = m;
  obj.material().base_color.a = 1.0f;
  obj.material().reflection = 0.0f;
  obj.material().base_color = {1.f, 0.f, 0.f, 1.f};

  model::SceneSettings scene;
  scene.col_bg({0.f, 0.f, 0.f, 1.f});
  scene.ambient_col({1.f, 1.f, 1.f, 1.f});
  scene.ambient_intens(1.0f);
  scene.light_intens(0.0f);  // disable direct light; ambient only
  scene.push_entity(std::move(obj));

  model::RayTracer rt(scene);
  model::Ray ray{{0.f, 0.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  const model::ColorRGBA color = rt.TraceRay(ray, 1);
  // Ambient-only hit on the triangle → red base color.
  EXPECT_TRUE(Near(color.r, 1.0f));
  EXPECT_TRUE(Near(color.g, 0.0f));
  EXPECT_TRUE(Near(color.b, 0.0f));
}

TEST(RayTracer, RoughnessAffectsSpecularExponent) {
  // Same geometry, same light/view, different roughness → different color.
  auto make_scene = [](float roughness) {
    model::Mesh m;
    m.vertices = {
        {{-1.f, -1.f, 0.f}, {}, {}},
        {{1.f, -1.f, 0.f}, {}, {}},
        {{0.f, 1.f, 0.f}, {}, {}},
    };
    m.facets = {0u, 1u, 2u};

    model::ObjectProperties obj;
    obj.mesh() = m;
    obj.material().roughness = roughness;
    obj.material().base_color = {0.f, 0.f, 0.f, 1.f};  // no base color

    model::SceneSettings scene;
    scene.col_bg({0.f, 0.f, 0.f, 1.f});
    scene.ambient_col({0.f, 0.f, 0.f, 1.f});
    scene.ambient_intens(0.0f);
    scene.light_col({1.f, 1.f, 1.f, 1.f});
    scene.light_intens(1.0f);
    // Light slightly off-axis to the side, same side as viewer.
    scene.light_offset({0.5f, 0.0f, -1.0f});
    scene.push_entity(std::move(obj));
    return scene;
  };

  model::SceneSettings scene_smooth = make_scene(0.0f);
  model::SceneSettings scene_rough = make_scene(1.0f);
  model::RayTracer rt_smooth(scene_smooth);
  model::RayTracer rt_rough(scene_rough);

  // Ray hits the triangle from below, looking straight up; light above.
  model::Ray ray{{0.f, 0.f, -1.f}, {0.0f, 0.0f, 1.0f}};
  const model::ColorRGBA smooth = rt_smooth.TraceRay(ray, 1);
  const model::ColorRGBA rough = rt_rough.TraceRay(ray, 1);

  // Rougher surface has a broader specular highlight → higher value
  // away from perfect alignment.
  EXPECT_GT(rough.r, smooth.r);
  EXPECT_GT(rough.g, smooth.g);
  EXPECT_GT(rough.b, smooth.b);
}

// ============================================================
//  Analytic primitives: factory, scene tracing, rendering
// ============================================================

namespace {

ObjectProperties MakePrimitiveEntity(PrimitiveKind kind) {
  ObjectProperties obj;
  obj.id(1u);
  obj.primitive(DefaultPrimitiveSpec(kind));
  obj.mesh() = MakePrimitiveMesh(kind, obj.primitive());
  return obj;
}

bool AllVerticesOnUnitSphere(const Mesh& m) {
  for (const auto& v : m.vertices) {
    if (!Near(v.Position.length(), 1.0f)) return false;
    if (!Near(v.Normal.length(), 1.0f)) return false;
  }
  return true;
}

}  // namespace

TEST(PrimitiveFactory, SphereMeshLiesOnUnitSphere) {
  const Mesh m = MakePrimitiveMesh(PrimitiveKind::Sphere);
  EXPECT_EQ(m.fname, "Sphere");
  EXPECT_GT(m.vertices.size(), 0u);
  EXPECT_GT(m.facets.size() / 3, 0u);
  EXPECT_TRUE(AllVerticesOnUnitSphere(m));
  // Mesh::radius is the bounding-box half-diagonal, sqrt(3) for [-1,1]^3.
  EXPECT_TRUE(Near(m.radius, std::sqrt(3.0f)));
  EXPECT_TRUE(Near(m.center.length(), 0.0f));
}

TEST(PrimitiveFactory, CylinderMeshWithinBounds) {
  const Mesh m = MakePrimitiveMesh(PrimitiveKind::Cylinder);
  EXPECT_EQ(m.fname, "Cylinder");
  for (const auto& v : m.vertices) {
    EXPECT_LE(std::fabs(v.Position.y), 1.0f + kEps);
    EXPECT_LE(v.Position.x * v.Position.x + v.Position.z * v.Position.z,
              1.0f + 1e-4f);
  }
  EXPECT_GT(m.facets.size() / 3, 0u);
}

TEST(PrimitiveFactory, ConeMeshHasApexAndBase) {
  const Mesh m = MakePrimitiveMesh(PrimitiveKind::Cone);
  EXPECT_EQ(m.fname, "Cone");
  bool has_apex = false;
  bool has_base = false;
  for (const auto& v : m.vertices) {
    if (Near(v.Position.y, 1.0f) && Near(v.Position.x, 0.0f) &&
        Near(v.Position.z, 0.0f)) {
      has_apex = true;
    }
    if (Near(v.Position.y, 0.0f)) has_base = true;
  }
  EXPECT_TRUE(has_apex);
  EXPECT_TRUE(has_base);
}

TEST(PrimitiveFactory, CubeMeshIsExactPolyhedron) {
  const Mesh m = MakePrimitiveMesh(PrimitiveKind::Cube);
  EXPECT_EQ(m.fname, "Cube");
  EXPECT_EQ(m.vertices.size(), 24u);    // duplicated corners per face
  EXPECT_EQ(m.facets.size() / 3, 12u);  // 6 faces * 2 triangles
  for (const auto& v : m.vertices) {
    EXPECT_LE(std::fabs(v.Position.x), 0.5f + kEps);
    EXPECT_LE(std::fabs(v.Position.y), 0.5f + kEps);
    EXPECT_LE(std::fabs(v.Position.z), 0.5f + kEps);
    EXPECT_TRUE(Near(v.Normal.length(), 1.0f));
  }
}

TEST(PrimitiveFactory, PyramidMeshHasApexAndBase) {
  const Mesh m = MakePrimitiveMesh(PrimitiveKind::Pyramid);
  EXPECT_EQ(m.fname, "Pyramid");
  EXPECT_EQ(m.facets.size() / 3, 6u);  // base * 2 + 4 sides
  bool has_apex = false;
  for (const auto& v : m.vertices) {
    if (Near(v.Position.y, 1.0f)) has_apex = true;
    EXPECT_LE(std::fabs(v.Position.x), 0.5f + kEps);
    EXPECT_LE(std::fabs(v.Position.z), 0.5f + kEps);
  }
  EXPECT_TRUE(has_apex);
}

TEST(PrimitiveFactory, NoneKindThrows) {
  EXPECT_THROW(MakePrimitiveMesh(PrimitiveKind::None), std::invalid_argument);
  EXPECT_EQ(MakeAnalyticPrimitive(DefaultPrimitiveSpec(PrimitiveKind::None)),
            nullptr);
}

TEST(PrimitiveFactory, NameRoundTrip) {
  const PrimitiveKind kinds[] = {
      PrimitiveKind::None, PrimitiveKind::Sphere, PrimitiveKind::Cylinder,
      PrimitiveKind::Cone, PrimitiveKind::Cube,   PrimitiveKind::Pyramid};
  for (const PrimitiveKind kind : kinds) {
    EXPECT_EQ(PrimitiveKindFromName(PrimitiveName(kind)), kind);
  }
  EXPECT_EQ(PrimitiveKindFromName("sphere"), PrimitiveKind::Sphere);
  EXPECT_EQ(PrimitiveKindFromName("nope"), PrimitiveKind::None);
}

TEST(PrimitiveFactory, AnalyticSphereMatchesMeshSpec) {
  auto shape =
      MakeAnalyticPrimitive(DefaultPrimitiveSpec(PrimitiveKind::Sphere));
  ASSERT_NE(shape, nullptr);
  Ray ray{{0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(shape->intersect(ray, hit));
  EXPECT_TRUE(Near(hit.distance, 2.0f));
}

TEST(PrimitiveFactory, DegenerateSpecFallsBackToDefaults) {
  PrimitiveSpec bad = DefaultPrimitiveSpec(PrimitiveKind::Sphere);
  bad.radius = -5.0f;
  const Mesh m = MakePrimitiveMesh(PrimitiveKind::Sphere, bad);
  EXPECT_TRUE(AllVerticesOnUnitSphere(m));
}

TEST(IntersectScene, AnalyticSphereHitAtSpecRadius) {
  // Mesh approximation is radius 1, spec says radius 2: the analytic hit
  // must win, proving the mesh is not used for tracing.
  PrimitiveSpec spec = DefaultPrimitiveSpec(PrimitiveKind::Sphere);
  spec.radius = 2.0f;

  ObjectProperties obj;
  obj.id(1u);
  obj.primitive(spec);
  obj.mesh() = MakePrimitiveMesh(PrimitiveKind::Sphere);  // radius 1 mesh

  SceneSettings scene;
  scene.push_entity(std::move(obj));

  Ray ray{{0.0f, 0.0f, -5.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(Near(hit.distance, 3.0f));  // front of analytic sphere r=2
  EXPECT_TRUE(Near(hit.position.z, -2.0f));
  EXPECT_TRUE(Near(hit.normal.z, -1.0f));
}

TEST(IntersectScene, AnalyticSphereHonoursEntityTransform) {
  ObjectProperties obj = MakePrimitiveEntity(PrimitiveKind::Sphere);
  obj.offset_x(2.0f);

  SceneSettings scene;
  scene.push_entity(std::move(obj));

  Ray ray{{2.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(Near(hit.distance, 2.0f));
  EXPECT_TRUE(Near(hit.position.x, 2.0f));
  EXPECT_TRUE(Near(hit.position.z, -1.0f));
}

TEST(IntersectScene, AnalyticHitCarriesMaterialByValue) {
  ObjectProperties obj = MakePrimitiveEntity(PrimitiveKind::Sphere);
  obj.material().base_color = {0.25f, 0.5f, 0.75f, 1.0f};
  obj.material().reflection = 0.5f;

  SceneSettings scene;
  scene.push_entity(std::move(obj));

  Ray ray{{0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(Near(hit.material.base_color.r, 0.25f));
  EXPECT_TRUE(Near(hit.material.base_color.g, 0.5f));
  EXPECT_TRUE(Near(hit.material.base_color.b, 0.75f));
  EXPECT_TRUE(Near(hit.material.reflection, 0.5f));
}

TEST(IntersectScene, AnalyticSphereBeatsFartherMesh) {
  ObjectProperties sphere = MakePrimitiveEntity(PrimitiveKind::Sphere);
  sphere.id(1u);

  Mesh m;
  m.vertices = {
      {{-1.f, -1.f, 2.f}, {}, {}},
      {{1.f, -1.f, 2.f}, {}, {}},
      {{0.f, 1.f, 2.f}, {}, {}},
  };
  m.facets = {0u, 1u, 2u};
  ObjectProperties tri;
  tri.id(2u);
  tri.mesh() = m;

  SceneSettings scene;
  scene.push_entity(std::move(sphere));
  scene.push_entity(std::move(tri));

  Ray ray{{0.0f, 0.0f, -5.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(Near(hit.distance, 4.0f));  // sphere front at z=-1 beats z=2
}

TEST(IntersectScene, AnalyticCylinderHit) {
  ObjectProperties obj = MakePrimitiveEntity(PrimitiveKind::Cylinder);
  SceneSettings scene;
  scene.push_entity(std::move(obj));

  Ray ray{{0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  Hit hit;
  ASSERT_TRUE(IntersectScene(scene, ray, hit));
  EXPECT_TRUE(Near(hit.distance, 2.0f));
  EXPECT_TRUE(Near(hit.normal.z, -1.0f));
}

TEST(RayTracer, AnalyticSphereRendersWithMaterialColor) {
  ObjectProperties obj = MakePrimitiveEntity(PrimitiveKind::Sphere);
  obj.material().base_color = {1.0f, 0.0f, 0.0f, 1.0f};

  SceneSettings scene;
  scene.set_floor_enabled(false);
  scene.col_bg({0.0f, 0.0f, 0.0f, 1.0f});
  scene.ambient_col({1.0f, 1.0f, 1.0f, 1.0f});
  scene.ambient_intens(1.0f);
  scene.light_intens(0.0f);
  scene.push_entity(std::move(obj));

  RayTracer rt(scene);
  Ray ray{{0.0f, 0.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  const ColorRGBA color = rt.TraceRay(ray, 1);
  EXPECT_GT(color.r, 0.9f);
  EXPECT_LT(color.g, 0.1f);
  EXPECT_LT(color.b, 0.1f);
}

TEST(RayTracer, AnalyticSphereMissReturnsBackground) {
  ObjectProperties obj = MakePrimitiveEntity(PrimitiveKind::Sphere);
  SceneSettings scene;
  scene.set_floor_enabled(false);
  scene.col_bg({0.1f, 0.2f, 0.3f, 1.0f});
  scene.push_entity(std::move(obj));

  RayTracer rt(scene);
  Ray ray{{5.0f, 5.0f, -3.0f}, {0.0f, 0.0f, 1.0f}};
  EXPECT_EQ(rt.TraceRay(ray, 1), scene.col_bg());
}

}  // namespace
}  // namespace ec::model
