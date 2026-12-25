// §37 through RuntimeSession on Jolt: SessionOptions::physics, body state,
// kinematic bodies, world capacity, set_contacts, CollisionSpace.useGeometry and
// the enabled fields of collidables, spaces, the collider and the collection.
#include "doctest/doctest.h"
#include "x3d/physics.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/Contact.hpp"
#include "x3d/core/X3Denums.hpp"

#include <any>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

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
  (void)s->delta();
  sdk::RenderDelta d;
  for (int i = 1; i <= 30; ++i) {
    s->tick(i / 60.0);
    d = s->delta(); // one delta per tick, as the host contract says
  }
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

TEST_CASE("Physics session: the steps per tick do not depend on the clock's origin") {
  // A 0.1 s tick is six 1/60 s steps. Measured between two clock values near
  // 4096 or near an epoch time it falls a few ulps short of them or past them.
  for (const double origin : {0.0, 4096.0, 1.7e9}) {
    CAPTURE(origin);
    auto s = session("<RigidBodyCollection>" + box("B", "0 5 0") + "</RigidBodyCollection>",
                     PhysicsOptions{sdk::makeJoltBackend()});
    s->tick(origin);
    for (int i = 1; i <= 20; ++i) {
      CAPTURE(i);
      s->tick(origin + i / 10.0);
      CHECK(s->physics()->lastSubstepCount() == 6);
    }
  }
}

namespace {

std::string shape(const char *def, const char *geometry, const char *attrs = "") {
  return std::string("<CollidableShape DEF='") + def + "' containerField='geometry' " + attrs +
         "><Shape containerField='shape'>" + geometry + "</Shape></CollidableShape>";
}

std::unique_ptr<RuntimeSession> run(const std::string &scene, double seconds) {
  auto s = session(scene, {sdk::makeJoltBackend()});
  REQUIRE(s->physics());
  s->tick(0);
  const int ticks = static_cast<int>(seconds * 60.0 + 0.5);
  for (int i = 1; i <= ticks; ++i) s->tick(i / 60.0);
  return s;
}

SFVec3f positionOf(RuntimeSession &s, const char *def) {
  auto state = s.physics()->bodyState(body(s, def));
  REQUIRE(state);
  return state->position;
}

// A 20 x 20 quad at y = 0 as an IndexedFaceSet.
const char *kMeshFloor =
    "<IndexedFaceSet coordIndex='0 1 2 3 -1'>"
    "<Coordinate point='-10 0 -10 -10 0 10 10 0 10 10 0 -10'/></IndexedFaceSet>";

} // namespace

TEST_CASE("Physics session: a fixed IndexedFaceSet floor holds a falling ball") {
  auto s = run("<RigidBodyCollection>"
               "<RigidBody DEF='Floor' containerField='bodies' fixed='true'>" +
                   shape("FloorShape", kMeshFloor) + "</RigidBody>"
                   "<RigidBody DEF='Ball' containerField='bodies' position='0 3 0'>" +
                   shape("BallShape", "<Sphere radius='0.5'/>") +
                   "</RigidBody></RigidBodyCollection>",
               3.0);
  CHECK(s->physics()->droppedBodyCount() == 0);
  CHECK(positionOf(*s, "Ball").y == doctest::Approx(0.5).epsilon(0.05));
}

TEST_CASE("Physics session: a Cone collides as a cone, not as its bounding box") {
  // A small ball dropped near the rim of a fixed cone slides down its side to
  // the floor; the cone's bounding box would hold it at the cone's top.
  auto s = run("<RigidBodyCollection>" + ground() +
                   "<RigidBody DEF='Peak' containerField='bodies' fixed='true' position='0 1 0'>" +
                   shape("PeakShape", "<Cone bottomRadius='0.5' height='1'/>") +
                   "</RigidBody>"
                   "<RigidBody DEF='Ball' containerField='bodies' position='0.45 3 0'>" +
                   shape("BallShape", "<Sphere radius='0.1'/>") +
                   "</RigidBody></RigidBodyCollection>",
               3.0);
  CHECK(positionOf(*s, "Ball").y < 0.8f);
}

