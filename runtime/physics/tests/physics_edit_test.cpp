// §37 scene edits while the simulation runs, on Jolt: bodies, joints and
// collidables that join or leave a live RigidBodyCollection, what a sleeping
// body does when its support changes, and field values an engine must survive.
#include "doctest/doctest.h"
#include "x3d/nodes/BallJoint.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/Contact.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/physics.hpp"

#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <string>

using namespace x3d::runtime;
using x3d::core::MFNode;
using x3d::core::SFVec3f;
namespace sdk = x3d::sdk;

namespace {

struct World {
  std::unique_ptr<RuntimeSession> s;
  int frame = 0;

  explicit World(const std::string &scene) {
    SessionOptions options;
    options.physics.backend = sdk::makeJoltBackend();
    s = RuntimeSession::create(
        sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + scene + "</Scene></X3D>",
                           sdk::Encoding::XML),
        std::move(options));
    s->tick(0);
  }
  void run(int ticks) {
    for (int i = 0; i < ticks; ++i) s->tick(++frame / 60.0);
  }
  std::shared_ptr<x3d::nodes::X3DNode> node(const char *def) { return s->scene().resolve(def); }
  template <class T> void write(const char *def, const char *field, T value) {
    REQUIRE(s->context().writeField(node(def).get(), field, std::any(std::move(value))) ==
            FieldWriteResult::Ok);
  }
  static float y(const std::shared_ptr<x3d::nodes::X3DNode> &n) {
    auto *b = dynamic_cast<const x3d::nodes::RigidBody *>(n.get());
    REQUIRE(b);
    return b->getPosition().y;
  }
  float y(const char *def) { return y(node(def)); }
  bool awake(const char *def) {
    const auto state =
        s->physics()->bodyState(dynamic_cast<const x3d::nodes::RigidBody &>(*node(def)));
    REQUIRE(state);
    return state->awake;
  }
  bool touching(const char *def) {
    return dynamic_cast<const x3d::nodes::CollisionSensor &>(*node(def)).getIsActive();
  }
  std::shared_ptr<x3d::nodes::X3DNode> add(const char *parent, const char *field,
                                           const std::string &text) {
    const auto made = s->createNodes(text);
    REQUIRE(made.size() == 1);
    s->insertNode(node(parent).get(), field, 1000, made[0]);
    return made[0];
  }
  std::size_t indexOf(const char *parent, const char *field, const char *child) {
    const auto all = s->childNodes(node(parent).get(), field);
    for (std::size_t i = 0; i < all.size(); ++i)
      if (all[i] == node(child)) return i;
    FAIL("no such child");
    return 0;
  }
  void remove(const char *parent, const char *field, const char *child) {
    s->removeNode(node(parent).get(), field, indexOf(parent, field, child));
  }
};

std::string solid(const char *def, const char *geometry) {
  return std::string("<CollidableShape DEF='") + def +
         "' containerField='geometry'><Shape DEF='" + def + "Look' containerField='shape'>" +
         geometry + "</Shape></CollidableShape>";
}

std::string body(const std::string &def, const char *position, const char *extra = "",
                 const char *geometry = "<Box size='1 1 1'/>") {
  return "<RigidBody DEF='" + def + "' containerField='bodies' position='" + position + "' " +
         extra + ">" + solid((def + "Shape").c_str(), geometry) + "</RigidBody>";
}

const std::string kFloor = body("Floor", "0 0 0", "fixed='true'", "<Box size='20 1 20'/>");
const char *kSleepy = "<RigidBodyCollection DEF='C' autoDisable='true' disableTime='0.1'>";
const char *kSensor = "<CollisionSensor DEF='Touch'><CollisionCollection DEF='Watch' "
                      "containerField='collider'>"
                      "<CollidableShape USE='FloorShape'/><CollidableShape USE='BShape'/>"
                      "</CollisionCollection></CollisionSensor>";

} // namespace

TEST_SUITE_BEGIN("physics edits");

