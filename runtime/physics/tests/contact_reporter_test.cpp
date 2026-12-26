// contact_reporter_test.cpp — ungated pure-logic tests for the §37 contact-
// reporting bridge (ContactPoint seam struct + ContactReporter). No physics
// engine: synthetic ResolvedContacts + hand-built nodes exercise the translator.
#include "doctest/doctest.h"
#include "PhysicsBackend.hpp"
#include "ContactReporter.hpp"
#include "ContactTracker.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/Contact.hpp"
#include <cstdio>
#include <memory>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

TEST_CASE("contact point defaults") {
  ContactPoint cp;
  CHECK_MESSAGE((cp.bodyA == kInvalidBodyHandle), "ContactPoint.bodyA defaults invalid");
  CHECK_MESSAGE((cp.bodyB == kInvalidBodyHandle), "ContactPoint.bodyB defaults invalid");
  CHECK_MESSAGE((cp.normal.x == 0.0f && cp.normal.y == 1.0f && cp.normal.z == 0.0f),
                "ContactPoint.normal defaults to up");
  CHECK_MESSAGE((cp.depth == 0.0f), "ContactPoint.depth defaults 0");
}

// Build: sensor -> collider(collection{bounce=0.5, collidables=[shapeA,shapeB]})
// One ResolvedContact between bodyA/bodyB whose shapes are shapeA/shapeB.
// Expect: one Contact emitted with geometric + collection-default fields,
// intersections = {shapeA, shapeB}, isActive = true.
TEST_CASE("single contact emitted") {
  auto bodyA = std::make_shared<RigidBody>();
  auto bodyB = std::make_shared<RigidBody>();
  auto shapeA = std::make_shared<CollidableShape>();
  auto shapeB = std::make_shared<CollidableShape>();

  auto collection = std::make_shared<CollisionCollection>();
  collection->setBounce(0.5f);
  collection->setMinBounceSpeed(0.2f);
  collection->setFrictionCoefficients(SFVec2f{0.3f, 0.4f});
  collection->setSlipFactors(SFVec2f{0.1f, 0.2f});
  collection->setAppliedParameters({AppliedParametersChoices::BOUNCE, AppliedParametersChoices::SLIP_2});
  collection->setCollidables(MFNode{shapeA, shapeB});

  auto sensor = std::make_shared<CollisionSensor>();
  sensor->setCollider(collection);

  ResolvedContact rc;
  rc.body1 = bodyA; rc.body2 = bodyB;
  rc.geometry1 = shapeA; rc.geometry2 = shapeB;
  rc.position = SFVec3f{1, 2, 3};
  rc.normal = SFVec3f{0, 1, 0};
  rc.depth = 0.05f;
  rc.pairKey = (std::uint64_t(0) << 32) | 1;

  x3d::runtime::X3DExecutionContext ctx;
  ContactReporter reporter;
  reporter.addSensor(sensor.get());
  reporter.report(std::vector<ResolvedContact>{rc}, ctx);
  ctx.process();

  MFNode contacts = sensor->getContacts();
  CHECK_MESSAGE((contacts.size() == 1), "one Contact emitted");
  CHECK_MESSAGE((sensor->getIsActive() == true), "isActive true when contacts");
  CHECK_MESSAGE((sensor->getIntersections().size() == 2), "two intersecting collidables");

  if (contacts.size() == 1) {
    auto *c = dynamic_cast<Contact *>(contacts[0].get());
    CHECK_MESSAGE((c != nullptr), "emitted node is a Contact");
    if (c) {
      CHECK_MESSAGE((c->getPosition().y == 2.0f), "Contact.position from engine");
      CHECK_MESSAGE((c->getContactNormal().y == 1.0f), "Contact.contactNormal from engine");
      CHECK_MESSAGE((c->getDepth() == 0.05f), "Contact.depth from engine");
      CHECK_MESSAGE((c->getBody1().get() == bodyA.get()), "Contact.body1 = bodyA");
      CHECK_MESSAGE((c->getGeometry2().get() == shapeB.get()), "Contact.geometry2 = shapeB");
      CHECK_MESSAGE((c->getBounce() == 0.5f), "Contact.bounce from collection default");
      CHECK_MESSAGE((c->getFrictionCoefficients().x == 0.3f), "frictionCoefficients copied");
      CHECK_MESSAGE((c->getSlipCoefficients().y == 0.2f), "slipFactors -> slipCoefficients");
      CHECK_MESSAGE((c->getMinBounceSpeed() == 0.2f), "minBounceSpeed copied");
      CHECK_MESSAGE((c->getAppliedParameters() == collection->getAppliedParameters()), "appliedParameters copied");
    }
  }
}