TEST_CASE("Physics session: CollidableOffset places its collidable off the body origin") {
  // The sphere sits 1 m above the body origin, so the body comes to rest
  // with its origin 0.5 m below the floor top (y = 0.5).
  auto s = run("<RigidBodyCollection>" + ground() +
                   "<RigidBody DEF='Body' containerField='bodies' position='0 4 0'>"
                   "<CollidableOffset containerField='geometry' translation='0 1 0'>"
                   "<CollidableShape DEF='Inner' containerField='collidable'>"
                   "<Shape containerField='shape'><Sphere radius='0.5'/></Shape>"
                   "</CollidableShape></CollidableOffset></RigidBody></RigidBodyCollection>",
               3.0);
  CHECK(std::fabs(positionOf(*s, "Body").y) < 0.05f);
}

TEST_CASE("Physics session: a body with two collidables collides on both and names each") {
  // A dumbbell of two spheres rests level on the floor; each sphere's
  // CollidableShape appears in a Contact.
  auto s = session("<RigidBodyCollection>"
                   "<RigidBody DEF='Floor' containerField='bodies' fixed='true' position='0 -0.5 0'>" +
                       shape("FloorShape", "<Box size='20 1 20'/>") + "</RigidBody>"
                       "<RigidBody DEF='Bell' containerField='bodies' position='0 2 0'>" +
                       shape("Left", "<Sphere radius='0.5'/>", "translation='-1 0 0'") +
                       shape("Right", "<Sphere radius='0.5'/>", "translation='1 0 0'") +
                       "</RigidBody></RigidBodyCollection>"
                       "<CollisionSensor DEF='Sensor'><CollisionCollection containerField='collider'>"
                       "<CollidableShape USE='FloorShape'/><CollidableShape USE='Left'/>"
                       "<CollidableShape USE='Right'/></CollisionCollection></CollisionSensor>",
                   {sdk::makeJoltBackend()});
  REQUIRE(s->physics());
  auto *sensor = dynamic_cast<const x3d::nodes::CollisionSensor *>(s->scene().resolve("Sensor").get());
  REQUIRE(sensor);
  const auto *left = s->scene().resolve("Left").get();
  const auto *right = s->scene().resolve("Right").get();
  bool touchedLeft = false, touchedRight = false;
  s->tick(0);
  for (int i = 1; i <= 120; ++i) {
    s->tick(i / 60.0);
    for (const auto &n : sensor->getContacts()) {
      auto *c = dynamic_cast<const x3d::nodes::Contact *>(n.get());
      REQUIRE(c);
      for (const auto *g : {c->getGeometry1().get(), c->getGeometry2().get()}) {
        touchedLeft |= g == left;
        touchedRight |= g == right;
      }
    }
  }
  CHECK(touchedLeft);
  CHECK(touchedRight);
  const SFVec3f p = positionOf(*s, "Bell");
  CHECK(p.y == doctest::Approx(0.5).epsilon(0.05));
  CHECK(std::fabs(p.x) < 0.05f);
}

TEST_CASE("Physics session: a body whose collidables are all disabled moves without colliding") {
  auto s = run("<RigidBodyCollection>" + ground() +
                   "<RigidBody DEF='Ghost' containerField='bodies' position='0 2 0'>" +
                   shape("GhostShape", "<Box size='1 1 1'/>", "enabled='false'") +
                   "</RigidBody></RigidBodyCollection>",
               1.5);
  CHECK(s->physics()->bodyCount() == 2);
  CHECK(positionOf(*s, "Ghost").y < -2.0f);
}

