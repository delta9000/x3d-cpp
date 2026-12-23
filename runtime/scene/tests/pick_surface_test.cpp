// A ray meets the surface of a geometry node and not its bounding box, through
// boxes over the triangles that change no answer.
#include "AvatarSweep.hpp"
#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "PickMesh.hpp"
#include "RuntimeSession.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"
#include <any>
#include <cmath>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::runtime;

namespace {

std::unique_ptr<sdk::RuntimeSession> load(const std::string &body) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"));
  session->tick(0);
  return session;
}

Ray down(float x, float z) { return {{x, 50, z}, {0, -1, 0}}; }

// Triangles in a grid, or anywhere.
extract::MeshData mesh(std::mt19937 &random, int triangles, bool scattered) {
  std::uniform_real_distribution<float> unit(0, 1);
  extract::MeshData m;
  for (int i = 0; i < triangles; ++i) {
    const float x = scattered ? 20 * unit(random) : float(i % 20), z = scattered ? 20 * unit(random) : float(i / 20);
    for (const auto &[dx, dz] : {std::pair{0, 0}, {1, 0}, {0, 1}}) {
      m.indices.push_back(static_cast<std::uint32_t>(m.positions.size()));
      m.positions.push_back({x + dx, scattered ? 10 * unit(random) : std::sin(x + dx) + z + dz, z + dz});
      m.texcoords.push_back({unit(random), unit(random)});
    }
  }
  return m;
}

} // namespace

TEST_CASE("a pick hits the surface of every geometry that has one") {
  // Each surface rises from y = 0 at x = 0 to y = 10 at x = 10, so its box has
  // its top at 10 everywhere.
  const std::vector<std::pair<const char *, const char *>> slopes{
      {"ElevationGrid", "<ElevationGrid xDimension='2' zDimension='2' xSpacing='10' zSpacing='10' height='0 10 0 10'/>"},
      {"IndexedFaceSet", "<IndexedFaceSet coordIndex='0 1 2 3 -1'><Coordinate point='0 0 0 0 0 10 10 10 10 10 10 0'/></IndexedFaceSet>"},
      {"IndexedQuadSet", "<IndexedQuadSet index='0 1 2 3'><Coordinate point='0 0 0 0 0 10 10 10 10 10 10 0'/></IndexedQuadSet>"},
      {"QuadSet", "<QuadSet><Coordinate point='0 0 0 0 0 10 10 10 10 10 10 0'/></QuadSet>"},
      {"Extrusion", "<Extrusion beginCap='false' endCap='false' solid='false' crossSection='0 0 10 -10' "
                    "spine='0 0 0 0 0 10'/>"},
      {"NurbsPatchSurface", "<NurbsPatchSurface uDimension='2' vDimension='2' uOrder='2' vOrder='2'>"
                            "<Coordinate containerField='controlPoint' point='0 0 0 10 10 0 0 0 10 10 10 10'/></NurbsPatchSurface>"},
  };
  for (const auto &slope : slopes) {
    const char *const name = slope.first;
    const char *const xml = slope.second;
    CAPTURE(name);
    auto session = load("<Shape DEF='S'>" + std::string(xml) + "</Shape>");
    for (const float x : {1.0f, 4.0f, 9.0f}) {
      CAPTURE(x);
      const auto hit = session->context().pick(down(x, 2));
      REQUIRE(hit.hit);
      CHECK(hit.point.y == doctest::Approx(x).epsilon(1e-3));
      CHECK(std::fabs(hit.normal.x) == doctest::Approx(std::sqrt(0.5)).epsilon(1e-3));
      CHECK(hit.triangleIndex != UINT32_MAX);
      const auto ground = session->context().collide(down(x, 2), 100);
      REQUIRE(ground.hit);
      CHECK(ground.point.y == doctest::Approx(x).epsilon(1e-3));
    }
    // Above the slope and inside the box.
    CHECK_FALSE(session->context().pick(Ray{{1, 9, -5}, {0, 0, 1}}).hit);
  }
}

