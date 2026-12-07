// contact_solver_test.cpp — §37.4.11 set_contacts without an engine: the
// Contact appliedParameters settlement, the impulse solve against a scripted
// backend, and PhysicsSystem's set_contacts wiring.
#include "doctest/doctest.h"
#include "ContactSolver.hpp"
#include "PhysicsSystem.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/core/X3Denums.hpp"
#include "x3d/nodes/Contact.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"

#include <any>
#include <cmath>
#include <map>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {

using AP = AppliedParametersChoices;

// Point-mass-like bodies (unit inverse inertia) whose impulses are recorded
// and applied to their velocities.
class ImpulseBackend : public PhysicsBackend {
public:
  std::map<BodyHandle, BodyDynamics> bodies;
  std::map<BodyHandle, std::pair<SFVec3f, SFVec3f>> impulses;
  int steps = 0;

  BodyHandle add(SFVec3f com, SFVec3f velocity, float inverseMass) {
    BodyDynamics d;
    d.centerOfMass = com;
    d.linearVelocity = velocity;
    d.inverseMass = inverseMass;
    for (int i = 0; i < 3; ++i) d.inverseInertia.matrix[i][i] = inverseMass;
    const BodyHandle h = bodies.size() + 1;
    bodies[h] = d;
    return h;
  }

  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &, bool fixed,
                     const SFVec3f &pos, const SFRotation &, const SFVec3f &lin,
                     const SFVec3f &) override {
    return add(pos, lin, fixed ? 0.0f : 1.0f);
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override { return 1; }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &, const SFVec3f &) override {}
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void getBodyVelocity(WorldHandle, BodyHandle b, SFVec3f &l, SFVec3f &a) const override {
    l = bodies.at(b).linearVelocity;
    a = bodies.at(b).angularVelocity;
  }
  void step(WorldHandle, double) override { ++steps; }
  void getBodyTransform(WorldHandle, BodyHandle b, SFVec3f &p, SFRotation &o) const override {
    p = bodies.at(b).centerOfMass;
    o = {0, 0, 1, 0};
  }
  bool getBodyDynamics(WorldHandle, BodyHandle b, BodyDynamics &out) const override {
    auto it = bodies.find(b);
    if (it == bodies.end()) return false;
    out = it->second;
    return true;
  }
  void applyImpulse(WorldHandle, BodyHandle b, const SFVec3f &lin, const SFVec3f &ang) override {
    auto &[l, a] = impulses[b];
    l = SFVec3f{l.x + lin.x, l.y + lin.y, l.z + lin.z};
    a = SFVec3f{a.x + ang.x, a.y + ang.y, a.z + ang.z};
    BodyDynamics &d = bodies[b];
    d.linearVelocity.x += d.inverseMass * lin.x;
    d.linearVelocity.y += d.inverseMass * lin.y;
    d.linearVelocity.z += d.inverseMass * lin.z;
  }
};

ContactConstraint against(BodyHandle body, SFVec3f at) {
  ContactConstraint c;
  c.body1 = body;            // the body ...
  c.normal = {0, -1, 0};     // ... rests on the world below it
  c.position = at;
  c.constantForceMix = 0.0f;
  c.errorCorrection = 0.0f;
  return c;
}

} // namespace

