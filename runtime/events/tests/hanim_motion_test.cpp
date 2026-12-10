#include "doctest/doctest.h"
#include "HAnimMotionSystem.hpp"
#include "JsonWriter.hpp"
#include "VrmlWriter.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"
#include "x3d/nodes/Transform.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

namespace {
struct Fixture {
  Scene scene;
  X3DExecutionContext ctx;
  std::shared_ptr<HAnimHumanoid> human = std::make_shared<HAnimHumanoid>();
  std::shared_ptr<HAnimJoint> root = std::make_shared<HAnimJoint>();
  std::shared_ptr<HAnimJoint> arm = std::make_shared<HAnimJoint>();
  std::shared_ptr<HAnimMotion> motion = std::make_shared<HAnimMotion>();
  std::shared_ptr<Transform> mirror = std::make_shared<Transform>();
  Fixture() {
    root->setName("root"); arm->setName("arm");
    human->setJoints(MFNode{root, arm});
    human->setSkeleton(MFNode{root, arm});
    human->setMotions(MFNode{motion});
    motion->setJoints("root, arm");
    motion->setChannels("4 Xposition, Yposition, Zrotation Xrotation, 2 Yposition Zrotation");
    motion->setValues(MFFloat{
      1, 2, 90, 90, 5, 45,
      3, 4, 0, 0, 6, 90,
      7, 8, 0, 0, 9, 180});
    motion->setFrameDuration(0.1);
    scene.addRootNode(human);
    scene.addRootNode(mirror);
    ctx.buildSceneGraph(scene);
    ctx.addRoute({root.get(), "translation"}, {mirror.get(), "translation"});
    attachStandardRuntime(scene, ctx);
  }
  void tick(double t) { ctx.tick(t); }
};
SFVec3f rotate(SFRotation r, SFVec3f v) {
  const float c = std::cos(r.angle), s = std::sin(r.angle);
  const SFVec3f a{r.x, r.y, r.z};
  const float dot = a.x*v.x+a.y*v.y+a.z*v.z;
  return {v.x*c+(a.y*v.z-a.z*v.y)*s+a.x*dot*(1-c),
          v.y*c+(a.z*v.x-a.x*v.z)*s+a.y*dot*(1-c),
          v.z*c+(a.x*v.y-a.y*v.x)*s+a.z*dot*(1-c)};
}
}

TEST_CASE("HAnimMotion frames, ordered Euler degrees and context events") {
  Fixture f;
  int routed = 0;
  f.ctx.addFieldWriteListener([&](const FieldAddress &a) {
    if (a.node == f.root.get() && a.field == "rotation") ++routed;
  });
  f.tick(1.0);
  CHECK(f.motion->getFrameCount() == 3);
  CHECK(f.motion->getCycleTime() == doctest::Approx(1.0));
  CHECK(f.motion->getElapsedTime() == doctest::Approx(0.0));
  CHECK(f.root->getTranslation() == (SFVec3f{1, 2, 0}));
  CHECK(f.mirror->getTranslation() == (SFVec3f{1, 2, 0}));
  CHECK(f.arm->getTranslation() == (SFVec3f{0, 5, 0}));
  const auto v = rotate(f.root->getRotation(), {0, 1, 0});
  CHECK(v.x == doctest::Approx(0).epsilon(0.001));
  CHECK(v.y == doctest::Approx(0).epsilon(0.001));
  CHECK(v.z == doctest::Approx(1).epsilon(0.001));
  CHECK(routed == 1);
  f.tick(1.1);
  CHECK(f.motion->getFrameIndex() == 1);
  CHECK(f.root->getTranslation() == (SFVec3f{3, 4, 0}));
  CHECK(f.motion->getElapsedTime() == doctest::Approx(0.1));
  f.tick(1.2);
  CHECK(f.motion->getFrameIndex() == 2);
  CHECK(f.arm->getTranslation() == (SFVec3f{0, 9, 0}));
  f.tick(1.3);
  CHECK(f.motion->getFrameIndex() == 2);
  f.tick(1.4);
  CHECK(f.motion->getFrameIndex() == 2);
}

TEST_CASE("HAnimMotion skips and reports ambiguous joint names") {
  Fixture f;
  f.arm->setName("root");
  std::size_t width = 0;
  const auto groups = hanim::HAnimMotionSystem::decode(*f.human, *f.motion, width);
  REQUIRE(groups.size() == 2);
  CHECK(width == 6);
  CHECK(groups[0].joint == nullptr);
  CHECK(groups[0].ambiguousJointName == "root");
  f.tick(0);
  CHECK(f.root->getTranslation() == SFVec3f{0, 0, 0});
  CHECK(f.arm->getTranslation() == SFVec3f{0, 0, 0});

  f.ctx.postEvent(f.arm.get(), "name", SFString{"arm"});
  f.ctx.process();
  f.tick(0.1);
  CHECK(f.root->getTranslation() == SFVec3f{3, 4, 0});
  CHECK(f.arm->getTranslation() == SFVec3f{0, 6, 0});

  f.ctx.postEvent(f.arm.get(), "name", SFString{"root"});
  f.ctx.process();
  f.tick(0.2);
  CHECK(f.motion->getFrameIndex() == 2);
  CHECK(f.root->getTranslation() == SFVec3f{3, 4, 0});
  CHECK(f.arm->getTranslation() == SFVec3f{0, 6, 0});
}

