// jolt_backend_test.cpp — gated (X3D_CPP_BUILD_PHYSICS) unit test for the Jolt
// PhysicsBackend implementation. Proves the engine itself integrates correctly:
//   (1) free-fall: a dynamic body at y=10 under gravity (0,-9.8,0), stepped 60x
//       at 1/60 s, lands near y = 10 - 1/2*9.8*1^2 = 5.1.
//   (2) rest-on-ground: a dynamic sphere dropped onto a fixed ground body comes
//       to rest at ~the sphere radius above the ground top (does not tunnel).
//   (3) determinism: two identical sims produce bit-identical final positions.

#include "doctest/doctest.h"
#include "JoltBackend.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace x3d::runtime;

static const SFRotation kNoRot{0, 0, 1, 0};
static const SFVec3f kZero{0, 0, 0};

// Run a free-fall sim and return the final y of the single body.
static float freeFallFinalY() {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  BodyHandle body = backend.addBody(world, ShapeDesc::sphere(0.5f),
                                    MassProperties{/*mass*/ 1.0f},
                                    /*fixed*/ false, SFVec3f{0, 10, 0}, kNoRot,
                                    kZero, kZero);
  for (int i = 0; i < 60; ++i)
    backend.step(world, 1.0 / 60.0);
  SFVec3f pos{0, 0, 0};
  SFRotation ori = kNoRot;
  backend.getBodyTransform(world, body, pos, ori);
  return pos.y;
}

TEST_CASE("free fall matches the analytic solution") {
  // (1) Free-fall correctness.
  float y = freeFallFinalY();
  std::fprintf(stderr, "free-fall y after 1s = %f (expected ~5.1)\n", y);
  CHECK_MESSAGE((std::fabs(y - 5.1f) < 0.25f), "free-fall y near 5.1");
}

TEST_CASE("a sphere comes to rest on a fixed box") {
  // (2) Rest-on-ground: a sphere (r=0.5) dropped onto a fixed thin box at y=0.
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  // Fixed ground: a wide, thin box centered at y=0; its top surface is y=0.1.
  backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.1f, 10}),
                  MassProperties{/*mass*/ 0.0f},
                  /*fixed*/ true, SFVec3f{0, 0, 0}, kNoRot, kZero, kZero);
  BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f),
                                    MassProperties{/*mass*/ 1.0f},
                                    /*fixed*/ false,
                                    SFVec3f{0, 3, 0}, kNoRot, kZero, kZero);
  for (int i = 0; i < 180; ++i)  // 3 s — plenty to fall + settle
    backend.step(world, 1.0 / 60.0);
  SFVec3f pos{0, 0, 0};
  SFRotation ori = kNoRot;
  backend.getBodyTransform(world, ball, pos, ori);
  std::fprintf(stderr, "rest-on-ground ball y = %f (expected ~0.6)\n", pos.y);
  // Ground top at 0.1 + sphere radius 0.5 = 0.6 center height.
  CHECK_MESSAGE((pos.y > 0.45f && pos.y < 0.8f), "ball rests on ground near y=0.6");
}

TEST_CASE("two identical free-fall runs are bit-identical") {
  // (3) Determinism: two identical free-fall sims => bit-identical final y.
  float y1 = freeFallFinalY();
  float y2 = freeFallFinalY();
  CHECK_MESSAGE((std::memcmp(&y1, &y2, sizeof(float)) == 0),
                "two identical sims are bit-identical");
}

TEST_CASE("a ball-joint pendulum holds its length and swings") {
  // (4) Ball-joint pendulum: a dynamic ball pinned to a world anchor at the
  //     origin, started 1 unit to the side, swings under gravity. The constraint
  //     must hold the bob ~1 unit from the anchor throughout (it does not fall
  //     freely, does not fly off) and the bob must actually swing (y drops, x
  //     moves toward the anchor).
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  const SFVec3f anchor{0, 0, 0};
  BodyHandle bob = backend.addBody(world, ShapeDesc::sphere(0.1f),
                                   MassProperties{1.0f}, false,
                                   SFVec3f{1, 0, 0}, kNoRot, kZero, kZero);
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::Ball;
  d.bodyA = bob;
  d.bodyB = kInvalidBodyHandle;  // bind to world
  d.anchor = anchor;
  ConstraintHandle ch = backend.addConstraint(world, d);
  CHECK_MESSAGE((ch != kInvalidConstraintHandle), "point constraint created");

  float maxDistErr = 0.0f, minY = 0.0f, maxX = -1e9f;
  for (int i = 0; i < 120; ++i) {
    backend.step(world, 1.0 / 60.0);
    SFVec3f p{0, 0, 0};
    SFRotation o = kNoRot;
    backend.getBodyTransform(world, bob, p, o);
    float dist = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
    maxDistErr = std::max(maxDistErr, std::fabs(dist - 1.0f));
    minY = std::min(minY, p.y);
    maxX = std::max(maxX, p.x);
  }
  std::fprintf(stderr,
               "pendulum(point): maxDistErr=%f minY=%f (must swing down)\n",
               maxDistErr, minY);
  CHECK_MESSAGE((maxDistErr < 0.05f), "point pendulum stays ~1 unit from anchor");
  CHECK_MESSAGE((minY < -0.3f), "point pendulum swings down (y drops well below start)");
}

TEST_CASE("a locked hinge holds while a free hinge swings") {
  // (5) Hinge, free vs limited: two bobs hinged at the origin about z,
  //     each started horizontally at +x. A free hinge (limits ±pi) swings down to
  //     the bottom (y -> ~-1). A locked hinge (minLimit == maxLimit == 0 — the
  //     start angle) is held at the stop and cannot swing (y stays ~0). The
  //     contrast proves the limits are honored. Both hold ~1 unit from the anchor.
  auto hingeRun = [&](float minLim, float maxLim) {
    JoltBackend backend;
    WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
    BodyHandle bob = backend.addBody(world, ShapeDesc::sphere(0.1f),
                                     MassProperties{1.0f}, false,
                                     SFVec3f{1, 0, 0}, kNoRot, kZero, kZero);
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::Hinge;
    d.bodyA = bob;
    d.bodyB = kInvalidBodyHandle;
    d.anchor = SFVec3f{0, 0, 0};
    d.axis = SFVec3f{0, 0, 1};  // hinge about z
    d.minLimit = minLim;
    d.maxLimit = maxLim;
    CHECK_MESSAGE((backend.addConstraint(world, d) != kInvalidConstraintHandle),
                  "hinge constraint created");
    float maxDistErr = 0.0f, minY = 0.0f;
    for (int i = 0; i < 240; ++i) {  // 4s — plenty to settle
      backend.step(world, 1.0 / 60.0);
      SFVec3f p{0, 0, 0};
      SFRotation o = kNoRot;
      backend.getBodyTransform(world, bob, p, o);
      maxDistErr = std::max(maxDistErr,
                            std::fabs(std::sqrt(p.x * p.x + p.y * p.y) - 1.0f));
      minY = std::min(minY, p.y);
    }
    CHECK_MESSAGE((maxDistErr < 0.05f), "hinge bob stays ~1 unit from anchor");
    return minY;
  };
  {
    const float pi = 3.14159265f;
    float freeMinY = hingeRun(-pi, pi);     // unconstrained: swings to bottom
    float lockedMinY = hingeRun(0.0f, 0.0f);  // locked at the start angle
    std::fprintf(stderr,
                 "hinge: free minY=%f (~-1) vs locked minY=%f (~0, stopped)\n",
                 freeMinY, lockedMinY);
    CHECK_MESSAGE((freeMinY < -0.9f), "free hinge swings to the bottom (~-1)");
    CHECK_MESSAGE((lockedMinY > -0.2f), "locked hinge limit stops the swing (~0)");
    CHECK_MESSAGE((freeMinY < lockedMinY - 0.5f), "the limit demonstrably restricts the swing");
  }
}

TEST_CASE("asymmetric hinge limits keep the §37 sign") {
  // (6) Asymmetric but spec-valid hinge limits (minAngle <= 0 <= maxAngle, so the
  //     initial pose is in range — §37: limits are measured from the initial
  //     position). This proves §37 minAngle/maxAngle map to Jolt with the correct
  //     sign: Jolt's hinge angle is the negative of the body's rotation about the
  //     axis, so the limits must be negated when handed to Jolt. Bob hinged about
  //     z, started at +x (angle 0), limited to [-0.3, 1.0]. Gravity pulls the
  //     angle down, so it must rest at the -0.3 lower stop and never pass it.
  //     (A symmetric range like the free/locked cases above can't catch a sign
  //     error — only an asymmetric one can.)
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  BodyHandle bob = backend.addBody(world, ShapeDesc::sphere(0.1f),
                                   MassProperties{1.0f}, false,
                                   SFVec3f{1, 0, 0}, kNoRot, kZero, kZero);
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::Hinge;
  d.bodyA = bob;
  d.bodyB = kInvalidBodyHandle;
  d.anchor = SFVec3f{0, 0, 0};
  d.axis = SFVec3f{0, 0, 1};
  d.minLimit = -0.3f;
  d.maxLimit = 1.0f;
  CHECK_MESSAGE((backend.addConstraint(world, d) != kInvalidConstraintHandle),
                "asymmetric hinge constraint created");
  float finalAngle = 0.0f, minAngle = 1e9f;
  for (int i = 0; i < 240; ++i) {  // 4s — settle against the lower stop
    backend.step(world, 1.0 / 60.0);
    SFVec3f p{0, 0, 0};
    SFRotation o = kNoRot;
    backend.getBodyTransform(world, bob, p, o);
    finalAngle = std::atan2(p.y, p.x);
    minAngle = std::min(minAngle, finalAngle);
  }
  std::fprintf(stderr,
               "asym hinge [-0.3,1.0]: final=%f min=%f (expect rest ~-0.3)\n",
               finalAngle, minAngle);
  CHECK_MESSAGE((finalAngle > -0.45f && finalAngle < -0.15f),
                "asymmetric hinge rests at the -0.3 lower stop (correct sign)");
  // The stop permits a small transient overshoot as the bob swings into
  // it; a sign bug would instead let it swing all the way to ~-1.0..-1.35.
  CHECK_MESSAGE((minAngle > -0.7f),
                "asymmetric hinge does not swing far past the -0.3 stop (no sign flip)");
}

TEST_CASE("per-contact bounce raises the rebound") {
  // (6) Per-contact restitution: a sphere dropped onto the ground rebounds clearly
  //     higher with bounce 0.8 than with restitution left at Jolt's default (0).
  auto reboundApex = [](float restitution) {
    JoltBackend backend;
    WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
    backend.setContactResponse(world, /*friction*/ -1.0f, restitution);
    backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.1f, 10}),
                    MassProperties{0.0f}, true, SFVec3f{0, 0, 0}, kNoRot, kZero,
                    kZero);
    BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f),
                                      MassProperties{1.0f}, false,
                                      SFVec3f{0, 3, 0}, kNoRot, kZero, kZero);
    float apex = 0.0f;
    bool landed = false;
    for (int i = 0; i < 180; ++i) {
      backend.step(world, 1.0 / 60.0);
      SFVec3f p{0, 0, 0};
      SFRotation o = kNoRot;
      backend.getBodyTransform(world, ball, p, o);
      if (p.y < 0.8f) landed = true;           // reached the ground
      if (landed) apex = std::max(apex, p.y);   // highest rebound after landing
    }
    return apex;
  };
  float bouncy = reboundApex(0.8f);
  float dead = reboundApex(-1.0f);  // unset -> Jolt default restitution 0
  std::fprintf(stderr, "bounce apex: restitution0.8=%.3f vs default=%.3f\n",
               bouncy, dead);
  CHECK_MESSAGE((bouncy > 1.0f), "restitution 0.8 sphere rebounds high (>1)");
  CHECK_MESSAGE((dead < 0.85f), "default-restitution sphere does not bounce (settles)");  // Jolt leaves a small impulse residual (~0.79) even at restitution 0; 0.85 is above it, well below a real bounce.
  CHECK_MESSAGE((bouncy > dead + 0.4f), "authored restitution clearly increases rebound");
}

