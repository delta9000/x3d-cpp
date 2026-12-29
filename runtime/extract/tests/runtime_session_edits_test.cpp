// Live scene edits on a running session (ADR-0126).
#include "AssetDocumentResolvers.hpp"
#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <any>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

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

TEST_CASE("the outline lists what is open, inside Inlines and PROTO instances too") {
  SessionOptions options;
  options.inlineResolver = [](const std::vector<std::string> &, const std::string &) {
    return std::make_shared<Scene>(x3d::codec::parseDocument(
        R"(<X3D profile="Full" version="4.1"><Scene><Group DEF="Inside"/><Shape/></Scene></X3D>)").scene);
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ProtoDeclare name="Hut"><ProtoBody><Transform><Shape><Box/></Shape></Transform></ProtoBody></ProtoDeclare>
    <Group DEF="Root"><Shape DEF="S"><Box/></Shape><Shape USE="S"/></Group>
    <ProtoInstance name="Hut"/>
    <Inline DEF="Room" url='"a.x3d"'/>
    <Script DEF="Code"><field name="held" type="SFNode" accessType="initializeOnly"><Box/></field></Script>
    <StaticGroup><Shape/></StaticGroup>
    </Scene></X3D>)"), std::move(options));
  session->tick(0);
  std::unordered_set<const X3DNode *> open;
  const auto lines = [&](std::size_t most = 100) {
    std::vector<std::string> out;
    for (const auto &row : session->outline(open, most).rows)
      out.push_back(std::string(row.depth, ' ') + row.field + ":" + std::to_string(row.index) + " " +
                    row.node->nodeTypeName() + (row.hasChildren ? " +" : "") + (row.mountsScene ? " inline" : "") +
                    (row.protoName.empty() ? "" : " " + row.protoName));
    return out;
  };
  using Lines = std::vector<std::string>;
  CHECK(lines() == Lines{":0 Group +", ":1 Transform + Hut", ":2 Inline + inline", ":3 Script +", ":4 StaticGroup"});

  for (const auto &root : session->scene().rootNodes) open.insert(root.get());
  open.insert(session->scene().resolve("S").get());
  CHECK(lines() == Lines{":0 Group +", " children:0 Shape +", "  geometry:0 Box", " children:1 Shape +",
                         "  geometry:0 Box", ":1 Transform + Hut", " children:0 Shape +", ":2 Inline + inline",
                         " :0 Group", " :1 Shape", ":3 Script +", " held:0 Box", ":4 StaticGroup"});
  CHECK(lines(3).size() == 3);
  CHECK(session->outline(open, 3).truncated);
  CHECK_FALSE(session->outline(open, 13).truncated);
}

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

namespace {

// A world at http://w/scenes whose files arrive when a test adds them.
struct FetchingWorld {
  std::map<std::string, std::string> files;
  std::unique_ptr<RuntimeSession> session;

  FetchingWorld() {
    SessionOptions options;
    options.baseUrl = "http://w/scenes";
    options.assetResolver = [this](const std::string &url, extract::AssetKind) {
      const auto file = files.find(url);
      if (file == files.end()) return extract::AssetResult::makePending();
      return extract::AssetResult::makeReady({file->second.begin(), file->second.end()});
    };
    options.inlineResolver = x3d::codec::assetResolversFrom(options.assetResolver).inlineScene;
    session = RuntimeSession::create(
        x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene><Group DEF='Root'/><Transform DEF='Arm'/></Scene></X3D>",
                                  x3d::codec::Encoding::XML, options.baseUrl),
        options);
    session->tick(0);
  }
  X3DNode *root() { return session->scene().resolve("Root").get(); }
  MFNode place(const std::string &text) {
    const auto made = session->createNodes(text);
    for (const auto &node : made) session->insertNode(root(), "children", 99, node);
    return made;
  }
};

const std::string kBeamFile = R"(<X3D profile='Full' version='4.1'><Scene>
    <ProtoDeclare name='Beam'><ProtoInterface>
      <field name='at' type='SFVec3f' accessType='inputOutput' value='1 1 1'/></ProtoInterface><ProtoBody>
      <Transform><IS><connect nodeField='translation' protoField='at'/></IS></Transform><TimeSensor/></ProtoBody></ProtoDeclare>
    </Scene></X3D>)";
const std::string kBeam = "<ExternProtoDeclare name='Beam' url='\"beam.x3d#Beam\"'>"
                          "<field name='at' type='SFVec3f' accessType='inputOutput'/></ExternProtoDeclare>";

} // namespace

TEST_CASE("a ROUTE of created text to an IMPORTed node binds when the Inline loads") {
  FetchingWorld world;
  auto &session = *world.session;
  const auto made = world.place(R"(<Inline DEF='In' url='"part.x3d"'/>
      <IMPORT inlineDEF='In' importedDEF='Elbow' AS='Arm'/><IMPORT inlineDEF='In' importedDEF='Clock'/>
      <PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 10 0 0'/>
      <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>
      <ROUTE fromNode='P' fromField='value_changed' toNode='Arm' toField='set_translation'/>)");
  REQUIRE(made.size() == 2);
  session.tick(1);
  // Version 4.0: the clock counts from startTime 0, not from when it loads.
  world.files["http://w/scenes/part.x3d"] = R"(<X3D profile='Full' version='4.0'><Scene>
      <Transform DEF='Joint'/><TimeSensor DEF='Clock' loop='true' cycleInterval='4'/>
      <EXPORT localDEF='Joint' AS='Elbow'/><EXPORT localDEF='Clock'/></Scene></X3D>)";
  session.tick(4);
  session.tick(5);
  const auto &scene = session.scene();
  const auto child = scene.expandedInlineScenes.find(made[0].get());
  REQUIRE(child != scene.expandedInlineScenes.end());
  const auto joint = std::dynamic_pointer_cast<x3d::nodes::Transform>(child->second->resolve("Joint"));
  REQUIRE(joint);
  CHECK(joint->getTranslation().x == doctest::Approx(2.5));
  // The names stay in the text: the scene's own Arm is untouched.
  const auto own = std::dynamic_pointer_cast<x3d::nodes::Transform>(scene.resolve("Arm"));
  REQUIRE(own);
  CHECK(own->getTranslation().x == 0);
  CHECK_FALSE(scene.resolve("Clock"));

  // A new url gives new nodes, and the ROUTEs follow.
  world.files["http://w/scenes/other.x3d"] = world.files["http://w/scenes/part.x3d"];
  REQUIRE(session.context().writeField(made[0].get(), "url", std::any(MFString{"other.x3d"})) == FieldWriteResult::Ok);
  session.tick(6);
  session.tick(7);
  const auto again = std::dynamic_pointer_cast<x3d::nodes::Transform>(
      scene.expandedInlineScenes.find(made[0].get())->second->resolve("Joint"));
  REQUIRE(again);
  CHECK(again != joint);
  CHECK(again->getTranslation().x == doctest::Approx(7.5));
}

