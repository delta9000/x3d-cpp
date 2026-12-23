// Lines, points and splats: what a pick hits is what an exhaustive test finds,
// and lines and points are as wide as a pointer sees them.
#include "PickMesh.hpp"
#include "PickSystem.hpp"
#include "RuntimeSession.hpp"
#include "Splats.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"
#include <any>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <string>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::runtime;

namespace {

std::unique_ptr<sdk::RuntimeSession> loadThin(const std::string &body) {
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene><Viewpoint DEF='V' position='0 0 10'/>" + body + "</Scene></X3D>"));
  session->tick(0);
  return session;
}

// At depth 10 with the default field of view and 600 pixels.
const float kPixel = 20 * std::tan(0.785398f / 2) / 600;

Ray towards(float x, float y) {
  const SFVec3f from{0, 0, 10};
  return {from, vec3::normalize(vec3::sub({x, y, 0}, from))};
}

const std::string kDiagonal = "<Shape DEF='L'><LineSet vertexCount='2'><Coordinate point='-2 -2 0 2 2 0'/></LineSet></Shape>";

} // namespace

TEST_CASE("a line is hit within three pixels and not across its bounding box") {
  auto session = loadThin(kDiagonal + "<Transform translation='0 0 -5'><Shape DEF='Wall'><Box size='20 20 1'/></Shape></Transform>");
  const auto &ctx = session->context();
  const auto wall = session->scene().resolve("Wall").get(), line = session->scene().resolve("L").get();
  CHECK(ctx.pick(towards(1, -1)).node == wall); // in the line's box
  for (const float pixels : {0.0f, 2.8f, -2.8f}) {
    const float off = pixels * kPixel / std::sqrt(2.0f);
    const auto hit = ctx.pick(towards(1 + off, 1 - off));
    REQUIRE(hit.node == line);
    // The place is on the line.
    CHECK(hit.point.x == doctest::Approx(hit.point.y));
    CHECK(hit.point.x == doctest::Approx(1).epsilon(1e-3));
    CHECK(hit.point.z == 0);
    CHECK(hit.distance == doctest::Approx(vec3::length(vec3::sub(hit.point, {0, 0, 10}))));
    CHECK(hit.normal.z > 0.9f);
    CHECK(hit.triangleIndex == UINT32_MAX);
  }
  const float past = 3.2f * kPixel / std::sqrt(2.0f);
  CHECK(ctx.pick(towards(1 + past, 1 - past)).node == wall);
  CHECK(ctx.pick(towards(2.1f, 2.1f)).node == wall); // past the end
}

TEST_CASE("an axis-aligned line and a single point have a box without volume and are hit") {
  auto session = loadThin("<Shape DEF='L'><Polyline2D lineSegments='-2 1 2 1'/></Shape>"
                          "<Shape DEF='P'><PointSet><Coordinate point='0 -1 0'/></PointSet></Shape>");
  const auto &ctx = session->context();
  const auto node = [&](const char *def) { return session->scene().resolve(def).get(); };
  CHECK(ctx.pick(towards(.5f, 1 + 2 * kPixel)).node == node("L"));
  CHECK(ctx.pick(towards(0, -1 - 2 * kPixel)).node == node("P"));
  CHECK_FALSE(ctx.pick(towards(0, 0)).hit);
  CHECK_FALSE(ctx.pick(towards(4 * kPixel, -1)).hit);
}

TEST_CASE("wide lines and points are hit as wide as they are drawn") {
  auto session = loadThin(
      "<Shape><Appearance DEF='A'><LineProperties DEF='LP' linewidthScaleFactor='20'/></Appearance>"
      "<Polyline2D lineSegments='-2 1 2 1'/></Shape>"
      "<Shape><Appearance><PointProperties DEF='PP' pointSizeScaleFactor='40' pointSizeMaxValue='30'/></Appearance>"
      "<PointSet><Coordinate point='0 -1 0'/></PointSet></Shape>");
  auto &ctx = session->context();
  const auto lineAt = [&](float pixels) { return ctx.pick(towards(0, 1 + pixels * kPixel)).hit; };
  const auto pointAt = [&](float pixels) { return ctx.pick(towards(pixels * kPixel, -1)).hit; };
  const auto write = [&](const char *def, const char *field, std::any value) {
    CAPTURE(field);
    REQUIRE(ctx.writeField(session->scene().resolve(def).get(), field, value) == FieldWriteResult::Ok);
  };
  CHECK(lineAt(9.5f));
  CHECK_FALSE(lineAt(10.5f));
  CHECK(pointAt(14.5f));
  CHECK_FALSE(pointAt(15.5f));
  write("LP", "linewidthScaleFactor", 40.0f);
  CHECK(lineAt(19.5f));
  write("LP", "applied", false);
  CHECK_FALSE(lineAt(3.5f));
  CHECK(lineAt(2.5f));
  write("PP", "attenuation", SFVec3f{0, .2f, 0}); // 40 / (0.2 * 10) = 20 pixels across
  CHECK(pointAt(9.5f));
  CHECK_FALSE(pointAt(10.5f));
  write("PP", "pointSizeMinValue", 28.0f);
  CHECK(pointAt(13.5f));
  CHECK_FALSE(pointAt(14.5f));
  write("LP", "applied", true);
  write("LP", "linewidthScaleFactor", std::numeric_limits<float>::infinity());
  CHECK(lineAt(-90)); // as wide as any renderer draws
  write("A", "lineProperties", std::shared_ptr<nodes::X3DNode>{});
  CHECK_FALSE(lineAt(3.5f));
}

