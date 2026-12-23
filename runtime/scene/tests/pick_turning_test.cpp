// Placements that a Billboard turns, and particle systems, are found through a
// box that holds them for every viewer. Compare with testing each of them.
#include "BoundsSystem.hpp"
#include "GeometryFields.hpp"
#include "PickMesh.hpp"
#include "PickSystem.hpp"
#include "RuntimeSession.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"
#include <any>
#include <cmath>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {

std::unique_ptr<sdk::RuntimeSession> load(const std::string &body) {
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"));
  session->tick(0);
  return session;
}

std::string triple(float x, float y, float z) {
  return std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z);
}

struct Placed {
  extract::PathKey path;
  const X3DNode *node;
};

void collect(const X3DNode *node, extract::PathKey &path, std::vector<Placed> &out) {
  path.push_back(node);
  const auto type = node->nodeTypeName();
  if (type == "Shape" || type == "ParticleSystem") out.push_back({path, node});
  else
    for (const auto &child : geombounds::getField<MFNode>(*node, "children", {}))
      collect(child.get(), path, out);
  path.pop_back();
}

struct Expected {
  const X3DNode *node = nullptr;
  float distance = 0;
};

// The nearest hit over every placement, each in its own live frame.
Expected testAll(const sdk::RuntimeSession &session, const std::vector<Placed> &placed, const Ray &ray) {
  const auto &ctx = session.context();
  PickSystem frames;
  Expected best;
  for (const auto &[path, node] : placed) {
    const Mat4 world = frames.liveWorld(path, ctx.cameraWorldPosition(), ctx.cameraWorldUp(), nullptr);
    const Mat4 inverse = world.inverse();
    const Ray local{inverse.transformPoint(ray.origin), inverse.transformDirection(ray.direction)};
    std::optional<NarrowHit> hit;
    if (node->nodeTypeName() == "ParticleSystem") {
      if (const auto mesh = ctx.particlePickMesh(node)) hit = closestTriangle(*mesh, local);
    } else {
      hit = PickSystem::intersectGeometryHit(geombounds::sfGeometry(*node).get(), ctx.geoProjection(), local);
    }
    if (!hit) continue;
    const float distance = vec3::length(vec3::sub(world.transformPoint(local.pointAt(hit->t)), ray.origin));
    if (!best.node || distance < best.distance) best = {node, distance};
  }
  return best;
}

} // namespace

TEST_CASE("turned and simulated placements pick as if each were tested") {
  int hits = 0, misses = 0, particleHits = 0;
  for (unsigned seed = 0; seed < 8; ++seed) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> unit(0, 1);
    const auto spread = [&](float size) { return size * (2 * unit(random) - 1); };
    const auto pick = [&](auto... options) {
      const std::vector<std::string> all{options...};
      return all[random() % all.size()];
    };
    // Off-centre content under one or two Billboards, with scales between.
    std::string body = "<Viewpoint DEF='V' position='0 0 30'/>";
    for (int i = 0; i < 30; ++i) {
      const auto n = std::to_string(i);
      const std::string shape = "<Shape DEF='S" + n + "'>" +
          pick("<Box DEF='G" + n + "' size='1 3 .2'/>", "<Sphere radius='.7'/>",
               "<IndexedTriangleSet index='0 1 2'><Coordinate point='-1 -1 0 2 0 0 0 3 1'/></IndexedTriangleSet>") +
          "</Shape>";
      const std::string system = "<ParticleSystem geometryType='" + pick("QUAD", "TRIANGLE", "GEOMETRY") +
          "' particleSize='1 1' maxParticles='6' particleLifetime='3' lifetimeVariation='.5'>"
          "<ExplosionEmitter speed='1'/><Box containerField='geometry' size='.5 1 .5'/></ParticleSystem>";
      const std::string content = "<Transform DEF='I" + n + "' translation='" +
          triple(spread(2), spread(2), spread(2)) + "' rotation='1 2 3 " + std::to_string(spread(3)) +
          "' scale='" + triple(1, .5f + unit(random), 2 * unit(random) + .1f) + "'>" +
          (i % 3 == 0 ? system : shape) + "</Transform>";
      const auto turned = [&](const std::string &inner) {
        return "<Billboard axisOfRotation='" + pick("0 1 0", "0 0 0", "1 1 0") + "'>" + inner + "</Billboard>";
      };
      std::string placed = i % 5 == 0 ? content : turned(content);
      if (i % 4 == 0)
        placed = turned("<Transform translation='" + triple(spread(3), spread(3), 0) + "' scale='2 1 1'>" +
                        placed + "</Transform>");
      body += "<Transform DEF='T" + n + "' translation='" + triple(spread(12), spread(12), spread(12)) +
              "' scale='" + triple(.5f + unit(random), 1, .5f + unit(random)) + "'>" + placed + "</Transform>";
      if (i % 7 == 1)
        body += "<Transform translation='" + triple(spread(12), spread(12), spread(12)) +
                "'><Billboard><Shape USE='S" + n + "'/></Billboard></Transform>";
    }
    auto session = load(body);
    std::vector<Placed> placed;
    extract::PathKey path;
    for (const auto &root : session->scene().rootNodes) collect(root.get(), path, placed);
    const auto write = [&](const std::string &def, const char *field, SFVec3f value) {
      const auto node = session->scene().resolve(def);
      if (node) REQUIRE(session->context().writeField(node.get(), field, std::any(value)) == FieldWriteResult::Ok);
    };
    double now = 0;
    for (int step = 0; step < 25; ++step) {
      const auto n = std::to_string(random() % 30);
      switch (random() % 5) {
      case 0: write("T" + n, "translation", {spread(12), spread(12), spread(12)}); break;
      case 1: write("I" + n, "translation", {spread(4), spread(4), spread(4)}); break;
      case 2: write("V", "position", {spread(20), spread(20), 20 + spread(5)}); break;
      case 3: write("I" + n, "scale", {.2f + unit(random), 2 * unit(random) + .1f, 1}); break;
      default:
        write("G" + n, "size", {5 * unit(random), 1, 1}); // where it is a Box
      }
      session->tick(now += .1);
      for (int k = 0; k < 20; ++k) {
        const SFVec3f from{spread(20), spread(20), 25};
        const SFVec3f to{spread(12), spread(12), spread(12)};
        const Ray ray{from, vec3::normalize(vec3::sub(to, from))};
        const auto want = testAll(*session, placed, ray);
        const auto got = session->context().pick(ray);
        INFO("seed " << seed << " step " << step << " ray " << k);
        REQUIRE(got.hit == (want.node != nullptr));
        if (!want.node) { ++misses; continue; }
        ++hits;
        particleHits += want.node->nodeTypeName() == "ParticleSystem";
        CHECK(got.distance == doctest::Approx(want.distance).epsilon(1e-4));
        if (std::fabs(got.distance - want.distance) < 1e-6f) CHECK(got.node == want.node);
      }
    }
  }
  CHECK(hits > 500);
  CHECK(misses > 500);
  CHECK(particleHits > 50);
}

