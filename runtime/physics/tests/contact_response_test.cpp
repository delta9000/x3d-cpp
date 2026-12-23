// contact_response_test.cpp — ungated test that PhysicsSystem honours
// CollisionCollection.appliedParameters when forwarding friction/bounce to
// setContactResponse and the contact softness to setContactSoftness. §37:
// FRICTION_COEFFICIENT-2 gates frictionCoefficients; BOUNCE gates bounce
// (default ["BOUNCE"]); CONSTANT_FORCE / ERROR_REDUCTION select the
// collider's softness over the collection's constantForceMix / errorCorrection,
// capped by the collection's maxCorrectionSpeed.
// The selector gates, not the value (an explicit selection with value 0 still
// overrides; no selection leaves the engine default untouched). No engine.
#include "doctest/doctest.h"
#include "PhysicsSystem.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/core/X3Denums.hpp"

#include <cstdio>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

// Records the last setContactResponse and setContactSoftness args.
class RecordingBackend : public PhysicsBackend {
public:
  bool called = false;
  float friction = -99.0f, restitution = -99.0f;
  int softnessCalls = 0;
  ContactSoftness softness{-99.0f, -99.0f, -99.0f};
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &, bool,
                     const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override { return ++h_; }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override { return 1; }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &, const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &l, SFVec3f &a) const override { l = {0,0,0}; a = {0,0,0}; }
  void step(WorldHandle, double) override {}
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p, SFRotation &o) const override { p = {0,0,0}; o = {0,0,1,0}; }
  void setContactResponse(WorldHandle, float f, float r) override {
    called = true; friction = f; restitution = r;
  }
  int surfaceCalls = 0;
  ContactSurface surface;
  void setContactSurface(WorldHandle, const ContactSurface &s) override {
    ++surfaceCalls; surface = s;
  }
  void setContactSoftness(WorldHandle, const ContactSoftness &s) override {
    ++softnessCalls; softness = s;
  }
private:
  BodyHandle h_ = 0;
};

// One-body collection whose collider is a CollisionCollection configured with
// the given appliedParameters, frictionCoefficients, and bounce.
static std::shared_ptr<RigidBodyCollection>
makeColl(const std::vector<AppliedParametersChoices> &ap, SFVec2f fc, float bounce) {
  auto box = std::make_shared<Box>(); box->setSizeUnchecked(SFVec3f{1, 1, 1});
  auto shp = std::make_shared<Shape>();
  shp->setGeometry(std::static_pointer_cast<X3DNode>(box));
  auto coll = std::make_shared<CollidableShape>();
  coll->setShapeUnchecked(std::static_pointer_cast<X3DNode>(shp));
  auto body = std::make_shared<RigidBody>();
  body->setGeometry(MFNode{std::static_pointer_cast<X3DNode>(coll)});
  auto cc = std::make_shared<CollisionCollection>();
  cc->setAppliedParameters(ap);
  cc->setFrictionCoefficients(fc);
  cc->setBounce(bounce);
  auto rbc = std::make_shared<RigidBodyCollection>();
  rbc->setBodies(MFNode{std::static_pointer_cast<X3DNode>(body)});
  rbc->setColliderUnchecked(std::static_pointer_cast<X3DNode>(cc));
  return rbc;
}

TEST_CASE("FRICTION_COEFFICIENT-2 selects friction only") {
  // FRICTION_COEFFICIENT_2 selected, frictionCoefficients (1,1), bounce 0.
  // Selector present -> frictionCoefficients.x applied; BOUNCE not selected -> restitution unset.
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem sys(backend);
  X3DExecutionContext ctx;
  auto rbc = makeColl(
      std::vector<AppliedParametersChoices>{AppliedParametersChoices::FRICTION_COEFFICIENT_2},
      SFVec2f{1.0f, 1.0f}, 0.0f);
  sys.attach(rbc.get(), ctx);
  CHECK_MESSAGE((backend->called), "setContactResponse called (friction selector)");
  CHECK_MESSAGE((backend->friction == 1.0f),
                "FRICTION_COEFFICIENT-2 selector -> frictionCoefficients.x forwarded");
  CHECK_MESSAGE((backend->restitution < 0.0f), "no BOUNCE selector -> restitution unset (-1)");
}