TEST_CASE("contactConstraint settles appliedParameters against the collection") {
  Contact contact;
  RigidBodyCollection collection;
  collection.setConstantForceMix(0.25f);
  collection.setErrorCorrection(0.5f);
  contact.setBounceUnchecked(0.7f);
  contact.setFrictionCoefficientsUnchecked(SFVec2f{0.3f, 0.4f});
  contact.setSurfaceSpeed(SFVec2f{1, 2});
  contact.setSlipCoefficients(SFVec2f{3, 4});
  contact.setSoftnessConstantForceMixUnchecked(0.01f);
  contact.setSoftnessErrorCorrectionUnchecked(0.9f);

  contact.setAppliedParameters({});
  ContactConstraint none = contactConstraint(contact, collection);
  CHECK(none.bounce == 0.0f);
  CHECK(none.friction.x == 0.0f);
  CHECK(none.friction.y == 0.0f);
  CHECK(none.surfaceSpeed.x == 0.0f);
  CHECK(none.slip.y == 0.0f);
  CHECK_FALSE(none.userFriction);
  CHECK(none.constantForceMix == 0.25f);
  CHECK(none.errorCorrection == 0.5f);

  contact.setAppliedParameters({AP::BOUNCE, AP::USER_FRICTION, AP::FRICTION_COEFFICIENT_2,
                                AP::ERROR_REDUCTION, AP::CONSTANT_FORCE, AP::SPEED_2,
                                AP::SLIP_1});
  ContactConstraint all = contactConstraint(contact, collection);
  CHECK(all.bounce == 0.7f);
  CHECK(all.userFriction);
  CHECK(all.friction.x == 0.3f);
  CHECK(all.friction.y == 0.4f);
  CHECK(all.surfaceSpeed.x == 0.0f);
  CHECK(all.surfaceSpeed.y == 2.0f);
  CHECK(all.slip.x == 3.0f);
  CHECK(all.slip.y == 0.0f);
  CHECK(all.constantForceMix == 0.01f);
  CHECK(all.errorCorrection == 0.9f);
}

TEST_CASE("solveContacts stops the approach, bounces past minBounceSpeed, and never pulls") {
  ImpulseBackend backend;
  ContactSolveSettings settings;

  const BodyHandle falling = backend.add({0, 1, 0}, {0, -2, 0}, 1.0f);
  CHECK(solveContacts(backend, 1, {against(falling, {0, 1, 0})}, settings) == 1);
  CHECK(backend.bodies[falling].linearVelocity.y == doctest::Approx(0.0f).epsilon(1e-4));

  const BodyHandle bouncing = backend.add({0, 1, 0}, {0, -2, 0}, 1.0f);
  ContactConstraint bounce = against(bouncing, {0, 1, 0});
  bounce.bounce = 0.5f;
  solveContacts(backend, 1, {bounce}, settings);
  CHECK(backend.bodies[bouncing].linearVelocity.y == doctest::Approx(1.0f).epsilon(1e-4));

  const BodyHandle slow = backend.add({0, 1, 0}, {0, -0.05f, 0}, 1.0f);
  ContactConstraint below = against(slow, {0, 1, 0});
  below.bounce = 0.5f; // 0.05 m/s is under the 0.1 m/s minBounceSpeed
  solveContacts(backend, 1, {below}, settings);
  CHECK(backend.bodies[slow].linearVelocity.y == doctest::Approx(0.0f).epsilon(1e-4));

  const BodyHandle leaving = backend.add({0, 1, 0}, {0, 3, 0}, 1.0f);
  solveContacts(backend, 1, {against(leaving, {0, 1, 0})}, settings);
  CHECK(backend.impulses.count(leaving) == 0);
  CHECK(backend.bodies[leaving].linearVelocity.y == 3.0f);
}

TEST_CASE("solveContacts corrects depth over the frame and caps it at maxCorrectionSpeed") {
  ImpulseBackend backend;
  ContactSolveSettings settings;
  settings.frameTime = 0.5;
  const BodyHandle sunk = backend.add({0, 1, 0}, {0, 0, 0}, 1.0f);
  ContactConstraint c = against(sunk, {0, 1, 0});
  c.depth = 0.2f;
  c.errorCorrection = 0.5f;
  solveContacts(backend, 1, {c}, settings);
  CHECK(backend.bodies[sunk].linearVelocity.y == doctest::Approx(0.2f).epsilon(1e-4));

  const BodyHandle capped = backend.add({0, 1, 0}, {0, 0, 0}, 1.0f);
  c.body1 = capped;
  settings.maxCorrectionSpeed = 0.05f;
  solveContacts(backend, 1, {c}, settings);
  CHECK(backend.bodies[capped].linearVelocity.y == doctest::Approx(0.05f).epsilon(1e-4));
}