TEST_CASE("Physics edit: a body added to a running collection is simulated") {
  World w("<RigidBodyCollection DEF='C'>" + kFloor + body("B", "0 3 0") +
          "</RigidBodyCollection><RigidBodyCollection DEF='D'>" + body("Other", "50 5 0") +
          "</RigidBodyCollection>");
  w.run(10);
  const auto fresh = w.add("C", "bodies", body("New", "4 3 0"));
  CHECK(w.s->physics()->bodyCount() == 3);
  w.run(120);
  CHECK(w.s->physics()->bodyCount() == 4);
  CHECK(World::y(fresh) == doctest::Approx(1.0).epsilon(0.05));
  // The other collection keeps its own pace: one world step per step.
  CHECK(w.y("Other") == doctest::Approx(5 - 0.5 * 9.8 * std::pow(130 / 60.0, 2)).epsilon(0.03));
}

TEST_CASE("Physics edit: a body taken out of bodies stops though a joint still names it") {
  World w("<RigidBodyCollection DEF='C'>" + body("A", "0 5 0") + body("B", "2 5 0") +
          "<BallJoint DEF='J' anchorPoint='1 5 0' containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/><RigidBody USE='B' containerField='body2'/>"
          "</BallJoint></RigidBodyCollection>");
  w.run(10);
  w.remove("C", "bodies", "B");
  w.run(1);
  const float a = w.y("A"), b = w.y("B");
  CHECK(w.s->physics()->bodyCount() == 1);
  w.run(30);
  CHECK(w.y("B") == b);
  CHECK(w.y("A") < a - 1.0f); // the joint went with it, so A falls freely
  // Put back, it moves again and the joint holds again.
  w.s->insertNode(w.node("C").get(), "bodies", 1000, w.node("B"));
  w.run(30);
  CHECK(w.y("B") < b - 0.5f);
}

TEST_CASE("Physics edit: joints added and removed at run time take effect") {
  World w("<RigidBodyCollection DEF='C'>" + body("A", "0 5 0") + "</RigidBodyCollection>");
  w.run(1);
  const auto joint = w.add("C", "joints",
                           "<BallJoint anchorPoint='0 5 0' containerField='joints'/>");
  auto *ball = dynamic_cast<x3d::nodes::BallJoint *>(joint.get());
  REQUIRE(ball);
  // Unresolved until body1 names a body of the collection.
  w.run(1);
  REQUIRE(w.s->context().writeField(ball, "body1", std::any(x3d::core::SFNode{w.node("A")})) ==
          FieldWriteResult::Ok);
  w.run(1);
  const float held = w.y("A");
  w.run(60);
  CHECK(w.y("A") == doctest::Approx(held).epsilon(0.01));
  CHECK(w.s->physics()->jointCount() == 1);
  w.s->removeNode(w.node("C").get(), "joints", 0);
  w.run(60);
  CHECK(w.s->physics()->jointCount() == 0);
  CHECK(w.y("A") < held - 3.0f);
}

TEST_CASE("Physics edit: a joint whose bodies are cleared holds nothing") {
  World w("<RigidBodyCollection DEF='C'>" + body("A", "0 5 0") +
          "<BallJoint DEF='J' anchorPoint='0 5 0' containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/></BallJoint></RigidBodyCollection>");
  w.run(30);
  const float held = w.y("A");
  CHECK(held == doctest::Approx(5.0).epsilon(0.01));
  w.write("J", "body1", x3d::core::SFNode{});
  w.run(60);
  CHECK(w.y("A") < held - 3.0f);
}

TEST_CASE("Physics edit: a collection added to a scene without one is simulated") {
  World w("<Transform DEF='T'/>");
  const auto made = w.s->createNodes("<RigidBodyCollection>" + body("B", "0 5 0") +
                                     "</RigidBodyCollection>");
  w.s->insertNode(nullptr, "", 0, made.at(0));
  w.run(30);
  REQUIRE(w.s->physics());
  CHECK(w.s->physics()->bodyCount() == 1);
  CHECK(World::y(w.s->childNodes(made[0].get(), "bodies").at(0)) < 4.0f);
}

TEST_CASE("Physics edit: a body listed twice is one body") {
  World w("<RigidBodyCollection DEF='C'>" + body("B", "0 5 0") +
          "<RigidBody USE='B' containerField='bodies'/></RigidBodyCollection>");
  w.run(30);
  CHECK(w.s->physics()->bodyCount() == 1);
  CHECK(w.y("B") == doctest::Approx(5 - 0.5 * 9.8 * 0.25).epsilon(0.03));
}