TEST_CASE("a pick on an ElevationGrid reports its texture coordinate") {
  auto session = load("<Shape><ElevationGrid xDimension='2' zDimension='2' xSpacing='10' zSpacing='10' "
                      "height='0 10 0 10'/></Shape>");
  const auto hit = session->context().pick(down(2.5f, 7.5f));
  REQUIRE(hit.hit);
  CHECK(hit.texCoord.x == doctest::Approx(0.25f));
  CHECK(hit.texCoord.y == doctest::Approx(0.75f));
}

TEST_CASE("a pick on a GeoElevationGrid meets the terrain and not its box") {
  auto session = load("<Shape><GeoElevationGrid DEF='G' xDimension='3' zDimension='3' xSpacing='0.001' zSpacing='0.001' "
                      "height='0 50 0 50 0 50 0 50 0'><GeoOrigin containerField='geoOrigin' geoCoords='0 0 0'/>"
                      "</GeoElevationGrid></Shape>");
  auto &ctx = session->context();
  const auto surface = extract::buildLocalMesh(session->scene().resolve("G").get(), ctx.geoProjection());
  REQUIRE(surface.indices.size() == 24);
  for (std::size_t i = 0; i < surface.indices.size(); i += 3) {
    const auto &a = surface.positions[surface.indices[i]], &b = surface.positions[surface.indices[i + 1]],
               &c = surface.positions[surface.indices[i + 2]];
    const SFVec3f middle{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3};
    // The equator at longitude 0: up is +x, in the frame of the GeoOrigin.
    const auto hit = ctx.pick(Ray{{middle.x + 500, middle.y, middle.z}, {-1, 0, 0}});
    REQUIRE(hit.hit);
    CHECK(hit.point.x == doctest::Approx(middle.x).epsilon(1e-3));
  }
}

TEST_CASE("a pick passes through the holes in a surface") {
  auto session = load("<Shape><Disk2D innerRadius='1' outerRadius='2'/></Shape>"
                      "<Transform translation='10 0 0'><Shape><Extrusion solid='false' beginCap='false' endCap='false' "
                      "crossSection='1 1 1 -1 -1 -1 -1 1 1 1' spine='0 0 -1 0 0 1'/></Shape></Transform>");
  const auto &ctx = session->context();
  CHECK_FALSE(ctx.pick(Ray{{0, 0, 5}, {0, 0, -1}}).hit);
  CHECK(ctx.pick(Ray{{1.5f, 0, 5}, {0, 0, -1}}).hit);
  CHECK_FALSE(ctx.pick(Ray{{10, 0, 5}, {0, 0, -1}}).hit);
  CHECK(ctx.pick(Ray{{10, 5, 0}, {0, -1, 0}}).hit);
}

TEST_CASE("a pick on Text meets the glyphs the host lays out") {
  extract::MeshBuildOptions options;
  const auto advance = std::make_shared<float>(2.0f); // twice as wide as the stub's
  options.fontMetrics = [advance](const extract::FontKey &key) {
    auto glyph = extract::makeMonospaceStub()(key);
    glyph.metrics.advanceEm = *advance;
    return glyph;
  };
  sdk::SessionOptions sessionOptions;
  sessionOptions.meshOptions = options;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape><Text string='\"iiii\" \"i\"'/></Shape>"
                         "</Scene></X3D>"),
      sessionOptions);
  session->tick(0);
  const auto hits = [&](float x, float y) {
    return session->context().pick(Ray{{x, y, 5}, {0, 0, -1}}).hit;
  };
  CHECK(hits(7.5f, 0.2f));        // the fourth glyph of the first line
  CHECK(hits(1.0f, -0.8f));       // the only glyph of the second
  CHECK_FALSE(hits(5.0f, -0.8f)); // beside it, in the box of both lines
  CHECK_FALSE(hits(-1.0f, 0.2f));
  CHECK(session->context().collide(Ray{{7.5f, 0.2f, 5}, {0, 0, -1}}, 10).hit);

  *advance = 0.5f; // the host's font changed
  session->extractor().invalidateText();
  session->tick(1);
  CHECK(hits(1.75f, 0.2f));
  CHECK_FALSE(hits(7.5f, 0.2f));
}