TEST_CASE("HAnimMotion consumes ambiguous channels and rebinds on a topology change") {
  Fixture f;
  auto duplicate = std::make_shared<HAnimJoint>();
  duplicate->setName("root");
  // Only the first group is ambiguous. The arm must read its own channels.
  REQUIRE(f.ctx.writeField(f.human.get(), "joints", MFNode{f.root, f.arm, duplicate}) == FieldWriteResult::Ok);
  f.tick(0);
  CHECK(f.root->getTranslation() == SFVec3f{0, 0, 0});
  CHECK(f.arm->getTranslation().y == 5);
  REQUIRE(f.ctx.writeField(f.human.get(), "joints", MFNode{f.arm}) == FieldWriteResult::Ok);
  duplicate.reset();
  f.tick(0.1);
  CHECK(f.root->getTranslation() == SFVec3f{3, 4, 0});
  CHECK(f.arm->getTranslation().y == 6);
}

TEST_CASE("HAnimMotion rejects partial counts and inconsistent frame widths") {
  Fixture f;
  std::size_t width = 0;
  const auto groups = hanim::HAnimMotionSystem::decode(*f.human, *f.motion, width);
  REQUIRE(width == 6);
  CHECK(hanim::HAnimMotionSystem::poseAt(groups, *f.motion, width - 1, 0).empty());
  CHECK(hanim::HAnimMotionSystem::poseAt(groups, *f.motion, width + 1, 0).empty());
  CHECK(hanim::HAnimMotionSystem::poseAt(groups, *f.motion, width, -1).empty());
  f.motion->setChannels("1oops Xposition 1 Yposition");
  CHECK(hanim::HAnimMotionSystem::decode(*f.human, *f.motion, width).empty());
  CHECK(width == 0);
}

TEST_CASE("a shared motion still steps after one humanoid drops it") {
  Fixture f;
  auto other = std::make_shared<HAnimHumanoid>();
  auto otherArm = std::make_shared<HAnimJoint>();
  otherArm->setName("arm");
  other->setSkeleton({otherArm});
  other->setMotions({f.motion});
  REQUIRE(f.ctx.writeField(f.mirror.get(), "children", MFNode{other}) == FieldWriteResult::Ok);
  f.motion->setFrameIncrement(0);
  f.tick(0);
  CHECK(otherArm->getTranslation().y == 5);
  REQUIRE(f.ctx.writeField(other.get(), "motions", MFNode{}) == FieldWriteResult::Ok);
  f.tick(1);
  f.ctx.postEvent(f.motion.get(), "next", true);
  f.ctx.process();
  CHECK(f.arm->getTranslation().y == 6);
  CHECK(otherArm->getTranslation().y == 5);
}

TEST_CASE("HAnimMotion joint names are scoped to their humanoid") {
  Fixture f;
  auto nested = std::make_shared<HAnimHumanoid>();
  auto otherRoot = std::make_shared<HAnimJoint>();
  otherRoot->setName("root");
  nested->setSkeleton({otherRoot});
  auto segment = std::make_shared<HAnimSegment>();
  segment->setChildren({nested});
  f.root->setChildren({segment});

  std::size_t width = 0;
  const auto outer = hanim::HAnimMotionSystem::decode(*f.human, *f.motion, width);
  REQUIRE(outer.size() == 2);
  CHECK(outer.front().joint == f.root.get());
  const auto inner = hanim::HAnimMotionSystem::decode(*nested, *f.motion, width);
  REQUIRE(inner.size() == 2);
  CHECK(inner.front().joint == otherRoot.get());
}

TEST_CASE("HAnimMotion pause, reverse, loops and manual steps") {
  Fixture f;
  f.motion->setFrameIncrement(0);
  f.tick(0);
  f.tick(1);
  CHECK(f.motion->getFrameIndex() == 0);
  CHECK(f.motion->getElapsedTime() == doctest::Approx(0));
  f.ctx.postEvent(f.motion.get(), "next", std::any(SFBool{true})); f.ctx.process();
  CHECK(f.motion->getFrameIndex() == 1);
  CHECK(f.root->getTranslation().x == doctest::Approx(3));
  f.ctx.postEvent(f.motion.get(), "previous", std::any(SFBool{true})); f.ctx.process();
  CHECK(f.motion->getFrameIndex() == 0);
  f.ctx.postEvent(f.motion.get(), "previous", std::any(SFBool{true})); f.ctx.process();
  CHECK(f.motion->getFrameIndex() == 2);
  f.ctx.postEvent(f.motion.get(), "next", std::any(SFBool{false})); f.ctx.process();
  CHECK(f.motion->getFrameIndex() == 2);
  f.motion->setFrameIncrement(-1);
  f.motion->setLoop(true);
  f.tick(1.1);
  CHECK(f.motion->getFrameIndex() == 1);
  f.tick(1.2);
  CHECK(f.motion->getFrameIndex() == 0);
  f.tick(1.3);
  CHECK(f.motion->getFrameIndex() == 2);
  CHECK(f.motion->getCycleTime() == doctest::Approx(1.3));
}