TEST_CASE("Physics edit: new collision geometry replaces the old") {
  SUBCASE("a collidable's Shape geometry") {
    World w("<RigidBodyCollection DEF='C'>" + kFloor + body("B", "0 3 0") +
            "</RigidBodyCollection>");
    w.run(120);
    CHECK(w.y("B") == doctest::Approx(1.0).epsilon(0.05));
    w.s->removeNode(w.node("BShapeLook").get(), "geometry", 0);
    w.add("BShapeLook", "geometry", "<Box size='1 3 1'/>");
    w.run(120);
    CHECK(w.y("B") == doctest::Approx(2.0).epsilon(0.05));
  }
  SUBCASE("a mesh's coordinates") {
    World w("<RigidBodyCollection DEF='C'>" +
            body("Floor", "0 0 0", "fixed='true'",
                 "<IndexedFaceSet solid='false' coordIndex='0 1 2 3 -1'>"
                 "<Coordinate DEF='Points' point='-9 0 9 9 0 9 9 0 -9 -9 0 -9'/>"
                 "</IndexedFaceSet>") +
            body("B", "0 3 0") + "</RigidBodyCollection>");
    w.run(120);
    CHECK(w.y("B") == doctest::Approx(0.5).epsilon(0.1));
    w.write("Points", "point",
            x3d::core::MFVec3f{{-9, -2, 9}, {9, -2, 9}, {9, -2, -9}, {-9, -2, -9}});
    w.run(120);
    CHECK(w.y("B") == doctest::Approx(-1.5).epsilon(0.1));
  }
}

TEST_CASE("Physics edit: a body whose new geometry has no surface drops the old collidable") {
  World w("<RigidBodyCollection DEF='C'>" + kFloor + body("B", "0 3 0") +
          "</RigidBodyCollection>");
  w.run(2);
  w.remove("B", "geometry", "BShape");
  w.add("B", "geometry",
        "<CollidableShape containerField='geometry'><Shape containerField='shape'>"
        "<LineSet vertexCount='2'><Coordinate point='0 0 0 1 0 0'/></LineSet></Shape>"
        "</CollidableShape>");
  const float held = w.y("B");
  w.run(60);
  // Left out, as a collection built with it would leave it out.
  CHECK(w.s->physics()->droppedBodyCount() == 1);
  CHECK(w.s->physics()->bodyCount() == 1);
  CHECK(w.y("B") == held);
  // A surface brings it back.
  w.add("B", "geometry", solid("Again", "<Box size='1 1 1'/>"));
  w.run(120);
  CHECK(w.s->physics()->droppedBodyCount() == 0);
  CHECK(w.y("B") == doctest::Approx(1.0).epsilon(0.05));
}

TEST_CASE("Physics edit: a body keeps its collidables' offsets when it leaves and returns") {
  // The step writes each collidable's world placement into its translation; that
  // must not be read back as an offset from the body.
  World w("<RigidBodyCollection DEF='C'>" + kFloor + body("B", "0 6 0") +
          "</RigidBodyCollection><RigidBodyCollection DEF='Idle'/>");
  w.run(5);
  SUBCASE("collection paused") {
    w.write("C", "enabled", x3d::core::SFBool{false});
    w.run(5);
    w.write("C", "enabled", x3d::core::SFBool{true});
  }
  SUBCASE("body taken out and put back") {
    const auto b = w.node("B");
    w.s->insertNode(w.node("Idle").get(), "joints", 0,
                    w.s->createNodes("<BallJoint containerField='joints'/>").at(0));
    auto *joint = w.s->childNodes(w.node("Idle").get(), "joints").at(0).get();
    w.s->insertNode(joint, "body1", 0, b); // keeps B in the scene
    w.remove("C", "bodies", "B");
    w.run(5);
    w.s->insertNode(w.node("C").get(), "bodies", 1000, b);
  }
  w.run(180);
  CHECK(w.y("B") == doctest::Approx(1.0).epsilon(0.05));
}