// The first pick after a change scans such a face set and the next ones search
// boxes over it. Neither tessellates, and both agree with the tessellated mesh.
TEST_CASE("an IndexedFaceSet of triangles picks as its mesh does") {
  std::mt19937 random(5);
  std::uniform_real_distribution<float> unit(0, 1);
  auto session = load("<Shape><IndexedFaceSet DEF='F' ccw='false' creaseAngle='1'><Coordinate DEF='C'/></IndexedFaceSet></Shape>");
  auto &ctx = session->context();
  const auto node = [&](const char *def) { return session->scene().resolve(def).get(); };
  double now = 0;
  int hits = 0;
  for (const int triangles : {1, 64, 65, 700}) { // 65 have fewer corners than there are points
    std::vector<int> corners;
    for (int i = 0; i < triangles; ++i) {
      for (int k = 0; k < 3; ++k) corners.push_back(static_cast<int>(random() % 300)); // some repeat a corner
      corners.push_back(-1);
    }
    REQUIRE(ctx.writeField(node("F"), "coordIndex", std::any(corners)) == FieldWriteResult::Ok);
    for (int edit = 0; edit < 4; ++edit) {
      std::vector<SFVec3f> points;
      for (int i = 0; i < 300; ++i) points.push_back({20 * unit(random), 10 * unit(random), 15 * unit(random)});
      if (edit == 3) points[static_cast<std::size_t>(corners[0])].y = NAN; // left to the tessellator
      REQUIRE(ctx.writeField(node("C"), "point", std::any(points)) == FieldWriteResult::Ok);
      session->tick(now += 1);
      const auto mesh = extract::buildLocalMesh(node("F"), ctx.geoProjection());
      const auto built = extract::buildLocalMeshCallCount();
      for (int k = 0; k < 40; ++k) {
        CAPTURE(triangles);
        CAPTURE(edit);
        CAPTURE(k);
        const Ray ray = down(20 * unit(random), 15 * unit(random));
        const auto want = closestTriangle(mesh, ray);
        const auto got = ctx.pick(ray);
        REQUIRE(got.hit == want.has_value());
        if (!want) continue;
        ++hits;
        CHECK(got.triangleIndex == want->triangleIndex);
        CHECK(got.barycentric == want->barycentric);
        if (edit != 3) CHECK(got.texCoord == want->texCoord); // else projected over NaN
        CHECK(vec3::dot(got.normal, want->normal) == doctest::Approx(1)); // normalized once more
      }
      if (edit != 3) CHECK(extract::buildLocalMeshCallCount() == built);
    }
  }
  CHECK(hits > 200);
}

TEST_CASE("a write drops the pick meshes that read the node, and no other") {
  auto session = load("<Shape DEF='S'><ElevationGrid DEF='G' xDimension='2' zDimension='2' xSpacing='10' "
                      "zSpacing='10' height='0 10 0 10'/></Shape>"
                      "<Transform translation='20 0 0'><Shape><IndexedQuadSet index='0 1 2 3'>"
                      "<Coordinate DEF='C' point='0 0 0 0 0 10 10 0 10 10 0 0'/></IndexedQuadSet></Shape></Transform>");
  auto &ctx = session->context();
  double now = 0;
  const auto write = [&](const char *def, const char *field, std::any value) {
    REQUIRE(ctx.writeField(session->scene().resolve(def).get(), field, std::move(value)) == FieldWriteResult::Ok);
    session->tick(now += 1);
  };
  const auto heights = [&](float grid, float quad) {
    CHECK(ctx.pick(down(4, 2)).point.y == doctest::Approx(grid));
    CHECK(ctx.pick(down(24, 2)).point.y == doctest::Approx(quad));
  };
  heights(4, 0);
  const auto quad = [](float y) { return std::any(std::vector<SFVec3f>{{0, y, 0}, {0, y, 10}, {10, y, 10}, {10, y, 0}}); };
  auto built = extract::buildLocalMeshCallCount();
  write("C", "point", quad(3));
  heights(4, 3);
  CHECK(extract::buildLocalMeshCallCount() - built == 1); // the quads only
  built = extract::buildLocalMeshCallCount();
  write("G", "set_height", std::any(std::vector<float>{0, 20, 0, 20}));
  heights(8, 3);
  CHECK(extract::buildLocalMeshCallCount() - built == 1);
}