TEST_CASE("Physics session: a line collidable has no surface and drops its body") {
  auto s = session("<RigidBodyCollection>"
                   "<RigidBody DEF='Wire' containerField='bodies'>" +
                       shape("WireShape", "<LineSet vertexCount='2'><Coordinate point='0 0 0 1 0 0'/>"
                                          "</LineSet>") +
                       "</RigidBody></RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  REQUIRE(s->physics());
  CHECK(s->physics()->bodyCount() == 0);
  CHECK(s->physics()->droppedBodyCount() == 1);
}

TEST_CASE("Physics session: a body's own disable speeds and time put it to sleep") {
  // Generous per-body speeds put a falling ball to sleep 0.2 s into its fall.
  auto s = run("<RigidBodyCollection autoDisable='true'>"
               "<RigidBody DEF='Ball' containerField='bodies' position='0 10 0' autoDisable='true' "
               "disableLinearSpeed='100' disableAngularSpeed='100' disableTime='0.2'>" +
                   shape("BallShape", "<Sphere radius='0.5'/>") +
                   "</RigidBody></RigidBodyCollection>",
               1.0);
  const auto state = s->physics()->bodyState(body(*s, "Ball"));
  REQUIRE(state);
  CHECK_FALSE(state->awake);
  CHECK(state->position.y > 9.0f);
}

TEST_CASE("Physics session: disableAngularSpeed keeps a spinning body awake") {
  auto spinAwake = [](const char *angular) {
    auto s = run(std::string("<RigidBodyCollection autoDisable='true' gravity='0 0 0'>"
                             "<RigidBody DEF='Top' containerField='bodies' autoDisable='true' "
                             "angularVelocity='0 1 0' disableLinearSpeed='1' disableTime='0.2' "
                             "disableAngularSpeed='") +
                     angular + "'>" + shape("TopShape", "<Sphere radius='0.5'/>") +
                     "</RigidBody></RigidBodyCollection>",
                 1.0);
    return s->physics()->bodyState(body(*s, "Top"))->awake;
  };
  CHECK(spinAwake("0.5"));
  CHECK_FALSE(spinAwake("2"));
}

TEST_CASE("Physics session: massDensityModel sets the inertia a torque turns") {
  // A 1 kg body under a 1 N·m torque about Y for 1 s: its spin is torque /
  // inertia. A 2 m sphere model gives I = 0.4·m·r² = 1.6; the 1 m box
  // collision shape alone gives I = m(1+1)/12.
  auto spin = [](const char *model) {
    auto s = run(std::string("<RigidBodyCollection gravity='0 0 0'>"
                             "<RigidBody DEF='B' containerField='bodies' torques='0 1 0'>") +
                     model + shape("BShape", "<Box size='1 1 1'/>") +
                     "</RigidBody></RigidBodyCollection>",
                 1.0);
    return s->physics()->bodyState(body(*s, "B"))->angularVelocity.y;
  };
  CHECK(spin("<Sphere containerField='massDensityModel' radius='2'/>") ==
        doctest::Approx(1.0 / 1.6).epsilon(0.03));
  // A solid cone about its axis: I = 0.3·m·r² = 1.2.
  CHECK(spin("<Cone containerField='massDensityModel' bottomRadius='2' height='5'/>") ==
        doctest::Approx(1.0 / 1.2).epsilon(0.03));
  CHECK(spin("") == doctest::Approx(6.0).epsilon(0.03));
}

namespace {

// A Contact between `b1` (a RigidBody, or null for the world) and the world,
// as set_contacts receives it.
x3d::core::SFNode contact(const x3d::core::SFNode &b1, SFVec3f normal, float depth,
                          std::vector<x3d::core::AppliedParametersChoices> applied,
                          float bounce = 0, x3d::core::SFVec2f friction = {0, 0},
                          SFVec3f position = {0, 0, 0}) {
  auto c = std::make_shared<x3d::nodes::Contact>();
  c->setPosition(position);
  c->setBody1(b1);
  c->setContactNormal(normal);
  c->setDepth(depth);
  c->setAppliedParameters(std::move(applied));
  c->setBounceUnchecked(bounce);
  c->setFrictionCoefficientsUnchecked(friction);
  return c;
}

// Run `seconds`, sending `contacts(i)` to the collection before each tick.
template <class F>
void runWithContacts(RuntimeSession &s, const char *collection, double seconds, F contacts) {
  auto *rbc = s.scene().resolve(collection).get();
  REQUIRE(rbc);
  s.tick(0);
  const int ticks = static_cast<int>(seconds * 60.0 + 0.5);
  for (int i = 1; i <= ticks; ++i) {
    x3d::core::MFNode set = contacts(i);
    if (!set.empty()) s.context().postEvent(rbc, "set_contacts", std::any(set));
    s.tick(i / 60.0);
  }
}

// A body with no collidable: Jolt never collides it, so only set_contacts can.
std::string ghost(const char *def, const char *position, const char *extra = "") {
  return std::string("<RigidBody DEF='") + def + "' containerField='bodies' position='" +
         position + "' " + extra + "/>";
}

} // namespace

TEST_CASE("Physics session: set_contacts holds a body that collides with nothing") {
  // A Contact against the world below, sent every tick, stops the fall; the
  // normal points from body1 down to the world.
  auto s = session("<RigidBodyCollection DEF='C'>" + ghost("B", "0 5 0") +
                       "</RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  const auto b = s->scene().resolve("B");
  runWithContacts(*s, "C", 1.0, [&](int) {
    return x3d::core::MFNode{contact(b, SFVec3f{0, -1, 0}, 0, {}, 0, {0, 0}, positionOf(*s, "B"))};
  });
  CHECK(s->physics()->lastAppliedContactCount() == 1);
  CHECK(s->physics()->ignoredContactCount() == 0);
  const auto state = s->physics()->bodyState(body(*s, "B"));
  CHECK(state->position.y == doctest::Approx(5.0).epsilon(0.01));
  CHECK(std::fabs(state->linearVelocity.y) < 0.2f);

  // Without contacts the same body falls.
  auto free = run("<RigidBodyCollection>" + ghost("B", "0 5 0") + "</RigidBodyCollection>", 1.0);
  CHECK(positionOf(*free, "B").y < 1.0f);
}

TEST_CASE("Physics session: set_contacts BOUNCE reverses the approach speed") {
  auto s = session("<RigidBodyCollection DEF='C' gravity='0 0 0'>" +
                       ghost("B", "0 0 0", "linearVelocity='0 -2 0'") + "</RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  const auto b = s->scene().resolve("B");
  using AP = x3d::core::AppliedParametersChoices;
  runWithContacts(*s, "C", 0.1, [&](int i) {
    return i == 1 ? x3d::core::MFNode{contact(b, SFVec3f{0, -1, 0}, 0, {AP::BOUNCE}, 0.5f)}
                  : x3d::core::MFNode{};
  });
  CHECK(s->physics()->bodyState(body(*s, "B"))->linearVelocity.y ==
        doctest::Approx(1.0).epsilon(0.02));
}

TEST_CASE("Physics session: set_contacts friction stops a sliding body") {
  // Held up by a contact at its centre (so friction does not spin it);
  // FRICTION_COEFFICIENT-2 brings the slide to rest, a frictionless contact
  // lets it keep going.
  auto slide = [](std::vector<x3d::core::AppliedParametersChoices> applied) {
    auto s = session("<RigidBodyCollection DEF='C'>" +
                         ghost("B", "0 1 0", "linearVelocity='3 0 0'") + "</RigidBodyCollection>",
                     {sdk::makeJoltBackend()});
    const auto b = s->scene().resolve("B");
    runWithContacts(*s, "C", 1.0, [&](int) {
      const SFVec3f at = positionOf(*s, "B");
      return x3d::core::MFNode{
          contact(b, SFVec3f{0, -1, 0}, 0, applied, 0, x3d::core::SFVec2f{1, 1}, at)};
    });
    return s->physics()->bodyState(body(*s, "B"))->linearVelocity.x;
  };
  using AP = x3d::core::AppliedParametersChoices;
  CHECK(std::fabs(slide({AP::FRICTION_COEFFICIENT_2})) < 0.05f);
  CHECK(slide({}) == doctest::Approx(3.0).epsilon(0.01));
}

TEST_CASE("Physics session: set_contacts naming no body of the collection is ignored") {
  auto s = session("<RigidBodyCollection DEF='C'>" + ghost("B", "0 5 0") +
                       "</RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  runWithContacts(*s, "C", 0.5, [&](int) {
    return x3d::core::MFNode{contact(nullptr, SFVec3f{0, -1, 0}, 0, {})};
  });
  CHECK(s->physics()->lastAppliedContactCount() == 0);
  CHECK(s->physics()->ignoredContactCount() > 0);
  CHECK(positionOf(*s, "B").y < 4.5f);
}

TEST_CASE("Physics session: CollisionSpace.useGeometry chooses bounds or geometry") {
  // A small ball dropped near the edge of a fixed sphere. In a space with
  // useGeometry FALSE the sphere collides as its bounding box and holds the
  // ball on the flat top (y = 1.1); with TRUE the ball slides off the curve.
  auto drop = [](const char *useGeometry) {
    return session(std::string("<RigidBodyCollection DEF='C'>") +
                       "<RigidBody DEF='Dome' containerField='bodies' fixed='true'>" +
                       shape("DomeShape", "<Sphere radius='1'/>") + "</RigidBody>"
                       "<RigidBody DEF='Ball' containerField='bodies' position='0.9 2 0'>" +
                       shape("BallShape", "<Sphere radius='0.1'/>") + "</RigidBody>"
                       "<CollisionCollection containerField='collider'>"
                       "<CollisionSpace DEF='Space' useGeometry='" + useGeometry + "'>"
                       "<CollidableShape USE='DomeShape'/></CollisionSpace>"
                       "<CollidableShape USE='BallShape'/></CollisionCollection>"
                       "</RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  };
  auto settle = [](RuntimeSession &s, double from, double seconds) {
    const int first = static_cast<int>(from * 60.0 + 0.5);
    const int ticks = static_cast<int>(seconds * 60.0 + 0.5);
    for (int i = first; i <= first + ticks; ++i) s.tick(i / 60.0);
  };
  auto bounds = drop("false");
  settle(*bounds, 0, 1.5);
  CHECK(positionOf(*bounds, "Ball").y == doctest::Approx(1.1).epsilon(0.03));
  auto geometry = drop("true");
  settle(*geometry, 0, 1.5);
  CHECK(positionOf(*geometry, "Ball").y < 0.9f);

  // Switching the space to geometry at run time drops the resting ball.
  REQUIRE(bounds->context().writeField(bounds->scene().resolve("Space").get(), "useGeometry",
                                       x3d::core::SFBool{true}) == FieldWriteResult::Ok);
  settle(*bounds, 1.6, 1.5);
  CHECK(positionOf(*bounds, "Ball").y < 0.9f);
}

namespace {

// A ball over a fixed floor, both listed in the collider's CollisionSpace.
std::string colliderScene(const char *collectionEnabled, const char *spaceEnabled) {
  return std::string("<RigidBodyCollection DEF='C'>") +
         "<RigidBody DEF='Floor' containerField='bodies' fixed='true'>" +
         shape("FloorShape", "<Box size='20 0.2 20'/>") + "</RigidBody>"
         "<RigidBody DEF='Ball' containerField='bodies' position='0 1 0'>" +
         shape("BallShape", "<Sphere radius='0.5'/>") + "</RigidBody>"
         "<CollisionCollection DEF='Collider' containerField='collider' enabled='" +
         collectionEnabled + "'><CollisionSpace DEF='Space' enabled='" + spaceEnabled +
         "'><CollidableShape USE='FloorShape'/><CollidableShape USE='BallShape'/>"
         "</CollisionSpace></CollisionCollection></RigidBodyCollection>";
}

void ticks(RuntimeSession &s, int from, int to) {
  for (int i = from; i <= to; ++i) s.tick(i / 60.0);
}

void write(RuntimeSession &s, const char *def, const char *field, bool value) {
  REQUIRE(s.context().writeField(s.scene().resolve(def).get(), field,
                                 x3d::core::SFBool{value}) == FieldWriteResult::Ok);
}

} // namespace

TEST_CASE("Physics session: a disabled collider or CollisionSpace detects no collisions") {
  // §37.4.4: with the collider disabled its collision detection does not run;
  // §37.3.2: a disabled space is left out of collision processing. Either way
  // the ball falls through the floor instead of resting on it (y = 0.6).
  auto rests = session(colliderScene("true", "true"), {sdk::makeJoltBackend()});
  ticks(*rests, 0, 90);
  CHECK(positionOf(*rests, "Ball").y == doctest::Approx(0.6).epsilon(0.03));
  for (const auto &enabled : {std::pair{"false", "true"}, std::pair{"true", "false"}}) {
    const auto *collection = enabled.first, *space = enabled.second; // not a structured binding: clang 14 cannot capture them
    CAPTURE(collection);
    CAPTURE(space);
    auto s = session(colliderScene(collection, space), {sdk::makeJoltBackend()});
    ticks(*s, 0, 90);
    CHECK(positionOf(*s, "Ball").y < -1.0f);
  }

  // Disabling the space at run time lets the resting ball fall.
  write(*rests, "Space", "enabled", false);
  ticks(*rests, 91, 180);
  CHECK(positionOf(*rests, "Ball").y < -1.0f);
}

TEST_CASE("Physics session: disabling a collidable at run time stops its collisions") {
  // §37.3.1: enabled says whether the collidable takes part in collision
  // detection, read each frame like the other collidable fields.
  auto s = session(colliderScene("true", "true"), {sdk::makeJoltBackend()});
  ticks(*s, 0, 90);
  REQUIRE(positionOf(*s, "Ball").y == doctest::Approx(0.6).epsilon(0.03));
  write(*s, "FloorShape", "enabled", false);
  ticks(*s, 91, 180);
  CHECK(positionOf(*s, "Ball").y < -1.0f);
}

TEST_CASE("Physics session: RigidBodyCollection.enabled pauses and resumes the model") {
  // §37.4.11: enabled says whether the collection's physics model runs for
  // each frame. Disabled, the falling ball holds its pose; enabled again it
  // falls on from there. A collection authored disabled starts when enabled.
  auto s = session(colliderScene("true", "true"), {sdk::makeJoltBackend()});
  s->tick(0);
  ticks(*s, 1, 12);
  const float paused = body(*s, "Ball").getPosition().y;
  CHECK(paused < 1.0f);
  write(*s, "C", "enabled", false);
  ticks(*s, 13, 40);
  CHECK(body(*s, "Ball").getPosition().y == paused);
  CHECK_FALSE(s->physics()->bodyState(body(*s, "Ball")));
  write(*s, "C", "enabled", true);
  ticks(*s, 41, 42);
  const float resumed = body(*s, "Ball").getPosition().y;
  CHECK(resumed < paused);
  CHECK(resumed > paused - 0.1f); // resumes from the pause, not 28 frames later

  std::string off = colliderScene("true", "true");
  off.replace(off.find("DEF='C'"), 7, "DEF='C' enabled='false'");
  auto late = session(off, {sdk::makeJoltBackend()});
  late->tick(0);
  ticks(*late, 1, 30);
  CHECK(body(*late, "Ball").getPosition().y == 1.0f);
  write(*late, "C", "enabled", true);
  ticks(*late, 31, 120);
  CHECK(body(*late, "Ball").getPosition().y == doctest::Approx(0.6).epsilon(0.03));
}

TEST_CASE("Physics session: a fixed body ignores a velocity write") {
  for (const int path : {0, 1, 2}) {
    CAPTURE(path); // authored fixed; made fixed; made fixed while disabled, then enabled
    auto s = session("<RigidBodyCollection gravity='0 0 0'>" +
                         box("B", "0 0 0", path == 0 ? "fixed='true'" : path == 2 ? "enabled='false'" : "") +
                         "</RigidBodyCollection>",
                     {sdk::makeJoltBackend()});
    auto *b = s->scene().resolve("B").get();
    double t = 0;
    s->tick(t);
    if (path > 0) {
      REQUIRE(s->context().writeField(b, "fixed", true) == FieldWriteResult::Ok);
      s->tick(t += 1.0 / 60);
    }
    if (path == 2) {
      REQUIRE(s->context().writeField(b, "enabled", true) == FieldWriteResult::Ok);
      s->tick(t += 1.0 / 60);
    }
    // A pose write moves it there kinematically; the velocity write after it moves nothing.
    REQUIRE(s->context().writeField(b, "position", SFVec3f{0, 1, 0}) == FieldWriteResult::Ok);
    s->tick(t += 1.0 / 60);
    REQUIRE(s->context().writeField(b, "linearVelocity", SFVec3f{1, 0, 0}) == FieldWriteResult::Ok);
    REQUIRE(s->context().writeField(b, "angularVelocity", SFVec3f{0, 1, 0}) == FieldWriteResult::Ok);
    for (int i = 0; i < 30; ++i) s->tick(t += 1.0 / 60);
    const auto state = s->physics()->bodyState(body(*s, "B"));
    CHECK(state->position.x == doctest::Approx(0.0));
    CHECK(state->position.y == doctest::Approx(1.0));
    CHECK(state->orientation.angle == doctest::Approx(0.0));
    // The step reports the velocity the body has.
    CHECK(body(*s, "B").getLinearVelocity().x == doctest::Approx(0.0));
  }
}

TEST_CASE("Physics session: a fast spin keeps its speed") {
  // Jolt's default cap is a quarter turn per 60 Hz step (about 47 rad/s).
  auto s = session("<RigidBodyCollection gravity='0 0 0'>" +
                       box("B", "0 0 0", "angularVelocity='0 100 0'") + "</RigidBodyCollection>",
                   {sdk::makeJoltBackend()});
  double t = 0;
  s->tick(t);
  for (int i = 0; i < 10; ++i) s->tick(t += 1.0 / 60);
  CHECK(s->physics()->bodyState(body(*s, "B"))->angularVelocity.y ==
        doctest::Approx(100.0).epsilon(0.01));
}

TEST_CASE("Physics session: contacts name each collidable, with or without a body") {
  const std::string scene =
      "<CollisionCollection DEF='Hits'><CollidableShape DEF='Ground' containerField='collidables' "
      "translation='0 -0.5 0'><Shape containerField='shape'><Box size='20 1 20'/></Shape>"
      "</CollidableShape></CollisionCollection>"
      "<RigidBodyCollection>" + box("A", "0 1 0") + box("B", "0 2.5 0") + box("Far", "8 40 0") +
      "<CollisionCollection USE='Hits' containerField='collider'/></RigidBodyCollection>";
  const auto weigh = [&](unsigned workers, bool report) {
    PhysicsOptions physics{sdk::makeJoltBackend({workers})};
    physics.reportContacts = report;
    auto s = session(scene, std::move(physics));
    for (int i = 0; i <= 120; ++i) s->tick(i / 60.0);
    REQUIRE(s->physics()->reportsContacts() == report);
    return s;
  };
  CHECK(weigh(0, false)->physics()->contacts().empty());
  for (unsigned workers : {0u, 3u}) {
    CAPTURE(workers);
    const auto s = weigh(workers, true);
    const auto &contacts = s->physics()->contacts();
    REQUIRE(contacts.size() == 2);
    const auto *a = &body(*s, "A"), *b = &body(*s, "B");
    const auto ground = s->scene().resolve("Ground");
    for (const auto &c : contacts) {
      CHECK(c.phase == BodyContact::Phase::Touching);
      const bool onGround = c.geometry1 == ground || c.geometry2 == ground;
      // Each is 1 kg: the ground holds both, A holds B, for one step of 1/60 s.
      CHECK(c.impulse == doctest::Approx((onGround ? 2 : 1) * 9.8f / 60).epsilon(0.05));
      CHECK(std::abs(c.normal.y) == doctest::Approx(1));
      CHECK(c.approachSpeed <= 9.8f / 60 + 0.01f); // what gravity adds in a step
      if (onGround) {
        CHECK((c.geometry1 == ground ? c.body1 : c.body2) == nullptr);
        CHECK((c.geometry1 == ground ? c.body2 : c.body1).get() == a);
      } else {
        CHECK((c.body1.get() == b || c.body2.get() == b));
      }
    }
  }
}