TEST_CASE("HAnimMotion gating, IGNORED, enabled channels and range") {
  Fixture f;
  f.motion->setJoints("root, IGNORED, arm");
  f.motion->setChannels("1 Xposition, 1 Xposition, 1 Yposition");
  f.motion->setValues(MFFloat{1, 100, 4, 2, 200, 5, 3, 300, 6});
  f.motion->setChannelsEnabled(MFBool{false, true, true});
  f.human->setMotionsEnabled(MFBool{false});
  f.tick(0);
  CHECK(f.motion->getFrameCount() == 3);
  CHECK(f.root->getTranslation().x == 0);
  f.human->setMotionsEnabled(MFBool{});
  f.tick(0.1);
  CHECK(f.root->getTranslation().x == 0);
  CHECK(f.arm->getTranslation().y == 4);
  f.motion->setEnabled(false);
  f.tick(0.2);
  CHECK(f.arm->getTranslation().y == 4);
  f.motion->setEnabled(true);
  f.motion->setStartFrame(1);
  f.motion->setEndFrame(2);
  f.ctx.postEvent(f.motion.get(), "frameIndex", std::any(SFInt32{20})); f.ctx.process();
  f.tick(0.3);
  CHECK(f.motion->getFrameIndex() == 2);
  CHECK(f.arm->getTranslation().y == 6);
  f.motion->setFrameIncrement(0);
  f.ctx.postEvent(f.motion.get(), "next", std::any(SFBool{true})); f.ctx.process();
  CHECK(f.motion->getFrameIndex() == 1);
  CHECK(f.arm->getTranslation().y == 5);
  f.motion->setEnabled(false);
  f.ctx.postEvent(f.motion.get(), "frameIndex", std::any(SFInt32{20})); f.ctx.process();
  f.tick(0.4);
  CHECK(f.motion->getFrameIndex() == 2);
  CHECK(f.arm->getTranslation().y == 5);
}

TEST_CASE("HAnimMotion unknown channels consume exactly one column") {
  Fixture f;
  f.motion->setChannels("2 Xscale Yposition 1 Zposition");
  f.motion->setValues({99, 2, 3});
  f.tick(0);
  CHECK(f.motion->getFrameCount() == 1);
  CHECK(f.root->getScale() == (SFVec3f{1, 1, 1}));
  CHECK(f.root->getTranslation() == (SFVec3f{0, 2, 0}));
  CHECK(f.arm->getTranslation() == (SFVec3f{0, 0, 3}));
}

TEST_CASE("HAnimMotion holds a sub-nanosecond frame for its full interval") {
  Fixture f;
  f.motion->setFrameDuration(1e-10);
  f.tick(0);
  f.tick(5e-11);
  CHECK(f.motion->getFrameIndex() == 0);
  f.tick(1e-10);
  CHECK(f.motion->getFrameIndex() == 1);
}