namespace {

// The velocity of a 1 kg cube on a fixed floor after a steady push.
SFVec3f pushedCube(const ContactSurface &surface, const SFVec3f &force, float friction = 1.0f,
                   bool floorFirst = true, double seconds = 2.0) {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -10.0f, 0});
  backend.setContactResponse(world, friction, 0.0f);
  backend.setContactSurface(world, surface);
  auto addFloor = [&] {
    backend.addBody(world, ShapeDesc::box(SFVec3f{100, 0.1f, 100}), MassProperties{0.0f}, true,
                    SFVec3f{0, -0.1f, 0}, kNoRot, kZero, kZero);
  };
  if (floorFirst) addFloor();
  BodyHandle cube = backend.addBody(world, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}),
                                    MassProperties{1.0f}, false, SFVec3f{0, 0.5f, 0}, kNoRot,
                                    kZero, kZero);
  if (!floorFirst) addFloor();
  for (int i = 0; i < static_cast<int>(seconds * 60.0); ++i) {
    backend.applyForce(world, cube, force, kZero);
    backend.step(world, 1.0 / 60.0);
  }
  SFVec3f lin, ang;
  backend.getBodyVelocity(world, cube, lin, ang);
  return lin;
}

} // namespace

TEST_CASE("surface speed makes a conveyor belt") {
  for (const bool floorFirst : {true, false}) {
    CAPTURE(floorFirst);
    const SFVec3f v = pushedCube(ContactSurface{{2.0f, -1.5f}, {0, 0}, -1.0f}, kZero, 1.0f,
                                 floorFirst);
    CHECK(v.x == doctest::Approx(2.0f).epsilon(0.01));
    CHECK(v.z == doctest::Approx(-1.5f).epsilon(0.01));
  }
  // The belt acts through friction: mu g along the belt until it has the speed.
  const SFVec3f early = pushedCube(ContactSurface{{8.0f, 0}, {0, 0}, -1.0f}, kZero, 0.2f, true, 1.0);
  CHECK(early.x == doctest::Approx(2.0f).epsilon(0.05));
  const SFVec3f ice = pushedCube(ContactSurface{{8.0f, 0}, {0, 0}, -1.0f}, kZero, 0.0f);
  CHECK(std::abs(ice.x) < 1e-3f);
}

TEST_CASE("a belt carries one free body on another") {
  // The body added first is the belt: the one on top moves over it.
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -10.0f, 0});
  backend.setContactResponse(world, 1.0f, 0.0f);
  backend.setContactSurface(world, ContactSurface{{1.0f, 0}, {0, 0}, -1.0f});
  BodyHandle bottom = backend.addBody(world, ShapeDesc::box(SFVec3f{5, 0.5f, 5}),
                                      MassProperties{1000.0f}, false, kZero, kNoRot, kZero, kZero);
  BodyHandle top = backend.addBody(world, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}),
                                   MassProperties{1.0f}, false, SFVec3f{0, 1.0f, 0}, kNoRot, kZero,
                                   kZero);
  backend.setGravityFactor(world, bottom, 0.0f);
  for (int i = 0; i < 60; ++i) backend.step(world, 1.0 / 60.0);
  SFVec3f below, above, ang;
  backend.getBodyVelocity(world, bottom, below, ang);
  backend.getBodyVelocity(world, top, above, ang);
  CHECK(above.x - below.x == doctest::Approx(1.0f).epsilon(0.02));
}

TEST_CASE("slip lets a loaded contact slide in proportion to the force") {
  // Four contact points share the 3 N push, each sliding at slip times its part.
  const SFVec3f along1 = pushedCube(ContactSurface{{0, 0}, {0.4f, 0}, -1.0f}, SFVec3f{3, 0, 0});
  CHECK(along1.x == doctest::Approx(0.3f).epsilon(0.03));
  const SFVec3f along2 = pushedCube(ContactSurface{{0, 0}, {0, 0.4f}, -1.0f}, SFVec3f{0, 0, 3});
  CHECK(along2.z == doctest::Approx(0.3f).epsilon(0.03));
  // The other direction holds.
  const SFVec3f across = pushedCube(ContactSurface{{0, 0}, {0.4f, 0}, -1.0f}, SFVec3f{0, 0, 3});
  CHECK(std::abs(across.z) < 1e-3f);
  // Friction still gives way at its limit.
  const SFVec3f over = pushedCube(ContactSurface{{0, 0}, {0.4f, 0}, -1.0f}, SFVec3f{6, 0, 0}, 0.2f);
  CHECK(over.x > 6.0f);
}

TEST_CASE("each friction direction has its own coefficient") {
  const ContactSurface skate{{0, 0}, {0, 0}, 0.0f};
  CHECK(std::abs(pushedCube(skate, SFVec3f{3, 0, 0}).x) < 1e-3f);
  CHECK(pushedCube(skate, SFVec3f{0, 0, 3}).z == doctest::Approx(6.0f).epsilon(0.02));
  // mu 0.5 along X, 0.1 along Z: a 3 N push slides only along Z.
  const ContactSurface grain{{0, 0}, {0, 0}, 0.1f};
  CHECK(std::abs(pushedCube(grain, SFVec3f{3, 0, 0}, 0.5f).x) < 1e-3f);
  CHECK(pushedCube(grain, SFVec3f{0, 0, 3}, 0.5f).z == doctest::Approx(4.0f).epsilon(0.05));
  // None along X, all along Z.
  const ContactSurface rail{{0, 0}, {0, 0}, 1.0f};
  CHECK(pushedCube(rail, SFVec3f{3, 0, 0}, 0.0f).x == doctest::Approx(6.0f).epsilon(0.02));
}

TEST_CASE("extreme surface values leave the pose finite") {
  const float inf = std::numeric_limits<float>::infinity(), nan = std::nanf("");
  for (const float v : {inf, -inf, nan, 3e38f, 1e-38f, -1.0f}) {
    CAPTURE(v);
    const SFVec3f out = pushedCube(ContactSurface{{v, v}, {v, v}, v}, SFVec3f{3, 0, 0});
    CHECK((std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z)));
  }
}

TEST_CASE("a body sleeps only when told to, and a contact wakes it") {
  // §37 auto-disable is PhysicsSystem's: Jolt never sleeps a body on its own,
  // setBodyActive(false) stops integrating it, and a falling body landing on
  // it wakes it.
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.1f, 10}), MassProperties{0.0f}, true,
                  SFVec3f{0, 0, 0}, kNoRot, kZero, kZero);
  BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f), MassProperties{1.0f}, false,
                                    SFVec3f{0, 0.65f, 0}, kNoRot, kZero, kZero);
  for (int i = 0; i < 180; ++i) backend.step(world, 1.0 / 60.0);
  CHECK_MESSAGE(backend.isBodyActive(world, ball), "a resting body stays awake by itself");
  backend.setBodyActive(world, ball, false);
  CHECK_FALSE(backend.isBodyActive(world, ball));
  BodyHandle dropped = backend.addBody(world, ShapeDesc::sphere(0.5f), MassProperties{1.0f}, false,
                                       SFVec3f{0.2f, 3.0f, 0}, kNoRot, kZero, kZero);
  (void)dropped;
  bool woke = false;
  for (int i = 0; i < 120 && !woke; ++i) {
    backend.step(world, 1.0 / 60.0);
    woke = backend.isBodyActive(world, ball);
  }
  CHECK_MESSAGE(woke, "a body landing on a sleeping one wakes it");
}

namespace {

SFVec3f bodyPos(JoltBackend &b, WorldHandle w, BodyHandle h) {
  SFVec3f p{0, 0, 0};
  SFRotation o = kNoRot;
  b.getBodyTransform(w, h, p, o);
  return p;
}

// The unit cube's corners, as hull or mesh points.
std::vector<SFVec3f> cubeCorners(float half) {
  std::vector<SFVec3f> pts;
  pts.reserve(8);
  for (int i = 0; i < 8; ++i)
    pts.push_back(SFVec3f{i & 1 ? half : -half, i & 2 ? half : -half, i & 4 ? half : -half});
  return pts;
}

// The yaw (rotation about +Y) of a body.
float yawOf(JoltBackend &b, WorldHandle w, BodyHandle h) {
  SFVec3f p{0, 0, 0};
  SFRotation o = kNoRot;
  b.getBodyTransform(w, h, p, o);
  const float len = std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z);
  if (len < 1e-6f) return 0.0f;
  const float s = std::sin(o.angle * 0.5f) * o.y / len, c = std::cos(o.angle * 0.5f);
  return 2.0f * std::atan2(s, c);
}

} // namespace

TEST_CASE("a sphere rests on a fixed triangle mesh") {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  // A 10 x 10 quad facing +Y at y = 0, two triangles.
  ShapeDesc ground = ShapeDesc::mesh(
      {SFVec3f{-5, 0, -5}, SFVec3f{-5, 0, 5}, SFVec3f{5, 0, 5}, SFVec3f{5, 0, -5}},
      {0, 1, 2, 0, 2, 3});
  REQUIRE(backend.addBody(world, ground, MassProperties{0.0f}, true, kZero, kNoRot, kZero, kZero) !=
          kInvalidBodyHandle);
  BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f), MassProperties{1.0f}, false,
                                    SFVec3f{0, 3, 0}, kNoRot, kZero, kZero);
  for (int i = 0; i < 180; ++i) backend.step(world, 1.0 / 60.0);
  CHECK(bodyPos(backend, world, ball).y == doctest::Approx(0.5f).epsilon(0.05));
}

TEST_CASE("a moving body collides through the convex hull of its points") {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.5f, 10}), MassProperties{0.0f}, true,
                  SFVec3f{0, -0.5f, 0}, kNoRot, kZero, kZero);
  ShapeDesc hull;
  hull.kind = ShapeDesc::Kind::ConvexHull;
  hull.points = cubeCorners(0.5f);
  // The same cube as a triangle mesh on a moving body: its hull.
  std::vector<std::uint32_t> tris = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                     2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
  ShapeDesc meshCube = ShapeDesc::mesh(cubeCorners(0.5f), tris);
  BodyHandle a = backend.addBody(world, hull, MassProperties{1.0f}, false, SFVec3f{-2, 2, 0},
                                 kNoRot, kZero, kZero);
  BodyHandle b = backend.addBody(world, meshCube, MassProperties{1.0f}, false, SFVec3f{2, 2, 0},
                                 kNoRot, kZero, kZero);
  REQUIRE(a != kInvalidBodyHandle);
  REQUIRE(b != kInvalidBodyHandle);
  for (int i = 0; i < 180; ++i) backend.step(world, 1.0 / 60.0);
  CHECK(bodyPos(backend, world, a).y == doctest::Approx(0.5f).epsilon(0.05));
  CHECK(bodyPos(backend, world, b).y == doctest::Approx(0.5f).epsilon(0.05));
}

TEST_CASE("a compound body rests on all its parts and names the part in each contact") {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  BodyHandle ground = backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.5f, 10}),
                                      MassProperties{0.0f}, true, SFVec3f{0, -0.5f, 0}, kNoRot,
                                      kZero, kZero);
  ShapeDesc dumbbell;
  dumbbell.kind = ShapeDesc::Kind::Compound;
  dumbbell.parts.push_back(ShapePart{ShapeDesc::sphere(0.5f), SFVec3f{-1, 0, 0}, kNoRot});
  dumbbell.parts.push_back(ShapePart{ShapeDesc::sphere(0.5f), SFVec3f{1, 0, 0}, kNoRot});
  BodyHandle body = backend.addBody(world, dumbbell, MassProperties{2.0f}, false,
                                    SFVec3f{0, 2, 0}, kNoRot, kZero, kZero);
  REQUIRE(body != kInvalidBodyHandle);
  bool sawPart[2] = {false, false};
  std::vector<ContactPoint> contacts;
  for (int i = 0; i < 180; ++i) {
    backend.step(world, 1.0 / 60.0);
    backend.drainContacts(world, contacts);
    for (const ContactPoint &c : contacts) {
      const std::uint32_t part = c.bodyA == body ? c.partA : c.partB;
      CHECK((c.bodyA == ground || c.bodyB == ground));
      if (part < 2) sawPart[part] = true;
    }
  }
  const SFVec3f p = bodyPos(backend, world, body);
  CHECK(p.y == doctest::Approx(0.5f).epsilon(0.05));
  CHECK(std::fabs(p.x) < 0.05f);
  CHECK(sawPart[0]);
  CHECK(sawPart[1]);
}