TEST_CASE("the size of a pixel follows the projection, the surface and the viewport of a layer") {
  SUBCASE("orthographic: the same at every depth") {
    auto session = sdk::RuntimeSession::create(sdk::parseDocument(
        "<X3D profile='Full' version='4.1'><Scene><OrthoViewpoint position='0 0 100' fieldOfView='-6 -6 6 6'/>"
        "<Shape><Polyline2D lineSegments='-2 0 2 0'/></Shape></Scene></X3D>"));
    session->tick(0);
    const auto at = [&](float pixels, float z) {
      return session->context().pick(Ray{{0, pixels * 12 / 600, z}, {0, 0, -1}}).hit;
    };
    for (const float z : {1.0f, 100.0f}) {
      CHECK(at(2.8f, z));
      CHECK_FALSE(at(3.2f, z));
    }
  }
  SUBCASE("a larger surface has smaller pixels") {
    auto session = loadThin(kDiagonal);
    layout::Surface surface;
    surface.width = 2400;
    surface.height = 1800;
    session->context().setSurface(surface);
    CHECK(session->context().pick(towards(1 + kPixel / 2, 1 - kPixel / 2)).hit);
    CHECK_FALSE(session->context().pick(towards(1 + kPixel, 1 - kPixel)).hit);
  }
  SUBCASE("a layer that covers a quarter of the height has larger ones") {
    auto session = loadThin("<LayerSet activeLayer='1' order='1'><Layer><Viewport DEF='P' containerField='viewport' "
                            "clipBoundary='0 1 0 .25'/><Viewpoint position='0 0 10'/>"
                            "<Shape><Polyline2D lineSegments='-2 0 2 0'/></Shape></Layer></LayerSet>");
    auto &ctx = session->context();
    CHECK(ctx.pick(towards(0, 11 * kPixel)).hit);
    CHECK_FALSE(ctx.pick(towards(0, 13 * kPixel)).hit);
    REQUIRE(ctx.writeField(session->scene().resolve("P").get(), "clipBoundary",
                           std::any(MFFloat{0, 1, 0, 1})) == FieldWriteResult::Ok);
    CHECK_FALSE(ctx.pick(towards(0, 4 * kPixel)).hit);
  }
}

// A rail that runs away from the viewer comes within reach only far off.
TEST_CASE("a line that recedes toward the pointer is hit where it comes within reach") {
  auto session = loadThin("<Shape><LineSet vertexCount='2'><Coordinate point='1 0 9 1 0 -1000'/></LineSet></Shape>");
  const auto hit = session->context().pick(Ray{{0, 0, 10}, {0, 0, -1}});
  REQUIRE(hit.hit);
  const double reach = 3 * 2 * std::tan(0.785398 / 2) / 600;
  CHECK(10 - hit.point.z == doctest::Approx(1 / reach).epsilon(1e-3));
}