TEST_CASE("a pick resolves only the Billboards and particle systems near the ray") {
  std::string body = "<Viewpoint DEF='V' position='50 50 200'/>";
  for (int i = 0; i < 2000; ++i)
    body += "<Transform translation='" + triple(float(i % 50) * 4, float(i / 50) * 4, 0) + "'>" +
            (i % 2 ? "<Billboard><Shape><Box/></Shape></Billboard>"
                   : "<ParticleSystem geometryType='QUAD' particleSize='1 1' maxParticles='4'>"
                     "<ExplosionEmitter speed='0'/></ParticleSystem>") +
            "</Transform>";
  auto session = load(body);
  auto &ctx = session->context();
  session->tick(.1);
  TransformSystem transforms;
  transforms.buildIndex(session->scene());
  BoundsSystem bounds;
  bounds.buildBounds(session->scene(), transforms);
  bounds.setParticleSource([&](const X3DNode *system) {
    Aabb box;
    if (const auto mesh = ctx.particlePickMesh(system))
      for (const auto &p : mesh->positions) box.expand(p);
    return box;
  });
  PickSystem picks;
  picks.build(session->scene());
  int meshes = 0;
  picks.setParticleSource([&](const X3DNode *system) {
    ++meshes;
    return ctx.particlePickMesh(system);
  });
  const Ray billboard{{4, 0, 50}, {0, 0, -1}}, particles{{8, 0, 50}, {0, 0, -1}};
  const auto pick = [&](const Ray &ray, SFVec3f viewer) {
    return picks.pickClosest(ray, bounds, viewer, {0, 1, 0}, kMaxGraphWalkVisits, &transforms);
  };
  for (const Ray &ray : {billboard, particles}) {
    CHECK(pick(ray, {50, 50, 200}).hit);
    CHECK(picks.lastLiveFrames() == 1);
  }
  CHECK(meshes == 2); // the box test and the triangles of one system
  // A new viewer moves no box, and a simulation step moves only boxes.
  CHECK(pick(billboard, {-90, 0, 90}).hit);
  picks.invalidateMeshes(session->scene().rootNodes[1].get());
  CHECK(pick(billboard, {-90, 0, 90}).hit);
  CHECK(picks.lastLiveFrames() == 1);
  CHECK(meshes == 2);
}