TEST_CASE("a compound's centre of mass is its parts' centroid unless authored") {
  // One sphere placed off the body origin: the body rests on it without
  // rolling, because the centre of mass sits at the sphere's centre.
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.5f, 10}), MassProperties{0.0f}, true,
                  SFVec3f{0, -0.5f, 0}, kNoRot, kZero, kZero);
  ShapeDesc offset;
  offset.kind = ShapeDesc::Kind::Compound;
  offset.parts.push_back(ShapePart{ShapeDesc::sphere(0.5f), SFVec3f{1, 0, 0}, kNoRot});
  BodyHandle body = backend.addBody(world, offset, MassProperties{1.0f}, false, SFVec3f{0, 1, 0},
                                    kNoRot, kZero, kZero);
  for (int i = 0; i < 120; ++i) backend.step(world, 1.0 / 60.0);
  const SFVec3f p = bodyPos(backend, world, body);
  CHECK(p.y == doctest::Approx(0.5f).epsilon(0.05));
  CHECK(std::fabs(p.x) < 0.02f);
}

namespace {

// A body yawing at 2 rad/s into a DoubleAxisHinge stop at ±0.3 rad; returns
// the largest yaw reached and the lowest yaw rate after it.
struct StopRun {
  float maxYaw = 0, minRate = 0, finalYaw = 0;
};
StopRun runDoubleAxisStop(float bounce, float cfm) {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, 0, 0});
  BodyHandle body = backend.addBody(world, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}),
                                    MassProperties{1.0f}, false, kZero, kNoRot, kZero,
                                    SFVec3f{0, 2, 0});
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::DoubleAxisHinge;
  d.bodyA = body;
  d.axis = SFVec3f{0, 1, 0};
  d.axis2 = SFVec3f{1, 0, 0};
  d.minLimit = -0.3f;
  d.maxLimit = 0.3f;
  d.stopBounce = bounce;
  d.stopErrorCorrection = 0.8f;
  d.stopConstantForceMix = cfm;
  REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
  StopRun r;
  for (int i = 0; i < 90; ++i) {
    backend.step(world, 1.0 / 60.0);
    SFVec3f lin, ang;
    backend.getBodyVelocity(world, body, lin, ang);
    r.maxYaw = std::max(r.maxYaw, yawOf(backend, world, body));
    r.minRate = std::min(r.minRate, ang.y);
  }
  r.finalYaw = yawOf(backend, world, body);
  return r;
}

} // namespace

TEST_CASE("DoubleAxisHinge stop1Bounce, ErrorCorrection and ConstantForceMix shape the stop") {
  const StopRun hard = runDoubleAxisStop(0.0f, 0.0f);
  const StopRun bouncy = runDoubleAxisStop(1.0f, 0.0f);
  const StopRun soft = runDoubleAxisStop(0.0f, 1.0f);
  std::fprintf(stderr,
               "DAH stop: hard max %.3f rate %.3f | bouncy max %.3f rate %.3f | soft max %.3f\n",
               hard.maxYaw, hard.minRate, bouncy.maxYaw, bouncy.minRate, soft.maxYaw);
  // A rigid stop holds the yaw at the limit and absorbs the motion.
  CHECK(hard.maxYaw < 0.3f + 0.05f);
  CHECK(hard.minRate > -0.2f);
  CHECK(hard.finalYaw == doctest::Approx(0.3f).epsilon(0.1));
  // A full bounce sends the body back at about the speed it came in.
  CHECK(bouncy.maxYaw < 0.3f + 0.05f);
  CHECK(bouncy.minRate < -1.5f);
  // Constraint force mixing lets the stop give.
  CHECK(soft.maxYaw > hard.maxYaw + 0.05f);
}

TEST_CASE("preferAccuracy and authored solver settings are accepted") {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  SolverSettings s;
  s.preferAccuracy = true;
  s.velocityIterations = 20;
  backend.setSolverSettings(world, s);
  BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f), MassProperties{1.0f}, false,
                                    SFVec3f{0, 10, 0}, kNoRot, kZero, kZero);
  for (int i = 0; i < 60; ++i) backend.step(world, 1.0 / 60.0);
  CHECK(bodyPos(backend, world, ball).y == doctest::Approx(5.1f).epsilon(0.02));
}

// §37.4.11 constantForceMix is ODE's constraint force mixing: with error
// correction ERP over a step h, a constraint holding a load F gives by
// h * CFM * F / ERP (the spring of stiffness ERP / (h CFM)).
namespace {

constexpr double kStep = 1.0 / 60.0;
constexpr float kG = 9.8f;

float odeSag(float cfm, float erp, float force) {
  return static_cast<float>(kStep) * cfm * force / erp;
}

// A sphere (radius 0.5, 1 kg unless given) settled on a fixed box whose top
// is y = 0.1.
float restingSphereY(float cfm, float erp, float maxCorrectionSpeed = -1.0f, float mass = 1.0f) {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -kG, 0});
  backend.setContactSoftness(world, ContactSoftness{cfm, erp, maxCorrectionSpeed});
  backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.1f, 10}), MassProperties{0.0f}, true,
                  kZero, kNoRot, kZero, kZero);
  BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f), MassProperties{mass}, false,
                                    SFVec3f{0, 0.6f, 0}, kNoRot, kZero, kZero);
  for (int i = 0; i < 300; ++i) backend.step(world, kStep);
  return bodyPos(backend, world, ball).y;
}

} // namespace

TEST_CASE("sphere penetration correction is independent of sliding and spin") {
  // In one step the ball slides 0.1 m and may spin by 1.5 rad. Both motions
  // leave its support point directly below its centre. The normal correction
  // must lift it without adding a rotation, even at the higher spin.
  for (float spin : {0.0f, 90.0f}) {
    CAPTURE(spin);
    JoltBackend backend;
    const auto world = backend.createWorld(kZero);
    SolverSettings settings;
    settings.errorCorrection = 0.8f;
    settings.contactSurfaceThickness = 0;
    backend.setSolverSettings(world, settings);
    backend.setContactResponse(world, 0, 0);
    backend.addBody(world, ShapeDesc::box({10, 0.5f, 10}), MassProperties{1}, true,
                    {0, -0.5f, 0}, kNoRot, kZero, kZero);
    const auto ball = backend.addBody(world, ShapeDesc::sphere(0.2f), MassProperties{1}, false,
                                      {0, 0.1f, 0}, kNoRot, {6, 0, 0}, {0, 0, spin});
    REQUIRE(ball != kInvalidBodyHandle);
    backend.step(world, kStep);
    SFVec3f p;
    SFRotation q;
    backend.getBodyTransform(world, ball, p, q);
    // Two position passes leave 0.1 * (1 - 0.8)^2 = 0.004 m of overlap.
    CHECK(p.y == doctest::Approx(0.196f).epsilon(0.0001));
    CHECK(std::fabs(q.z * q.angle - spin * kStep) < 0.0001);
  }
}

TEST_CASE("sphere friction and off-centre contacts still turn the body") {
  JoltBackend backend;
  const auto world = backend.createWorld(kZero);
  backend.setContactResponse(world, 0.5f, 0);
  backend.addBody(world, ShapeDesc::box({10, 0.5f, 10}), MassProperties{1}, true,
                  {0, -0.5f, 0}, kNoRot, kZero, kZero);
  const auto ball = ShapeDesc::sphere(0.2f);
  const auto sliding = backend.addBody(world, ball, MassProperties{1}, false, {-2, 0.15f, 0},
                                       kNoRot, {6, -5, 0}, kZero);
  REQUIRE(sliding != kInvalidBodyHandle);
  MassProperties offset{1};
  offset.centerOfMass = {0.1f, 0, 0};
  const auto shifted = backend.addBody(world, ball, offset, false, {0, 0.1f, 0},
                                       kNoRot, kZero, kZero);
  ShapeDesc pair;
  pair.kind = ShapeDesc::Kind::Compound;
  pair.parts = {{ball, kZero, kNoRot}, {ball, {0.6f, 0.6f, 0}, kNoRot}};
  const auto compound = backend.addBody(world, pair, MassProperties{1}, false, {2, 0.1f, 0},
                                        kNoRot, kZero, kZero);
  backend.step(world, kStep);
  SFVec3f v, w;
  backend.getBodyVelocity(world, sliding, v, w);
  CHECK(v.x < 6);
  CHECK(w.z < -1);
  // Both stationary bodies have their centre of mass to the right of the
  // support. Pushing the left side up must rotate them clockwise.
  for (auto body : {shifted, compound}) {
    REQUIRE(body != kInvalidBodyHandle);
    SFVec3f p;
    SFRotation q;
    backend.getBodyTransform(world, body, p, q);
    CHECK(q.z * q.angle < -0.01f);
  }
}

TEST_CASE("contact constantForceMix sinks a resting body by ODE's spring") {
  // Jolt allows a 0.02 m penetration slop; a soft contact's spring holds the
  // weight past it.
  const float hard = restingSphereY(0.0f, 0.8f);
  const float soft = restingSphereY(0.1f, 0.8f);
  const float softer = restingSphereY(0.5f, 0.8f);
  const float slowFix = restingSphereY(0.1f, 0.4f);
  std::fprintf(stderr, "soft contact rest y: hard %.4f cfm0.1 %.4f cfm0.5 %.4f erp0.4 %.4f\n",
               hard, soft, softer, slowFix);
  CHECK(hard > 0.575f);
  CHECK(hard < 0.605f);
  CHECK(soft == doctest::Approx(0.58f - odeSag(0.1f, 0.8f, kG)).epsilon(0.005));
  CHECK(softer == doctest::Approx(0.58f - odeSag(0.5f, 0.8f, kG)).epsilon(0.005));
  CHECK(slowFix == doctest::Approx(0.58f - odeSag(0.1f, 0.4f, kG)).epsilon(0.005));
}

TEST_CASE("a contact spring stiffer than the step resolves stays rigid") {
  // The default constantForceMix 0.0001 gives a 1 kg body a spring of period
  // under one step, so the contact is rigid: a dropped ball lands without
  // rebounding. A 1000 kg body resolves the same spring and sinks by it.
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -kG, 0});
  backend.setContactSoftness(world, ContactSoftness{0.0001f, 0.8f, -1.0f});
  backend.addBody(world, ShapeDesc::box(SFVec3f{10, 0.1f, 10}), MassProperties{0.0f}, true,
                  kZero, kNoRot, kZero, kZero);
  BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f), MassProperties{1.0f}, false,
                                    SFVec3f{0, 3.0f, 0}, kNoRot, kZero, kZero);
  float rebound = 0.0f;
  for (int i = 0; i < 120; ++i) {
    backend.step(world, kStep);
    SFVec3f lin, ang;
    backend.getBodyVelocity(world, ball, lin, ang);
    rebound = std::max(rebound, lin.y);
  }
  CHECK(rebound < 0.05f);
  const float rest = bodyPos(backend, world, ball).y;
  CHECK(rest > 0.575f);
  CHECK(rest < 0.605f);
  CHECK(restingSphereY(0.0001f, 0.8f, -1.0f, 1000.0f) ==
        doctest::Approx(0.58f - odeSag(0.0001f, 0.8f, 1000.0f * kG)).epsilon(0.005));
}

TEST_CASE("maxCorrectionSpeed limits how fast an overlap is corrected") {
  // Two balls of radius 1 overlap by 0.5. After half a second at 0.25 m/s they
  // are 0.125 m further apart, whatever the length of the step.
  const auto parted = [](float speed, int stepsPerSecond) {
    JoltBackend backend;
    WorldHandle world = backend.createWorld(kZero);
    SolverSettings settings;
    settings.errorCorrection = 0.8f;
    settings.maxCorrectionSpeed = speed;
    backend.setSolverSettings(world, settings);
    backend.addBody(world, ShapeDesc::sphere(1.0f), MassProperties{0.0f}, true, kZero, kNoRot, kZero, kZero);
    BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(1.0f), MassProperties{1.0f}, false,
                                      SFVec3f{1.5f, 0, 0}, kNoRot, kZero, kZero);
    for (int i = 0; i < stepsPerSecond / 2; ++i) backend.step(world, 1.0 / stepsPerSecond);
    return bodyPos(backend, world, ball).x - 1.5f;
  };
  CHECK(parted(0.0f, 60) == doctest::Approx(0.0f).epsilon(1e-4));
  CHECK(parted(0.25f, 60) == doctest::Approx(0.125f).epsilon(0.05));
  CHECK(parted(0.25f, 120) == doctest::Approx(0.125f).epsilon(0.05));
  CHECK(parted(100.0f, 60) > 0.4f);
}