TEST_CASE("X3D 4.0 HAnimMotion field access and live ranges match the node signature") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <HAnimMotion DEF="Motion" name="walk"/>
    <Script DEF="Source"><field name="sample" type="SFTime" accessType="inputOutput"/></Script>
    <ROUTE fromNode="Source" fromField="sample_changed" toNode="Motion" toField="set_frameDuration"/>
  </Scene></X3D>)");
  const auto motion = std::dynamic_pointer_cast<HAnimMotion>(doc.scene.resolve("Motion"));
  const auto source = doc.scene.resolve("Source");
  REQUIRE(motion);
  REQUIRE(source);

  const auto check = [&](std::string_view name, X3DFieldType type, AccessType access) {
    const auto &fields = motion->fields();
    const auto field = std::ranges::find(fields, name, &FieldInfo::x3dName);
    REQUIRE(field != fields.end());
    CHECK(field->type == type);
    CHECK(field->access == access);
  };
  for (const auto *name : {"next", "previous"}) check(name, X3DFieldType::SFBool, AccessType::InputOnly);
  for (const auto *name : {"cycleTime", "elapsedTime"}) check(name, X3DFieldType::SFTime, AccessType::OutputOnly);
  check("frameCount", X3DFieldType::SFInt32, AccessType::OutputOnly);
  for (const auto *name : {"channels", "description", "joints", "name"})
    check(name, X3DFieldType::SFString, AccessType::InputOutput);
  for (const auto *name : {"endFrame", "frameIncrement", "frameIndex", "loa", "startFrame"})
    check(name, X3DFieldType::SFInt32, AccessType::InputOutput);
  for (const auto *name : {"enabled", "loop"}) check(name, X3DFieldType::SFBool, AccessType::InputOutput);
  check("channelsEnabled", X3DFieldType::MFBool, AccessType::InputOutput);
  check("frameDuration", X3DFieldType::SFTime, AccessType::InputOutput);
  check("metadata", X3DFieldType::SFNode, AccessType::InputOutput);
  check("values", X3DFieldType::MFFloat, AccessType::InputOutput);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  REQUIRE(ctx.buildFrom(doc.scene).routesAdded == 1);
  for (const auto *name : {"startFrame", "endFrame"}) {
    CHECK(ctx.writeField(motion.get(), name, SFInt32{0}) == FieldWriteResult::Ok);
    CHECK(ctx.writeField(motion.get(), name, SFInt32{-1}) == FieldWriteResult::Filtered);
  }
  CHECK(ctx.writeField(motion.get(), "loa", SFInt32{-1}) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(motion.get(), "loa", SFInt32{4}) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(motion.get(), "loa", SFInt32{5}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(motion.get(), "loa", SFInt32{-2}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(motion.get(), "frameIncrement", std::numeric_limits<SFInt32>::min()) ==
        FieldWriteResult::Ok);
  CHECK(ctx.writeField(motion.get(), "frameDuration", SFTime{0.25}) == FieldWriteResult::Ok);
  CHECK(ctx.postEvent(motion.get(), "set_frameDuration", std::numeric_limits<SFTime>::infinity()) ==
        FieldWriteResult::Filtered);
  CHECK(ctx.writeField(motion.get(), "values", MFFloat{std::numeric_limits<float>::quiet_NaN()}) ==
        FieldWriteResult::Filtered);
  REQUIRE(ctx.postEvent(source.get(), "set_sample", SFTime{0}) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(motion->getFrameDuration() == 0.25);
  CHECK(motion->getLoa() == 4);
  CHECK(motion->getValues().empty());
}

TEST_CASE("HAnimMotion normalizes frame selections before observers and ROUTEs") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <HAnimHumanoid name="human">
      <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton"/>
      <HAnimMotion DEF="Motion" name="walk" joints="humanoid_root" channels="1 Xposition"
                   values="1 2 3" frameIncrement="0"/>
    </HAnimHumanoid>
    <Script DEF="Source"><field name="index" type="SFInt32" accessType="inputOutput"/></Script>
    <IntegerTrigger DEF="Sink"/>
    <ROUTE fromNode="Source" fromField="index_changed" toNode="Motion" toField="set_frameIndex"/>
    <ROUTE fromNode="Motion" fromField="frameIndex_changed" toNode="Sink" toField="set_integerKey"/>
  </Scene></X3D>)");
  const auto motion = std::dynamic_pointer_cast<HAnimMotion>(doc.scene.resolve("Motion"));
  const auto root = std::dynamic_pointer_cast<HAnimJoint>(doc.scene.resolve("Root"));
  const auto sink = doc.scene.resolve("Sink");
  const auto source = doc.scene.resolve("Source");
  REQUIRE(motion);
  REQUIRE(root);
  REQUIRE(sink);
  REQUIRE(source);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  REQUIRE(ctx.buildFrom(doc.scene).routesAdded == 2);
  attachStandardRuntime(doc.scene, ctx);
  const auto routedIndex = [&]() { return std::any_cast<SFInt32>(findField(*sink, "integerKey")->get(*sink)); };
  std::vector<SFInt32> observed;
  ctx.observe(motion.get(), "frameIndex_changed", [&](const auto &event) {
    observed.push_back(std::any_cast<SFInt32>(event.value));
  });
  REQUIRE(ctx.writeField(motion.get(), "set_frameIndex", SFInt32{99}) == FieldWriteResult::Ok);
  CHECK(motion->getFrameIndex() == 2); // before frameCount has been published
  REQUIRE(ctx.writeField(motion.get(), "frameIndex", SFInt32{-7}) == FieldWriteResult::Ok);
  CHECK(motion->getFrameIndex() == 0);
  CHECK(observed == std::vector<SFInt32>{2, 0});
  ctx.tick(1);
  CHECK(root->getTranslation().x == 1);

  REQUIRE(ctx.postEvent(motion.get(), "set_frameIndex", SFInt32{99}) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK(routedIndex() == 2);
  CHECK(root->getTranslation().x == 3);
  REQUIRE(ctx.postEvent(source.get(), "set_index", SFInt32{-9}) == FieldWriteResult::Ok);
  ctx.tick(3);
  CHECK(routedIndex() == 0);
  CHECK(root->getTranslation().x == 1);

  using Outcome = X3DExecutionContext::IngressOutcome;
  std::vector<Outcome> outcomes;
  ctx.tick(4, nullptr, {{{motion.get(), "values"}, MFFloat{4, 5}},
                        {{motion.get(), "frameIndex"}, SFInt32{99}}}, &outcomes);
  CHECK(outcomes == std::vector{Outcome::Applied, Outcome::Applied});
  CHECK(routedIndex() == 1);
  CHECK(motion->getFrameIndex() == 1);
  CHECK(root->getTranslation().x == 5);
  CHECK(std::ranges::all_of(observed, [](SFInt32 index) { return index >= 0 && index <= 2; }));
}

TEST_CASE("HAnimMotion steps from the frame selected earlier in the timestamp") {
  Fixture f;
  f.motion->setFrameIncrement(0);
  f.tick(0);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "frameIndex", SFInt32{2}) == FieldWriteResult::Ok);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "next", SFBool{true}) == FieldWriteResult::Ok);
  f.tick(1);
  CHECK(f.motion->getFrameIndex() == 0);
  CHECK(f.root->getTranslation().x == 1);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "next", SFBool{true}) == FieldWriteResult::Ok);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "next", SFBool{true}) == FieldWriteResult::Ok);
  f.tick(2);
  CHECK(f.motion->getFrameIndex() == 2);
  CHECK(f.root->getTranslation().x == 7);
}

