// X3D 4.1 HAnimPose: poses in HAnimHumanoid.children drive the skeleton's
// joints by name (HAnimPoseSystem).
#include "doctest/doctest.h"
#include "HAnimPoseSystem.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimPose.hpp"

#include <any>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {
constexpr float kHalfPi = std::numbers::pi_v<float> / 2;

struct Fixture {
  Scene scene;
  X3DExecutionContext ctx;
  std::shared_ptr<HAnimHumanoid> human = std::make_shared<HAnimHumanoid>();
  std::shared_ptr<HAnimJoint> root = std::make_shared<HAnimJoint>();
  std::shared_ptr<HAnimJoint> knee = std::make_shared<HAnimJoint>();
  std::shared_ptr<HAnimJoint> extra = std::make_shared<HAnimJoint>();
  std::shared_ptr<HAnimPose> pose = std::make_shared<HAnimPose>();
  std::shared_ptr<HAnimJoint> poseRoot = std::make_shared<HAnimJoint>();
  std::shared_ptr<HAnimJoint> poseKnee = std::make_shared<HAnimJoint>();
  std::vector<bool> active;
  explicit Fixture(double duration = 0) {
    root->setName("humanoid_root");
    knee->setName("l_knee");
    extra->setName("custom_tail");
    root->setChildren(MFNode{knee, extra});
    human->setSkeleton(MFNode{root});
    // The pose's joint tree: root moved up, knee bent 90 degrees about X.
    poseRoot->setName("humanoid_root");
    poseRoot->setTranslation({0, 2, 0});
    poseKnee->setName("l_knee");
    poseKnee->setRotation({1, 0, 0, kHalfPi});
    poseKnee->setScale({2, 2, 2});
    poseRoot->setChildren(MFNode{poseKnee});
    pose->setName("crouch");
    pose->setChildren(MFNode{poseRoot});
    pose->setTransitionDuration(duration);
    human->setChildren(MFNode{pose});
    scene.addRootNode(human);
    ctx.buildSceneGraph(scene);
    attachStandardRuntime(scene, ctx);
    ctx.addFieldWriteListener([this](const FieldAddress &a) {
      if (a.node == pose.get() && a.field == "isActive") active.push_back(pose->getIsActive());
    });
    ctx.tick(0);
  }
  void send(const char *field, std::any value) { ctx.postEvent(pose.get(), field, std::move(value)); }
};
}

TEST_CASE("commencePose sets matching joints at once when transitionDuration is 0") {
  Fixture f;
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  CHECK(f.root->getTranslation().y == doctest::Approx(2));
  CHECK(f.knee->getRotation().angle == doctest::Approx(kHalfPi));
  CHECK(f.knee->getRotation().x == doctest::Approx(1));
  CHECK(f.knee->getScale().x == doctest::Approx(2));
  CHECK(f.extra->getRotation().angle == doctest::Approx(0)); // not in the pose
  CHECK(f.poseKnee->getRotation().angle == doctest::Approx(kHalfPi)); // pose data unchanged
  CHECK(f.active == std::vector<bool>{false});
  CHECK_FALSE(f.pose->getIsActive());
}

TEST_CASE("a transition blends over transitionDuration and reports isActive") {
  Fixture f(2.0);
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  CHECK(f.root->getTranslation().y == doctest::Approx(0));
  CHECK(f.pose->getIsActive());
  f.ctx.tick(2);
  CHECK(f.root->getTranslation().y == doctest::Approx(1));
  CHECK(f.knee->getRotation().angle == doctest::Approx(kHalfPi / 2));
  CHECK(f.knee->getScale().x == doctest::Approx(1.5));
  f.ctx.tick(3);
  CHECK(f.root->getTranslation().y == doctest::Approx(2));
  CHECK_FALSE(f.pose->getIsActive());
  f.ctx.tick(4); // ended: no further writes
  REQUIRE(f.active.size() == 2);
}

TEST_CASE("set_startTime schedules the transition") {
  Fixture f(1.0);
  f.send("set_startTime", std::any(SFTime{5}));
  f.ctx.tick(1);
  CHECK_FALSE(f.pose->getIsActive());
  f.ctx.tick(5);
  CHECK(f.pose->getIsActive());
  f.ctx.tick(5.5);
  CHECK(f.root->getTranslation().y == doctest::Approx(1));
  f.ctx.tick(7);
  CHECK(f.root->getTranslation().y == doctest::Approx(2));
  CHECK_FALSE(f.pose->getIsActive());
}

TEST_CASE("set_fraction blends from the values when the first fraction arrived") {
  Fixture f;
  f.root->setTranslation({0, 1, 0});
  f.send("set_fraction", std::any(SFFloat{0.5f}));
  f.ctx.tick(1);
  CHECK(f.root->getTranslation().y == doctest::Approx(1.5));
  f.send("set_fraction", std::any(SFFloat{0.0f}));
  f.ctx.tick(2);
  CHECK(f.root->getTranslation().y == doctest::Approx(1));
  f.send("set_fraction", std::any(SFFloat{1.0f}));
  f.ctx.tick(3);
  CHECK(f.root->getTranslation().y == doctest::Approx(2));
  CHECK(f.knee->getRotation().angle == doctest::Approx(kHalfPi));
}

TEST_CASE("resetAllJoints returns every skeleton joint to the binding pose") {
  Fixture f;
  f.extra->setTranslation({1, 1, 1});
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  f.send("resetAllJoints", std::any(SFBool{true}));
  f.ctx.tick(2);
  for (const auto &joint : {f.root, f.knee, f.extra}) {
    CHECK(joint->getTranslation().y == doctest::Approx(0));
    CHECK(joint->getRotation().angle == doctest::Approx(0));
    CHECK(joint->getScale().x == doctest::Approx(1));
  }
}