TEST_CASE("Physics edit: an authored joint leaves with the bodies it joined running") {
  World w("<RigidBodyCollection DEF='C'>" + body("A", "0 5 0") + body("B", "2 5 0") +
          "<BallJoint forceOutput='\"ALL\"' anchorPoint='1 5 0' containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/></BallJoint></RigidBodyCollection>");
  w.run(5);
  w.s->removeNode(w.node("C").get(), "joints", 0);
  w.run(60);
  CHECK(w.y("A") == doctest::Approx(w.y("B")).epsilon(0.1));
}

TEST_CASE("Physics edit: a MotorJoint axis change turns the body the new way") {
  World w("<RigidBodyCollection DEF='C' gravity='0 0 0'>" + body("A", "0 0 0") +
          "<MotorJoint DEF='M' axis1Torque='1' motor1Axis='0 1 0' enabledAxes='1' "
          "containerField='joints'><RigidBody USE='A' containerField='body1'/></MotorJoint>"
          "</RigidBodyCollection>");
  w.run(10);
  auto spin = [&] {
    return dynamic_cast<const x3d::nodes::RigidBody &>(*w.node("A")).getAngularVelocity();
  };
  CHECK(spin().y > 0.1f);
  w.write("M", "motor1Axis", SFVec3f{1, 0, 0});
  w.write("A", "angularVelocity", SFVec3f{0, 0, 0});
  w.run(10);
  CHECK(spin().x > 0.1f);
  CHECK(std::fabs(spin().y) < 0.01f);
}

TEST_CASE("Physics edit: autoDamp brings a light body to rest") {
  World w("<RigidBodyCollection DEF='C' gravity='0 0 0'>" +
          body("B", "0 0 0", "mass='0.001' autoDamp='true' linearDampingFactor='0.5' "
                             "angularDampingFactor='0.5' linearVelocity='1 0 0' "
                             "angularVelocity='0 1 0'") +
          "</RigidBodyCollection>");
  w.run(60);
  const auto &b = dynamic_cast<const x3d::nodes::RigidBody &>(*w.node("B"));
  CHECK(std::fabs(b.getLinearVelocity().x) < 0.01f);
  CHECK(std::fabs(b.getAngularVelocity().y) < 0.01f);
  CHECK(std::fabs(b.getPosition().x) < 0.1f);
}

TEST_CASE("Physics edit: a fixed body moved far in one tick gets there") {
  World w("<RigidBodyCollection DEF='C'>" + kFloor + "</RigidBodyCollection>");
  w.run(2);
  w.write("Floor", "position", SFVec3f{0, 9000, 0});
  w.run(3);
  CHECK(w.y("Floor") == doctest::Approx(9000.0));
}

TEST_CASE("Physics edit: collidables moved into and out of a disabled space") {
  World w("<RigidBodyCollection DEF='C'>" + kFloor + body("B", "0 3 0") +
          "<CollisionCollection DEF='Collider' containerField='collider'>"
          "<CollisionSpace DEF='Off' enabled='false'/><CollidableShape USE='BShape'/>"
          "</CollisionCollection></RigidBodyCollection>");
  w.run(120);
  CHECK(w.y("B") == doctest::Approx(1.0).epsilon(0.05));
  w.s->insertNode(w.node("Off").get(), "collidables", 0, w.node("FloorShape"));
  w.run(60);
  CHECK(w.y("B") < -1.0f);
}

TEST_CASE("Physics edit: a sleeping body wakes when what holds it changes") {
  World w(kSleepy + kFloor + body("B", "0 1.2 0", "autoDisable='true'") +
          "</RigidBodyCollection>");
  w.run(120);
  REQUIRE_FALSE(w.awake("B"));
  SUBCASE("its floor leaves the collection") { w.remove("C", "bodies", "Floor"); }
  SUBCASE("its floor is disabled") { w.write("Floor", "enabled", x3d::core::SFBool{false}); }
  SUBCASE("its floor stops colliding") {
    w.write("FloorShape", "enabled", x3d::core::SFBool{false});
  }
  SUBCASE("its floor moves away") { w.write("Floor", "position", SFVec3f{0, -40, 0}); }
  SUBCASE("its floor is made free") { w.write("Floor", "fixed", x3d::core::SFBool{false}); }
  SUBCASE("gravity changes") { w.write("C", "gravity", SFVec3f{0, 9.8f, 0}); }
  w.run(60);
  CHECK(std::fabs(w.y("B") - 1.0f) > 1.0f);
}

