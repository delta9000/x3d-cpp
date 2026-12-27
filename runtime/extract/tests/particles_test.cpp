// §40 ParticleSystems: emission, emitters, physics models, ramps, the
// renderer-facing frame and mesh, extraction and picking.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "Particles.hpp"
#include "ParticleSystemSim.hpp"
#include "TriangleSegmentIndex.hpp"
#include "Vec3.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/LinePickSensor.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::core::SFVec3f;

namespace {

std::unique_ptr<RuntimeSession> session(const std::string &body, const std::string &version = "4.0") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='" + version + "'><Scene>" + body + "</Scene></X3D>"));
  s->fullSnapshot();
  return s;
}

RenderItemId particleItem(RuntimeSession &s) {
  for (RenderItemId id = 0; id < s.extractor().itemCount(); ++id)
    if (s.extractor().item(id).particles) return id;
  FAIL("no particle item");
  return 0;
}

const ParticleFrame &frameOf(RuntimeSession &s) {
  const ParticleFrame *f = s.extractor().particleFrame(particleItem(s));
  REQUIRE(f != nullptr);
  return *f;
}

void run(RuntimeSession &s, double from, double to, double step = 1.0 / 60.0) {
  for (double t = from; t <= to + 1e-9; t += step) s.tick(t);
  s.delta();
}

x3d::nodes::ParticleSystem &systemOf(RuntimeSession &s) {
  auto *n = dynamic_cast<x3d::nodes::ParticleSystem *>(
      const_cast<x3d::nodes::X3DNode *>(s.extractor().item(particleItem(s)).particles->node));
  REQUIRE(n != nullptr);
  return *n;
}

float len(const SFVec3f &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

const std::string kSteady =
    "<ParticleSystem maxParticles='100' particleLifetime='2' lifetimeVariation='0'>"
    "<PointEmitter containerField='emitter' speed='1' direction='0 1 0' variation='0'/>"
    "</ParticleSystem>";

} // namespace

TEST_CASE("Particles: steady emission, ageing and isActive") {
  auto s = session(kSteady);
  run(*s, 0.0, 1.0);
  const auto &f = frameOf(*s);
  CHECK(systemOf(*s).getIsActive());
  CHECK(f.size() > 45);
  CHECK(f.size() < 55);
  for (std::size_t i = 0; i < f.size(); ++i) {
    // Straight up at speed 1: height equals age.
    CHECK(f.positions[i].y == doctest::Approx(f.ages[i]).epsilon(0.02));
    CHECK(f.lifetimes[i] == doctest::Approx(2.0f));
  }
  run(*s, 1.0 + 1.0 / 60.0, 6.0);
  const auto &later = frameOf(*s);
  CHECK(later.size() <= 100);
  CHECK(later.size() > 90);
  for (float age : later.ages) CHECK(age < 2.0f);
}

TEST_CASE("Particles: writing an emitter field keeps the item while no particle is alive") {
  auto s = session(kSteady);
  const RenderItemId id = particleItem(*s);
  const auto *emitter = systemOf(*s).getEmitter().get();
  REQUIRE(emitter != nullptr);
  REQUIRE(s->context().writeField(const_cast<x3d::nodes::X3DNode *>(
              static_cast<const x3d::nodes::X3DNode *>(emitter)), "speed", 2.0f) == FieldWriteResult::Ok);
  s->tick(0.0);
  const auto delta = s->delta();
  // The item stays live: a removal is only allowed beside a re-add of the same id.
  const bool removed = std::find(delta.removed.begin(), delta.removed.end(), id) != delta.removed.end();
  const bool added = std::find(delta.added.begin(), delta.added.end(), id) != delta.added.end();
  CHECK((!removed || added));
  CHECK(particleItem(*s) == id);
}

TEST_CASE("Particles: enabled, createParticles and a missing emitter") {
  auto s = session(kSteady);
  auto &ps = systemOf(*s);
  run(*s, 0.0, 1.0);
  ps.setCreateParticles(false);
  run(*s, 1.02, 1.5);
  const std::size_t kept = frameOf(*s).size();
  CHECK(kept > 0);
  run(*s, 1.52, 3.2);
  CHECK(frameOf(*s).empty()); // the last ones died after 2 s
  CHECK(ps.getIsActive());    // still active and enabled with no particles
  ps.setCreateParticles(true);
  run(*s, 3.22, 3.6);
  CHECK(!frameOf(*s).empty());
  ps.setEnabled(false);
  run(*s, 3.62, 3.7);
  CHECK(frameOf(*s).empty());
  CHECK_FALSE(ps.getIsActive());
  ps.setEnabled(true);
  run(*s, 3.72, 4.2);
  CHECK(!frameOf(*s).empty());
  CHECK(ps.getIsActive());

  auto none = session("<ParticleSystem/>");
  run(*none, 0.0, 0.5);
  CHECK(frameOf(*none).empty());
  CHECK_FALSE(systemOf(*none).getIsActive());
}

TEST_CASE("Particles: maxParticles caps the live count") {
  auto s = session("<ParticleSystem maxParticles='10' particleLifetime='0.5'>"
                   "<PointEmitter containerField='emitter' speed='0'/></ParticleSystem>");
  run(*s, 0.0, 2.0);
  CHECK(frameOf(*s).size() <= 10);
  systemOf(*s).setMaxParticles(3);
  run(*s, 2.02, 2.1);
  CHECK(frameOf(*s).size() <= 3);
}

TEST_CASE("Particles: all systems of a scene share one cap") {
  std::string body;
  for (int i = 0; i < 3; ++i)
    body += "<ParticleSystem maxParticles='40' particleLifetime='2'>"
            "<ExplosionEmitter containerField='emitter'/></ParticleSystem>";
  auto doc = x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>");
  X3DExecutionContext ctx;
  const auto sim = std::make_shared<ParticleSystemSim>(1u, std::size_t{100});
  installParticleSystems(sim, ctx);
  ctx.buildSceneGraph(doc.scene);
  for (const auto &root : doc.scene.rootNodes) sim->attach(root.get(), ctx);
  ctx.tick(0.0);
  ctx.tick(0.1);
  const auto live = [&](std::size_t i) { return sim->frame(doc.scene.rootNodes[i].get())->size(); };
  CHECK(live(0) == 40);
  CHECK(live(1) == 40);
  CHECK(live(2) == 20);
}