// collider == NULL -> no contacts, no isActive event (stays default false).
TEST_CASE("null collider silent") {
  auto sensor = std::make_shared<CollisionSensor>();  // collider defaults NULL
  x3d::runtime::X3DExecutionContext ctx;
  ContactReporter reporter;
  reporter.addSensor(sensor.get());
  reporter.report({}, ctx);
  ctx.process();
  CHECK_MESSAGE((sensor->getContacts().empty()), "null collider -> no contacts");
  CHECK_MESSAGE((sensor->getIsActive() == false), "null collider -> isActive false");
}

// collection.enabled == FALSE silences the sensor even with a matching contact.
TEST_CASE("disabled collection silent") {
  auto shapeA = std::make_shared<CollidableShape>();
  auto shapeB = std::make_shared<CollidableShape>();
  auto col = std::make_shared<CollisionCollection>();
  col->setEnabled(false);
  col->setCollidables(MFNode{shapeA, shapeB});
  auto sensor = std::make_shared<CollisionSensor>();
  sensor->setCollider(col);
  ResolvedContact rc;
  rc.geometry1 = shapeA; rc.geometry2 = shapeB; rc.pairKey = 1;
  x3d::runtime::X3DExecutionContext ctx;
  ContactReporter reporter;
  reporter.addSensor(sensor.get());
  reporter.report({rc}, ctx);
  ctx.process();
  CHECK_MESSAGE((sensor->getContacts().empty()), "disabled collection -> no contacts");
}

// Two ResolvedContacts with the same pairKey collapse to one (keep max depth).
TEST_CASE("dedupe by pair keep max depth") {
  auto shapeA = std::make_shared<CollidableShape>();
  auto shapeB = std::make_shared<CollidableShape>();
  auto col = std::make_shared<CollisionCollection>();
  col->setCollidables(MFNode{shapeA, shapeB});
  auto sensor = std::make_shared<CollisionSensor>();
  sensor->setCollider(col);
  ResolvedContact a; a.geometry1 = shapeA; a.geometry2 = shapeB; a.pairKey = 7; a.depth = 0.01f;
  ResolvedContact b; b.geometry1 = shapeA; b.geometry2 = shapeB; b.pairKey = 7; b.depth = 0.09f;
  x3d::runtime::X3DExecutionContext ctx;
  ContactReporter reporter;
  reporter.addSensor(sensor.get());
  reporter.report({a, b}, ctx);
  ctx.process();
  CHECK_MESSAGE((sensor->getContacts().size() == 1), "same pairKey deduped to one Contact");
  auto *c = sensor->getContacts().empty()
                ? nullptr
                : dynamic_cast<Contact *>(sensor->getContacts()[0].get());
  CHECK_MESSAGE((c && c->getDepth() == 0.09f), "dedupe keeps the deepest contact");
}

// Contacts emit sorted by pairKey regardless of input order.
TEST_CASE("deterministic ordering") {
  auto s1 = std::make_shared<CollidableShape>();
  auto s2 = std::make_shared<CollidableShape>();
  auto s3 = std::make_shared<CollidableShape>();
  auto col = std::make_shared<CollisionCollection>();
  col->setCollidables(MFNode{s1, s2, s3});
  auto sensor = std::make_shared<CollisionSensor>();
  sensor->setCollider(col);
  ResolvedContact hi; hi.geometry1 = s2; hi.geometry2 = s3; hi.pairKey = 100;
  ResolvedContact lo; lo.geometry1 = s1; lo.geometry2 = s2; lo.pairKey = 5;
  x3d::runtime::X3DExecutionContext ctx;
  ContactReporter reporter;
  reporter.addSensor(sensor.get());
  reporter.report({hi, lo}, ctx);  // deliberately out of order
  ctx.process();
  auto cs = sensor->getContacts();
  CHECK_MESSAGE((cs.size() == 2), "two distinct-pair contacts emitted");
  // lo (pairKey 5) must come first.
  auto *first = cs.empty() ? nullptr : dynamic_cast<Contact *>(cs[0].get());
  CHECK_MESSAGE((first && first->getGeometry1().get() == s1.get()),
                "contacts ordered by pairKey (lowest first)");
}