TEST_CASE("Physics edit: a body with autoDisable turned off at run time wakes") {
  World w(kSleepy + kFloor + body("B", "0 1.2 0", "autoDisable='true'") +
          "</RigidBodyCollection>");
  w.run(120);
  REQUIRE_FALSE(w.awake("B"));
  w.write("B", "autoDisable", x3d::core::SFBool{false});
  w.run(5);
  CHECK(w.awake("B"));
}

TEST_CASE("Physics edit: a sleeping body still touches its floor") {
  World w(kSleepy + kFloor + body("B", "0 1.2 0", "autoDisable='true'") +
          "</RigidBodyCollection>" + kSensor);
  w.run(120);
  REQUIRE_FALSE(w.awake("B"));
  CHECK(w.touching("Touch"));
  w.write("B", "position", SFVec3f{0, 9, 0});
  w.run(3);
  CHECK_FALSE(w.touching("Touch"));
}

TEST_CASE("Physics edit: a CollisionSensor goes quiet when the simulation stops") {
  World w("<RigidBodyCollection DEF='C'>" + kFloor + body("B", "0 1 0") +
          "</RigidBodyCollection>" + kSensor);
  w.run(30);
  REQUIRE(w.touching("Touch"));
  SUBCASE("collection disabled") { w.write("C", "enabled", x3d::core::SFBool{false}); }
  SUBCASE("bodies disabled") {
    w.write("B", "enabled", x3d::core::SFBool{false});
    w.write("Floor", "enabled", x3d::core::SFBool{false});
  }
  SUBCASE("collection removed") {
    const auto roots = w.s->childNodes(nullptr, "");
    w.s->removeNode(nullptr, "", 0);
  }
  w.run(3);
  CHECK_FALSE(w.touching("Touch"));
}

TEST_CASE("Physics edit: minBounceSpeed is the engine contacts' threshold") {
  auto rebound = [](const char *threshold) {
    World w("<RigidBodyCollection DEF='C' gravity='0 0 0'>" + kFloor +
            body("B", "0 1.02 0", "linearVelocity='0 -0.5 0'") +
            "<CollisionCollection containerField='collider' bounce='1' minBounceSpeed='" +
            threshold + "'/></RigidBodyCollection>");
    w.run(30);
    return dynamic_cast<const x3d::nodes::RigidBody &>(*w.node("B")).getLinearVelocity().y;
  };
  CHECK(rebound("0.1") == doctest::Approx(0.5).epsilon(0.05));
  CHECK(rebound("0.8") == doctest::Approx(0.0));
}

TEST_CASE("Physics edit: a hostile iteration count does not hang the step") {
  World w("<RigidBodyCollection DEF='C' iterations='2000000000' preferAccuracy='true'>" + kFloor +
          body("B", "0 1 0") + "</RigidBodyCollection>");
  const auto start = std::chrono::steady_clock::now();
  w.run(30);
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(20));
  CHECK(w.y("B") == doctest::Approx(1.0).epsilon(0.05));
}

TEST_CASE("Physics edit: non-finite and extreme body fields leave the others running") {
  const float inf = std::numeric_limits<float>::infinity();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  for (const float bad : {nan, inf, -inf, 3e38f, 1e-40f}) {
    CAPTURE(bad);
    for (const char *field : {"position", "linearVelocity", "angularVelocity", "centerOfMass",
                              "forces", "torques", "mass", "inertia", "orientation"}) {
      const std::string f = field;
      CAPTURE(f);
      World w("<RigidBodyCollection DEF='C'>" + kFloor + body("Bad", "4 2 0") +
              body("B", "-4 2 0") + "</RigidBodyCollection>");
      w.run(5);
      if (f == "mass") w.write("Bad", field, x3d::core::SFFloat{bad});
      else if (f == "forces" || f == "torques")
        w.write("Bad", field, x3d::core::MFVec3f{{bad, 0, bad}});
      else if (f == "orientation") w.write("Bad", field, x3d::core::SFRotation{bad, 0, 1, bad});
      else if (f == "inertia") {
        x3d::core::SFMatrix3f m{};
        m.matrix[0][0] = m.matrix[1][2] = bad;
        w.write("Bad", field, m);
      } else w.write("Bad", field, SFVec3f{bad, 1, bad});
      w.run(90);
      CHECK(w.y("B") == doctest::Approx(1.0).epsilon(0.05));
    }
  }
}