TEST_CASE("Particles: ExplosionEmitter emits everything once") {
  auto s = session("<ParticleSystem maxParticles='50' particleLifetime='1' lifetimeVariation='0'>"
                   "<ExplosionEmitter containerField='emitter' position='1 2 3' speed='2' variation='0'/>"
                   "</ParticleSystem>");
  s->tick(0.0);
  s->delta();
  const auto &f = frameOf(*s);
  REQUIRE(f.size() == 50);
  for (const SFVec3f &p : f.positions) CHECK(len({p.x - 1, p.y - 2, p.z - 3}) < 1e-4f);
  run(*s, 0.1, 0.5);
  CHECK(frameOf(*s).size() == 50);
  for (std::size_t i = 0; i < 50; ++i) CHECK(len(frameOf(*s).velocities[i]) == doctest::Approx(2.0f));
  run(*s, 0.52, 1.2);
  CHECK(frameOf(*s).empty());
  CHECK_FALSE(systemOf(*s).getIsActive());
  systemOf(*s).setEnabled(false);
  s->tick(1.25);
  systemOf(*s).setEnabled(true);
  s->tick(1.5);
  CHECK(systemOf(*s).getIsActive());
  CHECK(frameOf(*s).size() == 50);
}

TEST_CASE("Particles: ConeEmitter, PolylineEmitter and SurfaceEmitter placement") {
  auto cone = session("<ParticleSystem maxParticles='200' particleLifetime='5'>"
                      "<ConeEmitter containerField='emitter' direction='0 0 1' angle='0.3' speed='1'/>"
                      "</ParticleSystem>");
  run(*cone, 0.0, 1.0);
  REQUIRE(!frameOf(*cone).empty());
  for (const SFVec3f &v : frameOf(*cone).velocities)
    CHECK(std::acos(std::clamp(v.z / len(v), -1.0f, 1.0f)) <= 0.3f + 1e-4f);

  auto line = session("<ParticleSystem maxParticles='200' particleLifetime='5'>"
                      "<PolylineEmitter containerField='emitter' speed='0' coordIndex='0 1 -1'>"
                      "<Coordinate point='0 0 0 2 0 0'/></PolylineEmitter></ParticleSystem>");
  run(*line, 0.0, 1.0);
  REQUIRE(!frameOf(*line).empty());
  bool spread = false;
  for (const SFVec3f &p : frameOf(*line).positions) {
    CHECK(p.x >= -1e-5f);
    CHECK(p.x <= 2.0f + 1e-5f);
    CHECK(std::fabs(p.y) < 1e-5f);
    spread = spread || p.x > 1.0f;
  }
  CHECK(spread);

  auto surface = session("<ParticleSystem maxParticles='200' particleLifetime='5'>"
                         "<SurfaceEmitter containerField='emitter' speed='1' variation='0'>"
                         "<Sphere containerField='surface' radius='2'/></SurfaceEmitter>"
                         "</ParticleSystem>");
  run(*surface, 0.0, 0.2);
  const auto &f = frameOf(*surface);
  REQUIRE(!f.empty());
  for (std::size_t i = 0; i < f.size(); ++i) {
    // Emitted on the sphere along its outward normal, then travelled radially.
    const float r = len(f.positions[i]);
    CHECK(r == doctest::Approx(2.0f + f.ages[i]).epsilon(0.03));
    const SFVec3f &v = f.velocities[i], &p = f.positions[i];
    CHECK((v.x * p.x + v.y * p.y + v.z * p.z) / (len(v) * r) > 0.99f);
  }
}

TEST_CASE("Particles: ForcePhysicsModel needs mass; WindPhysicsModel caps at wind speed") {
  auto s = session("<ParticleSystem maxParticles='60' particleLifetime='3' lifetimeVariation='0'>"
                   "<PointEmitter containerField='emitter' speed='0' mass='2' variation='0'/>"
                   "<ForcePhysicsModel containerField='physics' force='0 -4 0'/></ParticleSystem>");
  run(*s, 0.0, 1.0);
  const auto &f = frameOf(*s);
  REQUIRE(!f.empty());
  for (std::size_t i = 0; i < f.size(); ++i) {
    // a = F/m = -2: y = -t^2 (explicit Euler at 60 Hz).
    CHECK(f.positions[i].y == doctest::Approx(-f.ages[i] * f.ages[i]).epsilon(0.1));
    CHECK(f.velocities[i].y == doctest::Approx(-2.0f * f.ages[i]).epsilon(0.05));
  }

  auto massless = session("<ParticleSystem maxParticles='60' particleLifetime='3'>"
                          "<PointEmitter containerField='emitter' speed='0' mass='0'/>"
                          "<ForcePhysicsModel containerField='physics' force='0 -4 0'/></ParticleSystem>");
  run(*massless, 0.0, 1.0);
  for (const SFVec3f &p : frameOf(*massless).positions) CHECK(len(p) < 1e-6f);

  auto wind = session("<ParticleSystem maxParticles='60' particleLifetime='5'>"
                      "<PointEmitter containerField='emitter' speed='0' mass='0.01' surfaceArea='1' variation='0'/>"
                      "<WindPhysicsModel containerField='physics' direction='1 0 0' speed='3' gustiness='0'/>"
                      "</ParticleSystem>");
  run(*wind, 0.0, 2.0);
  const auto &w = frameOf(*wind);
  REQUIRE(!w.empty());
  for (const SFVec3f &v : w.velocities) {
    CHECK(v.x <= 3.0f + 1e-3f);
    CHECK(std::fabs(v.y) < 1e-4f);
  }
  CHECK(w.velocities.front().x == doctest::Approx(3.0f)); // the oldest reached wind speed

  // Two winds both push: each caps only the velocity along its own direction.
  auto winds = session("<ParticleSystem maxParticles='60' particleLifetime='5'>"
                       "<PointEmitter containerField='emitter' speed='0' mass='0.01' surfaceArea='1' variation='0'/>"
                       "<WindPhysicsModel containerField='physics' direction='1 0 0' speed='3' gustiness='0'/>"
                       "<WindPhysicsModel containerField='physics' direction='0 0 1' speed='2' gustiness='0'/>"
                       "</ParticleSystem>");
  run(*winds, 0.0, 2.0);
  const auto &ww = frameOf(*winds);
  REQUIRE(!ww.empty());
  CHECK(ww.velocities.front().x == doctest::Approx(3.0f));
  CHECK(ww.velocities.front().z == doctest::Approx(2.0f));
}