TEST_CASE("HAnimMotion computes only the omitted endFrame as motion data changes") {
  Fixture inferred;
  inferred.motion->setFrameIncrement(0);
  inferred.tick(0);
  CHECK(inferred.motion->getEndFrame() == 2);
  inferred.motion->setValues(MFFloat{1, 2, 90, 90, 5, 45, 3, 4, 0, 0, 6, 90});
  inferred.tick(1);
  CHECK(inferred.motion->getFrameCount() == 2);
  CHECK(inferred.motion->getEndFrame() == 1);
  REQUIRE(inferred.ctx.postEvent(inferred.motion.get(), "previous", SFBool{true}) == FieldWriteResult::Ok);
  inferred.tick(2);
  CHECK(inferred.motion->getFrameIndex() == 1);

  Fixture explicitZero;
  explicitZero.motion->setEndFrame(0);
  explicitZero.motion->setLoop(true);
  explicitZero.tick(0);
  CHECK(explicitZero.motion->getEndFrame() == 0);
  explicitZero.tick(0.15);
  CHECK(explicitZero.motion->getFrameIndex() == 0);
  CHECK(explicitZero.motion->getCycleTime() == doctest::Approx(0.1));
  REQUIRE(explicitZero.ctx.postEvent(explicitZero.motion.get(), "previous", SFBool{true}) == FieldWriteResult::Ok);
  explicitZero.tick(0.16);
  CHECK(explicitZero.motion->getFrameIndex() == 0);

  REQUIRE(inferred.ctx.writeField(inferred.motion.get(), "set_endFrame", SFInt32{0}) == FieldWriteResult::Ok);
  REQUIRE(inferred.ctx.postEvent(inferred.motion.get(), "next", SFBool{true}) == FieldWriteResult::Ok);
  inferred.tick(3);
  CHECK(inferred.motion->getEndFrame() == 0);
  CHECK(inferred.motion->getFrameIndex() == 0);
  CHECK(inferred.root->getTranslation().x == 1);
}

TEST_CASE("HAnimMotion steps through a descending authored frame interval") {
  Fixture f;
  f.motion->setStartFrame(2);
  f.motion->setEndFrame(0);
  f.motion->setFrameIndex(2);
  f.motion->setFrameIncrement(0);
  f.tick(0);
  CHECK(f.motion->getFrameIndex() == 2);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "next", SFBool{true}) == FieldWriteResult::Ok);
  f.tick(1);
  CHECK(f.motion->getFrameIndex() == 1);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "next", SFBool{true}) == FieldWriteResult::Ok);
  f.tick(2);
  CHECK(f.motion->getFrameIndex() == 0);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "next", SFBool{true}) == FieldWriteResult::Ok);
  f.tick(3);
  CHECK(f.motion->getFrameIndex() == 2);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "previous", SFBool{true}) == FieldWriteResult::Ok);
  f.tick(4);
  CHECK(f.motion->getFrameIndex() == 0);
}

TEST_CASE("HAnimMotion starts descending playback at startFrame unless an index was selected") {
  Fixture f;
  f.motion->setStartFrame(2);
  f.motion->setEndFrame(0);
  f.motion->setFrameIncrement(-1);
  SUBCASE("An explicit zero remains the initial selection") {
    f.motion->setFrameIndex(0);
    f.tick(1);
    CHECK(f.motion->getFrameIndex() == 0);
    CHECK(f.root->getTranslation().x == 1);
  }
  SUBCASE("The omitted selection follows the start of the interval") {
    f.tick(1);
    CHECK(f.motion->getFrameIndex() == 2);
    CHECK(f.root->getTranslation().x == 7);
    f.tick(1.1);
    CHECK(f.motion->getFrameIndex() == 1);
    CHECK(f.root->getTranslation().x == 3);
    f.tick(1.2);
    CHECK(f.motion->getFrameIndex() == 0);
    CHECK(f.root->getTranslation().x == 1);
    f.tick(1.4);
    CHECK(f.motion->getFrameIndex() == 0);
    CHECK(f.motion->getCycleTime() == 1);
  }
}

TEST_CASE("HAnimMotion bounds live endpoints on input and when samples shrink") {
  Fixture f;
  f.motion->setFrameIncrement(0);
  REQUIRE(f.ctx.writeField(f.motion.get(), "set_startFrame", SFInt32{9}) == FieldWriteResult::Ok);
  REQUIRE(f.ctx.writeField(f.motion.get(), "set_endFrame", SFInt32{9}) == FieldWriteResult::Ok);
  CHECK(f.motion->getStartFrame() == 2);
  CHECK(f.motion->getEndFrame() == 2);
  f.tick(0);
  REQUIRE(f.ctx.postEvent(f.motion.get(), "set_values", MFFloat{1, 2, 90, 90, 5, 45}) == FieldWriteResult::Ok);
  f.tick(1);
  CHECK(f.motion->getFrameCount() == 1);
  CHECK(f.motion->getStartFrame() == 0);
  CHECK(f.motion->getEndFrame() == 0);
  CHECK(f.motion->getFrameIndex() == 0);
}

TEST_CASE("HAnimMotion samples the current pose and latest wrap on a late tick") {
  Fixture f;
  const double duration = std::ldexp(1.0, -60);
  f.motion->setFrameDuration(duration);
  f.motion->setLoop(true);
  f.tick(0);
  // 2^60 steps modulo three frames leaves frame 1.
  f.tick(1);
  CHECK(f.motion->getFrameIndex() == 1);
  CHECK(f.motion->getElapsedTime() == 1);
  CHECK(f.root->getTranslation().x == 3);
  CHECK(f.mirror->getTranslation().x == 3);

  Fixture reverse;
  reverse.motion->setLoop(true);
  reverse.motion->setFrameDuration(0.25);
  reverse.motion->setFrameIncrement(-1);
  reverse.tick(0);
  reverse.tick(1.375);
  CHECK(reverse.motion->getFrameIndex() == 1);
  CHECK(reverse.motion->getCycleTime() == 1.0);
  CHECK(reverse.motion->getElapsedTime() == 1.25);

  Fixture once;
  once.motion->setFrameIncrement(std::numeric_limits<SFInt32>::max());
  once.tick(0);
  once.tick(1);
  CHECK(once.motion->getFrameIndex() == 2);
  CHECK(once.root->getTranslation().x == 7);
  CHECK(once.mirror->getTranslation().x == 7);
}