TEST_CASE("Physics edit: extreme authored sizes, collection and joint fields are survived") {
  const std::string extremes[] = {
      "<RigidBodyCollection gravity='3e38 -3e38 0' DEF='C'>" + body("B", "0 0 0"),
      "<RigidBodyCollection contactSurfaceThickness='3e38' maxCorrectionSpeed='3e38' DEF='C'>" +
          kFloor + body("B", "0 1 0"),
      "<RigidBodyCollection constantForceMix='3e38' errorCorrection='1' DEF='C'>" + kFloor +
          body("B", "0 1 0"),
      "<RigidBodyCollection constantForceMix='1e-38' errorCorrection='0' DEF='C'>" + kFloor +
          body("B", "0 1 0"),
      "<RigidBodyCollection DEF='C'>" + body("B", "0 1 0", "", "<Box size='3e38 3e38 1'/>"),
      "<RigidBodyCollection DEF='C'>" + body("B", "0 1 0", "", "<Sphere radius='3e38'/>") +
          body("A", "0 1 0", "", "<Cylinder radius='1e-30' height='3e38'/>"),
      "<RigidBodyCollection DEF='C'>" + body("B", "3e38 1 0", "linearVelocity='3e38 0 3e38' "
                                             "angularVelocity='3e38 0 0'") + kFloor,
      "<RigidBodyCollection DEF='C'>" + body("B", "0 1 0", "autoDamp='true' "
                                             "linearDampingFactor='3e38' angularDampingFactor='3e38' "
                                             "linearVelocity='1 0 0' angularVelocity='1 2 3'") + kFloor,
      "<RigidBodyCollection DEF='C'>" + body("A", "0 1 0") + body("B", "3 1 0") +
          "<BallJoint anchorPoint='3e38 0 0' containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/><RigidBody USE='B' containerField='body2'/>"
          "</BallJoint>",
      "<RigidBodyCollection DEF='C'>" + body("A", "0 1 0") + body("B", "3 1 0") +
          "<SingleAxisHingeJoint axis='3e38 3e38 0' minAngle='-3' maxAngle='3' "
          "containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/><RigidBody USE='B' containerField='body2'/>"
          "</SingleAxisHingeJoint>",
      "<RigidBodyCollection DEF='C'>" + body("A", "0 1 0") + body("B", "3 1 0") +
          "<SliderJoint axis='0 1 0' sliderForce='3e38' minSeparation='-3e38' maxSeparation='3e38' "
          "containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/><RigidBody USE='B' containerField='body2'/>"
          "</SliderJoint>",
      "<RigidBodyCollection DEF='C'>" + body("A", "0 1 0") + body("B", "3 1 0") +
          "<DoubleAxisHingeJoint axis1='0 1 0' axis2='1 0 0' suspensionForce='3e38' "
          "maxTorque1='3e38' desiredAngularVelocity1='3e38' stop1ConstantForceMix='1e-38' "
          "containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/><RigidBody USE='B' containerField='body2'/>"
          "</DoubleAxisHingeJoint>",
  };
  for (const std::string &scene : extremes) {
    CAPTURE(scene);
    World w(scene + "</RigidBodyCollection>");
    w.run(60);
    const auto &b = dynamic_cast<const x3d::nodes::RigidBody &>(*w.node("B"));
    CHECK(std::isfinite(b.getPosition().x + b.getPosition().y + b.getPosition().z));
    CHECK(std::isfinite(b.getLinearVelocity().y + b.getAngularVelocity().x));
  }
}

TEST_SUITE_END();

