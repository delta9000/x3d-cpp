// Live scene edits on a running session (ADR-0126).
#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "x3d/nodes/Transform.hpp"

#include <any>
#include <memory>
#include <string>

using namespace x3d::runtime;
using namespace x3d::core;

TEST_SUITE_BEGIN("runtime_session_edits");

namespace {

std::unique_ptr<RuntimeSession> world() {
  return RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Group DEF="Root"><Shape DEF="Existing"><Box/></Shape></Group>
    <TimeSensor DEF="Clock" loop="true" cycleInterval="2"/>
    <Transform DEF="Mover"/>
    </Scene></X3D>)"));
}

SceneEditError::Kind kindOf(auto &&edit) {
  try {
    edit();
  } catch (const SceneEditError &e) {
    return e.kind;
  }
  FAIL("the edit was accepted");
  return SceneEditError::Kind::Refused;
}

} // namespace

TEST_CASE("created nodes join the scene when inserted and leave it when removed") {
  auto session = world();
  auto &ctx = session->context();
  auto *root = session->scene().resolve("Root").get();
  session->tick(0);
  session->fullSnapshot();

  const auto made = session->createNodes("<Transform translation='3 0 0'><Shape><Sphere/></Shape></Transform>");
  REQUIRE(made.size() == 1);
  CHECK_FALSE(ctx.sceneNodes().contains(made[0].get()));
  CHECK(session->childNodes(root, "children").size() == 1);

  session->insertNode(root, "", 7, made[0]); // containerField: children; past the end appends
  const auto children = session->childNodes(root, "children");
  REQUIRE(children.size() == 2);
  CHECK(children[1] == made[0]);
  CHECK(ctx.sceneNodes().contains(made[0].get()));
  session->tick(1);
  const auto added = session->delta();
  std::size_t moved = 0;
  for (const auto id : added.added)
    if (session->extractor().item(id).worldTransform.m[12] == doctest::Approx(3)) ++moved;
  CHECK(moved == 1);

  CHECK(session->removeNode(root, "children", 1) == made[0]);
  CHECK_FALSE(ctx.sceneNodes().contains(made[0].get()));
  session->tick(2);
  const auto gone = session->delta();
  CHECK(gone.removed.size() == 1);
  CHECK(gone.added.empty());

  // Root nodes take an index, and a node already in the scene is shared.
  const auto existing = session->scene().resolve("Existing");
  session->insertNode(nullptr, "", 0, existing);
  CHECK(session->childNodes(nullptr, "").front() == existing);
  CHECK(session->childNodes(root, "children").front() == existing);
  CHECK(session->removeNode(nullptr, "", 0) == existing);
  CHECK(ctx.sceneNodes().contains(existing.get())); // still under Root
}

TEST_CASE("created text keeps its ROUTEs, PROTO interfaces, body peers and author fields") {
  auto session = world();
  auto &ctx = session->context();
  auto *root = session->scene().resolve("Root").get();
  const auto made = session->createNodes(R"(<ProtoDeclare name="Sized">
      <ProtoInterface><field name="offset" type="SFVec3f" accessType="inputOutput" value="1 1 1"/></ProtoInterface>
      <ProtoBody>
        <Transform><IS><connect nodeField="translation" protoField="offset"/></IS><Shape><Box/></Shape></Transform>
        <TimeSensor DEF="BodyClock" loop="true"/>
      </ProtoBody></ProtoDeclare>
    <ProtoInstance DEF="Inst" name="Sized"><fieldValue name="offset" value="2 2 2"/></ProtoInstance>
    <Script DEF="S"><field name="count" type="SFInt32" accessType="inputOutput" value="3"/></Script>
    <TimeSensor DEF="T" loop="true" cycleInterval="1"/>
    <PositionInterpolator DEF="P" key="0 1" keyValue="0 0 0 10 0 0"/>
    <Transform DEF="Moved"/>
    <ROUTE fromNode="T" fromField="fraction_changed" toNode="P" toField="set_fraction"/>
    <ROUTE fromNode="P" fromField="value_changed" toNode="Moved" toField="set_translation"/>)");
  REQUIRE(made.size() == 5);
  const auto &instance = made[0];
  const auto &script = made[1];
  const auto moved = std::dynamic_pointer_cast<x3d::nodes::Transform>(made[4]);
  REQUIRE(moved);

  CHECK(session->scene().expandedSources.contains(instance.get()));
  CHECK(session->scene().protoRedirects.contains(instance.get()));
  const auto offset = ctx.protoFieldInfo(*instance, "offset");
  REQUIRE(offset);
  CHECK(std::any_cast<SFVec3f>(offset->get(*instance)).x == 2);
  const auto count = findEffectiveField(*script, ctx.authorFields(), "count");
  REQUIRE(count);
  CHECK(std::any_cast<SFInt32>(count->get(*script)) == 3);

  const auto peerCount = [&] { return session->scene().protoPeerNodes.size(); };
  const auto before = peerCount();
  for (std::size_t i = 0; i < made.size(); ++i) session->insertNode(root, "children", 99, made[i]);
  CHECK(peerCount() == before + 1); // the body TimeSensor runs once its instance is placed

  CHECK(ctx.writeField(instance.get(), "offset", std::any(SFVec3f{4, 4, 4})) == FieldWriteResult::Ok);
  const auto body = std::dynamic_pointer_cast<x3d::nodes::Transform>(instance);
  REQUIRE(body);
  CHECK(body->getTranslation().x == 4);

  session->tick(10);
  session->tick(10.25);
  CHECK(moved->getTranslation().x == doctest::Approx(2.5));
}