TEST_CASE("maxCorrectionSpeed caps the load a soft contact holds") {
  // At equilibrium the spring's correction speed ERP * C / h balances
  // CFM * F, so a cap v holds at most F = v / CFM. With no cap (-1) the
  // contact holds the weight however far the spring has to give.
  const float uncapped = restingSphereY(0.5f, 0.4f);
  const float roomy = restingSphereY(0.5f, 0.4f, 100.0f);  // holds 200 N
  const float tight = restingSphereY(0.5f, 0.4f, 1.0f);    // holds 2 N of 9.8
  CHECK(uncapped == doctest::Approx(0.58f - odeSag(0.5f, 0.4f, kG)).epsilon(0.005));
  CHECK(roomy == doctest::Approx(uncapped).epsilon(0.001));
  CHECK(tight < 0.0f);
}

namespace {

// A 1 kg bob hanging 1 m below a world anchor at the origin on a BallJoint.
struct Hanging {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -kG, 0});
  BodyHandle bob = backend.addBody(world, ShapeDesc::sphere(0.1f), MassProperties{1.0f}, false,
                                   SFVec3f{0, -1, 0}, kNoRot, kZero, kZero);
  ConstraintDesc desc;
  ConstraintHandle joint = kInvalidConstraintHandle;
  explicit Hanging(float cfm) {
    desc.kind = ConstraintDesc::Kind::Ball;
    desc.bodyA = bob;
    desc.constantForceMix = cfm;
    joint = backend.addConstraint(world, desc);
  }
  float settle(int steps = 300) {
    for (int i = 0; i < steps; ++i) backend.step(world, kStep);
    return bodyPos(backend, world, bob).y;
  }
};

// The rotation about x of a free 1 kg unit box on a hinge about z through its
// centre, after a steady 1 N m torque about x (a locked axis).
float twistedHingeAngle(float cfm) {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, 0, 0});
  BodyHandle box = backend.addBody(world, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}),
                                   MassProperties{1.0f}, false, kZero, kNoRot, kZero, kZero);
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::Hinge;
  d.bodyA = box;
  d.axis = SFVec3f{0, 0, 1};
  d.minLimit = -3.14159265f;
  d.maxLimit = 3.14159265f;
  d.constantForceMix = cfm;
  REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
  for (int i = 0; i < 600; ++i) {
    backend.applyForce(world, box, kZero, SFVec3f{1, 0, 0});
    backend.step(world, kStep);
  }
  SFVec3f p;
  SFRotation o;
  backend.getBodyTransform(world, box, p, o);
  return o.angle * o.x;
}

} // namespace

TEST_CASE("joint constantForceMix lets a locked translation give by ODE's spring") {
  Hanging hard(0.0f), soft(0.1f);
  const float hardY = hard.settle(), softY = soft.settle();
  std::fprintf(stderr, "soft ball joint: hard y %.4f soft y %.4f\n", hardY, softY);
  CHECK(hardY == doctest::Approx(-1.0f).epsilon(0.001));
  CHECK(softY == doctest::Approx(-1.0f - odeSag(0.1f, 0.8f, kG)).epsilon(0.002));
}

namespace {

SFVec3f turned(const SFRotation &r, const SFVec3f &v);

struct ChainPeaks {
  float energy = 0, speed = 0, tipTravel = 0, anchorGap = 0, penetration = 0;
  bool hitFloor = false;
};

constexpr float kChainRadius = 0.2f;

// Four 1 kg spheres, initially at rest at x = link, 2 link, 3 link, 4 link.
// The first hinge joins the world at the origin. Each subsequent hinge
// joins the previous sphere at its centre. All angles are unrestricted.
ConstraintHandle addHingeChain(JoltBackend &backend, WorldHandle world, BodyHandle (&bodies)[4],
                               float link, float cfm, SFVec3f axis) {
  SolverSettings settings;
  settings.velocityIterations = 10;
  settings.errorCorrection = 0.8f;
  backend.setSolverSettings(world, settings);

  ConstraintHandle root = kInvalidConstraintHandle;
  for (int i = 0; i < 4; ++i) {
    bodies[i] = backend.addBody(world, ShapeDesc::sphere(kChainRadius), MassProperties{1.0f},
                                false, {(i + 1) * link, 0, 0}, kNoRot, kZero, kZero);
    REQUIRE(bodies[i] != kInvalidBodyHandle);
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::Hinge;
    d.bodyA = i == 0 ? bodies[0] : bodies[i - 1];
    d.bodyB = i == 0 ? kInvalidBodyHandle : bodies[i];
    d.reversed = i == 0;
    d.anchor = {i * link, 0, 0};
    d.axis = axis;
    d.minLimit = -3.14159265f;
    d.maxLimit = 3.14159265f;
    d.constantForceMix = cfm;
    const auto hinge = backend.addConstraint(world, d);
    REQUIRE(hinge != kInvalidConstraintHandle);
    if (i == 0) root = hinge;
  }
  return root;
}

ChainPeaks runHingeChain(float link, float cfm, SFVec3f axis, bool floor = false) {
  JoltBackend backend;
  const auto world = backend.createWorld({0, -kG, 0});
  BodyHandle bodies[4];
  addHingeChain(backend, world, bodies, link, cfm, axis);
  const float floorY = -0.6f * (4 * link);
  BodyHandle ground = kInvalidBodyHandle;
  if (floor) {
    ground = backend.addBody(world, ShapeDesc::box({100, 0.5f, 100}), MassProperties{1}, true,
                             {0, floorY - 0.5f, 0}, kNoRot, kZero, kZero);
    REQUIRE(ground != kInvalidBodyHandle);
    backend.setContactResponse(world, 0.4f, 0);
  }

  std::vector<ContactPoint> contacts;
  ChainPeaks peak;
  const auto squared = [](SFVec3f v) { return v.x * v.x + v.y * v.y + v.z * v.z; };
  for (int step = 0; step < 360; ++step) {
    CAPTURE(step);
    backend.step(world, kStep);
    if (floor) {
      backend.drainContacts(world, contacts);
      for (const auto &c : contacts)
        if (c.bodyA == ground || c.bodyB == ground) peak.hitFloor = true;
    }
    float energy = 0.0f;
    SFVec3f previous = kZero;
    for (const auto body : bodies) {
      SFVec3f p, v, w;
      SFRotation q;
      backend.getBodyTransform(world, body, p, q);
      backend.getBodyVelocity(world, body, v, w);
      // Each solid sphere has inertia 2/5 m r². Initial energy is zero.
      energy += 0.5f * squared(v) + 0.2f * kChainRadius * kChainRadius * squared(w) + kG * p.y;
      peak.speed = std::max(peak.speed, std::sqrt(squared(v)));
      if (floor) peak.penetration = std::max(peak.penetration, floorY + kChainRadius - p.y);
      // Check the actual anchors. Centre spacing alone misses sideways drift.
      const auto arm = turned(q, {-link, 0, 0});
      const SFVec3f gap{p.x + arm.x - previous.x, p.y + arm.y - previous.y, p.z + arm.z - previous.z};
      const float distance = std::sqrt(squared(gap));
      REQUIRE(std::isfinite(distance));
      peak.anchorGap = std::max(peak.anchorGap, distance);
      previous = p;
    }
    REQUIRE(std::isfinite(energy));
    peak.energy = std::max(peak.energy, energy);
    peak.tipTravel = std::max(peak.tipTravel, std::fabs(previous.y));
  }
  return peak;
}

void checkRigidChain(const ChainPeaks &peak) {
  CHECK(peak.speed < 0.25f);
  CHECK(peak.tipTravel < 0.05f);
  CHECK(peak.anchorGap < 0.02f);
}

// Gravity could release this much energy if the chain swung straight down.
float fullDrop(float link) { return kG * link * (1 + 2 + 3 + 4); }

} // namespace

TEST_CASE("four long hinges carrying a transverse load do not gain energy at default settings") {
  // Vertical hinge axes forbid any downward swing. The energy check alone
  // passed even when the tip of the 16 m chain dropped almost 10 m.
  for (float link : {4.0f, 6.0f}) {
    CAPTURE(link);
    const auto peak = runHingeChain(link, 0.0001f, {0, 1, 0});
    CHECK(peak.energy < 0.01f * fullDrop(link));
    checkRigidChain(peak);
  }
}

TEST_CASE("four long hinges stay stable across both constantForceMix transitions") {
  // At 60 Hz and ERP 0.8 the world hinge softens at 0.8/60, the other
  // three at 1.6/60. Just above the first crossing this chain gained 47 kJ.
  constexpr float link = 6.0f;
  for (float cfm : {0.01332f, 0.01334f, 0.02f, 0.02665f, 0.02668f}) {
    CAPTURE(cfm);
    const auto peak = runHingeChain(link, cfm, {0, 1, 0});
    CHECK(peak.energy < 0.01f * fullDrop(link));
    if (cfm < 0.8f * kStep) {
      checkRigidChain(peak);
    } else {
      // Allow the springs to give. No single 1 kg body can take more
      // kinetic energy than the whole chain releases, plus a small margin.
      CHECK(0.5f * peak.speed * peak.speed < 1.05f * fullDrop(link));
      CHECK(peak.anchorGap < 0.1f);
      CHECK(peak.tipTravel > 0.01f);
    }
  }
}

TEST_CASE("four long hinges swing freely about horizontal axes") {
  for (float link : {4.0f, 6.0f}) {
    CAPTURE(link);
    const auto peak = runHingeChain(link, 0.0001f, {0, 0, 1});
    CHECK(peak.tipTravel > 3 * link);
    CHECK(peak.anchorGap < 0.05f);
    CHECK(peak.energy < 0.01f * fullDrop(link));
  }
}

TEST_CASE("a swinging hinge chain stays together on impact with the floor") {
  // At 60 Hz the sliding tip struck the floor at about 16 m/s. Correcting
  // penetration at the midpoint of the cached points turned the 0.2 m sphere
  // enough to open its 6 m hinge by 0.464 m, even with no energy gain.
  constexpr float link = 6.0f;
  for (float cfm : {0.0001f, 0.02f, 0.04f}) {
    CAPTURE(cfm);
    const auto peak = runHingeChain(link, cfm, {0, 0, 1}, true);
    CHECK(peak.hitFloor);
    CHECK(peak.tipTravel > 2 * link);
    CHECK(peak.penetration < 0.1f);
    CHECK(peak.anchorGap < (cfm < 0.8f * kStep ? 0.03f : 0.12f));
    CHECK(peak.energy < 0.01f * fullDrop(link));
  }
}

