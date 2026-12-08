// §37 solver fields retain backend defaults unless authored off their X3D defaults.
// A recording backend checks which settings cross the PhysicsSystem boundary.
#include "doctest/doctest.h"
#include "PhysicsSystem.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

// A backend that records every setSolverSettings() call and no-ops the rest.
class RecordingBackend : public PhysicsBackend {
public:
  struct Call {
    WorldHandle world;
    SolverSettings settings;
  };
  std::vector<Call> solverCalls;

  WorldHandle createWorld(const SFVec3f &) override { return ++nextWorld_; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &,
                     bool, const SFVec3f &, const SFRotation &, const SFVec3f &,
                     const SFVec3f &) override {
    return ++nextBody_;
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override {
    return kInvalidConstraintHandle;
  }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &,
                  const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float factor) override {
    gravityFactors.push_back(factor);
  }
  void setGravity(WorldHandle, const SFVec3f &gravity) override { gravities.push_back(gravity); }
  void setContactResponse(WorldHandle, float friction, float restitution) override {
    responses.emplace_back(friction, restitution);
  }
  bool rebuildBody(WorldHandle, BodyHandle, const ShapeDesc &, const MassProperties &mass,
                   bool fixed) override {
    rebuilds.push_back({mass, fixed});
    return true;
  }
  void setBodyEnabled(WorldHandle, BodyHandle, bool enabled) override {
    enables.push_back(enabled);
  }
  void setBodyTransform(WorldHandle, BodyHandle, const SFVec3f &pos,
                        const SFRotation &) override {
    transforms.push_back(pos);
  }
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &lin,
                       SFVec3f &ang) const override {
    lin = SFVec3f{0, 0, 0};
    ang = SFVec3f{0, 0, 0};
  }
  void step(WorldHandle, double) override {}
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &,
                        SFRotation &) const override {}
  void setSolverSettings(WorldHandle world,
                         const SolverSettings &settings) override {
    solverCalls.push_back({world, settings});
  }
  void destroyWorld(WorldHandle world) override { destroyed.push_back(world); }
  void removeBody(WorldHandle world, BodyHandle body) override {
    removed.emplace_back(world, body);
  }
  std::vector<WorldHandle> destroyed;
  std::vector<std::pair<WorldHandle, BodyHandle>> removed;
  struct Rebuild {
    MassProperties mass;
    bool fixed;
  };
  std::vector<float> gravityFactors;
  std::vector<SFVec3f> gravities;
  std::vector<std::pair<float, float>> responses;
  std::vector<Rebuild> rebuilds;
  std::vector<bool> enables;
  std::vector<SFVec3f> transforms;

private:
  WorldHandle nextWorld_ = 0;
  BodyHandle nextBody_ = 0;
};

static std::shared_ptr<RigidBodyCollection> makeCollection() {
  auto box = std::make_shared<Box>();
  box->setSizeUnchecked(SFVec3f{1, 1, 1});
  auto shape = std::make_shared<Shape>();
  shape->setGeometry(std::static_pointer_cast<X3DNode>(box));
  auto collidable = std::make_shared<CollidableShape>();
  collidable->setShapeUnchecked(std::static_pointer_cast<X3DNode>(shape));
  auto body = std::make_shared<RigidBody>();
  body->setMass(1.0f);
  body->setPosition(SFVec3f{0, 10, 0});
  body->setGeometry(MFNode{std::static_pointer_cast<X3DNode>(collidable)});
  auto collection = std::make_shared<RigidBodyCollection>();
  collection->setBodies(MFNode{std::static_pointer_cast<X3DNode>(body)});
  return collection;
}

TEST_CASE("§37 defaults leave every solver field at its sentinel") {
  // (a) §37 defaults: every solver field is left at its sentinel.
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem physics(backend);
  X3DExecutionContext ctx;
  auto collection = makeCollection();
  physics.attach(collection.get(), ctx);

  CHECK_MESSAGE((backend->solverCalls.size() == 1), "solver settings delivered once on attach");
  if (!backend->solverCalls.empty()) {
    const SolverSettings &s = backend->solverCalls.front().settings;
    std::fprintf(stderr,
                 "defaults -> iterations=%d errorCorrection=%g thickness=%g "
                 "maxCorrectionSpeed=%g\n",
                 s.velocityIterations, s.errorCorrection,
                 s.contactSurfaceThickness, s.maxCorrectionSpeed);
    CHECK_MESSAGE((s.velocityIterations == 0),
                  "default iterations leaves the sentinel (engine default untouched)");
    CHECK_MESSAGE((s.errorCorrection < 0.0f), "default errorCorrection leaves the sentinel");
    CHECK_MESSAGE((s.contactSurfaceThickness < 0.0f),
                  "default contactSurfaceThickness leaves the sentinel");
    CHECK_MESSAGE((s.maxCorrectionSpeed < 0.0f),
                  "default maxCorrectionSpeed leaves the sentinel");
  }
}