TEST_CASE("an EXTERNPROTO instance in created text loads through the session's resolver") {
  FetchingWorld world;
  auto &session = *world.session;
  auto &ctx = session.context();
  const std::string text = kBeam + R"(<Transform><ProtoInstance DEF='B' name='Beam'><fieldValue name='at' value='3 0 0'/></ProtoInstance></Transform>
      <PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 10 0 0'/>
      <ROUTE fromNode='P' fromField='value_changed' toNode='B' toField='at'/>)";
  const auto beamIn = [](const SFNode &holder) {
    const auto group = std::dynamic_pointer_cast<x3d::nodes::Transform>(holder);
    REQUIRE(group);
    REQUIRE(group->getChildren().size() == 1);
    return std::dynamic_pointer_cast<x3d::nodes::Transform>(group->getChildren()[0]);
  };
  const auto drive = [&](const SFNode &interpolator, double now) {
    REQUIRE(ctx.postEvent(interpolator.get(), "set_fraction", std::any(SFFloat(0.5))) == FieldWriteResult::Ok);
    session.tick(now);
  };

  SUBCASE("the file is there") {
    world.files["http://w/scenes/beam.x3d"] = kBeamFile;
    const auto made = world.place(text);
    REQUIRE(made.size() == 2);
    const auto beam = beamIn(made[0]);
    REQUIRE(beam);
    CHECK(beam->getTranslation().x == 3);
    CHECK(session.scene().protoPeerNodes.size() == 1);
    drive(made[1], 1);
    CHECK(beam->getTranslation().x == 5);
  }
  SUBCASE("the file arrives after the nodes are placed") {
    const auto made = world.place(text);
    session.tick(1);
    CHECK_FALSE(beamIn(made[0]));
    world.files["http://w/scenes/beam.x3d"] = kBeamFile;
    session.tick(2);
    const auto beam = beamIn(made[0]);
    REQUIRE(beam);
    CHECK(beam->getTranslation().x == 3);
    CHECK(session.scene().pendingExternInstances.empty());
    CHECK(session.scene().pendingExternProtos.empty());
    drive(made[1], 3);
    CHECK(beam->getTranslation().x == 5);
  }
  SUBCASE("the file arrives before the nodes are placed") {
    const auto made = session.createNodes(text);
    session.tick(1);
    session.tick(2);
    world.files["http://w/scenes/beam.x3d"] = kBeamFile;
    session.tick(3);
    CHECK_FALSE(beamIn(made[0]));
    for (const auto &node : made) session.insertNode(world.root(), "children", 99, node);
    session.tick(4);
    const auto beam = beamIn(made[0]);
    REQUIRE(beam);
    drive(made[1], 5);
    CHECK(beam->getTranslation().x == 5);
  }
  SUBCASE("nodes that are dropped stop the load") {
    session.createNodes(text);
    CHECK(session.scene().pendingExternInstances.size() == 1);
    session.tick(1);
    CHECK(session.scene().pendingExternInstances.empty());
    CHECK(session.scene().pendingExternProtos.empty());
  }
  SUBCASE("the instance is a root node and a ROUTE ends at an IMPORTed node") {
    const auto made = world.place(kBeam + R"(<ProtoInstance DEF='B' name='Beam'/><Inline DEF='In' url='"part.x3d"'/>
        <IMPORT inlineDEF='In' importedDEF='Joint'/>
        <ROUTE fromNode='B' fromField='at' toNode='Joint' toField='translation'/>)");
    session.tick(1);
    world.files["http://w/scenes/beam.x3d"] = kBeamFile;
    session.tick(2);
    world.files["http://w/scenes/part.x3d"] =
        "<X3D profile='Full' version='4.1'><Scene><Transform DEF='Joint'/><EXPORT localDEF='Joint'/></Scene></X3D>";
    session.tick(3);
    const auto placed = session.childNodes(world.root(), "children");
    REQUIRE(placed.size() == 2);
    REQUIRE(ctx.postEvent(placed[0].get(), "at", std::any(SFVec3f{6, 0, 0})) == FieldWriteResult::Ok);
    session.tick(4);
    REQUIRE(session.scene().expandedInlineScenes.contains(made[1]));
    const auto joint = std::dynamic_pointer_cast<x3d::nodes::Transform>(
        session.scene().expandedInlineScenes.find(made[1].get())->second->resolve("Joint"));
    REQUIRE(joint);
    CHECK(joint->getTranslation().x == 6);
  }
  SUBCASE("a file that does not load leaves a warning") {
    world.files["http://w/scenes/beam.x3d"] = "not a scene";
    const auto made = world.place(text);
    session.tick(1);
    CHECK_FALSE(beamIn(made[0]));
    REQUIRE(session.document().protoWarnings.size() == 1);
    CHECK(session.document().protoWarnings[0].kind == ProtoWarning::Kind::UnresolvedExtern);
  }
}