TEST_CASE("HAnimMotion Korean archive smoke when X3D_ARCHIVE_DIR is set") {
  const char *dir = std::getenv("X3D_ARCHIVE_DIR");
  if (!dir) return;
  const auto file = std::filesystem::path(dir) / "HumanoidAnimation" / "Specifications" /
      "KoreanCharacterMotionAnnexD01Jin.x3d";
  std::ifstream stream(file);
  REQUIRE(stream.good());
  std::ostringstream text;
  text << stream.rdbuf();
  auto doc = x3d::codec::parseDocument(text.str());
  Scene &scene = doc.getScene();
  HAnimMotion *motion = nullptr;
  HAnimJoint *hip = nullptr, *knee = nullptr;
  detail::forEachNode(scene, [&](X3DNode *n) {
    if (auto *m = dynamic_cast<HAnimMotion *>(n)) motion = m;
    if (auto *j = dynamic_cast<HAnimJoint *>(n)) {
      if (j->getName() == "l_hip") hip = j;
      if (j->getName() == "l_knee") knee = j;
    }
  });
  REQUIRE(motion);
  REQUIRE(hip);
  REQUIRE(knee);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachStandardRuntime(scene, ctx);
  ctx.tick(0);
  CHECK(motion->getFrameCount() == 392);
  const auto hip0 = hip->getRotation();
  const auto knee0 = knee->getRotation();
  for (int i = 1; i <= 10; ++i) ctx.tick(i * motion->getFrameDuration());
  CHECK(hip->getRotation() != hip0);
  CHECK(knee->getRotation() != knee0);
}

TEST_CASE("HAnimHumanoid motions accepts a newly assigned Motion") {
  Scene scene;
  auto human = std::make_shared<HAnimHumanoid>();
  auto joint = std::make_shared<HAnimJoint>();
  human->setName("figure");
  joint->setName("root");
  human->setSkeleton(MFNode{joint});
  human->setJoints(MFNode{joint});
  scene.addRootNode(human);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachStandardRuntime(scene, ctx);
  auto motion = std::make_shared<HAnimMotion>();
  motion->setJoints("root");
  motion->setChannels("1 Xposition");
  motion->setValues(MFFloat{5});
  REQUIRE(ctx.writeField(human.get(), "motions", std::any(MFNode{motion})) == FieldWriteResult::Ok);
  ctx.tick(0);
  CHECK(joint->getTranslation().x == doctest::Approx(5));
  CHECK(motion->getFrameCount() == 1);
}

TEST_CASE("HAnim grouping nodes apply addChildren and removeChildren") {
  auto joint = std::make_shared<HAnimJoint>();
  auto segment = std::make_shared<HAnimSegment>();
  auto site = std::make_shared<HAnimSite>();
  joint->setName("root");
  segment->setName("sacrum");
  site->setName("marker_pt");
  auto oldChild = std::make_shared<Transform>();
  site->setChildren(MFNode{oldChild});
  Scene scene;
  scene.addRootNode(joint);
  scene.addRootNode(segment);
  scene.addRootNode(site);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.postEvent(joint.get(), "addChildren", std::any(MFNode{std::make_shared<HAnimJoint>()}));
  ctx.postEvent(segment.get(), "addChildren", std::any(MFNode{std::make_shared<HAnimSite>()}));
  ctx.postEvent(site.get(), "addChildren", std::any(MFNode{std::make_shared<Transform>()}));
  ctx.postEvent(site.get(), "removeChildren", std::any(MFNode{oldChild}));
  ctx.process();
  CHECK(joint->getChildren().size() == 1);
  CHECK(segment->getChildren().size() == 1);
  REQUIRE(site->getChildren().size() == 1);
  CHECK(site->getChildren()[0].get() != oldChild.get());
}