TEST_CASE("Particles: bounds follow the live particles") {
  auto s = session("<Transform translation='5 0 0'>"
                   "<ParticleSystem maxParticles='100' particleLifetime='2' lifetimeVariation='0' particleSize='0.2 0.4'>"
                   "<PointEmitter containerField='emitter' speed='1' direction='0 1 0' variation='0'/>"
                   "<BoundedPhysicsModel containerField='physics'><Box containerField='geometry' size='50 50 50'/></BoundedPhysicsModel>"
                   "</ParticleSystem></Transform>");
  auto &ps = systemOf(*s);
  CHECK(s->context().localBounds(&ps).empty);
  run(*s, 0.0, 1.0);
  const auto &f = frameOf(*s);
  float top = 0.0f;
  for (const SFVec3f &p : f.positions) top = std::max(top, p.y);
  const Aabb b = s->context().localBounds(&ps);
  REQUIRE(!b.empty);
  CHECK(b.min.x == doctest::Approx(-0.1f));
  CHECK(b.max.x == doctest::Approx(0.1f));
  CHECK(b.max.y == doctest::Approx(top + 0.2f));
  CHECK(b.max.z == doctest::Approx(0.0f)); // the 50 m box is not part of the extent
  CHECK(s->context().worldBounds(&ps).min.x == doctest::Approx(4.9f));
  // The placement reports the same box. The scene's box leaves it out, so a
  // fitted camera does not follow the particles.
  const auto ids = s->fullSnapshot().added;
  REQUIRE(ids.size() == 1);
  CHECK(s->extractor().localBounds(ids.front()).max.y == b.max.y);
  CHECK(s->extractor().sceneWorldBounds().empty);
  // Bounds grow with the particles and empty when they are removed.
  run(*s, 1.0 + 1.0 / 60.0, 1.5);
  CHECK(s->context().localBounds(&ps).max.y > b.max.y);
  ps.setEnabled(false);
  run(*s, 1.5 + 1.0 / 60.0, 1.6);
  CHECK(s->context().localBounds(&ps).empty);
}

TEST_CASE("Particles: newborns reflect during their first integration step") {
  auto s = session("<ParticleSystem maxParticles='6' particleLifetime='0.75' lifetimeVariation='0'>"
                   "<PointEmitter containerField='emitter' direction='0 0 1' speed='4' variation='0'/>"
                   "<BoundedPhysicsModel containerField='physics'><Box size='0.5 0.5 0.5'/></BoundedPhysicsModel>"
                   "</ParticleSystem>");
  s->tick(0.0);
  s->tick(0.125);
  const auto &f = frameOf(*s);
  REQUIRE(f.size() == 1);
  CHECK(f.ages[0] == doctest::Approx(0.0625f));
  CHECK(f.positions[0].z == doctest::Approx(0.25f));
  CHECK(f.velocities[0].z == doctest::Approx(-4.0f));
}

TEST_CASE("Particles: BoundedPhysicsModel and an internal VolumeEmitter keep particles inside") {
  auto s = session("<ParticleSystem maxParticles='100' particleLifetime='10'>"
                   "<PointEmitter containerField='emitter' direction='0 0 0' speed='4'/>"
                   "<BoundedPhysicsModel containerField='physics'><Box size='2 2 2'/></BoundedPhysicsModel>"
                   "</ParticleSystem>");
  run(*s, 0.0, 3.0);
  REQUIRE(frameOf(*s).size() > 20);
  for (const SFVec3f &p : frameOf(*s).positions) {
    CHECK(std::fabs(p.x) <= 1.0f + 1e-3f);
    CHECK(std::fabs(p.y) <= 1.0f + 1e-3f);
    CHECK(std::fabs(p.z) <= 1.0f + 1e-3f);
  }
  // The bounds geometry is a parameter, not a drawn shape.
  CHECK(s->extractor().itemCount() == 1);

  auto v = session(
      "<ParticleSystem maxParticles='100' particleLifetime='10'>"
      "<VolumeEmitter containerField='emitter' direction='0 0 0' speed='3' internal='true' "
      "coordIndex='0 3 2 1 -1 4 5 6 7 -1 0 1 5 4 -1 2 3 7 6 -1 1 2 6 5 -1 0 4 7 3 -1'>"
      "<Coordinate point='-1 -1 -1 1 -1 -1 1 1 -1 -1 1 -1 -1 -1 1 1 -1 1 1 1 1 -1 1 1'/>"
      "</VolumeEmitter></ParticleSystem>");
  run(*v, 0.0, 3.0);
  REQUIRE(frameOf(*v).size() > 20);
  for (const SFVec3f &p : frameOf(*v).positions) {
    CHECK(std::fabs(p.x) <= 1.0f + 1e-3f);
    CHECK(std::fabs(p.y) <= 1.0f + 1e-3f);
    CHECK(std::fabs(p.z) <= 1.0f + 1e-3f);
  }
}