TEST_CASE("a removed PROTO instance takes its body peers along and brings them back") {
  auto session = world();
  auto *root = session->scene().resolve("Root").get();
  const auto &peers = session->scene().protoPeerNodes;
  auto made = session->createNodes(R"(<ProtoDeclare name="Ticking"><ProtoBody>
      <Group/><TimeSensor loop="true"/></ProtoBody></ProtoDeclare><ProtoInstance name="Ticking"/>)");
  REQUIRE(made.size() == 1);
  const auto before = peers.size();
  session->insertNode(root, "children", 99, made[0]);
  REQUIRE(peers.size() == before + 1);
  const std::weak_ptr clock = std::dynamic_pointer_cast<x3d::nodes::TimeSensor>(peers.back());
  REQUIRE(clock.lock());
  session->tick(1);
  session->tick(2);
  CHECK(clock.lock()->getTime() == 2);

  const auto place = session->childNodes(root, "children").size() - 1;
  session->removeNode(root, "children", place);
  CHECK(peers.size() == before);
  session->tick(3);
  REQUIRE(clock.lock());
  CHECK(clock.lock()->getTime() == 2);
  session->insertNode(root, "children", 99, made[0]);
  CHECK(peers.size() == before + 1);
  session->tick(4);
  CHECK(clock.lock()->getTime() == 4);

  // A field write that drops the instance counts as a removal at the next tick.
  auto kept = session->childNodes(root, "children");
  kept.pop_back();
  REQUIRE(session->context().writeField(root, "children", std::any(kept)) == FieldWriteResult::Ok);
  made.clear();
  session->tick(5);
  CHECK(peers.size() == before);
  session->tick(6);
  CHECK(clock.expired());
}

TEST_CASE("content that comes and goes leaves no records behind") {
  auto session = world();
  auto &scene = session->scene();
  auto *root = scene.resolve("Root").get();
  const auto place = session->childNodes(root, "children").size();
  const auto peers = scene.protoPeerNodes.size();
  for (int i = 0; i < 500; ++i) {
    for (const auto &node : session->createNodes(R"(<ProtoDeclare name="P"><ProtoBody>
          <Group><Shape><Box/></Shape></Group><TimeSensor loop="true"/></ProtoBody></ProtoDeclare>
        <ProtoInstance name="P"/>
        <Script><field name="count" type="SFInt32" accessType="inputOutput" value="3"/></Script>)"))
      session->insertNode(root, "children", 99, node);
    session->tick(i);
    while (session->childNodes(root, "children").size() > place) session->removeNode(root, "children", place);
  }
  session->tick(500);
  CHECK(scene.nodeBaseUrls.size() < 200);
  CHECK(scene.authorFields->entryCount() < 200);
  CHECK(scene.protoPeerNodes.size() == peers);
  CHECK(scene.pendingProtoPeers.size() <= 1);
  CHECK(scene.runtimeInstances.size() <= 1);
}

TEST_CASE("instances whose EXTERNPROTO file came late leave no records behind") {
  FetchingWorld world;
  auto &session = *world.session;
  const auto &scene = session.scene();
  for (int i = 0; i < 100; ++i) {
    const auto file = "beam" + std::to_string(i) + ".x3d";
    const auto made = world.place("<ExternProtoDeclare name='Beam' url='\"" + file + "#Beam\"'>"
                                  "<field name='at' type='SFVec3f' accessType='inputOutput'/></ExternProtoDeclare>"
                                  "<Transform><ProtoInstance name='Beam'/></Transform>");
    session.tick(2 * i + 1);
    world.files["http://w/scenes/" + file] = kBeamFile;
    session.tick(2 * i + 2);
    REQUIRE(session.childNodes(made[0].get(), "children").size() == 1);
    session.removeNode(world.root(), "children", 0);
  }
  session.tick(300);
  world.place("<Group/>");
  CHECK(scene.expandedSources.size() < 40);
  CHECK(scene.protoRedirects.size() < 40);
  CHECK(scene.pendingProtoPeers.size() < 40);
  CHECK(scene.protoPeerNodes.empty());
}

TEST_CASE("removed PROTO instances go once nothing owns them") {
  // The interface leads to the primary, and the body Script names it as well.
  const std::string text = R"(<ProtoDeclare name="P">
      <ProtoInterface><field name="offset" type="SFVec3f" accessType="inputOutput" value="0 0 0"/></ProtoInterface>
      <ProtoBody>
        <Transform DEF="Body"><IS><connect nodeField="translation" protoField="offset"/></IS></Transform>
        <Script><field name="body" type="SFNode" accessType="initializeOnly"><Transform USE="Body"/></field></Script>
      </ProtoBody></ProtoDeclare>
    <Group><ProtoInstance name="P"/></Group>)";
  auto session = world();
  auto &scene = session->scene();
  auto *root = scene.resolve("Root").get();
  std::vector<std::weak_ptr<x3d::nodes::X3DNode>> gone;
  const auto spawn = [&] {
    auto made = session->createNodes(text);
    REQUIRE(made.size() == 1);
    session->insertNode(root, "children", 1, made[0]);
    const auto instance = session->childNodes(made[0].get(), "children").at(0);
    session->tick(static_cast<double>(gone.size()));
    session->removeNode(root, "children", 1);
    return std::pair(made[0], instance);
  };
  const auto [keptGroup, unused] = spawn();
  const auto kept = spawn().second;
  for (int i = 0; i < 300; ++i) gone.push_back(spawn().second);
  CHECK(std::ranges::count_if(gone, [](const auto &node) { return !node.expired(); }) < 40);
  CHECK(scene.expandedSources.size() < 40);
  CHECK(scene.protoRedirects.size() < 40);
  CHECK(scene.pendingProtoPeers.size() < 40);

  // An instance the host still holds, itself or by its parent, works as before.
  for (const auto &node : {keptGroup, kept}) {
    const auto peers = scene.protoPeerNodes.size();
    session->insertNode(root, "children", 1, node);
    CHECK(scene.protoPeerNodes.size() == peers + 1);
  }
  CHECK(session->context().writeField(kept.get(), "offset", std::any(SFVec3f{4, 4, 4})) == FieldWriteResult::Ok);
  CHECK(std::dynamic_pointer_cast<x3d::nodes::Transform>(kept)->getTranslation().x == 4);
}