TEST_CASE("BOUNCE selects restitution only") {
  // BOUNCE selected, frictionCoefficients (0,0), bounce 0.8.
  // Selector present -> bounce applied; FRICTION_COEFFICIENT-2 not selected -> friction unset.
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem sys(backend);
  X3DExecutionContext ctx;
  auto rbc = makeColl(
      std::vector<AppliedParametersChoices>{AppliedParametersChoices::BOUNCE},
      SFVec2f{0.0f, 0.0f}, 0.8f);
  sys.attach(rbc.get(), ctx);
  CHECK_MESSAGE((backend->friction < 0.0f),
                "no FRICTION_COEFFICIENT-2 selector -> friction unset (-1)");
  CHECK_MESSAGE((backend->restitution == 0.8f),
                "BOUNCE selector -> bounce forwarded as restitution");
}

TEST_CASE("default selector applies an explicit zero bounce") {
  // default selector {BOUNCE}, bounce = 0.
  // BOUNCE present -> restitution = bounce = 0 (explicit zero, not -1);
  // no FRICTION_COEFFICIENT-2 -> friction unset.
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem sys(backend);
  X3DExecutionContext ctx;
  auto rbc = makeColl(
      std::vector<AppliedParametersChoices>{AppliedParametersChoices::BOUNCE},
      SFVec2f{0.0f, 0.0f}, 0.0f);
  sys.attach(rbc.get(), ctx);
  CHECK_MESSAGE((backend->friction < 0.0f), "default selector (BOUNCE only) -> friction unset");
  CHECK_MESSAGE((backend->restitution == 0.0f),
                "BOUNCE selector with bounce=0 -> restitution=0 (explicit, not -1)");
}

TEST_CASE("empty appliedParameters leaves both unset") {
  // explicit empty appliedParameters {}.
  // Neither selector -> both unset (-1).
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem sys(backend);
  X3DExecutionContext ctx;
  auto rbc = makeColl(
      std::vector<AppliedParametersChoices>{},
      SFVec2f{0.0f, 0.0f}, 0.0f);
  sys.attach(rbc.get(), ctx);
  CHECK_MESSAGE((backend->friction < 0.0f && backend->restitution < 0.0f),
                "empty appliedParameters -> both unset (-1)");
}

TEST_CASE("the selector gates, not the value") {
  // selector gates, not the value: {} but frictionCoefficients (1,1).
  // No FRICTION_COEFFICIENT-2 selector -> friction not applied despite non-zero value.
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem sys(backend);
  X3DExecutionContext ctx;
  auto rbc = makeColl(
      std::vector<AppliedParametersChoices>{},
      SFVec2f{1.0f, 1.0f}, 0.0f);
  sys.attach(rbc.get(), ctx);
  CHECK_MESSAGE((backend->friction < 0.0f),
                "SELECTOR gates (not value): no FRICTION_COEFFICIENT-2 -> friction unset even when coefficients non-zero");
}