TEST_CASE("Particles: the segment index finds the same first hit as testing every triangle") {
  std::mt19937 rng(7);
  const auto random = [&](float lo, float hi) {
    const auto one = [&] { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    const float x = one(), y = one();
    return SFVec3f{x, y, one()};
  };
  extract::MeshData mesh;
  const auto add = [&](const SFVec3f &a, const SFVec3f &b, const SFVec3f &c) {
    for (const SFVec3f &p : {a, b, c}) {
      mesh.indices.push_back(static_cast<std::uint32_t>(mesh.positions.size()));
      mesh.positions.push_back(p);
    }
  };
  for (int i = 0; i < 600; ++i) {
    const SFVec3f at = random(-10, 10);
    add(at, vec3::add(at, random(-2, 2)), vec3::add(at, random(-2, 2)));
  }
  // Two copies of one triangle with opposite windings: the earlier one wins.
  add({-1, 20, -1}, {1, 20, -1}, {0, 20, 1});
  add({1, 20, -1}, {-1, 20, -1}, {0, 20, 1});
  // Malformed corners must neither hit nor disturb the others.
  const float inf = std::numeric_limits<float>::infinity();
  add({std::nanf(""), 0, 0}, {1, 0, 0}, {0, 1, 0});
  add({-inf, -1, 0}, {inf, -1, 0}, {0, 1, 0});

  // Every triangle in mesh order, with no bounds involved.
  const auto everyTriangle = [&](const SFVec3f &p0, const SFVec3f &p1) {
    std::optional<TriangleSegmentIndex::Hit> best;
    const SFVec3f d = vec3::sub(p1, p0);
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
      const SFVec3f &a = mesh.positions[i];
      const SFVec3f e1 = vec3::sub(mesh.positions[i + 1], a), e2 = vec3::sub(mesh.positions[i + 2], a);
      const SFVec3f pv = vec3::cross(d, e2), tv = vec3::sub(p0, a), qv = vec3::cross(tv, e1);
      const float det = vec3::dot(e1, pv), inv = 1.0f / det;
      const float t = vec3::dot(e2, qv) * inv, u = vec3::dot(tv, pv) * inv, v = vec3::dot(d, qv) * inv;
      if (std::fabs(det) >= 1e-12f && t > 1e-5f && t <= 1.0f && u >= 0.0f && v >= 0.0f &&
          u + v <= 1.0f && (!best || t < best->t))
        best = TriangleSegmentIndex::Hit{t, vec3::normalize(vec3::cross(e1, e2))};
    }
    return best;
  };
  const TriangleSegmentIndex index(mesh);
  int hits = 0;
  for (int i = 0; i < 4000; ++i) {
    const SFVec3f p0 = random(-10, 10);
    const SFVec3f p1 = i % 2 ? random(-10, 10) : vec3::add(p0, random(-0.5f, 0.5f));
    const auto expected = everyTriangle(p0, p1);
    const auto found = index.firstHit(p0, p1);
    REQUIRE(found.has_value() == expected.has_value());
    if (!found) continue;
    ++hits;
    CHECK(found->t == expected->t);
    CHECK(vec3::dot(found->normal, expected->normal) == doctest::Approx(1.0f));
  }
  CHECK(hits > 1000);

  const auto tie = index.firstHit({0, 21, 0}, {0, 19, 0});
  REQUIRE(tie);
  CHECK(tie->t == doctest::Approx(0.5f));
  CHECK(tie->normal.y == doctest::Approx(-1.0f));
  CHECK_FALSE(TriangleSegmentIndex(extract::MeshData{}).firstHit({0, 1, 0}, {0, -1, 0}));
}

TEST_CASE("Particles: colour and texture coordinate ramps") {
  auto s = session(
      "<ParticleSystem maxParticles='100' particleLifetime='3' lifetimeVariation='0' "
      "colorKey='0 1' texCoordKey='0 0.5'>"
      "<PointEmitter containerField='emitter' speed='0'/>"
      "<ColorRGBA containerField='color' color='1 0 0 1 0 0 1 0'/>"
      "<TextureCoordinate containerField='texCoord' "
      "point='0 0 0.5 0 0.5 0.5 0 0.5 0.5 0.5 1 0.5 1 1 0.5 1'/>"
      "</ParticleSystem>");
  run(*s, 0.0, 2.0);
  const auto &f = frameOf(*s);
  REQUIRE(f.colors.size() == f.size());
  REQUIRE(f.texCoords.size() == f.size());
  for (std::size_t i = 0; i < f.size(); ++i) {
    const float age = f.ages[i];
    if (age >= 1.0f) {
      CHECK(f.colors[i].b == doctest::Approx(1.0f)); // held after the last key
      CHECK(f.colors[i].a == doctest::Approx(0.0f));
    } else {
      CHECK(f.colors[i].a == doctest::Approx(1.0f - age).epsilon(0.01));
    }
    const float u0 = f.texCoords[i][0].x;
    CHECK(u0 == doctest::Approx(age < 0.5f ? 0.0f : 0.5f));
  }
}

// X3D 4.0 §40.4.5 keys the ramps by age in seconds, 4.1 by fraction of particleLifetime.
TEST_CASE("Particles: a 4.1 file's ramp keys are fractions of the lifetime") {
  auto s = session(
      "<ParticleSystem maxParticles='100' particleLifetime='4' lifetimeVariation='0' "
      "colorKey='0 1' texCoordKey='0 0.5'>"
      "<PointEmitter containerField='emitter' speed='0'/>"
      "<ColorRGBA containerField='color' color='1 0 0 1 0 0 1 0'/>"
      "<TextureCoordinate containerField='texCoord' "
      "point='0 0 0.5 0 0.5 0.5 0 0.5 0.5 0.5 1 0.5 1 1 0.5 1'/>"
      "</ParticleSystem>", "4.1");
  run(*s, 0.0, 3.0);
  const auto &f = frameOf(*s);
  REQUIRE(f.size() > 0);
  REQUIRE(f.colors.size() == f.size());
  REQUIRE(f.texCoords.size() == f.size());
  for (std::size_t i = 0; i < f.size(); ++i) {
    CHECK(f.colors[i].a == doctest::Approx(1.0f - f.ages[i] / 4.0f).epsilon(0.01));
    CHECK(f.texCoords[i][0].x == doctest::Approx(f.ages[i] < 2.0f ? 0.0f : 0.5f));
  }
}

TEST_CASE("Particles: particleMesh expands each geometry type") {
  ParticleFrame f;
  f.positions = {{1, 2, 3}};
  f.velocities = {{0, 0, 5}};
  f.sizes = {{2, 4}};
  f.ages = {0};
  f.lifetimes = {1};
  f.colors = {{1, 0, 0, 1}};

  f.type = ParticleGeometry::Quad;
  MeshData q = particleMesh(f);
  REQUIRE(q.positions.size() == 6);
  CHECK(q.topology == Topology::Triangles);
  CHECK(q.hasColors);
  CHECK(q.normals[0].z == doctest::Approx(1.0f));
  CHECK(q.positions[0].x == doctest::Approx(0.0f)); // lower left
  CHECK(q.positions[0].y == doctest::Approx(0.0f));
  CHECK(q.positions[2].x == doctest::Approx(2.0f)); // upper right
  CHECK(q.positions[2].y == doctest::Approx(4.0f));
  CHECK(q.texcoords[2].x == doctest::Approx(1.0f));

  f.type = ParticleGeometry::Sprite;
  MeshData sp = particleMesh(f, ParticleView{{0, 0, -1}, {0, 1, 0}});
  CHECK(sp.positions[0].z == doctest::Approx(4.0f)); // right is -Z, so lower left is +Z
  CHECK(sp.normals[0].x == doctest::Approx(1.0f));

  f.type = ParticleGeometry::Line;
  MeshData l = particleMesh(f);
  REQUIRE(l.positions.size() == 2);
  CHECK(l.topology == Topology::Lines);
  CHECK(l.positions[0].z == doctest::Approx(1.0f));
  CHECK(l.positions[1].z == doctest::Approx(5.0f));

  f.type = ParticleGeometry::Point;
  MeshData p = particleMesh(f);
  CHECK(p.topology == Topology::Points);
  CHECK(p.positions.size() == 1);

  f.type = ParticleGeometry::Geometry;
  MeshData tri;
  tri.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  tri.indices = {0, 1, 2};
  MeshData g = particleMesh(f, {}, &tri);
  REQUIRE(g.positions.size() == 3);
  CHECK(g.positions[1].x == doctest::Approx(2.0f));
  CHECK(g.colors.size() == 3);
  CHECK(particleMesh(f).positions.empty());
}