TEST_CASE("a removed PROTO instance of the document or an Inline leaves no record for a later node") {
  const std::string declared = R"(<ProtoDeclare name="Q"><ProtoBody><Group/><TimeSensor loop="true"/></ProtoBody></ProtoDeclare>)";
  SessionOptions options;
  options.inlineResolver = [&](const MFString &, const std::string &) {
    return std::make_shared<Scene>(std::move(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene>" + declared + "<Group><ProtoInstance name='Q'/></Group></Scene></X3D>").scene));
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + declared +
      "<Group DEF='Root'><ProtoInstance name='Q'/><Group/></Group><Inline DEF='In' url='\"q.x3d\"'/></Scene></X3D>"), options);
  session->tick(0);
  auto &scene = session->scene();
  auto *root = scene.resolve("Root").get();
  const auto inlined = scene.expandedInlineScenes.at(scene.resolve("In"));
  const auto recorded = [](const Scene &in) { return in.expandedSources.size(); };
  REQUIRE(recorded(scene) == 1);
  REQUIRE(recorded(*inlined) == 1);

  // One that is held keeps its record and can come back.
  auto held = session->removeNode(root, "children", 0);
  session->tick(1);
  session->createNodes("<Group/>");
  CHECK(recorded(scene) == 1);
  session->insertNode(root, "children", 0, held);
  held.reset();
  CHECK(session->writeScene(x3d::codec::Encoding::XML).find("<ProtoInstance name=\"Q\"") != std::string::npos);

  // Once it is gone, a node made in its place is written as what it is.
  session->removeNode(root, "children", 0);
  const auto group = inlined->rootNodes.at(0);
  (void)session->context().postEvent(group.get(), "children", MFNode{});
  session->tick(2);
  session->insertNode(root, "children", 0, session->createNodes("<Group><Switch/></Group>")[0]);
  CHECK(recorded(scene) == 0);
  CHECK(recorded(*inlined) == 0);
  CHECK(session->writeScene(x3d::codec::Encoding::XML).find("<Switch") != std::string::npos);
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

TEST_CASE("a node goes to every body field that a PROTO field feeds, or to none") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ProtoDeclare name="P"><ProtoInterface><field name="n" type="SFNode" accessType="inputOutput"/></ProtoInterface>
      <ProtoBody><Group><IS><connect nodeField="metadata" protoField="n"/></IS>
        <Shape><Text string='"a"'><IS><connect nodeField="fontStyle" protoField="n"/></IS></Text></Shape></Group></ProtoBody>
    </ProtoDeclare><ProtoInstance name="P" DEF="I"/></Scene></X3D>)"));
  session->tick(0);
  auto *instance = session->scene().resolve("I").get();
  const auto made = session->createNodes("<MetadataString/>");
  // The Group takes metadata and the Text's fontStyle does not.
  CHECK(kindOf([&] { session->insertNode(instance, "n", 0, made[0]); }) == SceneEditError::Kind::Refused);
  CHECK(session->context().writeField(instance, "n", std::any(SFNode(made[0]))) != FieldWriteResult::Ok);
  CHECK(session->childNodes(instance, "n").empty());
  CHECK(session->childNodes(instance, "metadata").empty());
  CHECK_FALSE(session->context().sceneNodes().contains(made[0].get()));
}

TEST_CASE("a node whose Script names an ancestor can be put back") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Group DEF="A"><Group DEF="G"><Script><field name="up" type="SFNode" accessType="initializeOnly"><Group USE="A"/></field></Script>
    </Group></Group></Scene></X3D>)"));
  session->tick(0);
  const auto outer = session->scene().resolve("A");
  const auto inner = session->removeNode(outer.get(), "children", 0);
  session->insertNode(outer.get(), "children", 0, inner);
  CHECK(session->childNodes(outer.get(), "children") == MFNode{inner});
  CHECK(kindOf([&] { session->insertNode(inner.get(), "children", 0, outer); }) == SceneEditError::Kind::Contains);
}

TEST_CASE("an edit takes only the node types that a field holds") {
  auto session = world();
  session->tick(0);
  auto *group = session->scene().resolve("Root").get();
  auto *shape = session->scene().resolve("Existing").get();
  const auto refused = [&](X3DNode *parent, const char *field, const char *text) {
    const auto made = session->createNodes(text);
    if (parent == shape && std::string(field) == "geometry") session->removeNode(shape, "geometry", 0);
    const auto before = session->childNodes(parent, field).size();
    const auto kind = kindOf([&] { session->insertNode(parent, field, 0, made[0]); });
    return kind == SceneEditError::Kind::Refused && session->childNodes(parent, field).size() == before;
  };
  CHECK(refused(group, "children", "<Box/>"));
  CHECK(refused(group, "metadata", "<Shape/>"));
  CHECK(refused(shape, "geometry", "<Group/>"));
  CHECK(refused(shape, "appearance", "<Material/>"));
  CHECK(refused(nullptr, "", "<Material/>"));

  for (const char *text : {"<Script/>", "<Shape/>", "<Viewpoint/>", "<ProtoDeclare name='P'><ProtoBody><Group/></ProtoBody></ProtoDeclare><ProtoInstance name='P'/>"}) {
    INFO(text);
    session->insertNode(group, "children", 0, session->createNodes(text)[0]);
    session->insertNode(nullptr, "", 0, session->createNodes(text)[0]);
  }
  session->insertNode(shape, "geometry", 0, session->createNodes("<Sphere/>")[0]);
  session->insertNode(shape, "appearance", 0, session->createNodes("<Appearance/>")[0]);
}