TEST_CASE("X3D 4.0 HAnimJoint filters incompatible live child lists across encodings") {
  using x3d::codec::Encoding;
  using x3d::codec::parseDocument;
  const auto xml = parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid><HAnimJoint DEF="J" containerField="skeleton">
      <HAnimSegment DEF="Existing"/>
    </HAnimJoint></HAnimHumanoid>
    <Script DEF="Source"><field name="parts" type="MFNode" accessType="inputOutput"/></Script>
    <ROUTE fromNode="Source" fromField="parts_changed" toNode="J" toField="set_children"/>
  </Scene></X3D>)", Encoding::XML);
  for (auto doc : {xml,
                   parseDocument(x3d::codec::VrmlWriter{}.writeDocument(xml), Encoding::ClassicVRML),
                   parseDocument(x3d::codec::JsonWriter{}.writeDocument(xml), Encoding::JSON)}) {
    auto joint = std::dynamic_pointer_cast<HAnimJoint>(doc.scene.resolve("J"));
    const auto existing = doc.scene.resolve("Existing");
    const auto source = doc.scene.resolve("Source");
    REQUIRE(joint);
    REQUIRE(existing);
    REQUIRE(source);
    REQUIRE(joint->getChildren() == MFNode{existing});
    const auto childJoint = std::make_shared<HAnimJoint>();
    const auto incompatible = std::make_shared<HAnimSite>();
    unsigned changes = 0;
    X3DExecutionContext ctx;
    ctx.buildSceneGraph(doc.scene);
    REQUIRE(ctx.buildFrom(doc.scene).routesAdded == 1);
    ctx.observe(joint.get(), "children_changed", [&](const auto &) { ++changes; });

    const MFNode mixed{existing, incompatible};
    CHECK(ctx.writeField(joint.get(), "set_children", mixed) == FieldWriteResult::Filtered);
    CHECK(ctx.postEvent(joint.get(), "addChildren", mixed) == FieldWriteResult::Filtered);
    CHECK(ctx.postEvent(joint.get(), "removeChildren", mixed) == FieldWriteResult::Filtered);
    CHECK(ctx.writeField(joint.get(), "children", MFNode{existing, existing}) == FieldWriteResult::Filtered);

    REQUIRE(ctx.postEvent(source.get(), "set_parts", MFNode{incompatible}) == FieldWriteResult::Ok);
    using Outcome = X3DExecutionContext::IngressOutcome;
    std::vector<Outcome> outcomes;
    ctx.tick(1.0, nullptr, {{{joint.get(), "children"}, mixed}}, &outcomes);
    CHECK(outcomes == std::vector{Outcome::Filtered});
    CHECK(joint->getChildren() == MFNode{existing});
    CHECK(changes == 0);

    REQUIRE(ctx.postEvent(joint.get(), "addChildren", MFNode{existing, childJoint}) == FieldWriteResult::Ok);
    ctx.tick(2.0);
    CHECK(joint->getChildren() == MFNode{existing, childJoint});
    REQUIRE(ctx.writeField(joint.get(), "removeChildren", MFNode{existing}) == FieldWriteResult::Ok);
    CHECK(joint->getChildren() == MFNode{childJoint});
    REQUIRE(ctx.postEvent(source.get(), "set_parts", MFNode{existing}) == FieldWriteResult::Ok);
    ctx.tick(3.0);
    CHECK(joint->getChildren() == MFNode{existing});
    CHECK(changes > 0);
  }
}

TEST_CASE("live HAnimJoint child constraints follow the Inline source edition") {
  using x3d::codec::Encoding;
  using x3d::codec::parseDocument;
  const InlineResolver loader = [](const auto &, const auto &) {
    auto child = parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <HAnimHumanoid><HAnimJoint DEF="ChildJoint" containerField="skeleton"/></HAnimHumanoid>
      <EXPORT localDEF="ChildJoint"/>
    </Scene></X3D>)", Encoding::XML);
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto doc = parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <HAnimHumanoid><HAnimJoint DEF="RootJoint" containerField="skeleton"/></HAnimHumanoid>
    <Inline DEF="Child" url='"child.x3d"'/>
    <IMPORT inlineDEF="Child" importedDEF="ChildJoint"/>
  </Scene></X3D>)", Encoding::XML, "", {}, loader);
  const auto child = std::dynamic_pointer_cast<HAnimJoint>(doc.scene.resolve("ChildJoint"));
  const auto root = std::dynamic_pointer_cast<HAnimJoint>(doc.scene.resolve("RootJoint"));
  REQUIRE(child);
  REQUIRE(root);
  auto site = std::make_shared<HAnimSite>();
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  CHECK(ctx.writeField(child.get(), "children", MFNode{site}) == FieldWriteResult::Filtered);
  CHECK(child->getChildren().empty());
  REQUIRE(ctx.writeField(root.get(), "children", MFNode{site}) == FieldWriteResult::Ok);
  CHECK(root->getChildren() == MFNode{site});
}