TEST_CASE("Particles: extraction places the system and picking hits quads only") {
  const auto scene = [](const std::string &type) {
    return session("<Transform translation='0 0 -5'>"
                   "<ParticleSystem maxParticles='200' particleLifetime='2' particleSize='1 1' "
                   "geometryType='" + type + "'>"
                   "<PointEmitter containerField='emitter' speed='0'/>"
                   "<Box containerField='geometry'/>"
                   "</ParticleSystem></Transform>");
  };
  auto s = scene("QUAD");
  run(*s, 0.0, 0.5);
  REQUIRE(s->extractor().itemCount() == 1);
  const RenderItemId id = particleItem(*s);
  const RenderItem &item = s->extractor().item(id);
  CHECK(item.particles->type == ParticleGeometry::Quad);
  CHECK(item.mesh->positions.empty()); // the template is only for GEOMETRY
  CHECK(item.worldTransform.transformPoint({0, 0, 0}).z == doctest::Approx(-5.0f));
  const MeshData mesh = s->extractor().particleMesh(id);
  CHECK(mesh.positions.size() == 6 * frameOf(*s).size());

  auto hit = s->context().pick(Ray{{0.1f, 0.1f, 0}, {0, 0, -1}});
  CHECK(hit.hit);
  CHECK(hit.distance == doctest::Approx(5.0f));
  CHECK(hit.node == item.particles->node);

  auto points = scene("POINT");
  run(*points, 0.0, 0.5);
  CHECK(!frameOf(*points).empty());
  CHECK_FALSE(points->context().pick(Ray{{0.1f, 0.1f, 0}, {0, 0, -1}}).hit);

  auto boxes = scene("GEOMETRY");
  run(*boxes, 0.0, 0.5);
  const RenderItem &geometryItem = boxes->extractor().item(particleItem(*boxes));
  CHECK(geometryItem.particles->type == ParticleGeometry::Geometry);
  CHECK(!geometryItem.mesh->positions.empty()); // the Box template
  CHECK(boxes->extractor().particleMesh(particleItem(*boxes)).positions.size() ==
        geometryItem.mesh->positions.size() * frameOf(*boxes).size());
  CHECK(boxes->context().pick(Ray{{0.9f, 0.9f, 0}, {0, 0, -1}}).hit);
}

TEST_CASE("Particles: pick sensors and viewer collision see QUAD particles, not POINT ones") {
  // A vertical segment through the emitter at x = 0.1 crosses the particle quads.
  const auto scene = [](const std::string &type) {
    return session("<Transform DEF='T' translation='0 0 -5'>"
                   "<ParticleSystem DEF='P' maxParticles='200' particleLifetime='2' particleSize='1 1' "
                   "geometryType='" + type + "'>"
                   "<PointEmitter containerField='emitter' speed='0'/>"
                   "</ParticleSystem></Transform>"
                   "<LinePickSensor DEF='S' intersectionType='GEOMETRY'>"
                   "<IndexedLineSet containerField='pickingGeometry' coordIndex='0 1 -1'>"
                   "<Coordinate point='0.1 0.1 0, 0.1 0.1 -10'/></IndexedLineSet>"
                   "<Transform USE='T' containerField='pickTarget'/></LinePickSensor>");
  };
  const auto sensor = [](RuntimeSession &s) {
    return dynamic_cast<x3d::nodes::LinePickSensor *>(
        s.document().getScene().defs.at("S").get());
  };
  auto quads = scene("QUAD");
  run(*quads, 0.0, 0.5);
  auto *line = sensor(*quads);
  REQUIRE(line != nullptr);
  CHECK(line->getIsActive());
  REQUIRE(!line->getPickedGeometry().empty());
  CHECK(line->getPickedGeometry()[0].get() == &systemOf(*quads));
  REQUIRE(!line->getPickedPoint().empty());
  CHECK(line->getPickedPoint()[0].z == doctest::Approx(-5.0f));

  const auto collide = quads->context().collide(Ray{{0.1f, 0.1f, 0}, {0, 0, -1}}, 10.0f);
  CHECK(collide.hit);
  CHECK(collide.distance == doctest::Approx(5.0f));
  CHECK(collide.node == &systemOf(*quads));
  // pickedGeometry reports the system; it is not a second placement.
  CHECK(quads->extractor().itemCount() == 1);

  auto points = scene("POINT");
  run(*points, 0.0, 0.5);
  CHECK(!frameOf(*points).empty());
  CHECK_FALSE(sensor(*points)->getIsActive());
  CHECK_FALSE(points->context().collide(Ray{{0.1f, 0.1f, 0}, {0, 0, -1}}, 10.0f).hit);
}

TEST_CASE("Particles: an enormous wind speed keeps particle state finite") {
  auto s = session("<ParticleSystem maxParticles='20' particleLifetime='5'>"
                   "<PointEmitter containerField='emitter' speed='0' mass='0.01' surfaceArea='1' variation='0'/>"
                   "<WindPhysicsModel containerField='physics' direction='1 0 0' speed='1e30' "
                   "gustiness='0' turbulence='0.5'/></ParticleSystem>");
  run(*s, 0.0, 0.5);
  const auto &f = frameOf(*s);
  REQUIRE(!f.empty());
  for (std::size_t i = 0; i < f.size(); ++i) {
    CHECK(std::isfinite(f.velocities[i].x));
    CHECK(std::isfinite(f.velocities[i].y));
    CHECK(std::isfinite(f.velocities[i].z));
    CHECK(std::isfinite(f.positions[i].x));
  }
}

