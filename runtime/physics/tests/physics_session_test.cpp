// §37 through RuntimeSession on Jolt: SessionOptions::physics, body state,
// kinematic bodies and world capacity.
#include "doctest/doctest.h"
#include "x3d/physics.hpp"

#include <string>

using namespace x3d::runtime;
using x3d::core::SFVec3f;
namespace sdk = x3d::sdk;

namespace {

std::unique_ptr<RuntimeSession> session(const std::string &scene, PhysicsOptions physics) {
  SessionOptions options;
  options.physics = std::move(physics);
  return RuntimeSession::create(
      sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + scene + "</Scene></X3D>",
                         sdk::Encoding::XML),
      std::move(options));
}

const x3d::nodes::RigidBody &body(RuntimeSession &s, const char *def) {
  auto *b = dynamic_cast<const x3d::nodes::RigidBody *>(s.scene().resolve(def).get());
  REQUIRE(b);
  return *b;
}

std::string ground() {
  return "<RigidBody DEF='Ground' containerField='bodies' fixed='true'>"
         "<CollidableShape containerField='geometry'><Shape containerField='shape'>"
         "<Box size='20 1 20'/></Shape></CollidableShape></RigidBody>";
}

std::string box(const char *def, const char *position, const char *extra = "") {
  return std::string("<RigidBody DEF='") + def + "' containerField='bodies' position='" + position +
         "' " + extra + "><CollidableShape containerField='geometry'><Shape containerField='shape'>"
         "<Box size='1 1 1'/></Shape></CollidableShape></RigidBody>";
}

} // namespace

TEST_CASE("Physics session: a body falls and its routed Transform moves in the delta") {
  auto s = session("<Transform DEF='T' translation='0 5 0'><Shape><Sphere/></Shape></Transform>"
                   "<RigidBodyCollection>" + box("B", "0 5 0") + "</RigidBodyCollection>"
                   "<ROUTE fromNode='B' fromField='position' toNode='T' toField='translation'/>",
                   {sdk::makeJoltBackend()});
  REQUIRE(s->physics());
  const auto first = s->fullSnapshot();
  REQUIRE(first.added.size() == 1);
  s->tick(0);
  for (int i = 1; i <= 30; ++i) s->tick(i / 60.0);
  const auto d = s->delta();
  REQUIRE(d.updatedTransform.size() == 1);
  CHECK(d.updatedTransform[0] == first.added[0]);
  const auto y = sdk::readField<SFVec3f>(*s->scene().resolve("T"), "translation");
  REQUIRE(y);
  CHECK(y->y < 4.0f);
}

TEST_CASE("Physics session: bodyState reports velocity mid-fall and sleep after settling") {
  auto s = session("<RigidBodyCollection autoDisable='true' disableTime='0.1'>" + ground() +
                       box("B", "0 3 0", "autoDisable='true'") + "</RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  s->tick(0);
  for (int i = 1; i <= 20; ++i) s->tick(i / 60.0);
  const auto falling = s->physics()->bodyState(body(*s, "B"));
  REQUIRE(falling);
  CHECK(falling->linearVelocity.y < -1.0f);
  CHECK(falling->awake);
  // The output events carry the same velocity to the node.
  CHECK(body(*s, "B").getLinearVelocity().y == doctest::Approx(falling->linearVelocity.y));
  for (int i = 21; i <= 300; ++i) s->tick(i / 60.0);
  const auto rested = s->physics()->bodyState(body(*s, "B"));
  REQUIRE(rested);
  CHECK(rested->position.y == doctest::Approx(1.0).epsilon(0.05));
  CHECK_FALSE(rested->awake);
}

TEST_CASE("Physics session: a host-moved fixed body is kinematic and carries a resting ball") {
  auto s = session("<RigidBodyCollection>" +
                       std::string("<RigidBody DEF='Platform' containerField='bodies' fixed='true'>"
                                   "<CollidableShape containerField='geometry'><Shape "
                                   "containerField='shape'><Box size='4 0.5 4'/></Shape>"
                                   "</CollidableShape></RigidBody>") +
                       "<RigidBody DEF='Ball' containerField='bodies' position='0 0.75 0'>"
                       "<CollidableShape containerField='geometry'><Shape containerField='shape'>"
                       "<Sphere radius='0.5'/></Shape></CollidableShape></RigidBody>"
                       "</RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  auto *platform = s->scene().resolve("Platform").get();
  double t = 0;
  s->tick(t);
  for (int i = 0; i < 60; ++i) s->tick(t += 1.0 / 60); // settle
  const float before = s->physics()->bodyState(body(*s, "Ball"))->position.y;
  for (int i = 1; i <= 120; ++i) { // raise the platform 1 m over 2 s
    REQUIRE(s->context().writeField(platform, "position", SFVec3f{0, i / 120.0f, 0}) ==
            FieldWriteResult::Ok);
    s->tick(t += 1.0 / 60);
  }
  const auto platformState = s->physics()->bodyState(body(*s, "Platform"));
  CHECK(platformState->position.y == doctest::Approx(1.0).epsilon(0.01));
  const float after = s->physics()->bodyState(body(*s, "Ball"))->position.y;
  CHECK(after - before == doctest::Approx(1.0).epsilon(0.1));
  // It stops where the host left it.
  for (int i = 0; i < 30; ++i) s->tick(t += 1.0 / 60);
  CHECK(s->physics()->bodyState(body(*s, "Platform"))->position.y ==
        doctest::Approx(1.0).epsilon(0.01));
}

TEST_CASE("Physics session: bodies past the world capacity are counted as dropped") {
  std::string bodies;
  for (int i = 0; i < 9; ++i)
    bodies += box(("B" + std::to_string(i)).c_str(), (std::to_string(i * 2) + " 0 0").c_str(),
                  "useGlobalGravity='false'");
  const std::string scene = "<RigidBodyCollection>" + bodies + "</RigidBodyCollection>";
  JoltOptions small;
  small.maxBodiesPerWorld = 8;
  auto full = session(scene, {sdk::makeJoltBackend(small)});
  CHECK(full->physics()->bodyCount() == 8);
  CHECK(full->physics()->droppedBodyCount() == 1);
  small.maxBodiesPerWorld = 9;
  auto fits = session(scene, {sdk::makeJoltBackend(small)});
  CHECK(fits->physics()->bodyCount() == 9);
  CHECK(fits->physics()->droppedBodyCount() == 0);
}

TEST_CASE("Physics session: fixedStep 1/240 takes four steps per 1/60 tick") {
  PhysicsOptions physics{sdk::makeJoltBackend()};
  physics.fixedStep = 1.0 / 240;
  auto s = session("<RigidBodyCollection>" + box("B", "0 5 0") + "</RigidBodyCollection>", physics);
  s->tick(0);
  s->tick(1.0 / 60);
  CHECK(s->physics()->lastSubstepCount() == 4);
}