TEST_CASE("solveContacts friction is bounded by the Coulomb cone") {
  // A body pressed down at 1 m/s and sliding at 3 m/s: the normal impulse is
  // 1 (unit mass), so mu = 0.5 removes at most 0.5 m/s of slide.
  ImpulseBackend backend;
  ContactSolveSettings settings;
  const BodyHandle b = backend.add({0, 0, 0}, {3, -1, 0}, 1.0f);
  ContactConstraint c = against(b, {0, 0, 0});
  c.friction = {0.5f, 0.5f};
  solveContacts(backend, 1, {c}, settings);
  CHECK(backend.bodies[b].linearVelocity.x == doctest::Approx(2.5f).epsilon(1e-3));

  // USER_FRICTION along z leaves the x slide alone.
  const BodyHandle u = backend.add({0, 0, 0}, {3, -1, 0}, 1.0f);
  c.body1 = u;
  c.userFriction = true;
  c.frictionDirection = {0, 0, 1};
  c.friction = {0.5f, 0.0f};
  solveContacts(backend, 1, {c}, settings);
  CHECK(backend.bodies[u].linearVelocity.x == doctest::Approx(3.0f).epsilon(1e-3));
}

TEST_CASE("solveContacts splits the impulse between two bodies and skips the immovable") {
  ImpulseBackend backend;
  ContactSolveSettings settings;
  // body1 below moving up, body2 above at rest: the normal points up from 1 to 2.
  const BodyHandle lower = backend.add({0, 0, 0}, {0, 2, 0}, 1.0f);
  const BodyHandle upper = backend.add({0, 1, 0}, {0, 0, 0}, 1.0f);
  ContactConstraint c;
  c.body1 = lower;
  c.body2 = upper;
  c.normal = {0, 1, 0};
  c.position = {0, 0.5f, 0};
  c.constantForceMix = 0.0f;
  c.errorCorrection = 0.0f;
  solveContacts(backend, 1, {c}, settings);
  CHECK(backend.bodies[lower].linearVelocity.y == doctest::Approx(1.0f).epsilon(1e-3));
  CHECK(backend.bodies[upper].linearVelocity.y == doctest::Approx(1.0f).epsilon(1e-3));

  const BodyHandle fixedBody = backend.add({0, 0, 0}, {0, -1, 0}, 0.0f);
  CHECK(solveContacts(backend, 1, {against(fixedBody, {0, 0, 0})}, settings) == 0);
  ContactConstraint world;
  CHECK(solveContacts(backend, 1, {world}, settings) == 0);
  ContactConstraint unknown = against(99, {0, 0, 0});
  CHECK(solveContacts(backend, 1, {unknown}, settings) == 0);
  ContactConstraint degenerate = against(lower, {0, 0, 0});
  degenerate.normal = {0, 0, 0};
  CHECK(solveContacts(backend, 1, {degenerate}, settings) == 0);
}

TEST_CASE("PhysicsSystem applies set_contacts on the next step, then drops them") {
  auto backend = std::make_shared<ImpulseBackend>();
  PhysicsSystem sys(backend);
  X3DExecutionContext ctx;
  auto body = std::make_shared<RigidBody>();
  body->setLinearVelocity(SFVec3f{0, -2, 0});
  auto other = std::make_shared<RigidBody>(); // in no collection: the world
  auto rbc = std::make_shared<RigidBodyCollection>();
  rbc->setBodies(MFNode{body});
  sys.attach(rbc.get(), ctx);
  REQUIRE(sys.bodyCount() == 1);

  auto contact = std::make_shared<Contact>();
  contact->setBody1(body);
  contact->setBody2(other);
  contact->setContactNormal(SFVec3f{0, -1, 0});
  ctx.postEvent(rbc.get(), "set_contacts", std::any(MFNode{contact}));
  ctx.process();
  sys.step(0.0, ctx);
  sys.step(1.0 / 60, ctx);
  CHECK(sys.lastAppliedContactCount() == 1);
  CHECK(backend->impulses.at(1).first.y == doctest::Approx(2.0f).epsilon(1e-3));

  backend->impulses.clear();
  sys.step(2.0 / 60, ctx); // the set held for one frame
  CHECK(sys.lastAppliedContactCount() == 0);
  CHECK(backend->impulses.empty());

  sys.detach(rbc.get(), ctx);
  ctx.postEvent(rbc.get(), "set_contacts", std::any(MFNode{contact})); // no handler left
  ctx.process();
}