TEST_CASE("nearby hinges keep a swinging chain's soft support stable") {
  // Five 6 m links start horizontally in a rotated frame. At 60 Hz only
  // the world hinge is soft. The first two spheres share two hard hinges
  // 1 mm apart, whose position correction used to move the support 0.8 m.
  const auto along = [](float d) { return SFVec3f{0.8f * d, -0.6f * d, 0}; };
  const SFVec3f gravity{0.48f * kG, 0.64f * kG, -0.6f * kG};
  JoltBackend backend;
  const auto world = backend.createWorld(gravity);
  backend.setSolverSettings(world, SolverSettings{10, 0.8f});
  BodyHandle bodies[5];
  for (int i = 0; i < 5; ++i) {
    bodies[i] = backend.addBody(world, ShapeDesc::sphere(kChainRadius), MassProperties{1.0f},
                                false, along(6.0f * (i + 1)), kNoRot, kZero, kZero);
    REQUIRE(bodies[i] != kInvalidBodyHandle);
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::Hinge;
    d.bodyA = bodies[i];
    d.bodyB = i ? bodies[i - 1] : kInvalidBodyHandle;
    d.axis = {0.36f, 0.48f, 0.8f};
    d.anchor = along(6.0f * i);
    d.minLimit = -3.14159265f;
    d.maxLimit = 3.14159265f;
    d.constantForceMix = 0.01334f;
    REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
    if (i == 1) {
      d.anchor = along(6.001f);
      REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
    }
  }

  const auto dot = [](SFVec3f a, SFVec3f b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
  float peakGap = 0, peakEnergy = 0;
  for (int step = 0; step < 360; ++step) {
    backend.step(world, kStep);
    float energy = 0;
    for (auto body : bodies) {
      SFVec3f p, v, w;
      SFRotation q;
      backend.getBodyTransform(world, body, p, q);
      backend.getBodyVelocity(world, body, v, w);
      energy += 0.5f * dot(v, v) + 0.2f * kChainRadius * kChainRadius * dot(w, w) - dot(gravity, p);
      if (body == bodies[0]) {
        const auto arm = turned(q, along(-6.0f));
        peakGap = std::max(peakGap, std::hypot(p.x + arm.x, p.y + arm.y, p.z + arm.z));
      }
    }
    REQUIRE(std::isfinite(energy));
    peakEnergy = std::max(peakEnergy, energy);
  }
  CHECK(peakGap > 0.01f);
  CHECK(peakGap < 0.1f);
  CHECK(peakEnergy < 1.0f); // The chain starts at rest at zero height, with no spring preload.
}

TEST_CASE("a long loop stays supported against gravity parallel to its hinge axes") {
  // Rotate the whole mechanism off the coordinate axes. Each link extends
  // 4 m perpendicular to gravity. None of the hinges permits it to sag.
  constexpr int count = 64;
  const SFVec3f axis{0.36f, 0.48f, 0.8f};
  for (bool twoSupports : {false, true}) {
    CAPTURE(twoSupports);
    JoltBackend backend;
    const auto world = backend.createWorld({-kG * axis.x, -kG * axis.y, -kG * axis.z});
    backend.setSolverSettings(world, SolverSettings{10, 0.8f});
    const auto hinge = [&](BodyHandle a, BodyHandle b, SFVec3f point) {
      ConstraintDesc d;
      d.kind = ConstraintDesc::Kind::Hinge;
      d.bodyA = a;
      d.bodyB = b;
      d.anchor = point;
      d.axis = axis;
      d.minLimit = -3.14159265f;
      d.maxLimit = 3.14159265f;
      d.constantForceMix = 0.0001f;
      REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
    };
    SFVec3f rest[count];
    BodyHandle bodies[count];
    SFVec3f point = kZero;
    for (int i = 0; i < count; ++i) {
      rest[i] = {point.x + 3.2f, point.y - 2.4f, 0};
      bodies[i] = backend.addBody(world, ShapeDesc::sphere(kChainRadius), MassProperties{1},
                                  false, rest[i], kNoRot, kZero, kZero);
      REQUIRE(bodies[i] != kInvalidBodyHandle);
      hinge(bodies[i], i ? bodies[i - 1] : kInvalidBodyHandle, point);
      point = rest[i];
    }
    hinge(bodies[count - 1], twoSupports ? kInvalidBodyHandle : bodies[0], point);

    float peak = 0;
    for (int step = 0; step < 120; ++step) {
      backend.step(world, kStep);
      for (int i = 0; i < count; ++i) {
        const auto p = bodyPos(backend, world, bodies[i]);
        const float travel = std::hypot(p.x - rest[i].x, p.y - rest[i].y, p.z);
        REQUIRE(std::isfinite(travel));
        peak = std::max(peak, travel);
      }
    }
    CHECK(peak < 0.002f);
  }
}

TEST_CASE("a hinge chain splits, rejoins and takes a new world hinge at the other end") {
  JoltBackend backend(2);
  const auto world = backend.createWorld({0, -kG, 0});
  BodyHandle bodies[4];
  const auto root = addHingeChain(backend, world, bodies, 4.0f, 0, {0, 1, 0});
  const auto step = [&](int count) {
    for (int i = 0; i < count; ++i) backend.step(world, kStep);
  };
  const auto y = [&](BodyHandle body) { return bodyPos(backend, world, body).y; };

  // Waking just the tip should eventually wake the whole sleeping chain.
  step(2);
  for (auto body : bodies) backend.setBodyActive(world, body, false);
  step(1);
  for (auto body : bodies) CHECK_FALSE(backend.isBodyActive(world, body));
  backend.setBodyActive(world, bodies[3], true);
  step(8);
  for (auto body : bodies) {
    CHECK(backend.isBodyActive(world, body));
    CHECK(std::fabs(y(body)) < 0.02f);
  }

  // Both hinges on the disabled body release. Only the last two links fall.
  const float held = y(bodies[1]);
  backend.setBodyEnabled(world, bodies[1], false);
  step(12);
  CHECK(std::fabs(y(bodies[0])) < 0.02f);
  CHECK(y(bodies[1]) == held);
  CHECK(y(bodies[2]) < -0.15f);
  CHECK(y(bodies[3]) < -0.15f);
  backend.setBodyEnabled(world, bodies[1], true);
  step(30);
  for (auto body : bodies) CHECK(std::fabs(y(body)) < 0.02f);

  // Removing the world hinge frees the entire chain. Reuse the vacant slot
  // to pin the falling tip at its current height, supporting the old head.
  backend.removeConstraint(world, root);
  step(12);
  for (auto body : bodies) CHECK(y(body) < -0.15f);
  ConstraintDesc pin;
  pin.kind = ConstraintDesc::Kind::Hinge;
  pin.bodyA = bodies[3];
  pin.anchor = bodyPos(backend, world, bodies[3]);
  pin.axis = {0, 1, 0};
  pin.minLimit = -3.14159265f;
  pin.maxLimit = 3.14159265f;
  REQUIRE(backend.addConstraint(world, pin) != kInvalidConstraintHandle);
  step(30);
  for (auto body : bodies) CHECK(std::fabs(y(body) - pin.anchor.y) < 0.02f);
}

TEST_CASE("branched and redundant hinges hold a transverse load until released") {
  enum Layout { Star, Duplicate, Loop, SpinningLoop, OffsetHinge, TwoSupports };
  Layout layout = Star;
  SUBCASE("star") { layout = Star; }
  SUBCASE("duplicate hinge") { layout = Duplicate; }
  SUBCASE("closed loop") { layout = Loop; }
  SUBCASE("spinning loop") { layout = SpinningLoop; }
  SUBCASE("spinning with a second hinge 1 mm away") { layout = OffsetHinge; }
  SUBCASE("both ends pinned") { layout = TwoSupports; }

  JoltBackend backend;
  const auto world = backend.createWorld({0, -kG, 0});
  backend.setSolverSettings(world, SolverSettings{10, 0.8f});
  const auto hinge = [&](BodyHandle a, BodyHandle b, SFVec3f anchor) {
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::Hinge;
    d.bodyA = a;
    d.bodyB = b;
    d.anchor = anchor;
    d.axis = {0, 1, 0};
    d.minLimit = -3.14159265f;
    d.maxLimit = 3.14159265f;
    const auto id = backend.addConstraint(world, d);
    REQUIRE(id != kInvalidConstraintHandle);
    return id;
  };
  // Five 6 m links in a straight line, or four diagonal spokes on the first link.
  const float a = 6.0f / std::sqrt(2.0f);
  SFVec3f rest[5] = {{6, 0, 0}, {6 + a, 0, a}, {6 - a, 0, a}, {6 - a, 0, -a}, {6 + a, 0, -a}};
  BodyHandle bodies[5];
  for (int i = 0; i < 5; ++i) {
    if (layout != Star) rest[i] = {6.0f * (i + 1), 0, 0};
    bodies[i] = backend.addBody(world, ShapeDesc::sphere(kChainRadius), MassProperties{1.0f},
                                false, rest[i], kNoRot, kZero, kZero);
    REQUIRE(bodies[i] != kInvalidBodyHandle);
  }
  const auto root = hinge(bodies[0], kInvalidBodyHandle, kZero);
  for (int i = 1; i < 5; ++i) {
    const int parent = layout == Star ? 0 : i - 1;
    hinge(bodies[i], bodies[parent], rest[parent]);
    if (layout == Duplicate && i == 1) hinge(bodies[i], bodies[parent], rest[parent]);
    if (layout == OffsetHinge && i == 1) hinge(bodies[i], bodies[parent], {6.001f, 0, 0});
  }
  if (layout == Loop || layout == SpinningLoop) hinge(bodies[4], bodies[0], rest[4]);
  const auto tip = layout == TwoSupports ? hinge(bodies[4], kInvalidBodyHandle, rest[4])
                                          : kInvalidConstraintHandle;

  for (int step = 0; step < 180; ++step) {
    backend.step(world, kStep);
    for (int i = 0; i < 5; ++i) {
      const auto p = bodyPos(backend, world, bodies[i]);
      REQUIRE(std::hypot(p.x - rest[i].x, p.y, p.z - rest[i].z) < 0.05f);
    }
  }
  if (layout == SpinningLoop || layout == OffsetHinge) {
    // Rotation around the vertical is allowed. In a nearly straight loop
    // the redundant rows used to amplify roundoff within a few frames.
    for (int i = 0; i < 5; ++i)
      backend.setBodyVelocity(world, bodies[i], {0, 0, -0.6f * rest[i].x}, {0, 0.6f, 0});
    for (int i = 0; i < 200; ++i) {
      backend.step(world, kStep);
      const auto tipPos = bodyPos(backend, world, bodies[4]);
      REQUIRE(std::fabs(std::hypot(tipPos.x, tipPos.z) - 30.0f) < 0.05f);
      REQUIRE(std::fabs(tipPos.y) < 0.05f);
    }
    CHECK(bodyPos(backend, world, bodies[4]).z < -20.0f);
    return;
  }
  // The internal constraints cannot resist uniform free fall.
  backend.removeConstraint(world, root);
  if (tip != kInvalidConstraintHandle) backend.removeConstraint(world, tip);
  for (int i = 0; i < 30; ++i) backend.step(world, kStep);
  const double drop = kG * kStep * kStep * 30 * 31 / 2;
  for (auto body : bodies) CHECK(std::fabs(bodyPos(backend, world, body).y + drop) < 0.05);
}

TEST_CASE("a moving support folds an almost straight pair of links without a kick") {
  // Two 4 m links span 8 m along X. A tiny bend selects the +Z side.
  JoltBackend backend;
  const auto world = backend.createWorld({0, -kG, 0});
  backend.setSolverSettings(world, SolverSettings{10, 0.8f});
  const auto add = [&](SFVec3f p, bool fixed) {
    return backend.addBody(world, ShapeDesc::sphere(kChainRadius), MassProperties{1.0f},
                           fixed, p, kNoRot, kZero, kZero);
  };
  const auto left = add({2, 0, 2e-6f}, false);
  const auto right = add({6, 0, 2e-6f}, false);
  const auto mount = add({8, 0, 0}, true);
  const auto hinge = [&](BodyHandle a, BodyHandle b, SFVec3f anchor) {
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::Hinge;
    d.bodyA = a;
    d.bodyB = b;
    d.axis = {0, 1, 0};
    d.anchor = anchor;
    d.minLimit = -3.14159265f;
    d.maxLimit = 3.14159265f;
    REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
  };
  hinge(left, kInvalidBodyHandle, kZero);
  hinge(right, left, {4, 0, 4e-6f});
  hinge(right, mount, {8, 0, 0});
  backend.step(world, kStep); // Build the group while the mount is still fixed.

  // Drive the right end inward at 0.1 m/s. The centres trace circles of
  // radius 2 m around their respective ends, each a quarter span inward.
  const float span = 8.0f - 0.1f * static_cast<float>(kStep);
  backend.setKinematicTarget(world, mount, {span, 0, 0}, kNoRot, kStep);
  backend.step(world, kStep);
  const float height = std::sqrt(4.0f - span * span / 16.0f);
  for (auto body : {left, right}) {
    const auto p = bodyPos(backend, world, body);
    CHECK(std::fabs(p.z - height) < 0.01f);
    SFVec3f v, w;
    backend.getBodyVelocity(world, body, v, w);
    CHECK(std::hypot(v.x, v.y, v.z) < 10.0f);
  }
}

TEST_CASE("two world hinges hold a rotated thin box in either order") {
  const SFVec3f axes[] = {{0.03915251f, -0.83313410f, -0.55168347f},
                          {0.12515634f, 0.87736776f, 0.46320806f}};
  for (int first : {0, 1}) {
    CAPTURE(first);
    JoltBackend backend;
    const auto world = backend.createWorld({0, -kG, 0});
    const SFVec3f rest{6, 0, 0};
    const SFRotation orientation{-0.66549426f, 0.70648579f, 0.24082196f, 0.97f};
    const auto box = backend.addBody(world, ShapeDesc::box({0.05f, 5, 0.05f}), MassProperties{1},
                                     false, rest, orientation, kZero, kZero);
    REQUIRE(box != kInvalidBodyHandle);
    for (int i : {first, 1 - first}) {
      ConstraintDesc d;
      d.kind = ConstraintDesc::Kind::Hinge;
      d.bodyA = box;
      d.reversed = true;
      d.axis = axes[i];
      d.minLimit = -3.14159265f;
      d.maxLimit = 3.14159265f;
      REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
    }
    for (int i = 0; i < 30; ++i) {
      backend.step(world, kStep);
      const auto p = bodyPos(backend, world, box);
      REQUIRE(std::hypot(p.x - rest.x, p.y, p.z) < 0.005f);
    }
  }
}

TEST_CASE("a joint switches from rigid to soft at the step stiffness limit") {
  // A 1 kg load and ERP 0.8 put the crossing at CFM = 0.8 h.
  const float limit = 0.8f * static_cast<float>(kStep);
  Hanging below(0.99f * limit), above(1.01f * limit);
  CHECK(std::fabs(below.settle() + 1.0f) < 1e-4f);
  CHECK(std::fabs(above.settle() + 1.0f + odeSag(1.01f * limit, 0.8f, kG)) < 1e-4f);
}

TEST_CASE("a spinning wheel keeps its suspension along the world's axis1") {
  // Omitting body1 has the same effect as giving the wheel a fixed chassis.
  for (const bool worldAnchor : {false, true}) {
    CAPTURE(worldAnchor);
    JoltBackend backend;
    const auto world = backend.createWorld({0, -kG, 0});
    const auto wheel = backend.addBody(world, ShapeDesc::sphere(0.3f), MassProperties{2.0f},
                                       false, kZero, kNoRot, kZero, {5, 0, 0});
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::DoubleAxisHinge;
    d.axis = {0, 1, 0};
    d.axis2 = {1, 0, 0};
    d.minLimit = -3.14159265f;
    d.maxLimit = 3.14159265f;
    d.suspensionForce = 400.0f;
    d.suspensionErrorCorrection = 1.0f;
    if (worldAnchor) {
      d.bodyA = wheel;
      d.reversed = true;
    } else {
      d.bodyA = backend.addBody(world, ShapeDesc::sphere(0.1f), MassProperties{1.0f},
                                true, {0, 1.5f, 0}, kNoRot, kZero, kZero);
      d.bodyB = wheel;
    }
    REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
    for (int i = 0; i < 120; ++i) backend.step(world, kStep);
    for (int i = 0; i < 90; ++i) {
      backend.step(world, kStep);
      const auto p = bodyPos(backend, world, wheel);
      REQUIRE(std::fabs(p.y + 2.0f * kG / d.suspensionForce) < 1e-3f);
      REQUIRE(std::fabs(p.z) < 1e-3f);
    }
    SFVec3f linear, angular;
    backend.getBodyVelocity(world, wheel, linear, angular);
    CHECK(angular.x == doctest::Approx(5.0f).epsilon(0.01));
  }
}

TEST_CASE("joint constantForceMix lets a locked rotation give by ODE's spring") {
  const float hard = twistedHingeAngle(0.0f), soft = twistedHingeAngle(1.0f);
  std::fprintf(stderr, "soft hinge lock: hard %.5f soft %.5f rad\n", hard, soft);
  CHECK(std::fabs(hard) < 1e-3f);
  CHECK(soft == doctest::Approx(odeSag(1.0f, 0.8f, 1.0f)).epsilon(0.1));
}

TEST_CASE("a constantForceMix change updates the joint in place") {
  Hanging h(0.1f);
  const float soft = h.settle();
  h.desc.constantForceMix = 0.0f;
  REQUIRE(h.backend.updateConstraint(h.world, h.joint, h.desc));
  const float rigid = h.settle();
  h.desc.constantForceMix = 0.5f;
  h.desc.errorCorrection = 0.4f;
  REQUIRE(h.backend.updateConstraint(h.world, h.joint, h.desc));
  const float softer = h.settle(600);
  std::fprintf(stderr, "in-place cfm: soft %.4f rigid %.4f softer %.4f\n", soft, rigid, softer);
  CHECK(soft < -1.015f);
  CHECK(rigid == doctest::Approx(-1.0f).epsilon(0.001));
  CHECK(softer == doctest::Approx(-1.0f - odeSag(0.5f, 0.4f, kG)).epsilon(0.01));
}

TEST_CASE("a slider stop softened by constantForceMix gives under load") {
  // A 1 kg body on a vertical slider to the world, held at its start by a
  // stop; stop error correction 0.8. The stop row is ODE's: its constraint
  // force mixing adds h * CFM * m * g / ERP to the sag past the stop.
  auto restPast = [](float cfm) {
    JoltBackend backend;
    WorldHandle world = backend.createWorld(SFVec3f{0, -kG, 0});
    BodyHandle body = backend.addBody(world, ShapeDesc::sphere(0.1f), MassProperties{1.0f}, false,
                                      kZero, kNoRot, kZero, kZero);
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::Slider;
    d.bodyA = body;
    d.axis = SFVec3f{0, 1, 0};
    // The world is body B: separation is the world's displacement from the
    // body, so the body sinking is a growing separation, stopped at 0.
    d.minLimit = -1.0f;
    d.maxLimit = 0.0f;
    d.stopConstantForceMix = cfm;
    REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
    for (int i = 0; i < 300; ++i) backend.step(world, kStep);
    return -bodyPos(backend, world, body).y;
  };
  const float hard = restPast(0.0f), soft = restPast(0.1f);
  std::fprintf(stderr, "slider stop sag: hard %.4f soft %.4f\n", hard, soft);
  CHECK(hard < 0.01f);
  CHECK(soft - hard == doctest::Approx(odeSag(0.1f, 0.8f, kG)).epsilon(0.1));
}

TEST_CASE("setGravity changes a world's gravity from the next step") {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  BodyHandle ball = backend.addBody(world, ShapeDesc::sphere(0.5f), MassProperties{1.0f}, false,
                                    SFVec3f{0, 10, 0}, kNoRot, kZero, kZero);
  backend.setGravity(world, SFVec3f{2, 0, 0});
  for (int i = 0; i < 60; ++i) backend.step(world, 1.0 / 60.0);
  SFVec3f lin{0, 0, 0}, ang{0, 0, 0};
  backend.getBodyVelocity(world, ball, lin, ang);
  CHECK(lin.x == doctest::Approx(2.0f).epsilon(0.01));
  CHECK(lin.y == doctest::Approx(0.0f));
}

TEST_CASE("rebuildBody makes a body fixed or free and changes its mass in place") {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  BodyHandle box = backend.addBody(world, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}),
                                   MassProperties{1.0f}, false, SFVec3f{0, 10, 0}, kNoRot,
                                   kZero, kZero);
  for (int i = 0; i < 30; ++i) backend.step(world, 1.0 / 60.0);

  // Made fixed: it stops where it is.
  REQUIRE(backend.rebuildBody(world, box, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}),
                              MassProperties{1.0f}, true));
  const SFVec3f held = bodyPos(backend, world, box);
  for (int i = 0; i < 30; ++i) backend.step(world, 1.0 / 60.0);
  CHECK(bodyPos(backend, world, box).y == held.y);
  SFVec3f lin{1, 1, 1}, ang{1, 1, 1};
  backend.getBodyVelocity(world, box, lin, ang);
  CHECK(lin.y == 0.0f);

  // Made free with mass 4: it falls from rest and weighs 4.
  MassProperties heavy{4.0f};
  REQUIRE(backend.rebuildBody(world, box, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}), heavy,
                              false));
  BodyDynamics dyn;
  REQUIRE(backend.getBodyDynamics(world, box, dyn));
  CHECK(dyn.inverseMass == doctest::Approx(0.25f));
  for (int i = 0; i < 60; ++i) backend.step(world, 1.0 / 60.0);
  backend.getBodyVelocity(world, box, lin, ang);
  CHECK(lin.y == doctest::Approx(-9.8f).epsilon(0.02));

  // A centre-of-mass change keeps the body's origin where it is.
  const SFVec3f before = bodyPos(backend, world, box);
  MassProperties offset{4.0f};
  offset.centerOfMass = SFVec3f{0.25f, 0, 0};
  REQUIRE(backend.rebuildBody(world, box, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}), offset,
                              false));
  const SFVec3f after = bodyPos(backend, world, box);
  CHECK(after.x == doctest::Approx(before.x));
  CHECK(after.y == doctest::Approx(before.y));
  REQUIRE(backend.getBodyDynamics(world, box, dyn));
  CHECK(dyn.centerOfMass.x == doctest::Approx(before.x + 0.25f));
}