TEST_CASE("created text reports what the reader left out") {
  auto session = world();
  const auto problems = [&](const char *text) {
    std::vector<SceneTextProblem> found{{}};
    session->createNodes(text, {}, static_cast<std::size_t>(-1), &found);
    return found;
  };
  CHECK(problems("<Transform translation='1 2 3'/>").empty());
  for (const char *text : {"<Group>\n<Nope/></Group>", "<Group>\n<Transform translation='abc'/></Group>",
                           "<Group>\n<Transform translaton='1 2 3'/></Group>", "<Group>\n<Group USE='Nowhere'/></Group>",
                           "<Group>\n<ProtoInstance name='Missing'/></Group>"}) {
    INFO(text);
    const auto found = problems(text);
    REQUIRE(found.size() == 1);
    CHECK_FALSE(found[0].isRoute);
    CHECK(found[0].line == 2);
    CHECK_FALSE(found[0].message.empty());
  }
  const auto routes = problems("<TimeSensor DEF='T'/>\n<Transform DEF='X'/>\n"
                               "<ROUTE fromNode='T' fromField='isActive' toNode='X' toField='translation'/>");
  REQUIRE(routes.size() == 1);
  CHECK(routes[0].isRoute);
  CHECK(routes[0].message.find("translation") != std::string::npos);

  // ClassicVRML without a header counts its lines from the first one too.
  const auto classic = problems("Group {\n  children Transform {\n    translaton 1 2 3\n  }\n}");
  REQUIRE(classic.size() == 1);
  CHECK(classic[0].line == 3);
}

TEST_CASE("a PROTO instance keeps its interface when it is removed and put back") {
  auto session = world();
  session->tick(0);
  auto *group = session->scene().resolve("Root").get();
  const auto made = session->createNodes(R"(<ProtoDeclare name="P">
    <ProtoInterface><field name="at" type="SFVec3f" accessType="inputOutput" value="1 0 0"/></ProtoInterface>
    <ProtoBody><Transform><IS><connect nodeField="translation" protoField="at"/></IS></Transform><TimeSensor/></ProtoBody>
    </ProtoDeclare><ProtoInstance name="P"/>)");
  for (X3DNode *parent : {group, static_cast<X3DNode *>(nullptr), group}) {
    session->insertNode(parent, "children", 0, made[0]);
    session->tick(1);
    CHECK(session->context().writeField(made[0].get(), "at", std::any(SFVec3f{0, 5, 0})) == FieldWriteResult::Ok);
    CHECK(std::dynamic_pointer_cast<x3d::nodes::Transform>(made[0])->getTranslation().y == 5);
    session->removeNode(parent, "children", 0);
    session->tick(2);
  }
}

TEST_CASE("removals leave a StaticGroup and its members as they are") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <StaticGroup DEF="Still"><Transform DEF="Member"/></StaticGroup>
    <Group DEF="Root"><Transform DEF="Free"/><StaticGroup><Transform DEF="Other"/></StaticGroup></Group>
    </Scene></X3D>)"));
  session->tick(0);
  auto &ctx = session->context();
  const auto root = session->scene().resolve("Root");
  const auto member = session->scene().resolve("Member"), other = session->scene().resolve("Other");
  const auto write = [&](const auto &node) {
    return ctx.writeField(node.get(), "translation", std::any(SFVec3f{1, 2, 3}));
  };
  session->removeNode(root.get(), "children", 0);
  CHECK(write(member) == FieldWriteResult::Filtered);
  const auto still = session->removeNode(root.get(), "children", 0);
  CHECK(write(member) == FieldWriteResult::Filtered);
  CHECK(write(other) == FieldWriteResult::DetachedNode);
  session->insertNode(root.get(), "children", 0, still);
  CHECK(write(other) == FieldWriteResult::Filtered);
}

TEST_CASE("a batch moves nodes without ending or starting anything") {
  using Edit = SceneEdit;
  for (const bool indexed : {false, true}) // the parent index exists after a first removal
    for (const bool toRoot : {false, true}) {
      CAPTURE(indexed);
      CAPTURE(toRoot);
      auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
        <Group DEF="A"><Group DEF="N"><TimeSensor DEF="Clock" loop="true"/><Viewpoint DEF="View"/>
          <Transform DEF="Turned"/></Group><Shape DEF="S"/></Group>
        <Group DEF="B"><Group DEF="Spare"/><Shape DEF="Last"/></Group>
        <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="View" toField="fieldOfView"/></Scene></X3D>)"));
      auto &scene = session->scene();
      auto &ctx = session->context();
      const auto at = [&](const char *name) { return scene.resolve(name); };
      session->tick(1);
      if (indexed) session->removeNode(at("B").get(), "children", 0);
      session->tick(2);
      int events = 0;
      for (const char *field : {"isActive", "cycleTime", "startTime"}) ctx.observe(at("Clock").get(), field, [&](const auto &) { ++events; });
      for (const char *field : {"isBound", "bindTime"}) ctx.observe(at("View").get(), field, [&](const auto &) { ++events; });
      ctx.addNodeDetachListener([&](const X3DNode *) { ++events; });
      const auto id = ctx.idOf(at("Turned").get());
      REQUIRE(ctx.boundViewpoint() == at("View").get());

      std::vector<Edit> edits(2);
      edits[0].kind = Edit::Kind::Move;
      edits[0].node = at("N");
      if (!toRoot) edits[0].into = at("B");
      if (!toRoot) edits[0].before = at("Last");
      edits[1].kind = Edit::Kind::Remove;
      edits[1].node = at("S");
      const auto slots = session->editScene(edits);
      REQUIRE(slots.size() == 2);
      CHECK(slots[0].parent == (toRoot ? nullptr : at("B")));
      CHECK(slots[0].index == (toRoot ? 2 : indexed ? 0 : 1));
      CHECK(slots[1].parent == at("A"));
      CHECK(session->childNodes(at("A").get(), "children").empty());
      session->tick(2.5);
      CHECK(events == 1); // S left the scene
      CHECK(ctx.idOf(at("Turned").get()) == id);
      CHECK(ctx.boundViewpoint() == at("View").get());
      CHECK(at("View")->nodeTypeName() == "Viewpoint");
      CHECK(ctx.graph().sinks({at("Clock").get(), "fraction_changed"}).size() == 1);
    }
}