TEST_CASE("boxes find the same line, point and splat as testing each") {
  std::mt19937 random(7);
  std::uniform_real_distribution<float> unit(-1, 1);
  const auto spread = [&](float size) { return size * unit(random); };
  const auto somewhere = [&](float size) { return SFVec3f{spread(size), spread(size), spread(size)}; };
  for (const auto topology : {extract::Topology::Lines, extract::Topology::Points}) {
    CAPTURE(static_cast<int>(topology));
    const bool lines = topology == extract::Topology::Lines;
    int hits = 0, misses = 0;
    for (int scene = 0; scene < 6; ++scene) {
      extract::MeshData mesh;
      mesh.topology = topology;
      for (std::uint32_t i = 0; i < 600; ++i) {
        const SFVec3f p = i % 97 ? somewhere(4) : somewhere(900); // some stray far out
        mesh.positions.push_back(p);
        mesh.indices.push_back(i);
        if (lines && i % 2) mesh.positions.back() = vec3::add(mesh.positions[i - 1], somewhere(1));
      }
      if (lines) mesh.positions[1] = mesh.positions[0]; // a segment without length
      const std::size_t corners = lines ? 2 : 1;
      const Mat4 world = Mat4::translation(somewhere(3)) * Mat4::scale({1, .1f + .5f * (1 + unit(random)), scene ? 2.0f : 0.0f});
      PickWidth width;
      width.pixels = 3;
      width.pointScale = 20;
      width.pointMin = 1;
      width.pointMax = 6;
      width.attenuation = {0, .5f, 0};
      const RayReach pixel{scene % 2 ? .01 : 0, scene % 3 ? .001 : 0};
      const PickMesh indexed(mesh);
      for (int k = 0; k < 200; ++k) {
        const SFVec3f from = somewhere(12);
        const Ray ray{from, vec3::scale(vec3::sub(k % 3 ? world.transformPoint(mesh.positions[random() % 600]) : somewhere(4), from),
                                        k % 2 ? 1.0f : .01f)};
        // One primitive a mesh, so that nothing is left out.
        std::optional<ThinHit> want;
        for (std::size_t i = 0; i + corners <= mesh.indices.size(); i += corners) {
          extract::MeshData one;
          one.topology = topology;
          for (std::size_t c = 0; c < corners; ++c) {
            one.positions.push_back(mesh.positions[i + c]);
            one.indices.push_back(static_cast<std::uint32_t>(c));
          }
          const auto hit = PickMesh(std::move(one)).closestThin(ray, world, pixel, width);
          if (hit && (!want || hit->distance < want->distance)) want = hit;
        }
        const auto got = indexed.closestThin(ray, world, pixel, width);
        INFO("scene " << scene << " ray " << k);
        REQUIRE(got.has_value() == want.has_value());
        ++(got ? hits : misses);
        if (got) CHECK(got->distance == want->distance);
      }
    }
    CHECK(hits > 100);
    CHECK(misses > 100);
  }

  int hits = 0;
  for (int scene = 0; scene < 4; ++scene) {
    extract::MeshData mesh;
    mesh.topology = extract::Topology::Points;
    extract::SplatData splats;
    for (int i = 0; i < 1500; ++i) {
      mesh.positions.push_back(i % 97 ? somewhere(4) : somewhere(900));
      SFVec4f q{unit(random), unit(random), unit(random), unit(random)};
      const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
      splats.rotations.push_back({q.x / length, q.y / length, q.z / length, q.w / length});
      const auto size = [&] { return .2f * std::exp(2 * spread(1)) * (scene == 3 ? .01f : 1); };
      splats.scales.push_back({size(), size(), i % 50 ? size() : 0});
      splats.opacities.push_back(i % 60 ? .5f : 0);
    }
    if (scene == 2) mesh.positions[3].x = std::numeric_limits<float>::quiet_NaN();
    mesh.splats = splats;
    const PickMesh indexed(mesh);
    for (int k = 0; k < 200; ++k) {
      const SFVec3f from = somewhere(12);
      const Ray ray{from, vec3::sub(mesh.positions[4 + random() % 1000], from)};
      std::optional<std::pair<float, SFVec3f>> want;
      for (std::size_t i = 0; i < splats.count(); ++i)
        if (const auto hit = extract::raySplat(splats, i, mesh.positions[i], ray.origin, ray.direction);
            hit && (!want || hit->first < want->first))
          want = hit;
      const auto got = indexed.closestSplat(ray);
      INFO("scene " << scene << " ray " << k);
      REQUIRE(got.has_value() == want.has_value());
      if (!got) continue;
      ++hits;
      CHECK(got->t == want->first);
      CHECK(got->normal == want->second);
    }
  }
  CHECK(hits > 600);
}

// A single precision quadratic lost the splat: it is 10,000 sigmas away.
TEST_CASE("a ray hits a small splat from far away, and only that splat") {
  extract::SplatData splats;
  splats.scales = {{.001f, .001f, .001f}};
  splats.rotations = {{0, 0, 0, 1}};
  splats.opacities = {1};
  const auto at = [&](float x) {
    return extract::raySplat(splats, 0, {0, 0, 0}, {x, 0, 10}, {0, 0, -1});
  };
  for (const float x : {0.0f, .0005f, -.00099f}) {
    const auto hit = at(x);
    REQUIRE(hit);
    CHECK(10 - hit->first == doctest::Approx(std::sqrt(1e-6 - x * x)).epsilon(.01));
  }
  for (const float x : {.00101f, .0015f, -.003f, .1f}) CHECK_FALSE(at(x));
}