TEST_CASE("a body taken out of the simulation holds still and lets its joints go") {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(SFVec3f{0, -9.8f, 0});
  BodyHandle pivot = backend.addBody(world, ShapeDesc::sphere(0.1f), MassProperties{1.0f}, true,
                                     kZero, kNoRot, kZero, kZero);
  BodyHandle bob = backend.addBody(world, ShapeDesc::sphere(0.1f), MassProperties{1.0f}, false,
                                   SFVec3f{1, 0, 0}, kNoRot, kZero, kZero);
  BodyHandle loose = backend.addBody(world, ShapeDesc::sphere(0.1f), MassProperties{1.0f}, false,
                                     SFVec3f{5, 0, 0}, kNoRot, kZero, kZero);
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::Ball;
  d.bodyA = pivot;
  d.bodyB = bob;
  d.anchor = kZero;
  REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);

  // Out of the simulation: no gravity, force, velocity or pose change moves it.
  backend.setBodyEnabled(world, loose, false);
  backend.applyForce(world, loose, SFVec3f{0, 100, 0}, kZero);
  backend.setBodyVelocity(world, loose, SFVec3f{0, 5, 0}, kZero);
  backend.setBodyTransform(world, loose, SFVec3f{9, 9, 9}, kNoRot);
  // The pivot out too: the joint holds nothing and the bob falls freely.
  backend.setBodyEnabled(world, pivot, false);
  for (int i = 0; i < 60; ++i) backend.step(world, 1.0 / 60.0);
  CHECK(bodyPos(backend, world, loose).x == 5.0f);
  CHECK(bodyPos(backend, world, loose).y == 0.0f);
  const SFVec3f fell = bodyPos(backend, world, bob);
  CHECK(fell.x == doctest::Approx(1.0f));
  CHECK(fell.y == doctest::Approx(-4.9f).epsilon(0.05));

  // Back in: the loose body falls from rest where it was.
  backend.setBodyEnabled(world, loose, true);
  for (int i = 0; i < 30; ++i) backend.step(world, 1.0 / 60.0);
  CHECK(bodyPos(backend, world, loose).y < -0.5f);
  CHECK(bodyPos(backend, world, loose).x == doctest::Approx(5.0f));
}