namespace {

x3d::nodes::X3DNode *named(RuntimeSession &s, const char *def) { return s.scene().resolve(def).get(); }

std::string bounded(const std::string &emitter, const std::string &geometry, int count = 200) {
  return "<ParticleSystem maxParticles='" + std::to_string(count) +
         "' particleLifetime='100' lifetimeVariation='0'>" + emitter +
         "<BoundedPhysicsModel containerField='physics'>" + geometry +
         "</BoundedPhysicsModel></ParticleSystem>";
}

} // namespace

TEST_CASE("Particles: a fast particle stays inside a small box") {
  auto s = session(bounded("<ExplosionEmitter containerField='emitter' speed='200'/>",
                           "<Box size='0.2 0.2 0.2'/>"));
  run(*s, 0.0, 2.0);
  REQUIRE(frameOf(*s).size() == 200);
  for (const SFVec3f &p : frameOf(*s).positions)
    CHECK(std::max({std::fabs(p.x), std::fabs(p.y), std::fabs(p.z)}) <= 0.1f);
}

TEST_CASE("Particles: many bounces leak nothing, near the origin or far from it") {
  for (const float x : {0.0f, 1000.0f, 50000.0f}) {
    CAPTURE(x);
    // The box as a face set, so every step is tested against its triangles.
    const auto at = [&](float dx) { return std::to_string(x + dx); };
    std::string points;
    for (const char *yz : {"-1 -1", "1 -1", "1 1", "-1 1"})
      for (const float dx : {-1.0f, 1.0f}) points += at(dx) + " " + yz + " ";
    auto s = session(bounded(
        "<ExplosionEmitter containerField='emitter' position='" + at(0) + " 0 0' speed='20'/>",
        "<IndexedFaceSet solid='false' coordIndex='0 1 3 2 -1 4 5 7 6 -1 0 1 7 6 -1 2 3 5 4 -1 "
        "0 2 4 6 -1 1 3 5 7 -1'><Coordinate point='" + points + "'/></IndexedFaceSet>", 2000));
    run(*s, 0.0, 10.0);
    REQUIRE(frameOf(*s).size() == 2000);
    int outside = 0;
    for (const SFVec3f &p : frameOf(*s).positions)
      outside += std::fabs(p.x - x) > 1.0f || std::fabs(p.y) > 1.0f || std::fabs(p.z) > 1.0f;
    CHECK(outside == 0);
  }
}

TEST_CASE("Particles: two boundaries that meet in a corner both hold") {
  // Each model is one slope of a V-shaped trough; gravity presses the particles into it.
  const auto slope = [](const char *points) {
    return std::string("<BoundedPhysicsModel containerField='physics'><IndexedFaceSet solid='false' "
                       "coordIndex='0 1 2 3 -1'><Coordinate point='") + points +
           "'/></IndexedFaceSet></BoundedPhysicsModel>";
  };
  auto s = session("<ParticleSystem maxParticles='300' particleLifetime='100' lifetimeVariation='0'>"
                   "<ConeEmitter containerField='emitter' position='0 1 0' direction='0 -1 0' "
                   "angle='0.4' speed='3' mass='1'/>"
                   "<ForcePhysicsModel containerField='physics' force='0 -9.8 0'/>" +
                   slope("0 0 -50 0 0 50 20 20 50 20 20 -50") +
                   slope("0 0 -50 0 0 50 -20 20 50 -20 20 -50") + "</ParticleSystem>");
  run(*s, 0.0, 10.0);
  REQUIRE(frameOf(*s).size() > 25);
  for (const SFVec3f &p : frameOf(*s).positions) CHECK(p.y >= std::fabs(p.x) - 1e-4f);
}

TEST_CASE("Particles: a coarse frame step keeps the system full") {
  for (const double step : {0.02, 0.5, 1.0, 5.0, 3600.0}) {
    CAPTURE(step);
    auto s = session("<ParticleSystem maxParticles='100' particleLifetime='1' lifetimeVariation='0'>"
                     "<PointEmitter containerField='emitter' direction='0 1 0'/></ParticleSystem>");
    for (double t = 0; t <= 4 * std::max(1.0, step); t += step) s->tick(t);
    s->delta();
    CHECK(frameOf(*s).size() >= 97);
    CHECK(frameOf(*s).size() <= 100);
  }
}

TEST_CASE("Particles: a vanishing lifetime, and one written back, keep the rate finite") {
  auto s = session("<ParticleSystem DEF='P' maxParticles='100' particleLifetime='1e-38' "
                   "lifetimeVariation='0'><PointEmitter containerField='emitter'/></ParticleSystem>");
  run(*s, 0.0, 0.5);
  REQUIRE(s->context().writeField(named(*s, "P"), "particleLifetime", 10.0f) == FieldWriteResult::Ok);
  run(*s, 0.52, 1.52);
  CHECK(frameOf(*s).size() >= 8);
  CHECK(frameOf(*s).size() <= 12);
}

TEST_CASE("Particles: enabled written FALSE and TRUE between two ticks restarts an explosion") {
  auto s = session("<ParticleSystem DEF='P' maxParticles='50' particleLifetime='1' "
                   "lifetimeVariation='0'><ExplosionEmitter containerField='emitter'/></ParticleSystem>");
  run(*s, 0.0, 2.0);
  CHECK(s->extractor().particleFrame(particleItem(*s))->size() == 0);
  for (const bool on : {false, true})
    REQUIRE(s->context().writeField(named(*s, "P"), "enabled", on) == FieldWriteResult::Ok);
  s->tick(2.1);
  s->delta();
  CHECK(frameOf(*s).size() == 50);
}

TEST_CASE("Particles: a boundary edited at run time holds the particles from then on") {
  auto s = session(bounded("<ExplosionEmitter containerField='emitter' speed='1'/>",
                           "<Box DEF='B' size='2 2 2'/>"));
  run(*s, 0.0, 0.5);
  REQUIRE(s->context().writeField(named(*s, "B"), "size", SFVec3f{4, 4, 4}) == FieldWriteResult::Ok);
  run(*s, 0.52, 10.0);
  float reach = 0;
  for (const SFVec3f &p : frameOf(*s).positions)
    reach = std::max({reach, std::fabs(p.x), std::fabs(p.y), std::fabs(p.z)});
  CHECK(reach > 1.5f);
  CHECK(reach <= 2.0f);
}