TEST_CASE("X3D 4.0 live HAnim edits distinguish placement from joint references") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid DEF="Human"/>
    <Group DEF="Outside"/>
    <GeoLOD DEF="Tiles"/>
    <TransformSensor DEF="Target"/>
    <Script DEF="Source"><field name="parts" type="MFNode" accessType="inputOutput"/></Script>
    <ROUTE fromNode="Source" fromField="parts_changed" toNode="Outside" toField="addChildren"/>
  </Scene></X3D>)");
  const auto human = std::dynamic_pointer_cast<HAnimHumanoid>(doc.scene.resolve("Human"));
  const auto outside = std::dynamic_pointer_cast<X3DGroupingNode>(doc.scene.resolve("Outside"));
  const auto tiles = doc.scene.resolve("Tiles");
  const auto target = doc.scene.resolve("Target");
  const auto source = doc.scene.resolve("Source");
  REQUIRE(human);
  REQUIRE(outside);
  REQUIRE(tiles);
  REQUIRE(target);
  REQUIRE(source);

  const auto root = std::make_shared<HAnimJoint>();
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  REQUIRE(ctx.buildFrom(doc.scene).routesAdded == 1);
  CHECK_FALSE(ctx.addRootNode(doc.scene, root));
  CHECK(ctx.writeField(tiles.get(), "rootNode", MFNode{root}) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(outside.get(), "addChildren", MFNode{root}) == FieldWriteResult::Filtered);
  REQUIRE(ctx.postEvent(source.get(), "set_parts", MFNode{root}) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(outside->getChildren().empty());

  REQUIRE(ctx.writeField(human.get(), "skeleton", MFNode{root}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(human.get(), "joints", MFNode{root}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(target.get(), "targetObject", SFNode{root}) == FieldWriteResult::Ok);
  CHECK(human->getSkeleton() == MFNode{root});
  CHECK(human->getJoints() == MFNode{root});
  CHECK(ctx.writeField(human.get(), "skin", MFNode{root}) == FieldWriteResult::Filtered);
  CHECK(human->getSkin().empty());
}

TEST_CASE("X3D 4.0 HAnim joint arrays reject invalid live input") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid><HAnimJoint DEF="Joint" containerField="skeleton"/></HAnimHumanoid>
    <Script DEF="Source"><field name="weights" type="MFFloat" accessType="inputOutput"/></Script>
    <ROUTE fromNode="Source" fromField="weights_changed" toNode="Joint" toField="set_skinCoordWeight"/>
  </Scene></X3D>)");
  const auto joint = std::dynamic_pointer_cast<HAnimJoint>(doc.scene.resolve("Joint"));
  const auto source = doc.scene.resolve("Source");
  REQUIRE(joint);
  REQUIRE(source);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  REQUIRE(ctx.buildFrom(doc.scene).routesAdded == 1);
  REQUIRE(ctx.writeField(joint.get(), "skinCoordIndex", MFInt32{0, 2}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(joint.get(), "skinCoordWeight", MFFloat{0, 1}) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(joint.get(), "skinCoordIndex", MFInt32{-1, 2}) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(joint.get(), "set_skinCoordWeight", MFFloat{0, 1.25f}) == FieldWriteResult::Filtered);
  REQUIRE(ctx.postEvent(source.get(), "set_weights", MFFloat{-0.25f, 0}) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(joint->getSkinCoordIndex() == MFInt32{0, 2});
  CHECK(joint->getSkinCoordWeight() == MFFloat{0, 1});

  CHECK(ctx.writeField(joint.get(), "llimit", MFFloat{0}) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(joint.get(), "set_ulimit", MFFloat{0, 0}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(joint.get(), "stiffness", MFFloat{0, 1, 2}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(joint.get(), "stiffness", MFFloat{0, 1}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(joint.get(), "stiffness", MFFloat{0, 1, std::numeric_limits<float>::quiet_NaN()}) ==
        FieldWriteResult::Filtered);
  CHECK(ctx.writeField(joint.get(), "llimit", MFFloat{}) == FieldWriteResult::Ok);
  REQUIRE(ctx.postEvent(source.get(), "set_weights", MFFloat{0.5f}) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK(joint->getSkinCoordWeight() == MFFloat{0.5f});
  CHECK(ctx.writeField(joint.get(), "skinCoordIndex", MFInt32{2}) == FieldWriteResult::Ok);
}

TEST_CASE("X3D 4.0 HAnim segment and displacer fields enforce live numeric constraints") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimSegment DEF="Segment" name="pelvis" mass="2">
      <HAnimDisplacer DEF="Displacer" name="morph_action" coordIndex="0" displacements="0 1 0"/>
    </HAnimSegment>
    <Script DEF="Source"><field name="tensor" type="MFFloat" accessType="inputOutput"/></Script>
    <ROUTE fromNode="Source" fromField="tensor_changed" toNode="Segment" toField="set_momentsOfInertia"/>
  </Scene></X3D>)");
  const auto segment = std::dynamic_pointer_cast<HAnimSegment>(doc.scene.resolve("Segment"));
  const auto displacer = std::dynamic_pointer_cast<HAnimDisplacer>(doc.scene.resolve("Displacer"));
  const auto source = doc.scene.resolve("Source");
  REQUIRE(segment);
  REQUIRE(displacer);
  REQUIRE(source);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  REQUIRE(ctx.buildFrom(doc.scene).routesAdded == 1);
  REQUIRE(ctx.writeField(segment.get(), "mass", 3.0f) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(segment.get(), "mass", -1.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(segment.get(), "set_mass", std::numeric_limits<float>::infinity()) ==
        FieldWriteResult::Filtered);
  const MFFloat tensor{1, 0, 0, 0, 2, 0, 0, 0, 3};
  REQUIRE(ctx.writeField(segment.get(), "momentsOfInertia", tensor) == FieldWriteResult::Ok);
  auto negativeTensor = tensor;
  negativeTensor[4] = -2;
  CHECK(ctx.writeField(segment.get(), "momentsOfInertia", negativeTensor) == FieldWriteResult::Filtered);
  REQUIRE(ctx.postEvent(source.get(), "set_tensor", MFFloat{2, 0, 1}) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(displacer.get(), "coordIndex", MFInt32{-1}) == FieldWriteResult::Filtered);
  REQUIRE(ctx.postEvent(displacer.get(), "set_weight", -1.25f) == FieldWriteResult::Ok);
  const auto nan = std::numeric_limits<float>::quiet_NaN();
  CHECK(ctx.writeField(displacer.get(), "weight", nan) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(displacer.get(), "displacements", MFVec3f{{0, 1, nan}}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(segment.get(), "centerOfMass", SFVec3f{0, nan, 0}) == FieldWriteResult::Filtered);
  ctx.tick(1);
  CHECK(segment->getMass() == 3);
  CHECK(segment->getMomentsOfInertia() == tensor);
  CHECK(displacer->getCoordIndex() == MFInt32{0});
  CHECK(displacer->getWeight() == -1.25f);
}