TEST_CASE("a batch builds, wires and names places as it goes") {
  using Kind = SceneEdit::Kind;
  auto session = world();
  session->tick(0);
  const auto root = session->scene().resolve("Root"), clock = session->scene().resolve("Clock"),
             existing = session->scene().resolve("Existing");
  const auto holder = session->createNodes("<Transform/>")[0], shape = session->createNodes("<Shape><Box/></Shape>")[0];
  std::vector<SceneEdit> edits(4);
  edits[0].node = holder; // in front of a sibling, whose parent it takes
  edits[0].before = existing;
  edits[1].node = shape; // into a node of the same batch
  edits[1].into = holder;
  edits[2].kind = Kind::Move;
  edits[2].node = existing;
  edits[2].into = holder;
  edits[2].before = shape;
  edits[3].kind = Kind::AddRoute;
  edits[3].node = clock;
  edits[3].field = "isActive";
  edits[3].to = holder;
  edits[3].toField = "visible";
  const auto slots = session->editScene(edits);
  CHECK(slots[1].field == "children");
  CHECK(session->childNodes(root.get(), "children") == MFNode{holder});
  CHECK(session->childNodes(holder.get(), "children") == MFNode{existing, shape});
  session->tick(1);
  CHECK(session->fullSnapshot().added.size() == 2);
  CHECK(session->placements(existing).size() == 1);

  // An SFNode field changes hands, and a ROUTE goes with the edit that says so.
  const auto sphere = session->createNodes("<Sphere/>")[0], box = session->childNodes(shape.get(), "geometry")[0];
  std::vector<SceneEdit> swap(3);
  swap[0].kind = Kind::Remove;
  swap[0].node = box;
  swap[1].node = sphere;
  swap[1].into = shape;
  swap[2] = edits[3];
  swap[2].kind = Kind::RemoveRoute;
  session->editScene(swap);
  CHECK(session->childNodes(shape.get(), "geometry") == MFNode{sphere});
  CHECK(kindOf([&] { session->removeRoute(clock.get(), "isActive", holder.get(), "visible"); }) == SceneEditError::Kind::NoRoute);
}

TEST_CASE("a refused batch says which edit and changes nothing") {
  using Kind = SceneEdit::Kind;
  using Why = SceneEditError::Kind;
  auto session = world();
  session->tick(0);
  auto &ctx = session->context();
  const auto root = session->scene().resolve("Root"), clock = session->scene().resolve("Clock"),
             existing = session->scene().resolve("Existing"), mover = session->scene().resolve("Mover");
  const auto roots = session->scene().rootNodes;
  const auto count = ctx.sceneNodes().size();
  const auto made = session->createNodes("<Group/><Box/><StaticGroup><Group DEF='In'/></StaticGroup>");
  const auto inside = session->createNodes("<Group/>")[0];
  const auto refused = [&](SceneEdit second) {
    std::vector<SceneEdit> edits(3);
    edits[0].kind = Kind::Move;
    edits[0].node = existing;
    edits[0].into = mover;
    edits[1].node = made[0];
    edits[2] = std::move(second);
    const auto revision = ctx.sceneTopologyRevision();
    const Why why = kindOf([&] {
      try {
        session->editScene(edits);
      } catch (const SceneEditError &error) {
        CHECK(error.edit == 2);
        throw;
      }
    });
    CHECK(session->scene().rootNodes == roots);
    CHECK(session->childNodes(root.get(), "children") == MFNode{existing});
    CHECK(session->childNodes(mover.get(), "children").empty());
    CHECK(ctx.sceneNodes().size() == count);
    CHECK(ctx.sceneTopologyRevision() == revision);
    return why;
  };
  const auto edit = [](Kind kind, const auto &node, const auto &into, std::string field = {}) {
    SceneEdit made;
    made.kind = kind;
    made.node = node;
    made.into = into;
    made.field = std::move(field);
    return made;
  };
  const SFNode none;
  CHECK(refused(edit(Kind::Insert, made[1], root)) == Why::UnknownField); // a Group has no geometry
  CHECK(refused(edit(Kind::Insert, made[1], root, "children")) == Why::Refused);
  CHECK(refused(edit(Kind::Insert, made[0], none)) == Why::Refused);              // a root node already
  CHECK(refused(edit(Kind::Insert, mover, existing, "children")) == Why::UnknownField);
  CHECK(refused(edit(Kind::Move, mover, mover)) == Why::Contains);
  CHECK(refused(edit(Kind::Remove, inside, none)) == Why::NoNode);
  CHECK(refused(edit(Kind::Insert, session->createNodes("<Box/>")[0], existing)) == Why::Occupied);
  auto before = edit(Kind::Insert, inside, root);
  before.before = existing; // it has moved
  CHECK(refused(before) == Why::NoNode);
  auto route = edit(Kind::AddRoute, clock, none, "fraction_changed");
  route.to = mover;
  route.toField = "translation";
  CHECK(refused(route) == Why::TypeMismatch);
  route.to = inside; // not in the scene
  CHECK(refused(route) == Why::Refused);
  route.kind = Kind::RemoveRoute;
  route.to = mover;
  CHECK(refused(route) == Why::NoRoute);

  // Two places need a choice, or all of them.
  session->insertNode(mover.get(), "children", 0, existing);
  CHECK(kindOf([&] { session->editScene({{edit(Kind::Remove, existing, none)}}); }) == Why::Ambiguous);
  CHECK(session->placements(existing).size() == 2);
  auto one = edit(Kind::Remove, existing, none);
  one.from = SceneEdit::From{mover, {}, {}};
  session->editScene({{one}});
  CHECK(session->childNodes(mover.get(), "children").empty());
  session->editScene({{edit(Kind::RemoveAll, existing, none)}});
  CHECK_FALSE(ctx.sceneNodes().contains(existing.get()));

  // The members of a StaticGroup that came in the same batch are fixed.
  std::vector<SceneEdit> fixed{edit(Kind::Insert, made[2], none), edit(Kind::Insert, inside, SFNode{})};
  const auto member = std::dynamic_pointer_cast<x3d::nodes::StaticGroup>(made[2])->getChildren()[0];
  fixed[1].into = member;
  CHECK(kindOf([&] { session->editScene(fixed); }) == Why::Refused);
}