namespace {

// v turned by an axis-angle rotation.
SFVec3f turned(const SFRotation &r, const SFVec3f &v) {
  const float n = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
  if (n == 0.0f) return v;
  const float kx = r.x / n, ky = r.y / n, kz = r.z / n;
  const float c = std::cos(r.angle), s = std::sin(r.angle);
  const float dot = kx * v.x + ky * v.y + kz * v.z;
  return SFVec3f{v.x * c + (ky * v.z - kz * v.y) * s + kx * dot * (1 - c),
                 v.y * c + (kz * v.x - kx * v.z) * s + ky * dot * (1 - c),
                 v.z * c + (kx * v.y - ky * v.x) * s + kz * dot * (1 - c)};
}

// A lopsided box on a two-axis joint to the world (axis1 y, axis2 x), set
// turning about both axes at once. Returns the largest |axis1 . axis2| over
// two seconds: the joint must keep the axes perpendicular. Not reversed,
// axis1 rides the box and axis2 the world; reversed, the other way round.
float twoAxisDrift(ConstraintDesc::Kind kind, float cfm, bool reversed) {
  JoltBackend backend;
  WorldHandle world = backend.createWorld(kZero);
  BodyHandle box = backend.addBody(world, ShapeDesc::box(SFVec3f{0.5f, 0.25f, 0.125f}),
                                   MassProperties{1.0f}, false, kZero, kNoRot, kZero,
                                   SFVec3f{2.5f, 1.5f, 0});
  ConstraintDesc d;
  d.kind = kind;
  d.bodyA = box;
  d.axis = SFVec3f{0, 1, 0};
  d.axis2 = SFVec3f{1, 0, 0};
  d.minLimit = -3.14159265f; // a DoubleAxisHinge stop left free
  d.maxLimit = 3.14159265f;
  d.constantForceMix = cfm;
  d.reversed = reversed;
  REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
  float worst = 0.0f;
  for (int i = 0; i < 120; ++i) {
    backend.step(world, 1.0 / 60.0);
    SFVec3f p;
    SFRotation o;
    backend.getBodyTransform(world, box, p, o);
    const float dot = reversed ? turned(o, SFVec3f{1, 0, 0}).y : turned(o, SFVec3f{0, 1, 0}).x;
    worst = std::max(worst, std::fabs(dot));
  }
  return worst;
}

} // namespace

TEST_CASE("Universal and DoubleAxisHinge joints keep axis1 perpendicular to axis2") {
  using K = ConstraintDesc::Kind;
  for (const K kind : {K::Universal, K::DoubleAxisHinge}) {
    for (const bool reversed : {false, true}) {
      const float hard = twoAxisDrift(kind, 0.0f, reversed);
      const float soft = twoAxisDrift(kind, 0.0001f, reversed); // the collection default
      std::fprintf(stderr, "%s%s axis drift: hard %.5f soft %.5f\n",
                   kind == K::Universal ? "Universal" : "DoubleAxisHinge",
                   reversed ? " (reversed)" : "", hard, soft);
      CHECK(hard < 2e-3f);
      CHECK(soft < 2e-3f);
    }
  }
}

TEST_CASE("a spinning wheel on the world stops steering at both axis1 limits") {
  for (const float yawRate : {-2.0f, 2.0f}) {
    CAPTURE(yawRate);
    JoltBackend backend;
    const auto world = backend.createWorld(kZero);
    const auto wheel = backend.addBody(world, ShapeDesc::sphere(0.3f), MassProperties{2.0f},
                                       false, kZero, kNoRot, kZero, {5, yawRate, 0});
    ConstraintDesc d;
    d.kind = ConstraintDesc::Kind::DoubleAxisHinge;
    d.bodyA = wheel;
    d.reversed = true; // axis1 rides the world, axis2 the spinning wheel
    d.axis = {0, 1, 0};
    d.axis2 = {1, 0, 0};
    d.minLimit = -0.2f;
    d.maxLimit = 0.3f;
    REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
    // The axle direction measures steering independently of wheel spin.
    const float limit = yawRate < 0 ? d.minLimit : d.maxLimit;
    for (int i = 0; i < 120; ++i) {
      backend.step(world, kStep);
      SFVec3f p;
      SFRotation q;
      backend.getBodyTransform(world, wheel, p, q);
      const SFVec3f axle = turned(q, d.axis2);
      const float yaw = std::atan2(-axle.z, axle.x);
      REQUIRE(yaw >= d.minLimit - 0.001f);
      REQUIRE(yaw <= d.maxLimit + 0.001f);
      if (i >= 20) REQUIRE(std::fabs(yaw - limit) < 0.001f);
    }
  }
}

TEST_CASE("a DoubleAxisHinge motor1 turns about axis1 as its body carries it") {
  // The box carries axis1 (steering, y) and spins about the world's axis2
  // (x); motor1 turns it about its own y at 1 rad/s whatever the spin.
  JoltBackend backend;
  WorldHandle world = backend.createWorld(kZero);
  BodyHandle box = backend.addBody(world, ShapeDesc::box(SFVec3f{0.5f, 0.5f, 0.5f}),
                                   MassProperties{1.0f}, false, kZero, kNoRot, kZero,
                                   SFVec3f{5, 0, 0});
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::DoubleAxisHinge;
  d.bodyA = box;
  d.axis = SFVec3f{0, 1, 0};
  d.axis2 = SFVec3f{1, 0, 0};
  d.minLimit = -3.14159265f;
  d.maxLimit = 3.14159265f;
  d.motor1Velocity = 1.0f;
  d.motor1MaxTorque = 100.0f;
  REQUIRE(backend.addConstraint(world, d) != kInvalidConstraintHandle);
  for (int i = 0; i < 60; ++i) backend.step(world, 1.0 / 60.0);
  SFVec3f p;
  SFRotation o;
  backend.getBodyTransform(world, box, p, o);
  // After the turn about its own y by phi1 and about the world x by phi2,
  // the box's x axis has world x component cos(phi1).
  const float phi1 = std::acos(std::clamp(turned(o, SFVec3f{1, 0, 0}).x, -1.0f, 1.0f));
  std::fprintf(stderr, "DAH motor1 under spin: phi1 after 1 s = %.3f (expect 1)\n", phi1);
  CHECK(phi1 == doctest::Approx(1.0f).epsilon(0.05));
}

TEST_CASE("native segment cast selects the nearest enabled solid in one world") {
  JoltBackend backend;
  NativePhysics &query = backend.nativePhysics();
  const auto w = backend.createWorld(kZero);
  const auto sphere = ShapeDesc::sphere(1);
  const auto far = backend.addBody(w, sphere, {}, true, {6, 0, 0}, kNoRot, kZero, kZero);
  const auto near = backend.addBody(w, sphere, {}, false, {3, 0, 0}, kNoRot,
                                    {1, 0, 0}, {0, 0, 2});
  auto ghost = sphere;
  ghost.collides = false;
  backend.addBody(w, ghost, {}, false, kZero, kNoRot, kZero, kZero);
  SegmentHit hit;
  const SFVec3f ray{8, 0, 0};
  REQUIRE(query.castSegment(w, kZero, ray, hit));
  CHECK(hit.body == near);
  CHECK(hit.fraction == doctest::Approx(0.25));
  CHECK(hit.position.x == doctest::Approx(2));
  CHECK(hit.normal.x == doctest::Approx(-1));
  CHECK(hit.pointVelocity.x == doctest::Approx(1));
  CHECK(hit.pointVelocity.y == doctest::Approx(-2));
  REQUIRE(query.castSegment(w, kZero, {2, 0, 0}, hit));
  CHECK(hit.fraction == doctest::Approx(1));
  REQUIRE(query.castSegment(w, {3, 0, 0}, ray, hit));
  CHECK(hit.fraction == 0);
  CHECK(hit.normal == kZero);
  REQUIRE(query.castSegment(w, kZero, ray, hit, near));
  CHECK(hit.body == far);
  CHECK(hit.fraction == doctest::Approx(0.625));
  CHECK_FALSE(query.castSegment(w, kZero, {1.99f, 0, 0}, hit));
  CHECK_FALSE(query.castSegment(w, kZero, kZero, hit));
  CHECK_FALSE(query.castSegment(w, {NAN, 0, 0}, ray, hit));
  CHECK_FALSE(query.castSegment(w, kZero, {INFINITY, 0, 0}, hit));
  CHECK_FALSE(query.castSegment(backend.createWorld(kZero), kZero, ray, hit));
  CHECK_FALSE(query.castSegment(0, kZero, ray, hit));
  CHECK_FALSE(NativePhysics{}.castSegment(w, kZero, ray, hit));
  CHECK(hit.body == far);
  CHECK(hit.position.x == doctest::Approx(5));
  backend.setBodyEnabled(w, near, false);
  REQUIRE(query.castSegment(w, kZero, ray, hit));
  CHECK(hit.body == far);
  backend.removeBody(w, far);
  CHECK_FALSE(query.castSegment(w, kZero, ray, hit));
}

TEST_CASE("native segment cast identifies a rotated compound's part") {
  JoltBackend backend;
  const auto w = backend.createWorld(kZero);
  ShapeDesc shape;
  shape.kind = ShapeDesc::Kind::Compound;
  shape.parts = {{ShapeDesc::sphere(1), {-3, 0, 0}}, {ShapeDesc::sphere(1), {3, 0, 0}}};
  const auto body = backend.addBody(w, shape, {}, true, kZero, {0, 0, 1, 1.5707963f},
                                    kZero, kZero);
  SegmentHit hit;
  REQUIRE(backend.nativePhysics().castSegment(w, kZero, {0, 4, 0}, hit));
  CHECK(hit.body == body);
  CHECK(hit.part == 1);
  CHECK(hit.position.y == doctest::Approx(2));
  CHECK(hit.normal.y == doctest::Approx(-1));
}

TEST_CASE("native contact speeds distinguish translation from rotation before resolution") {
  JoltBackend backend;
  for (bool reverse : {false, true}) {
    for (const auto &motion : {std::pair{2.f, 0.f}, {0.f, 3.f}, {2.f, 3.f}, {-1.f, 0.f}}) {
      const float closing = motion.first;
      const float spin = motion.second;
      CAPTURE(reverse);
      CAPTURE(closing);
      CAPTURE(spin);
      const auto w = backend.createWorld(kZero);
      const auto box = ShapeDesc::box({1, 1, 1});
      const auto floor = [&] {
        backend.addBody(w, box, {}, true, {0, -1, 0}, kNoRot, kZero, kZero);
      };
      if (!reverse) floor();
      const auto moving = backend.addBody(w, box, {}, false, {0, 0.99f, 0}, kNoRot,
                                          {0, -closing, 0}, {0, 0, spin});
      if (reverse) floor();
      backend.step(w, 1.0 / 60);
      std::vector<ContactPoint> contacts;
      std::vector<float> speeds;
      REQUIRE(backend.nativePhysics().drainContactsWithLinearSpeeds(w, contacts, speeds));
      REQUIRE(contacts.size() == 1);
      REQUIRE(speeds.size() == contacts.size());
      CHECK(speeds[0] == doctest::Approx(std::max(closing, 0.f)).epsilon(0.002));
      CHECK(contacts[0].approachSpeed ==
            doctest::Approx(std::max(closing + spin, 0.f)).epsilon(0.002));
      if (closing > 0 && spin == 0) {
        SFVec3f linear, angular;
        backend.getBodyVelocity(w, moving, linear, angular);
        CHECK(linear.y > -0.1f);
      }
      backend.drainContacts(w, contacts);
      CHECK(contacts.empty());
      backend.destroyWorld(w);
    }
  }
}

TEST_CASE("native joint contacts require every constraint on the pair to opt in") {
  JoltBackend backend;
  auto &api = backend.nativePhysics();
  const auto w = backend.createWorld(kZero);
  const auto sphere = ShapeDesc::sphere(1);
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::Slider;
  d.axis = {1, 0, 0};
  d.minLimit = 1;
  d.maxLimit = -1; // free translation along X
  d.bodyA = backend.addBody(w, sphere, {}, false, {-1, 0, 0}, kNoRot, kZero, kZero);
  d.bodyB = backend.addBody(w, sphere, {}, true, {1, 0, 0}, kNoRot, kZero, kZero);
  const auto first = backend.addConstraint(w, d);
  const auto check = [&](bool collide) {
    backend.setBodyTransform(w, d.bodyA, {-1, 0, 0}, kNoRot);
    backend.setBodyVelocity(w, d.bodyA, {2, 0, 0}, kZero);
    backend.step(w, 0.01);
    std::vector<ContactPoint> contacts;
    backend.drainContacts(w, contacts);
    CHECK(contacts.empty() == !collide);
    SFVec3f velocity, spin, impulse;
    backend.getBodyVelocity(w, d.bodyA, velocity, spin);
    if (collide) {
      REQUIRE_FALSE(contacts.empty());
      CHECK(contacts[0].impulse > 1);
      CHECK(velocity.x < 0.1f);
    } else {
      CHECK(velocity.x > 1.9f);
    }
    REQUIRE(api.getConstraintImpulse(w, first, impulse));
    CHECK(impulse.x == doctest::Approx(0)); // contact is not joint load
  };
  check(false);
  backend.setBodyActive(w, d.bodyA, false);
  REQUIRE(api.setConstraintContacts(w, first, true));
  CHECK(backend.isBodyActive(w, d.bodyA));
  check(true);
  const auto second = backend.addConstraint(w, d);
  check(false);
  REQUIRE(api.setConstraintContacts(w, second, true));
  check(true);
  REQUIRE(backend.updateConstraint(w, first, d));
  REQUIRE(backend.replaceConstraint(w, second, d));
  check(true);
  REQUIRE(api.setConstraintContacts(w, second, false));
  check(false);
  backend.removeConstraint(w, second);
  check(true);
  const auto third = backend.addConstraint(w, d);
  check(false);
  backend.removeConstraint(w, third);
  check(true);
}