TEST_CASE("surface speed, slip and the second friction coefficient are selected one by one") {
  using enum AppliedParametersChoices;
  auto backend = std::make_shared<RecordingBackend>();
  auto sys = std::make_shared<PhysicsSystem>(backend);
  X3DExecutionContext ctx;
  auto rbc = makeColl({BOUNCE}, SFVec2f{0.5f, 0.25f}, 0.0f);
  auto *cc = dynamic_cast<CollisionCollection *>(rbc->getCollider().get());
  REQUIRE(cc != nullptr);
  cc->setSurfaceSpeed(SFVec2f{2, 3});
  cc->setSlipFactors(SFVec2f{0.1f, 0.2f});
  sys->attach(rbc.get(), ctx);
  ctx.addSystem(sys);
  CHECK(backend->surfaceCalls == 0);

  double t = 0.0;
  auto select = [&](std::vector<AppliedParametersChoices> ap) {
    cc->setAppliedParameters(ap);
    ctx.tick(t += 1.0 / 60.0 + 1e-9);
    ctx.tick(t += 1.0 / 60.0 + 1e-9);
    return backend->surface;
  };
  CHECK(select({SPEED_1}) == ContactSurface{{2, 0}, {0, 0}, -1.0f});
  CHECK(select({SPEED_2, SLIP_1}) == ContactSurface{{0, 3}, {0.1f, 0}, -1.0f});
  CHECK(select({SLIP_2}) == ContactSurface{{0, 0}, {0, 0.2f}, -1.0f});
  CHECK(select({FRICTION_COEFFICIENT_2}) == ContactSurface{{0, 0}, {0, 0}, 0.25f});
  CHECK(backend->surfaceCalls == 4);
  cc->setFrictionCoefficients(SFVec2f{0.5f, 0.5f});
  CHECK(select({FRICTION_COEFFICIENT_2}) == ContactSurface{});
  CHECK(backend->surfaceCalls == 5);
}

TEST_CASE("contact softness: the collection's unless the collider selects its own") {
  auto backend = std::make_shared<RecordingBackend>();
  auto sys = std::make_shared<PhysicsSystem>(backend);
  X3DExecutionContext ctx;
  auto rbc = makeColl(std::vector<AppliedParametersChoices>{AppliedParametersChoices::BOUNCE},
                      SFVec2f{0.0f, 0.0f}, 0.0f);
  rbc->setConstantForceMix(0.02f);
  rbc->setErrorCorrection(0.6f);
  auto *cc = dynamic_cast<CollisionCollection *>(rbc->getCollider().get());
  REQUIRE(cc != nullptr);
  cc->setSoftnessConstantForceMix(0.5f);
  cc->setSoftnessErrorCorrection(0.3f);
  sys->attach(rbc.get(), ctx);
  ctx.addSystem(sys);
  CHECK(backend->softnessCalls == 1);
  CHECK(backend->softness.constantForceMix == 0.02f);
  CHECK(backend->softness.errorCorrection == 0.6f);
  CHECK(backend->softness.maxCorrectionSpeed == -1.0f);

  // A run-time selection reaches the engine before the next step.
  cc->setAppliedParameters(std::vector<AppliedParametersChoices>{
      AppliedParametersChoices::CONSTANT_FORCE, AppliedParametersChoices::ERROR_REDUCTION});
  ctx.tick(0.0);
  ctx.tick(1.0 / 60.0 + 1e-9);
  CHECK(backend->softnessCalls == 2);
  CHECK(backend->softness.constantForceMix == 0.5f);
  CHECK(backend->softness.errorCorrection == 0.3f);

  // Unchanged values are not sent again; a collection write is.
  ctx.tick(2.0 / 60.0 + 1e-9);
  CHECK(backend->softnessCalls == 2);
  cc->setAppliedParameters(std::vector<AppliedParametersChoices>{});
  rbc->setConstantForceMix(0.0f);
  ctx.tick(3.0 / 60.0 + 1e-9);
  CHECK(backend->softnessCalls == 3);
  CHECK(backend->softness.constantForceMix == 0.0f);
  CHECK(backend->softness.errorCorrection == 0.6f);

  // The collection's maxCorrectionSpeed caps the correction.
  rbc->setMaxCorrectionSpeed(2.0f);
  ctx.tick(4.0 / 60.0 + 1e-9);
  CHECK(backend->softnessCalls == 4);
  CHECK(backend->softness.maxCorrectionSpeed == 2.0f);
}