TEST_CASE("PROTO instances share a pick mesh until one is written") {
  std::string body = "<ProtoDeclare name='P'><ProtoBody><Shape><IndexedFaceSet solid='false' coordIndex='0 1 2 3 -1'>"
                     "<Coordinate point='0 0 0 0 0 1 1 0 1 1 0 0'/></IndexedFaceSet></Shape></ProtoBody></ProtoDeclare>";
  for (int i = 0; i < 3; ++i)
    body += "<Transform DEF='T" + std::to_string(i) + "' translation='" + std::to_string(10 * i) +
            " 0 0'><ProtoInstance name='P'/></Transform>";
  auto session = load(body);
  auto &ctx = session->context();
  const auto y = [&](int i) {
    const auto hit = ctx.pick(down(10.0f * i + 0.5f, 0.5f));
    REQUIRE(hit.hit);
    return hit.point.y;
  };

  auto before = extract::buildLocalMeshCallCount();
  for (int i = 0; i < 3; ++i) CHECK(y(i) == doctest::Approx(0));
  CHECK(extract::buildLocalMeshCallCount() == before + 1);

  // The write reaches the first instance, whose mesh the others took.
  const auto transform = std::dynamic_pointer_cast<nodes::Transform>(session->scene().resolve("T0"));
  const auto shape = std::dynamic_pointer_cast<nodes::Shape>(transform->getChildren().at(0));
  REQUIRE(shape);
  const auto coord = std::dynamic_pointer_cast<nodes::IndexedFaceSet>(shape->getGeometry())->getCoord();
  const auto raise = [&](float height) {
    REQUIRE(ctx.writeField(coord.get(), "point",
                           std::any(MFVec3f{{0, height, 0}, {0, height, 1}, {1, height, 1}, {1, height, 0}})) ==
            FieldWriteResult::Ok);
    session->tick(1);
  };
  raise(3);
  before = extract::buildLocalMeshCallCount();
  CHECK(y(0) == doctest::Approx(3));
  CHECK(y(1) == doctest::Approx(0));
  CHECK(y(2) == doctest::Approx(0));
  CHECK(extract::buildLocalMeshCallCount() == before + 1);
  raise(0); // equal to the others again
  CHECK(y(0) == doctest::Approx(0));
  CHECK(extract::buildLocalMeshCallCount() == before + 1);
}

TEST_CASE("boxes over a mesh's triangles change no ray's hit and no sweep's") {
  std::mt19937 random(7);
  std::uniform_real_distribution<float> unit(-1, 1);
  int found = 0;
  for (const int triangles : {1, 7, 8, 9, 33, 400})
    for (const bool scattered : {false, true}) {
      CAPTURE(triangles);
      CAPTURE(scattered);
      const auto all = mesh(random, triangles, scattered);
      const PickMesh boxed(all);
      const auto world = Mat4::translation({3, -2, 1}) * Mat4::rotation({0.6f, 0.8f, 0, 1.0f}) * Mat4::scale({2, 0.5f, -1});
      for (int i = 0; i < 300; ++i) {
        // Aim at a point of the mesh, often a corner that triangles share.
        const auto &target = all.positions[random() % all.positions.size()];
        const SFVec3f from{target.x + 30 * unit(random), target.y + 30, target.z + 30 * unit(random)};
        const float reach = i % 3 ? 1.0f : 0.1f;
        const Ray ray = i % 5 ? Ray{from, {reach * (target.x - from.x), reach * (target.y - from.y), reach * (target.z - from.z)}}
                              : Ray{{target.x, 40, target.z}, {0, -1, 0}};
        const auto expected = closestTriangle(all, ray), hit = boxed.closest(ray);
        REQUIRE(hit.has_value() == expected.has_value());
        if (hit) {
          ++found;
          CHECK(hit->t == expected->t);
          CHECK(hit->triangleIndex == expected->triangleIndex);
          CHECK(hit->texCoord == expected->texCoord);
          CHECK(hit->normal == expected->normal);
        }
        const float length = std::sqrt(0.25f + 1.0f);
        const AvatarSweep sweep{Ray{world.transformPoint({target.x + unit(random), target.y + unit(random), target.z}),
                                    {0.5f / length, -1.0f / length, 0}},
                                i % 4 ? 2.0f : 0.0f, 0.4f, std::nullopt, i % 7 == 0};
        const auto near = sweepAvatar(sweep, all, world), swept = sweepAvatar(sweep, boxed, world);
        REQUIRE(near.has_value() == swept.has_value());
        if (near) {
          ++found;
          CHECK(near->distance == swept->distance);
          CHECK(near->point == swept->point);
        }
      }
    }
  CHECK(found > 1000);
}