TEST_CASE("Physics edit: a body starts at the engine's speed limit") {
  for (const char *v : {"100000 100000 100000", "3e38 1 -3e38", "57735.03 57735.03 57735.03"}) {
    const std::string speeds = std::string("linearVelocity='") + v + "' angularVelocity='" + v + "'";
    CAPTURE(speeds);
    World w("<RigidBodyCollection DEF='C' gravity='0 0 0'>" +
            body("B", "0 0 0", speeds.c_str()) +
            "</RigidBodyCollection>");
    w.run(2);
    CHECK(std::isfinite(w.y("B")));
  }
}

TEST_CASE("Physics edit: a joint between bodies too far apart to solve leaves poses finite") {
  for (const char *fixed : {"", "fixed='true'"})
    for (const char *far : {"1e9 0 1.6e7", "0.5 1e9 -1e9", "1e6 0 0"})
      for (const std::string joint : {"BallJoint", "SingleAxisHingeJoint"}) {
        CAPTURE(std::string(fixed));
        CAPTURE(std::string(far));
        CAPTURE(joint);
        World w("<RigidBodyCollection DEF='C'>" + body("A", "0 1 0", fixed) + body("B", far) +
                body("Free", "0 1 9") + kFloor +
                "<" + joint + " containerField='joints'><RigidBody USE='A' containerField='body1'/>"
                "<RigidBody USE='B' containerField='body2'/></" + joint + "></RigidBodyCollection>");
        w.run(5);
        w.write("C", "constantForceMix", x3d::core::SFFloat{0}); // from soft to rigid
        w.run(40);
        for (const char *def : {"A", "B"}) {
          const auto &b = dynamic_cast<const x3d::nodes::RigidBody &>(*w.node(def));
          const auto p = b.getPosition(), v = b.getLinearVelocity();
          const auto q = b.getOrientation();
          CHECK(std::isfinite(p.x + p.y + p.z));
          CHECK(std::isfinite(v.x + v.y + v.z));
          CHECK(std::isfinite(q.x + q.y + q.z + q.angle));
        }
        CHECK(w.y("Free") == doctest::Approx(1.0).epsilon(0.05));
      }
}

TEST_CASE("Physics edit: a moving surface without a mass, and a shape far from its body, simulate") {
  const char *triangle =
      "<IndexedFaceSet solid='false' coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 0 1'/>"
      "</IndexedFaceSet>";
  for (const char *mass : {"mass='0'", "mass='-1'"}) {
    CAPTURE(std::string(mass));
    World w("<RigidBodyCollection DEF='C' gravity='0 -10 0'>" + body("B", "0 0 0", mass, triangle) +
            "</RigidBodyCollection>");
    w.run(60);
    CHECK(w.y("B") == doctest::Approx(-5.0).epsilon(0.05));
  }
  for (const char *shift : {"-3e38 -3e38 -3e38", "1e7 1e6 -1e7"}) {
    CAPTURE(std::string(shift));
    World w("<RigidBodyCollection DEF='C' gravity='0 0 0'>"
            "<RigidBody DEF='B' containerField='bodies' centerOfMass='100 1e10 100' angularVelocity='1 2 3'>"
            "<CollidableShape containerField='geometry' translation='" + std::string(shift) + "'>"
            "<Shape containerField='shape'><Box size='1 1 1'/></Shape></CollidableShape></RigidBody>"
            "</RigidBodyCollection>");
    w.run(30);
    CHECK(std::isfinite(w.y("B")));
  }
}

namespace {

// A ball over a floor no RigidBody holds, listed by the collection's collider.
const std::string kScenery =
    "<CollidableShape DEF='Ground' translation='0 0 0'><Shape DEF='GroundLook' containerField='shape'>"
    "<Box DEF='GroundBox' size='20 1 20'/></Shape></CollidableShape>"
    "<RigidBodyCollection DEF='C' autoDisable='true' disableTime='0.1'>" + body("B", "0 2 0", "autoDisable='true'") +
    "<CollisionCollection DEF='Hits' bounce='0' containerField='collider'>"
    "<CollidableShape USE='Ground' containerField='collidables'/>"
    "<CollidableShape USE='BShape' containerField='collidables'/></CollisionCollection>"
    "</RigidBodyCollection>"
    "<CollisionSensor DEF='Touch'><CollisionCollection USE='Hits' containerField='collider'/>"
    "</CollisionSensor>";

} // namespace