TEST_CASE("live edits refuse what the scene rules refuse and leave the scene unchanged") {
  using Kind = SceneEditError::Kind;
  auto session = world();
  auto &scene = session->scene();
  auto *root = scene.resolve("Root").get();
  const auto existing = scene.resolve("Existing");
  auto *shape = existing.get();
  const auto made = session->createNodes("<Box/> <Group/>");
  REQUIRE(made.size() == 2);

  CHECK(kindOf([&] { session->insertNode(root, "nope", 0, made[0]); }) == Kind::UnknownField);
  CHECK(kindOf([&] { session->insertNode(root, "bboxSize", 0, made[0]); }) == Kind::NotNodeField);
  CHECK(kindOf([&] { session->insertNode(shape, "geometry", 0, made[0]); }) == Kind::Occupied);
  CHECK(kindOf([&] { session->insertNode(shape, "children", 0, made[0]); }) == Kind::UnknownField);
  CHECK(kindOf([&] { session->insertNode(shape, "metadata", 0, scene.resolve("Root")); }) == Kind::Contains);
  CHECK(kindOf([&] { session->removeNode(root, "children", 5); }) == Kind::NoNode);
  CHECK(kindOf([&] { session->removeNode(nullptr, "", 50); }) == Kind::NoNode);
  CHECK(kindOf([&] { session->insertNode(nullptr, "", 0, scene.resolve("Root")); }) == Kind::Refused);
  CHECK(session->childNodes(root, "children").size() == 1);

  auto *clock = scene.resolve("Clock").get();
  auto *mover = scene.resolve("Mover").get();
  CHECK(kindOf([&] { session->addRoute(clock, "fraction_changed", mover, "set_translation"); }) == Kind::TypeMismatch);
  CHECK(kindOf([&] { session->addRoute(clock, "nope", mover, "set_translation"); }) == Kind::UnknownField);
  CHECK(kindOf([&] { session->addRoute(clock, "isActive", clock, "cycleTime"); }) == Kind::NotRouteable);
  CHECK(kindOf([&] { session->addRoute(mover, "bboxSize", mover, "set_translation"); }) == Kind::NotRouteable);
  CHECK(kindOf([&] { session->addRoute(clock, "enabled", made[1].get(), "visible"); }) == Kind::Refused);
  CHECK(kindOf([&] { session->removeRoute(clock, "isActive", mover, "visible"); }) == Kind::NoRoute);

  session->addRoute(clock, "isActive", mover, "visible");
  session->removeRoute(clock, "isActive", mover, "set_visible"); // aliases name the same ROUTE
  CHECK(kindOf([&] { session->removeRoute(clock, "isActive", mover, "visible"); }) == Kind::NoRoute);
}

TEST_CASE("created text obeys the scene's declared profile and the parse limits") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      R"(<X3D profile="Interchange" version="4.0"><Scene><Group DEF="Root"/></Scene></X3D>)"));
  CHECK_THROWS_AS(session->createNodes("<Script/>"), std::invalid_argument);
  x3d::codec::ParseLimits limits;
  limits.maxNodes = 2;
  CHECK_THROWS(session->createNodes("<Group><Group><Group/></Group></Group>", limits));
  CHECK(session->createNodes("<Group/>").size() == 1);
  CHECK(kindOf([&] { session->createNodes("<Group/><Group/>", {}, 1); }) == SceneEditError::Kind::TooManyRoots);
}

TEST_SUITE_END();