TEST_CASE("enabled FALSE ignores inputs and stops a running transition") {
  Fixture f(2.0);
  f.pose->setEnabled(false);
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  CHECK_FALSE(f.pose->getIsActive());
  f.pose->setEnabled(true);
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(2);
  CHECK(f.pose->getIsActive());
  f.ctx.postEvent(f.pose.get(), "enabled", std::any(SFBool{false}));
  f.ctx.tick(3);
  CHECK_FALSE(f.pose->getIsActive());
  const float frozen = f.root->getTranslation().y;
  f.ctx.tick(5);
  CHECK(f.root->getTranslation().y == doctest::Approx(frozen));
}

TEST_CASE("loa limits a pose to joints of that level of articulation") {
  using hanim::HAnimPoseSystem;
  CHECK(HAnimPoseSystem::withinLoa("l_knee", -1));
  CHECK(HAnimPoseSystem::withinLoa("custom_tail", -1));
  CHECK(HAnimPoseSystem::withinLoa("humanoid_root", 0));
  CHECK_FALSE(HAnimPoseSystem::withinLoa("l_knee", 0));
  CHECK(HAnimPoseSystem::withinLoa("l_knee", 1));
  CHECK_FALSE(HAnimPoseSystem::withinLoa("custom_tail", 4));
  Fixture f;
  f.pose->setLoa(0);
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  CHECK(f.root->getTranslation().y == doctest::Approx(2));
  CHECK(f.knee->getRotation().angle == doctest::Approx(0)); // LOA 1 joint skipped
}

TEST_CASE("loa reads a joint name without its humanoid's prefix") {
  using hanim::HAnimPoseSystem;
  CHECK(HAnimPoseSystem::withinLoa("bob_l_knee", 1, "bob"));
  CHECK_FALSE(HAnimPoseSystem::withinLoa("bob_l_knee", 0, "bob"));
  CHECK_FALSE(HAnimPoseSystem::withinLoa("bob_l_knee", 1, "bo"));
  CHECK_FALSE(HAnimPoseSystem::withinLoa("bob_l_knee", 1));
  CHECK(HAnimPoseSystem::withinLoa("l_knee", 1, "l")); // the exact name wins
  Fixture f;
  f.human->setName("bob");
  f.knee->setName("bob_l_knee");
  f.poseKnee->setName("bob_l_knee");
  f.pose->setLoa(1);
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  CHECK(f.knee->getRotation().angle == doctest::Approx(kHalfPi));
}

TEST_CASE("starting a pose stops another pose of the same humanoid") {
  Fixture f(2.0);
  auto other = std::make_shared<HAnimPose>();
  other->setName("stand");
  other->setTransitionDuration(2.0);
  f.human->setChildren(MFNode{f.pose, other});
  f.ctx.tick(0.5); // the system re-reads the children list
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  CHECK(f.pose->getIsActive());
  f.ctx.postEvent(other.get(), "commencePose", std::any(SFBool{true}));
  f.ctx.tick(1.5);
  CHECK(other->getIsActive());
  CHECK_FALSE(f.pose->getIsActive());
}

// An authored pose in the humanoid's children, driven by a ROUTE from a
// TimeSensor's SFFloat fraction_changed (set_fraction is SFFloat, as the 4.1
// draft declares).
TEST_CASE("an authored HAnimPose takes a TimeSensor fraction") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.1'><Scene>
    <HAnimHumanoid name='h' version='2.0'>
      <HAnimJoint containerField='skeleton' name='humanoid_root'/>
      <HAnimPose DEF='P' name='up'>
        <HAnimJoint name='humanoid_root' translation='0 4 0'/>
      </HAnimPose>
    </HAnimHumanoid>
    <TimeSensor DEF='T' cycleInterval='4' loop='true'/>
    <ROUTE fromNode='T' fromField='fraction_changed' toNode='P' toField='set_fraction'/>
    </Scene></X3D>)");
  Scene &scene = doc.getScene();
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  const auto routes = ctx.buildFrom(scene);
  CHECK(routes.routesAdded == 1);
  attachStandardRuntime(scene, ctx);
  HAnimJoint *joint = nullptr;
  HAnimPose *pose = nullptr;
  detail::forEachNode(scene, [&](X3DNode *n) {
    if (auto *p = dynamic_cast<HAnimPose *>(n)) pose = p;
    if (auto *h = dynamic_cast<HAnimHumanoid *>(n))
      joint = dynamic_cast<HAnimJoint *>(h->getSkeleton().front().get());
  });
  REQUIRE(pose);
  REQUIRE(joint);
  ctx.tick(0);
  ctx.tick(1); // fraction 0.25
  CHECK(joint->getTranslation().y == doctest::Approx(1).epsilon(0.05));
}

TEST_CASE("a pose in HAnimHumanoid.poses drives the skeleton") {
  Fixture f;
  f.human->setPoses(MFNode{f.pose}); // listed in both fields: one transition
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(1);
  CHECK(f.root->getTranslation().y == doctest::Approx(2));
  f.root->setTranslation({0, 0, 0});
  f.human->setChildren(MFNode{}); // listed in poses alone
  f.ctx.tick(2);
  f.send("commencePose", std::any(SFBool{true}));
  f.ctx.tick(3);
  CHECK(f.root->getTranslation().y == doctest::Approx(2));
}