TEST_CASE("Physics edit: a listed collidable without a body holds up what rests on it") {
  World w(kScenery);
  w.run(120);
  CHECK(w.y("B") == doctest::Approx(1.0).epsilon(0.05));
  CHECK_FALSE(w.awake("B"));
  CHECK(w.touching("Touch")); // still, with the body asleep
  CHECK(w.s->physics()->bodyCount() == 1);
  const auto &sensor = dynamic_cast<const x3d::nodes::CollisionSensor &>(*w.node("Touch"));
  REQUIRE(sensor.getContacts().size() == 1);
  const auto &contact = dynamic_cast<const x3d::nodes::Contact &>(*sensor.getContacts()[0]);
  const bool first = contact.getGeometry1() == w.node("Ground");
  CHECK((first ? contact.getGeometry1() : contact.getGeometry2()) == w.node("Ground"));
  CHECK((first ? contact.getBody1() : contact.getBody2()) == nullptr);
  CHECK((first ? contact.getBody2() : contact.getBody1()) == w.node("B"));
}

TEST_CASE("Physics edit: moving, reshaping or disabling a collidable without a body moves what rests on it") {
  {
    World w(kScenery);
    w.run(120);
    for (int i = 1; i <= 50; ++i) {
      w.write("Ground", "translation", SFVec3f{0, 0.01f * i, 0});
      w.run(1);
    }
    w.run(60);
    CHECK(w.y("B") == doctest::Approx(1.5).epsilon(0.05));
    w.write("Ground", "translation", SFVec3f{100, 0, 0});
    w.run(60);
    CHECK(w.y("B") < 0);
  }
  {
    World w(kScenery);
    w.run(120);
    w.remove("GroundLook", "geometry", "GroundBox");
    w.add("GroundLook", "geometry", "<Box size='20 0.2 20'/>");
    w.run(120);
    CHECK(w.y("B") == doctest::Approx(0.6).epsilon(0.08));
  }
  for (const char *off : {"Ground", "Hits"}) {
    CAPTURE(std::string(off));
    World w(kScenery);
    w.run(120);
    w.write(off, "enabled", x3d::core::SFBool{false});
    w.run(60);
    CHECK(w.y("B") < 0);
    CHECK_FALSE(w.touching("Touch"));
  }
}

TEST_CASE("Physics edit: a collidable joins and leaves the scenery with the collider's list") {
  World w(kScenery);
  w.run(120);
  w.remove("Hits", "collidables", "Ground");
  w.run(60);
  CHECK(w.y("B") < 0);
  // One that a body holds is that body's, not scenery.
  World held("<RigidBodyCollection DEF='C' gravity='0 0 0'>" +
             body("A", "0 5 0", "linearVelocity='0 -1 0'") + body("B", "9 0 0") +
             "<CollisionCollection containerField='collider'>"
             "<CollidableShape USE='AShape' containerField='collidables'/>"
             "<CollidableShape USE='BShape' containerField='collidables'/></CollisionCollection>"
             "</RigidBodyCollection>");
  held.run(60);
  CHECK(held.y("A") == doctest::Approx(4.0).epsilon(0.01));
}

TEST_CASE("Physics edit: bodies a joint holds collide again once it is gone") {
  // Two boxes overlapping by 0.1 m at their hinge.
  World w("<RigidBodyCollection DEF='C' gravity='0 0 0' autoDisable='false'>" + body("A", "0 0 0") +
          body("B", "0.9 0 0") +
          "<SingleAxisHingeJoint DEF='J' axis='0 0 1' anchorPoint='0.45 0 0' containerField='joints'>"
          "<RigidBody USE='A' containerField='body1'/><RigidBody USE='B' containerField='body2'/>"
          "</SingleAxisHingeJoint></RigidBodyCollection>");
  auto x = [&](const char *def) {
    return dynamic_cast<const x3d::nodes::RigidBody &>(*w.node(def)).getPosition().x;
  };
  w.run(60);
  CHECK(x("B") - x("A") == doctest::Approx(0.9).epsilon(0.001));
  w.remove("C", "joints", "J");
  w.run(60);
  CHECK(x("B") - x("A") > 0.95f);
}