TEST_CASE("Particles: values out of float range remove the particle, not the frame") {
  for (const char *emitter :
       {"speed='3e38' direction='1 1 0'", "speed='1' mass='1e-38'", "speed='1' position='3e38 0 0'"}) {
    CAPTURE(std::string(emitter));
    auto s = session("<ParticleSystem maxParticles='50' particleLifetime='5'>"
                     "<PointEmitter containerField='emitter' " + std::string(emitter) + "/>"
                     "<ForcePhysicsModel containerField='physics' force='3e38 -9.8 0'/>"
                     "<BoundedPhysicsModel containerField='physics'><Box size='3e38 3e38 1'/></BoundedPhysicsModel>"
                     "</ParticleSystem>");
    run(*s, 0.0, 1.0);
    for (const SFVec3f &p : frameOf(*s).positions) CHECK(std::isfinite(p.x + p.y + p.z));
  }
}

TEST_CASE("Particles: a PolylineEmitter without an index uses every point") {
  std::string points;
  for (int i = 0; i <= 5000; ++i) points += std::to_string(i) + " 0 0 ";
  auto s = session("<ParticleSystem maxParticles='2000' particleLifetime='5'>"
                   "<PolylineEmitter containerField='emitter' speed='0' coordIndex=''>"
                   "<Coordinate point='" + points + "'/></PolylineEmitter></ParticleSystem>");
  run(*s, 0.0, 3.0);
  float far = 0;
  for (const SFVec3f &p : frameOf(*s).positions) far = std::max(far, p.x);
  CHECK(far > 4500.0f);
}

TEST_CASE("Particles: a large system catches up after a pause in a bounded number of steps") {
  const auto fallen = [](int count) {
    auto s = session("<ParticleSystem maxParticles='" + std::to_string(count) +
                     "' particleLifetime='100' lifetimeVariation='0'>"
                     "<ExplosionEmitter containerField='emitter' speed='0' mass='1' variation='0'/>"
                     "<ForcePhysicsModel containerField='physics' force='0 -1 0'/></ParticleSystem>");
    s->tick(0.0);
    s->tick(10.0);
    s->delta();
    REQUIRE(frameOf(*s).size() == std::size_t(count));
    return -frameOf(*s).positions[0].y;
  };
  // n steps over t seconds overshoot the fall t^2 / 2 by 1/n of it.
  CHECK(fallen(100) == doctest::Approx(50.0 * (1 + 1.0 / 600)).epsilon(1e-4));
  CHECK(fallen(1 << 17) == doctest::Approx(50.0 * (1 + 1.0 / 32)).epsilon(1e-4));
}

TEST_CASE("Particles: a geometry write rebuilds only the meshes that read it") {
  auto s = session("<ParticleSystem DEF='PS' geometryType='GEOMETRY' maxParticles='5' particleLifetime='50'>"
                   "<ExplosionEmitter containerField='emitter' speed='0' variation='0'/>"
                   "<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate DEF='Mine' point='0 0 0 1 0 0 0 1 0'/>"
                   "</IndexedFaceSet></ParticleSystem>"
                   "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'>"
                   "<Coordinate DEF='Other' point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>");
  run(*s, 0.0, 0.1);
  const auto *sim = s->context().findSystem<ParticleSystemSim>();
  REQUIRE(sim != nullptr);
  const auto *ps = named(*s, "PS");
  const auto mesh = sim->pickMesh(ps);
  REQUIRE(mesh != nullptr);
  const x3d::core::MFVec3f moved{{0, 0, 0}, {3, 0, 0}, {0, 3, 0}};
  REQUIRE(s->context().writeField(named(*s, "Other"), "point", moved) == FieldWriteResult::Ok);
  CHECK(sim->pickMesh(ps) == mesh);
  for (const float reach : {3.0f, 5.0f}) { // the rebuilt mesh is tracked too
    REQUIRE(s->context().writeField(named(*s, "Mine"), "point",
                                    x3d::core::MFVec3f{{0, 0, 0}, {reach, 0, 0}, {0, reach, 0}}) ==
            FieldWriteResult::Ok);
    CHECK(sim->bounds(ps).max.x == doctest::Approx(reach));
    REQUIRE(sim->pickMesh(ps) != nullptr);
    CHECK(sim->pickMesh(ps)->positions[1].x == doctest::Approx(reach));
  }
}

TEST_CASE("Particles: emitters and boundaries follow writes to the coordinates they read") {
  auto s = session("<ParticleSystem maxParticles='400' particleLifetime='1' lifetimeVariation='0'>"
                   "<PolylineEmitter containerField='emitter' speed='4' variation='0' direction='1 0 0'"
                   " coordIndex='0 1 -1'><Coordinate DEF='Line' point='0 0 0 0 1 0'/></PolylineEmitter>"
                   "<BoundedPhysicsModel containerField='physics'><IndexedFaceSet solid='false'"
                   " coordIndex='0 1 2 3 -1'><Coordinate DEF='Wall' point='1 -9 -9 1 9 -9 1 9 9 1 -9 9'/>"
                   "</IndexedFaceSet></BoundedPhysicsModel></ParticleSystem>");
  const auto extent = [&] {
    Aabb box;
    for (const SFVec3f &p : frameOf(*s).positions) box.expand(p);
    return box;
  };
  run(*s, 0.0, 2.0);
  CHECK(extent().max.x <= 1.0f);
  CHECK(extent().max.y <= 1.0f);
  REQUIRE(s->context().writeField(named(*s, "Line"), "point",
                                  x3d::core::MFVec3f{{0, 5, 0}, {0, 6, 0}}) == FieldWriteResult::Ok);
  REQUIRE(s->context().writeField(named(*s, "Wall"), "point",
                                  x3d::core::MFVec3f{{2, -9, -9}, {2, 9, -9}, {2, 9, 9}, {2, -9, 9}}) ==
          FieldWriteResult::Ok);
  run(*s, 2.02, 4.5);
  CHECK(extent().min.y >= 5.0f);
  CHECK(extent().max.x > 1.5f);
  CHECK(extent().max.x <= 2.0f);
}