TEST_CASE("a Script starts inside a batch and sees the finished scene") {
  auto session = world();
  session->tick(0);
  const auto root = session->scene().resolve("Root");
  int nodes = 0;
  struct Watch : System {
    int &nodes;
    explicit Watch(int &n) : nodes(n) {}
    void attach(X3DNode *node, X3DExecutionContext &ctx) override {
      if (node->nodeTypeName() == "Script") nodes = static_cast<int>(ctx.sceneNodes().size());
    }
    void update(double, X3DExecutionContext &) override {}
  };
  session->context().addSystem(std::make_shared<Watch>(nodes));
  const auto before = session->context().sceneNodes().size();
  std::vector<SceneEdit> edits(2);
  edits[0].node = session->createNodes("<Script/>")[0];
  edits[1].node = session->createNodes("<Group/>")[0];
  edits[1].into = root;
  session->editScene(edits);
  CHECK(nodes == static_cast<int>(before) + 2);
}

TEST_CASE("the caller of a batch hears of each place and can refuse it") {
  auto session = world();
  session->tick(0);
  const auto root = session->scene().resolve("Root"), mover = session->scene().resolve("Mover");
  const auto existing = session->scene().resolve("Existing");
  session->insertNode(root.get(), "children", 0, mover);
  const auto outer = session->createNodes("<Group/>")[0];
  session->insertNode(nullptr, {}, 0, outer);
  session->insertNode(outer.get(), "children", 0, root); // Root stands twice, and Mover in it as well as at the top
  const auto made = session->createNodes("<Group/>")[0];
  std::vector<SceneEdit> edits(2);
  edits[0].node = made;
  edits[0].into = mover;
  edits[1].kind = SceneEdit::Kind::Remove;
  edits[1].node = existing;
  std::vector<std::string> heard;
  const auto listen = [&](const SceneEditStep &step) {
    heard.push_back(std::to_string(step.edit) + (step.placed ? " in " : " out ") + std::to_string(step.copies) + "x at " +
                    std::to_string(step.depth) + " " + step.slot.field + (step.slot.parent == (step.edit ? root : mover) ? "" : "?"));
  };
  const std::vector<std::string> all{"0 in 3x at 3 children", "1 out 2x at 2 children"};
  session->checkEdits(edits, listen);
  CHECK(heard == all);
  CHECK(session->childNodes(mover.get(), "children").empty());
  CHECK_FALSE(session->context().sceneNodes().contains(made.get()));

  // What it throws reaches the caller of the batch, and the scene is as before.
  const auto revision = session->context().sceneTopologyRevision();
  CHECK_THROWS_AS(session->editScene(edits, [](const SceneEditStep &step) { if (!step.placed) throw std::length_error("enough"); }),
                  std::length_error);
  CHECK(session->childNodes(mover.get(), "children").empty());
  CHECK(session->childNodes(root.get(), "children").size() == 2);
  CHECK(session->context().sceneTopologyRevision() == revision);

  heard.clear();
  session->editScene(edits, listen);
  CHECK(heard == all);
  CHECK(session->childNodes(mover.get(), "children") == MFNode{made});
}

TEST_CASE("many inserts into one list keep their order and name the one that is refused") {
  auto session = world();
  session->tick(0);
  const auto root = session->scene().resolve("Root"), existing = session->scene().resolve("Existing");
  std::string text;
  for (int i = 0; i < 100; ++i) text += "<Group/>";
  auto made = session->createNodes(text);
  std::vector<SceneEdit> edits(made.size());
  for (std::size_t i = 0; i < made.size(); ++i) {
    edits[i].node = made[i];
    edits[i].before = existing;
  }
  std::vector<std::size_t> heard;
  const auto slots = session->editScene(edits, [&](const SceneEditStep &step) {
    heard.push_back(step.edit);
    CHECK(step.copies == 1);
  });
  auto want = made;
  want.push_back(existing);
  CHECK(session->childNodes(root.get(), "children") == want);
  for (std::size_t i = 0; i < made.size(); ++i) {
    CHECK(slots[i].index == i);
    CHECK(slots[i].parent == root);
    CHECK(heard[i] == i);
  }

  for (const std::size_t bad : {0, 1, 37, 99}) {
    auto more = session->createNodes(text);
    more[bad] = session->createNodes("<Box/>")[0];
    std::vector<SceneEdit> wrong(more.size());
    for (std::size_t i = 0; i < more.size(); ++i) {
      wrong[i].node = more[i];
      wrong[i].into = root;
      wrong[i].field = "children";
    }
    try {
      session->editScene(wrong);
      FAIL("taken");
    } catch (const SceneEditError &error) {
      CHECK(error.edit == bad);
      CHECK(error.kind == SceneEditError::Kind::Refused);
    }
    CHECK(session->childNodes(root.get(), "children") == want);
  }
}