// A written template replaces the drawn one at once, and the box with it.
TEST_CASE("a particle's edited template picks before the next tick") {
  auto session = load("<ParticleSystem geometryType='GEOMETRY' maxParticles='1'><ExplosionEmitter speed='0'/>"
                      "<Box DEF='A' containerField='geometry'/></ParticleSystem>");
  auto &ctx = session->context();
  session->tick(.1);
  const Ray beside{{3, 0, 10}, {0, 0, -1}};
  CHECK_FALSE(ctx.pick(beside).hit);
  const auto system = session->scene().rootNodes[0];
  const auto wide = sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape><Box size='8 1 1'/></Shape></Scene></X3D>");
  REQUIRE(ctx.writeField(system.get(), "geometry",
                         std::any(geombounds::sfGeometry(*wide.scene.rootNodes[0]))) == FieldWriteResult::Ok);
  CHECK(ctx.pick(beside).hit);
  const auto narrow = sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape><Box size='1 1 1'/></Shape></Scene></X3D>");
  REQUIRE(ctx.writeField(system.get(), "geometry",
                         std::any(geombounds::sfGeometry(*narrow.scene.rootNodes[0]))) == FieldWriteResult::Ok);
  CHECK_FALSE(ctx.pick(beside).hit);
  CHECK(ctx.pick(Ray{{0, 0, 10}, {0, 0, -1}}).hit);
  session->tick(.2);
  CHECK_FALSE(ctx.pick(beside).hit);
  CHECK(ctx.pick(Ray{{0, 0, 10}, {0, 0, -1}}).hit);
}

// §25: geographic frames read a GeoOrigin that no transform log mentions.
TEST_CASE("a GeoOrigin write moves what a Billboard turns and what stands still") {
  for (const bool turned : {false, true}) {
    CAPTURE(turned);
    const std::string shape = "<Shape><Box/></Shape>";
    auto session = load("<GeoTransform geoSystem='\"GC\"' geoCenter='0 0 0'>"
                        "<GeoOrigin DEF='O' containerField='geoOrigin' geoSystem='\"GC\"' geoCoords='0 0 0'/>"
                        "</GeoTransform><GeoLocation geoSystem='\"GC\"' geoCoords='6378137 0 0'>"
                        "<GeoOrigin USE='O' containerField='geoOrigin'/><Transform DEF='T'>" +
                        (turned ? "<Billboard>" + shape + "</Billboard>" : shape) + "</Transform></GeoLocation>");
    auto &ctx = session->context();
    const auto hitAt = [&](float x) { return ctx.pick(Ray{{x, 0, 10}, {0, 0, -1}}).hit; };
    CHECK(hitAt(6378137));
    REQUIRE(ctx.writeField(session->scene().resolve("O").get(), "geoCoords", std::any(SFVec3d{6378137, 0, 0})) ==
            FieldWriteResult::Ok);
    session->tick(1);
    CHECK(hitAt(0));
    CHECK_FALSE(hitAt(6378137));
    // A later refit keeps the new origin.
    REQUIRE(ctx.writeField(session->scene().resolve("T").get(), "translation", std::any(SFVec3f{.25f, 0, 0})) ==
            FieldWriteResult::Ok);
    session->tick(2);
    CHECK(hitAt(0));
    CHECK_FALSE(hitAt(6378137));
  }
}

// Sensors pick during a tick, before the tick's writes are propagated.
TEST_CASE("a pick follows a transform write above a Billboard or particles at once") {
  for (const std::string content :
       {"<Billboard><Shape><Box/></Shape></Billboard>",
        "<ParticleSystem geometryType='QUAD' particleSize='2 2' maxParticles='1'><ExplosionEmitter speed='0'/></ParticleSystem>"}) {
    CAPTURE(content);
    auto session = load("<Transform DEF='T'><Group><TouchSensor DEF='S'/>" + content + "</Group></Transform>");
    auto &ctx = session->context();
    session->tick(.1);
    const auto move = [&](float x) {
      REQUIRE(ctx.writeField(session->scene().resolve("T").get(), "translation", std::any(SFVec3f{x, 0, 0})) ==
              FieldWriteResult::Ok);
    };
    const auto hitAt = [&](float x) { return ctx.pick(Ray{{x + .1f, .1f, 10}, {0, 0, -1}}).hit; };
    CHECK(hitAt(0));
    move(20);
    CHECK(hitAt(20));
    CHECK_FALSE(hitAt(0));
    move(0); // undone before any propagation
    CHECK(hitAt(0));
    CHECK_FALSE(hitAt(20));
    move(40);
    session->tick(.2);
    CHECK(hitAt(40));
    CHECK_FALSE(hitAt(0));
  }
}

TEST_CASE("Billboards nest to any depth a pick accepts") {
  for (const int depth : {1, 100, 170, 400}) {
    for (const std::string between : {"", "<Transform rotation='1 2 3 1'>"}) {
      CAPTURE(depth);
      std::string open, close;
      for (int i = 0; i < depth; ++i) {
        open += "<Billboard axisOfRotation='0 1 0'>" + between;
        close = (between.empty() ? "" : "</Transform>") + std::string("</Billboard>") + close;
      }
      auto session = load(open + "<Transform translation='3 0 0'><Shape><Sphere/></Shape></Transform>" + close);
      std::vector<Placed> placed;
      extract::PathKey path;
      collect(session->scene().rootNodes[0].get(), path, placed);
      const auto &ctx = session->context();
      const Mat4 world = PickSystem().liveWorld(placed.at(0).path, ctx.cameraWorldPosition(), ctx.cameraWorldUp(), nullptr);
      const SFVec3f at = world.transformPoint({0, 0, 0});
      CHECK(ctx.pick(Ray{{at.x, at.y, 20}, {0, 0, -1}}).hit);
    }
  }
}