TEST_CASE("Particles: visiblePlacements follows the live particles of every geometry type") {
  for (const char *type : {"POINT", "LINE", "QUAD", "TRIANGLE", "SPRITE", "GEOMETRY"}) {
    CAPTURE(std::string(type));
    auto s = session("<ParticleSystem geometryType='" + std::string(type) +
                     "' maxParticles='200' particleLifetime='50' particleSize='0.2 0.2'>"
                     "<PointEmitter containerField='emitter' position='-3 0 0' speed='1' variation='0'"
                     " direction='1 0 0'/><Box size='0.2 0.2 0.2'/></ParticleSystem>");
    const auto id = particleItem(*s);
    // World x from -4 to -2, around the emitter, then from 6 to 8.
    const std::array<ViewVolume, 2> views{{
        {Mat4::translation({3, 0, 0}), ClipDepth::MinusOneToOne, {}, {4000, 4000}},
        {Mat4::translation({-7, 0, 0}), ClipDepth::MinusOneToOne, {}, {4000, 4000}}}};
    const auto mask = [&] {
      std::vector<std::uint16_t> masks(s->extractor().itemCount());
      s->extractor().visiblePlacements(views, masks);
      return masks[id];
    };
    run(*s, 0.0, 3.0);
    REQUIRE_FALSE(frameOf(*s).empty());
    CHECK(mask() == 0b01);
    run(*s, 3.02, 14.0);
    CHECK(mask() == 0b11);
  }
}

TEST_CASE("Particles: live controls keep the retained placement and match full extraction") {
  const std::string body =
      "<Transform translation='0 0 -5'><ParticleSystem maxParticles='8' particleLifetime='1' "
      "lifetimeVariation='0' particleSize='1 1'><PointEmitter containerField='emitter' speed='0'/>"
      "</ParticleSystem></Transform><Transform translation='5 0 0'><Shape><Box/></Shape></Transform>";
  auto retained = session(body);
  auto full = session(body);
  auto &ps = systemOf(*retained);
  const auto id = particleItem(*retained);
  REQUIRE(retained->extractor().placementOrder().size() == 2);
  const auto boxId = retained->extractor().placementOrder().back();
  const auto box = retained->extractor().item(boxId).mesh;
  std::vector<bool> active;
  const auto listener = retained->context().observe(&ps, "isActive", [&](const auto &event) {
    active.push_back(std::any_cast<bool>(event.value));
  });
  double time = 0;
  const auto step = [&](const char *field, std::any value, double dt) {
    CAPTURE(std::string(field));
    CAPTURE(time);
    time += dt;
    for (auto *s : {retained.get(), full.get()}) {
      if (*field)
        REQUIRE(s->context().writeField(&systemOf(*s), field, value) == FieldWriteResult::Ok);
      s->tick(time);
    }
    CHECK((retained->context().dirtyTracker().flags(&ps) & DirtyBounds) != 0);
    const auto delta = retained->delta();
    full->fullSnapshot();
    CHECK_FALSE(delta.replacement.has_value());
    CHECK(delta.added.empty());
    CHECK(delta.removed.empty());
    CHECK(delta.updatedGeometry.empty());
    CHECK(delta.updatedMaterial.empty());
    CHECK(particleItem(*retained) == id);
    CHECK(retained->extractor().item(boxId).mesh == box);
    const auto &a = frameOf(*retained);
    const auto &b = frameOf(*full);
    CHECK(a.positions == b.positions);
    CHECK(a.sizes == b.sizes);
    CHECK(a.ages == b.ages);
    CHECK(a.lifetimes == b.lifetimes);
    CHECK(ps.getIsActive() == systemOf(*full).getIsActive());
    const auto bounds = retained->extractor().localBounds(id);
    const auto expected = full->extractor().localBounds(particleItem(*full));
    CHECK(bounds.empty == expected.empty);
    CHECK(bounds.min == expected.min);
    CHECK(bounds.max == expected.max);
    CHECK(bounds.empty == a.empty());
    const Ray ray{{0.75f, 0, 0}, {0, 0, -1}};
    const auto hit = retained->context().pick(ray);
    CHECK(hit.hit == full->context().pick(ray).hit);
    CHECK(hit.hit == (!bounds.empty && bounds.max.x > 0.75f));
  };

  step("", {}, 0); // isActive alone
  step("maxParticles", 16, 0.5);
  CHECK(frameOf(*retained).size() == 8);
  step("maxParticles", 2, 0.25);
  CHECK(frameOf(*retained).size() == 2);
  step("createParticles", false, 1.5);
  CHECK(frameOf(*retained).empty());
  step("createParticles", true, 0.5);
  step("particleSize", x3d::core::SFVec2f{2, 2}, 1.5);
  CHECK(retained->extractor().localBounds(id).max.x == 1.0f);
  step("particleSize", x3d::core::SFVec2f{0.5f, 0.5f}, 1.5);
  CHECK(retained->extractor().localBounds(id).max.x == 0.25f);
  step("particleLifetime", 0.25f, 1.5);
  REQUIRE_FALSE(frameOf(*retained).empty());
  CHECK(frameOf(*retained).lifetimes.front() == 0.25f);
  step("lifetimeVariation", 0.5f, 0.5);
  step("particleLifetime", 2.0f, 1.0);
  step("enabled", false, 0.25);
  CHECK(frameOf(*retained).empty());
  step("enabled", true, 0.25);
  step("", {}, 1.5);
  CHECK_FALSE(frameOf(*retained).empty());
  CHECK((active == std::vector<bool>{true, false, true}));
  retained->context().removeListener(listener);
}

TEST_CASE("Particles: placement edits still replace retained state") {
  for (const char *type : {"Shape", "ParticleSystem"}) {
    CAPTURE(std::string(type));
    const std::string start = std::string(type) == "Shape" ? "<Shape" : "<ParticleSystem geometryType='GEOMETRY'";
    auto s = session(start + " DEF='S'><Appearance/><Box/></" + type + ">"
                     "<Shape><Appearance DEF='A'><UnlitMaterial emissiveColor='1 0 0'/></Appearance>"
                     "<Sphere DEF='G'/></Shape>");
    double time = 0;
    const auto edit = [&](const char *field, std::any value) {
      CAPTURE(std::string(field));
      REQUIRE(s->context().writeField(named(*s, "S"), field, value) == FieldWriteResult::Ok);
      s->tick(++time);
      CHECK(s->delta().replacement.has_value());
    };
    edit("geometry", s->scene().resolve("G"));
    CHECK(s->extractor().item(0).geometry.node == named(*s, "G"));
    edit("appearance", s->scene().resolve("A"));
    CHECK(s->extractor().item(0).material.emissive == x3d::core::SFColor{1, 0, 0});
    edit("castShadow", false);
    CHECK_FALSE(s->extractor().item(0).castShadow);
    edit("visible", false);
    CHECK(s->extractor().placementOrder().size() == 1);
  }
}