// isActive only changes on transitions: true once, then false once contacts stop.
TEST_CASE("isactive transition") {
  auto shapeA = std::make_shared<CollidableShape>();
  auto shapeB = std::make_shared<CollidableShape>();
  auto col = std::make_shared<CollisionCollection>();
  col->setCollidables(MFNode{shapeA, shapeB});
  auto sensor = std::make_shared<CollisionSensor>();
  sensor->setCollider(col);
  ResolvedContact rc; rc.geometry1 = shapeA; rc.geometry2 = shapeB; rc.pairKey = 1;

  x3d::runtime::X3DExecutionContext ctx;
  ContactReporter reporter;
  reporter.addSensor(sensor.get());

  reporter.report({rc}, ctx); ctx.process();
  CHECK_MESSAGE((sensor->getIsActive() == true), "isActive true after a contact");

  reporter.report({}, ctx); ctx.process();
  CHECK_MESSAGE((sensor->getIsActive() == false), "isActive false after contacts stop");
}

namespace {

ResolvedContact touch(std::uint64_t pair, float impulse, float depth, float approach = 0.0f) {
  ResolvedContact c;
  c.pairKey = pair;
  c.impulse = impulse;
  c.depth = depth;
  c.approachSpeed = approach;
  c.position = SFVec3f{impulse, 0, 0};
  return c;
}

} // namespace

TEST_CASE("ContactTracker: a pair begins, stays and ends once") {
  using Phase = BodyContact::Phase;
  X3DExecutionContext ctx;
  ContactTracker tracker;
  tracker.update({}, ctx);
  CHECK(tracker.contacts().empty());

  // Close, but neither pushed apart nor overlapping: not a contact yet.
  tracker.update({touch(1, 0.0f, -0.01f)}, ctx);
  CHECK(tracker.contacts().empty());

  // Three steps of one tick are one entry, placed at the strongest contact.
  tracker.update({touch(1, 2.0f, 0.01f, 3.0f), touch(1, 5.0f, 0.02f, 1.0f), touch(1, 1.0f, 0.0f)}, ctx);
  REQUIRE(tracker.contacts().size() == 1);
  CHECK(tracker.contacts()[0].phase == Phase::Began);
  CHECK(tracker.contacts()[0].impulse == 8.0f);
  CHECK(tracker.contacts()[0].approachSpeed == 3.0f);
  CHECK(tracker.contacts()[0].position.x == 5.0f);
  CHECK(tracker.contacts()[0].depth == 0.02f);

  // A tick without a step does not repeat the impact.
  tracker.idle();
  REQUIRE(tracker.contacts().size() == 1);
  CHECK(tracker.contacts()[0].phase == Phase::Touching);
  CHECK(tracker.contacts()[0].impulse == 0.0f);
  CHECK(tracker.contacts()[0].approachSpeed == 0.0f);

  // A pair in touch stays so while the engine still reports it close.
  tracker.update({touch(1, 0.0f, -0.001f), touch(2, 1.0f, 0.0f)}, ctx);
  REQUIRE(tracker.contacts().size() == 2);
  CHECK(tracker.contacts()[0].phase == Phase::Touching);
  CHECK(tracker.contacts()[1].phase == Phase::Began);

  tracker.update({touch(2, 1.0f, 0.0f)}, ctx);
  REQUIRE(tracker.contacts().size() == 2);
  CHECK(tracker.contacts()[0].phase == Phase::Touching);
  CHECK(tracker.contacts()[1].phase == Phase::Ended);
  CHECK(tracker.contacts()[1].impulse == 0.0f);
  tracker.idle();
  REQUIRE(tracker.contacts().size() == 1);
  tracker.update({}, ctx);
  REQUIRE(tracker.contacts().size() == 1);
  CHECK(tracker.contacts()[0].phase == Phase::Ended);
  tracker.update({}, ctx);
  CHECK(tracker.contacts().empty());
}