TEST_CASE("native joint reactions report solved impulses only, with body A sign") {
  JoltBackend backend;
  NativePhysics &api = backend.nativePhysics();
  for (int support : {0, 1, 2}) {
    CAPTURE(support);
    const auto w = backend.createWorld(kZero);
    const auto sphere = ShapeDesc::sphere(0.5f);
    const auto moving = backend.addBody(w, sphere, {}, false, kZero, kNoRot, kZero, kZero);
    ConstraintDesc d;
    d.bodyA = moving;
    if (support) d.bodyB = backend.addBody(w, sphere, {}, true, kZero, kNoRot, kZero, kZero);
    if (support == 2) std::swap(d.bodyA, d.bodyB);
    const auto joint = backend.addConstraint(w, d);
    SFVec3f impulse{11, 0, 0};
    CHECK_FALSE(NativePhysics{}.getConstraintImpulse(w, joint, impulse));
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    CHECK(impulse.x == 11);
    if (!support) CHECK_FALSE(api.setConstraintContacts(w, joint, true));
    for (int i = 0; i < 3; ++i) {
      backend.applyForce(w, moving, {0, -100, 0}, kZero);
      backend.step(w, 0.01);
      REQUIRE(api.getConstraintImpulse(w, joint, impulse));
      CHECK(impulse.y == doctest::Approx(support == 2 ? -1 : 1).epsilon(0.002));
    }
    backend.setBodyActive(w, moving, false);
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    backend.step(w, 0.01);
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    backend.setBodyActive(w, moving, true);
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    backend.step(w, 0.01);
    REQUIRE(api.getConstraintImpulse(w, joint, impulse));
    CHECK(std::abs(impulse.y) < 0.001f);
    backend.setBodyEnabled(w, moving, false);
    backend.step(w, 0.01);
    backend.setBodyEnabled(w, moving, true);
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    backend.step(w, 0.01);
    REQUIRE(api.getConstraintImpulse(w, joint, impulse));
    REQUIRE(backend.updateConstraint(w, joint, d));
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    backend.step(w, 0.01);
    REQUIRE(api.getConstraintImpulse(w, joint, impulse));
    REQUIRE(backend.replaceConstraint(w, joint, d));
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    backend.removeConstraint(w, joint);
    CHECK_FALSE(api.getConstraintImpulse(w, joint, impulse));
    const auto fresh = backend.addConstraint(w, d);
    CHECK_FALSE(api.getConstraintImpulse(w, fresh, impulse));
    backend.destroyWorld(w);
  }
}

TEST_CASE("native slider reaction includes its linear stop") {
  JoltBackend backend;
  const auto w = backend.createWorld(kZero);
  ConstraintDesc d;
  d.kind = ConstraintDesc::Kind::Slider;
  d.bodyA = backend.addBody(w, ShapeDesc::sphere(1), {}, false, kZero, kNoRot,
                            {0, 3, 0}, kZero);
  const auto joint = backend.addConstraint(w, d);
  backend.step(w, 0.01);
  SFVec3f impulse;
  REQUIRE(backend.nativePhysics().getConstraintImpulse(w, joint, impulse));
  CHECK(impulse.y == doctest::Approx(-3));
}

TEST_CASE("native grouped joint reactions transmit a load through a chain") {
  JoltBackend backend;
  const auto w = backend.createWorld(kZero);
  const auto sphere = ShapeDesc::sphere(0.25f);
  ConstraintDesc top;
  top.bodyA = backend.addBody(w, sphere, {}, false, kZero, kNoRot, kZero, kZero);
  ConstraintDesc bottom;
  bottom.bodyA = backend.addBody(w, sphere, {}, false, {0, -1, 0}, kNoRot, kZero, kZero);
  bottom.bodyB = top.bodyA;
  const auto a = backend.addConstraint(w, top);
  const auto b = backend.addConstraint(w, bottom);
  backend.applyForce(w, bottom.bodyA, {0, -50, 0}, kZero);
  backend.step(w, 0.02);
  for (auto handle : {a, b}) {
    SFVec3f impulse;
    REQUIRE(backend.nativePhysics().getConstraintImpulse(w, handle, impulse));
    CHECK(impulse.y == doctest::Approx(1).epsilon(0.002));
  }
}

TEST_CASE("native linear speeds include kinematic motion and share the ordinary drain") {
  JoltBackend backend;
  const auto w = backend.createWorld(kZero);
  const auto sphere = ShapeDesc::sphere(1);
  const auto fixed = backend.addBody(w, sphere, {}, true, kZero, kNoRot, kZero, kZero);
  backend.addBody(w, sphere, {}, false, {2, 0, 0}, kNoRot, kZero, kZero);
  backend.setKinematicTarget(w, fixed, {0.03f, 0, 0}, kNoRot, 0.01);
  backend.step(w, 0.01);
  std::vector<ContactPoint> contacts;
  std::vector<float> speeds;
  auto &api = backend.nativePhysics();
  REQUIRE(api.drainContactsWithLinearSpeeds(w, contacts, speeds));
  REQUIRE(contacts.size() == 1);
  REQUIRE(speeds.size() == 1);
  CHECK(speeds[0] == doctest::Approx(3));
  CHECK_FALSE(api.drainContactsWithLinearSpeeds(0, contacts, speeds));
  CHECK(speeds.size() == 1);
  backend.step(w, 0.01);
  backend.drainContacts(w, contacts);
  REQUIRE(api.drainContactsWithLinearSpeeds(w, contacts, speeds));
  CHECK(contacts.empty());
  CHECK(speeds.empty());
}

TEST_CASE("native segment cast resolves small distant spheres before selecting the nearest body") {
  JoltBackend backend;
  auto &api = backend.nativePhysics();
  for (float scale : {1.f, 0.125f, 128.f}) {
    CAPTURE(scale);
    const auto w = backend.createWorld(kZero);
    const float center = 100 * scale, radius = 0.01f * scale;
    const auto sphere = backend.addBody(w, ShapeDesc::sphere(radius), {}, true,
                                        {center, 0, 0}, kNoRot, kZero, kZero);
    const SFVec3f ray{2 * center, 0, 0};
    SegmentHit hit;
    REQUIRE(api.castSegment(w, kZero, ray, hit));
    CHECK(hit.body == sphere);
    CHECK(std::abs(hit.position.x - (center - radius)) < radius * 0.002f);
    CHECK(hit.normal.x == doctest::Approx(-1));
    CHECK(hit.normal.y == doctest::Approx(0));
    CHECK_FALSE(api.castSegment(w, {0, radius * 1.01f, 0}, ray, hit));
    REQUIRE(api.castSegment(w, {0, radius * 0.6f, 0}, ray, hit));
    CHECK(hit.normal.x == doctest::Approx(-0.8));
    CHECK(hit.normal.y == doctest::Approx(0.6));
    const auto box = backend.addBody(w, ShapeDesc::box({scale, scale, scale}), {}, true,
                                    {center + scale - radius / 2, 0, 0}, kNoRot, kZero, kZero);
    REQUIRE(api.castSegment(w, kZero, ray, hit));
    CHECK(hit.body == sphere);
    REQUIRE(api.castSegment(w, kZero, ray, hit, sphere));
    CHECK(hit.body == box);
    backend.destroyWorld(w);
  }
}

TEST_CASE("native segment cast retains sphere detail at large coordinates and inside compounds") {
  JoltBackend backend;
  const auto w = backend.createWorld(kZero);
  auto &api = backend.nativePhysics();
  SegmentHit hit;
  // The returned float world point rounds to the centre. Its normal and
  // angular velocity contribution still depend on the physical radius.
  const auto small = backend.addBody(w, ShapeDesc::sphere(0.01f), {}, false,
                                     {1000000, 0, 0}, kNoRot, kZero, {0, 0, 2});
  REQUIRE(api.castSegment(w, {1000100, 0, 0}, {-200, 0, 0}, hit));
  CHECK(hit.body == small);
  CHECK(hit.normal.x == doctest::Approx(1));
  CHECK(hit.pointVelocity.y == doctest::Approx(0.02));

  ShapeDesc compound;
  compound.kind = ShapeDesc::Kind::Compound;
  compound.parts = {{ShapeDesc::box({1, 1, 1}), {0.995f, 0, 0}},
                    {ShapeDesc::sphere(0.01f), {0, 0, 0}}};
  const auto mixed = backend.addBody(w, compound, {}, true, {100, 0, 0}, kNoRot, kZero, kZero);
  REQUIRE(api.castSegment(w, kZero, {200, 0, 0}, hit));
  CHECK(hit.body == mixed);
  CHECK(hit.part == 1);
  CHECK(hit.normal.x == doctest::Approx(-1));
  CHECK_FALSE(api.castSegment(w, kZero, {99.989f, 0, 0}, hit));
  REQUIRE(api.castSegment(w, {0, 0.01f, 0}, {200, 0, 0}, hit));
  CHECK(hit.part == 0); // box starts before the tangent
}

TEST_CASE("native segment cast distinguishes an exact tangent from adjacent sphere radii") {
  JoltBackend backend;
  auto &api = backend.nativePhysics();
  // Powers of two preserve the 3:4:5 construction exactly in float.
  for (float scale : {1.f, 1.f / 1024, 4096.f}) {
    for (float length : {1.f, 1024.f}) {
      CAPTURE(scale);
      CAPTURE(length);
      const auto w = backend.createWorld(kZero);
      const SFVec3f ray{141 * scale * length, 188 * scale * length, 0};
      const auto addSphere = [&](float radius) {
        return backend.addBody(w, ShapeDesc::sphere(radius), {}, true,
                               {5 * scale, 15 * scale, 0}, kNoRot, kZero, kZero);
      };
      const float radius = 5 * scale;
      const auto tangent = addSphere(radius);
      SegmentHit hit;
      REQUIRE(api.castSegment(w, kZero, ray, hit));
      CHECK(hit.body == tangent);
      CHECK(hit.position.x == doctest::Approx(9 * scale));
      CHECK(hit.position.y == doctest::Approx(12 * scale));
      CHECK(hit.normal.x == doctest::Approx(0.8f));
      CHECK(hit.normal.y == doctest::Approx(-0.6f));

      const auto behind = backend.addBody(w, ShapeDesc::box({scale, scale, scale}), {}, true,
                                           {10.125f * scale, 13 * scale, 0}, kNoRot, kZero, kZero);
      REQUIRE(api.castSegment(w, kZero, ray, hit));
      CHECK(hit.body == tangent);
      backend.removeBody(w, tangent);
      const auto miss = addSphere(std::nextafter(radius, 0.f));
      CHECK_FALSE(api.castSegment(w, kZero, ray, hit, behind));
      CHECK(hit.body == tangent);
      REQUIRE(api.castSegment(w, kZero, ray, hit));
      CHECK(hit.body == behind);
      backend.removeBody(w, miss);
      const auto inside = addSphere(std::nextafter(radius, 2 * radius));
      REQUIRE(api.castSegment(w, kZero, ray, hit));
      CHECK(hit.body == inside);
      CHECK(hit.position.x < 9 * scale);
      backend.destroyWorld(w);
    }
  }
}