TEST_CASE("authored non-default solver values cross the seam verbatim") {
  // (b) authored non-default values cross the seam verbatim.
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem physics(backend);
  X3DExecutionContext ctx;
  auto collection = makeCollection();
  collection->setIterations(25);
  collection->setErrorCorrection(0.5f);
  collection->setContactSurfaceThickness(0.03f);
  collection->setMaxCorrectionSpeed(5.0f);
  // No engine mapping — must not change anything on the seam.
  collection->setConstantForceMix(0.2f);
  collection->setPreferAccuracy(true);
  physics.attach(collection.get(), ctx);

  CHECK_MESSAGE((backend->solverCalls.size() == 1), "solver settings delivered once on attach");
  if (!backend->solverCalls.empty()) {
    const SolverSettings &s = backend->solverCalls.front().settings;
    std::fprintf(stderr,
                 "authored -> iterations=%d errorCorrection=%g thickness=%g "
                 "maxCorrectionSpeed=%g\n",
                 s.velocityIterations, s.errorCorrection,
                 s.contactSurfaceThickness, s.maxCorrectionSpeed);
    CHECK_MESSAGE((s.velocityIterations == 25), "authored iterations crosses the seam");
    CHECK_MESSAGE((std::fabs(s.errorCorrection - 0.5f) < 1e-6f),
                  "authored errorCorrection crosses the seam");
    CHECK_MESSAGE((std::fabs(s.contactSurfaceThickness - 0.03f) < 1e-6f),
                  "authored contactSurfaceThickness crosses the seam");
    CHECK_MESSAGE((std::fabs(s.maxCorrectionSpeed - 5.0f) < 1e-6f),
                  "authored maxCorrectionSpeed crosses the seam");
  }
}

TEST_CASE("§37 detaching a body removes it from the engine; detaching a collection destroys its world") {
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem physics(backend);
  X3DExecutionContext ctx;
  auto collection = makeCollection();
  physics.attach(collection.get(), ctx);
  REQUIRE(physics.bodyCount() == 1);
  auto *body = collection->getBodies().front().get();
  physics.detach(body, ctx);
  CHECK(physics.bodyCount() == 0);
  REQUIRE(backend->removed.size() == 1);
  CHECK(backend->removed[0] == std::pair<WorldHandle, BodyHandle>{1, 1});
  CHECK(backend->destroyed.empty());
  physics.detach(collection.get(), ctx);
  CHECK(backend->destroyed == std::vector<WorldHandle>{1});
  CHECK(backend->removed.size() == 1); // the world goes whole; no per-body removal
}

TEST_CASE("§37.4.10, §37.4.11 run-time body and collection changes reach the engine before the next step") {
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem physics(backend);
  X3DExecutionContext ctx;
  auto collection = makeCollection();
  auto collider = std::make_shared<CollisionCollection>();
  collection->setColliderUnchecked(std::static_pointer_cast<X3DNode>(collider));
  auto body = std::dynamic_pointer_cast<RigidBody>(collection->getBodies().front());
  physics.attach(collection.get(), ctx);
  REQUIRE(backend->solverCalls.size() == 1);
  REQUIRE(backend->responses.size() == 1);
  CHECK(backend->responses[0] == std::pair{-1.0f, 0.0f}); // BOUNCE selected, bounce 0
  CHECK(backend->gravityFactors == std::vector<float>{1.0f});

  // Unchanged fields send nothing again.
  physics.step(0.0, ctx);
  physics.step(1.0 / 60.0, ctx);
  CHECK(backend->solverCalls.size() == 1);
  CHECK(backend->responses.size() == 1);
  CHECK(backend->gravities.empty());
  CHECK(backend->rebuilds.empty());
  CHECK(backend->enables.empty());

  collection->setGravity(SFVec3f{0, -1, 0});
  collection->setIterations(20);
  collider->setBounce(0.5f);
  body->setFixed(true);
  body->setMass(3.0f);
  body->setUseGlobalGravity(false);
  body->setEnabled(false);
  physics.step(2.0 / 60.0, ctx);
  REQUIRE(backend->gravities.size() == 1);
  CHECK(backend->gravities[0].y == -1.0f);
  REQUIRE(backend->solverCalls.size() == 2);
  CHECK(backend->solverCalls[1].settings.velocityIterations == 20);
  REQUIRE(backend->responses.size() == 2);
  CHECK(backend->responses[1] == std::pair{-1.0f, 0.5f});
  REQUIRE(backend->rebuilds.size() == 1);
  CHECK(backend->rebuilds[0].fixed);
  CHECK(backend->rebuilds[0].mass.mass == 3.0f);
  CHECK(backend->gravityFactors.back() == 0.0f);
  CHECK(backend->enables == std::vector<bool>{false});
  CHECK(physics.bodyCount() == 0);
  CHECK_FALSE(physics.bodyState(*body).has_value());

  // Enabled again, the body starts from its fields.
  body->setEnabled(true);
  body->setPosition(SFVec3f{1, 2, 3});
  physics.step(3.0 / 60.0, ctx);
  CHECK(backend->enables == std::vector<bool>{false, true});
  REQUIRE_FALSE(backend->transforms.empty());
  CHECK(backend->transforms.back() == SFVec3f{1, 2, 3});
  CHECK(physics.bodyCount() == 1);
  CHECK(backend->rebuilds.size() == 1);
}

TEST_CASE("§37.4.10 a body authored with enabled FALSE waits out of the simulation") {
  auto backend = std::make_shared<RecordingBackend>();
  PhysicsSystem physics(backend);
  X3DExecutionContext ctx;
  auto collection = makeCollection();
  auto body = std::dynamic_pointer_cast<RigidBody>(collection->getBodies().front());
  body->setEnabled(false);
  physics.attach(collection.get(), ctx);
  CHECK(backend->enables == std::vector<bool>{false});
  CHECK(physics.bodyCount() == 0);
  body->setEnabled(true);
  physics.step(0.0, ctx);
  physics.step(1.0 / 60.0, ctx);
  CHECK(backend->enables == std::vector<bool>{false, true});
  CHECK(physics.bodyCount() == 1);
}