TEST_CASE("a pick between a removal and the next tick leaves the removed node out") {
  // A Shape held by a field other than children.
  auto session = load("<CADFace DEF='F'><Shape containerField='shape'><Box/></Shape></CADFace>");
  auto &ctx = session->context();
  const Ray ray{{0, 0, 5}, {0, 0, -1}};
  REQUIRE(ctx.pick(ray).hit);
  REQUIRE(ctx.writeField(session->scene().resolve("F").get(), "shape", std::any(SFNode{})) == FieldWriteResult::Ok);
  CHECK_FALSE(ctx.pick(ray).hit);
}

TEST_CASE("a pick follows a GeoLocation whose GeoOrigin moves") {
  // 0.001 degrees along the equator, 111 m.
  auto session = load("<Transform><GeoLocation DEF='L' geoCoords='0 0.001 0'><GeoOrigin DEF='O' containerField='geoOrigin' "
                      "geoCoords='0 0 0'/><Shape DEF='S'><Box size='4 4 4'/></Shape></GeoLocation></Transform>");
  auto &ctx = session->context();
  const auto shape = session->scene().resolve("S");
  const auto toward = [&](const SFVec3f &at) { return Ray{{at.x + 50, at.y, at.z}, {-1, 0, 0}}; };
  const auto before = ctx.worldTransform(shape.get()).transformPoint({0, 0, 0});
  REQUIRE(ctx.pick(toward(before)).hit);
  REQUIRE(ctx.writeField(session->scene().resolve("O").get(), "geoCoords", std::any(SFVec3d{0, 0.002, 0})) == FieldWriteResult::Ok);
  session->tick(1);
  const auto now = ctx.worldOf(shape.get()).transformPoint({0, 0, 0}); // from the live fields
  REQUIRE(std::fabs(now.y - before.y) + std::fabs(now.z - before.z) > 50);
  CHECK(ctx.pick(toward(now)).hit);
  CHECK_FALSE(ctx.pick(toward(before)).hit);
  CHECK(ctx.worldTransform(shape.get()).transformPoint({0, 0, 0}) == now);
}

TEST_CASE("a pick reports no hit in a frame with a zero scale") {
  auto session = load("<Transform translation='0.5 0 0' scale='1 1 0'><Shape><Box/></Shape></Transform>"
                      "<Transform translation='0 0 -5'><Shape DEF='Behind'><Box/></Shape></Transform>");
  const auto hit = session->context().pick(Ray{{0, 0, 5}, {0, 0, -1}});
  REQUIRE(hit.hit);
  CHECK(hit.node == session->scene().resolve("Behind").get());
}

TEST_CASE("a pick finds the nearest object along a ray of any length") {
  auto session = load("<Transform translation='0 0 -5'><Shape><Sphere/></Shape></Transform><Shape DEF='Near'><Box/></Shape>");
  for (const float length : {1.0f, 1e15f, 1e20f, 1e30f}) {
    CAPTURE(length);
    CHECK(session->context().pick(Ray{{0, 0, 10}, {0, 0, -length}}).node == session->scene().resolve("Near").get());
  }
}

TEST_CASE("a pick follows a small geometry edit under a large scale") {
  auto session = load("<Transform scale='1000000 1000000 1000000'><Shape>"
                      "<Box DEF='B' size='0.000001 0.000001 0.000001'/></Shape></Transform>");
  auto &ctx = session->context();
  const Ray ray{{2, 0, 20}, {0, 0, -1}};
  REQUIRE_FALSE(ctx.pick(ray).hit);
  REQUIRE(ctx.writeField(session->scene().resolve("B").get(), "size", std::any(SFVec3f{8e-6f, 8e-6f, 8e-6f})) ==
          FieldWriteResult::Ok);
  session->tick(1);
  CHECK(ctx.pick(ray).hit); // 8 units wide now
}