TEST_CASE("a place in a PROTO body is the interface field that stands for it") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ProtoDeclare name="Hut"><ProtoInterface><field name="look" type="SFNode" accessType="inputOutput"/></ProtoInterface>
      <ProtoBody><Group><Shape><IS><connect nodeField="appearance" protoField="look"/></IS></Shape>
        <Shape><IS><connect nodeField="appearance" protoField="look"/></IS></Shape></Group></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF="Home" name="Hut"/></Scene></X3D>)"));
  session->tick(0);
  const auto home = session->scene().resolve("Home");
  const auto paint = session->createNodes("<Appearance/>")[0];
  session->insertNode(home.get(), "look", 0, paint);
  const auto places = session->placements(paint);
  REQUIRE(places.size() == 1);
  CHECK(places[0].parent == home);
  CHECK(places[0].field == "look");
  SceneEdit remove;
  remove.kind = SceneEdit::Kind::Remove;
  remove.node = paint;
  session->editScene({{remove}});
  CHECK(session->placements(paint).empty());
}

TEST_CASE("text can be read without becoming part of the session") {
  int asked = 0;
  SessionOptions options;
  options.protoResolver = [&](const auto &...) {
    ++asked;
    return nullptr;
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene/></X3D>)"), std::move(options));
  const std::string text = R"(<ExternProtoDeclare name="E" url='"e.x3d#E"'/><ProtoInstance name="E"/><Group/>)";
  auto document = session->readNodes(text, {}, 5, nullptr, false);
  CHECK(asked == 0);
  CHECK(document.scene.externProtoDeclarations.size() == 1);
  (void)session->readNodes(text, {});
  CHECK(asked > 0);
  const auto made = session->createNodes(session->readNodes("<Group DEF='G'/>", {}));
  REQUIRE(made.size() == 1);
  session->insertNode(nullptr, {}, 0, made[0]);
  CHECK(session->scene().rootNodes == made);
}

TEST_CASE("a DEF name and a path find a node only while it is in the scene") {
  auto session = world();
  auto *root = session->scene().resolve("Root").get();
  auto shape = session->findDef("Existing");
  REQUIRE(shape);
  const auto path = session->pathOf(shape.get());
  REQUIRE(path);
  session->removeNode(root, "children", 0);
  CHECK(session->findDef("Existing") == nullptr);
  CHECK(session->findByPath(*path) == nullptr);
  CHECK_FALSE(session->inScene(shape.get()));
  CHECK(session->findDef("Nobody") == nullptr);
  session->insertNode(root, "children", 0, shape);
  CHECK(session->findDef("Existing") == shape);
  CHECK(session->findByPath(*path) == shape.get());
}

TEST_CASE("itemPath gives the way from the root nodes to each placement") {
  SessionOptions options;
  options.inlineResolver = [](const std::vector<std::string> &, const std::string &) {
    return std::make_shared<Scene>(x3d::codec::parseDocument(
        R"(<X3D profile="Full" version="4.1"><Scene><Group DEF="In"><Shape><Box/></Shape></Group></Scene></X3D>)").scene);
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ProtoDeclare name="Hut"><ProtoBody><Transform><Shape><Box/></Shape></Transform></ProtoBody></ProtoDeclare>
    <Group DEF="Root"><Transform DEF="T"><Shape DEF="S"><Box/></Shape></Transform><Shape USE="S"/></Group>
    <ProtoInstance name="Hut" DEF="H"/>
    <Inline DEF="Room" url='"a.x3d"'/>
    <Shape DEF="Screen"><Appearance><RenderedTexture DEF="Mirror" dimensions="8 8 4">
      <Shape DEF="Filmed"><Sphere/></Shape>
    </RenderedTexture></Appearance><Box/></Shape>
    <StaticGroup DEF="Still"><Shape><Box/></Shape></StaticGroup>
    </Scene></X3D>)"), std::move(options));
  session->tick(0);
  const auto line = [&](std::uint32_t item) {
    std::string out;
    for (const auto &step : session->itemPath(item))
      out += "/" + std::string(step.field) + std::to_string(step.index) + ":" + step.node->nodeTypeName() +
             (step.inlineScene ? "(inline)" : "") + (step.protoInstance ? "(" + step.protoInstance->name + ")" : "");
    return out;
  };
  const auto lines = [&] {
    std::vector<std::string> out;
    for (const auto item : session->fullSnapshot().added) out.push_back(line(item));
    std::sort(out.begin(), out.end());
    return out;
  };
  const auto found = lines();
  const auto has = [&](const std::string &text) {
    CHECK_MESSAGE(std::find(found.begin(), found.end(), text) != found.end(), text);
  };
  has("/0:Group/children0:Transform/children0:Shape");
  has("/0:Group/children1:Shape");
  has("/1:Transform(Hut)/children0:Shape");
  has("/2:Inline(inline)/0:Group/children0:Shape");
  has("/3:Shape");
  has("/0:RenderedTexture/children0:Shape");
  // The snapshot stays as it was, while the scene changes below it.
  auto *root = session->scene().resolve("Root").get();
  std::uint32_t moved = 0, kept = 0;
  for (const auto item : session->fullSnapshot().added) {
    if (line(item) == "/0:Group/children0:Transform/children0:Shape") moved = item;
    if (line(item) == "/0:Group/children1:Shape") kept = item;
  }
  session->removeNode(root, "children", 0);
  CHECK(session->itemPath(moved).empty());
  CHECK(line(kept) == "/0:Group/children0:Shape");
  session->tick(1);
  session->delta();
  CHECK_THROWS(session->itemPath(9999));
}

TEST_SUITE_END();
