#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "AssetDocumentResolvers.hpp"
#include "Validate.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <any>
#include <memory>
#include <string>
#include <utility>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

TEST_SUITE_BEGIN("runtime_session_prototypes");

TEST_CASE("validate reports HAnim joint placement after deferred EXTERNPROTO resolution") {
  using namespace x3d::codec;
  const auto library = parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ProtoDeclare name="Part"><ProtoBody><HAnimJoint name="humanoid_root"/></ProtoBody></ProtoDeclare>
  </Scene></X3D>)", Encoding::XML);
  REQUIRE(library.scene.protoDeclarations.size() == 1);
  bool ready = false;
  const ProtoDeclarationResolver resolver = [&](const auto &, const auto &) {
    if (!ready) throw ProtoPendingError("library.x3d#Part");
    return library.scene.protoDeclarations.front();
  };
  auto doc = parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ExternProtoDeclare name="Part" url='"library.x3d#Part"'/>
    <GeoLOD><ProtoInstance name="Part" DEF="LateJoint" containerField="rootNode"/></GeoLOD>
  </Scene></X3D>)", Encoding::XML, "", resolver);
  REQUIRE(doc.scene.pendingExternInstances.size() == 1);
  SessionOptions options;
  options.protoResolver = resolver;
  auto session = RuntimeSession::create(std::move(doc), options);
  const auto placementErrors = [&]() {
    return std::ranges::count_if(validate(session->document()).diagnostics, [](const auto &issue) {
      return issue.category == DiagnosticCategory::Syntax && issue.severity == DiagnosticSeverity::Error &&
             issue.message.starts_with(
                 "HAnimJoint must be a child of HAnimJoint or in HAnimHumanoid.skeleton");
    });
  };
  CHECK(placementErrors() == 0);
  ready = true;
  session->tick(1);
  CHECK(session->scene().pendingExternInstances.empty());
  const auto joint = session->scene().resolve("LateJoint");
  REQUIRE(joint);
  CHECK(joint->nodeTypeName() == "HAnimJoint");
  CHECK(placementErrors() == 1);
}

TEST_CASE("SessionOptions::parseLimits bounds a deferred EXTERNPROTO and created text") {
  using namespace x3d::codec;
  const auto library = parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ProtoDeclare name="Pair"><ProtoBody>
      <Group><Transform/><Transform/></Group></ProtoBody></ProtoDeclare>
  </Scene></X3D>)", Encoding::XML);
  bool ready = false;
  const ProtoDeclarationResolver resolver = [&](const auto &, const auto &) {
    if (!ready) throw ProtoPendingError("library.x3d#Pair");
    return library.scene.protoDeclarations.front();
  };
  auto doc = parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ExternProtoDeclare name="Pair" url='"library.x3d#Pair"'/>
    <Group><ProtoInstance name="Pair" DEF="Late"/></Group>
  </Scene></X3D>)", Encoding::XML, "", resolver);
  REQUIRE(doc.scene.pendingExternInstances.size() == 1);
  SessionOptions options;
  options.protoResolver = resolver;
  bool fits = false;
  SUBCASE("past the limit") { options.parseLimits.maxNodes = 1; }
  SUBCASE("default limits") { fits = true; }
  auto session = RuntimeSession::create(std::move(doc), options);
  ready = true;
  session->tick(1);
  const auto late = session->scene().resolve("Late");
  CHECK((late && late->nodeTypeName() == "Group") == fits);
  const std::string text = "<Group><Transform/><Transform/></Group>";
  if (fits)
    CHECK(session->createNodes(text).size() == 1);
  else
    CHECK_THROWS_AS(session->createNodes(text), x3d::ParseResourceLimitError);
}

TEST_CASE("StaticGroup suppresses private PROTO peer events only for frozen instances") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <ProtoDeclare name="Clock">
      <ProtoBody><WorldInfo/><TimeSensor cycleInterval="1" loop="true"/></ProtoBody>
    </ProtoDeclare>
    <ProtoDeclare name="Wrapper"><ProtoBody><ProtoInstance name="Clock"/></ProtoBody></ProtoDeclare>
    <StaticGroup><ProtoInstance name="Wrapper" DEF="Fixed"/></StaticGroup>
    <ProtoInstance name="Wrapper" DEF="Live"/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc));
  const auto &peers = session->scene().protoPeerNodes;
  REQUIRE(peers.size() == 2);
  auto &ctx = session->context();
  CHECK(ctx.isStaticDescendant(peers[0].get()));
  CHECK_FALSE(ctx.isStaticDescendant(peers[1].get()));
  unsigned frozenEvents = 0, liveEvents = 0;
  ctx.observe(peers[0].get(), "time", [&](const auto &) { ++frozenEvents; });
  ctx.observe(peers[1].get(), "time", [&](const auto &) { ++liveEvents; });
  session->tick(0.1);
  session->tick(0.2);
  CHECK(frozenEvents == 0);
  CHECK(liveEvents == 2);
}

TEST_CASE("StaticGroup freezes PROTO peers hoisted from a loaded Inline") {
  const auto resolvers = x3d::codec::assetResolversFrom([](const std::string &, AssetKind) {
    const std::string content = R"(<X3D version="4.0" profile="Full"><Scene>
      <ProtoDeclare name="Clock"><ProtoBody>
        <WorldInfo/><TimeSensor loop="true"/>
      </ProtoBody></ProtoDeclare>
      <ProtoInstance name="Clock"/>
    </Scene></X3D>)";
    return AssetResult::makeReady({content.begin(), content.end()});
  });
  auto doc = x3d::codec::parseDocument(
      R"(<X3D version="4.0" profile="Full"><Scene><StaticGroup>)"
      R"(<Inline url='"clock.x3d"'/></StaticGroup></Scene></X3D>)",
      x3d::codec::Encoding::XML, "memory://static", resolvers.proto, resolvers.inlineScene);
  auto session = RuntimeSession::create(std::move(doc));
  const auto &peers = session->scene().protoPeerNodes;
  REQUIRE(peers.size() == 1);
  CHECK(session->context().isStaticDescendant(peers.front().get()));
  unsigned clockEvents = 0;
  session->context().observe(peers.front().get(), "time", [&](const auto &) { ++clockEvents; });
  session->tick(0.1);
  CHECK(clockEvents == 0);
}

TEST_CASE("Session: a pending EXTERNPROTO attaches silently and keeps its live identity") {
  const std::string base = "memory://world";
  const std::string implementation = R"(<X3D profile='Interchange' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>
      <field name='gain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <Transform><IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
        <Shape><Box/></Shape>
      </Transform>
    </ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  bool arrived = false;
  unsigned requests = 0;
  unsigned misses = 0;
  AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::ExternProto);
    if (url == base + "/missing.x3d") {
      ++misses;
      return AssetResult::makeFailed();
    }
    CHECK(url == base + "/library.x3d");
    ++requests;
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({implementation.begin(), implementation.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(assets);
  const std::string world = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='External' url='"missing.x3d#Item" "library.x3d#Item"'>
        <field name='position' accessType='inputOutput' type='SFVec3f'/>
        <field name='gain' accessType='inputOutput' type='SFFloat'/>
        <field name='reported' accessType='outputOnly' type='SFVec3f'/>
      </ExternProtoDeclare>
      <ProtoInstance DEF='Waiting' name='External'>
        <fieldValue name='position' value='7 8 9'/>
      </ProtoInstance>
      <Group DEF='Copies'><ProtoInstance USE='Waiting'/></Group>
      <Transform DEF='Sink'/>
      <ROUTE fromNode='Waiting' fromField='reported' toNode='Sink' toField='set_translation'/>
    </Scene></X3D>)";
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == x3d::codec::LoadResult::Status::Pending);
  SessionOptions options;
  options.assetResolver = assets;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto waiting = session->scene().resolve("Waiting");
  REQUIRE(waiting);
  const auto identity = session->idOf(waiting);
  const auto sink = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Sink"));
  REQUIRE(sink);
  unsigned outputEvents = 0;
  auto &ctx = session->context();
  const auto listener = ctx.observe(waiting.get(), "reported", [&](const auto &) { ++outputEvents; });
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*waiting, "reported")) == SFVec3f{});
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*waiting, "position")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*waiting, "gain")) == 0);
  session->tick(0);
  CHECK(requests == 2);
  CHECK(session->fullSnapshot().added.empty());
  CHECK(outputEvents == 0);

  arrived = true;
  session->tick(1);
  CHECK(requests == 3);
  const auto active = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Waiting"));
  REQUIRE(active);
  CHECK(session->nodeById(identity) == active.get());
  CHECK(active->getScale() == SFVec3f{1, 1, 1});
  CHECK(active->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*active, "gain")) == 2);
  const auto copies = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Copies"));
  REQUIRE(copies);
  CHECK(copies->getChildren() == MFNode{active});
  CHECK(session->fullSnapshot().added.size() == 2);
  CHECK(outputEvents == 0);
  CHECK(sink->getTranslation() == SFVec3f{});
  CHECK(session->scene().pendingExternProtos.empty());

  REQUIRE(ctx.postEvent(active.get(), "scale", SFVec3f{4, 5, 6}) == FieldWriteResult::Ok);
  session->tick(2);
  CHECK(outputEvents == 1);
  CHECK(sink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(requests == 3);
  CHECK(misses == 1);
  CHECK(ctx.removeListener(listener));

  arrived = false;
  auto removable = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                           loaders.proto, loaders.inlineScene);
  REQUIRE(removable.status == x3d::codec::LoadResult::Status::Pending);
  auto cancelled = RuntimeSession::create(std::move(removable.document), options);
  const auto removed = cancelled->scene().resolve("Waiting");
  REQUIRE(removed);
  auto &cancelCtx = cancelled->context();
  REQUIRE(cancelCtx.removeRootNode(cancelled->scene(), cancelled->scene().resolve("Copies").get()));
  REQUIRE(cancelCtx.removeRootNode(cancelled->scene(), removed.get()));
  const auto before = requests;
  cancelled->tick(0);
  CHECK(requests == before);
  CHECK(cancelled->scene().pendingExternProtos.empty());
  CHECK(cancelled->fullSnapshot().added.empty());
}

TEST_CASE("Session: an Inline stays active while its EXTERNPROTO attaches in scope") {
  const std::string base = "memory://project";
  const auto childUrl = base + "/sub/child.x3d";
  const auto libraryUrl = base + "/sub/library.x3d";
  const std::string child = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='External' url='"library.x3d#Item"'>
        <field name='position' type='SFVec3f' accessType='inputOutput'/>
        <field name='gain' type='SFFloat' accessType='inputOutput'/>
        <field name='reported' type='SFVec3f' accessType='outputOnly'/>
      </ExternProtoDeclare>
      <Shape DEF='Ready'><Box/></Shape>
      <ProtoInstance DEF='Waiting' name='External'>
        <fieldValue name='position' value='7 8 9'/>
      </ProtoInstance>
      <Transform DEF='ChildSink'/>
      <ROUTE fromNode='Waiting' fromField='reported' toNode='ChildSink' toField='set_translation'/>
      <EXPORT localDEF='Waiting'/>
    </Scene></X3D>)";
  const std::string library = R"(<X3D profile='Interchange' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>
      <field name='gain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
      <Shape><Sphere/></Shape>
    </Transform></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  unsigned childRequests = 0;
  unsigned libraryRequests = 0;
  bool arrived = false;
  const auto loaders = x3d::codec::assetResolversFrom([&](const std::string &url, AssetKind kind) {
    if (url == childUrl) {
      CHECK(kind == AssetKind::Inline);
      ++childRequests;
      return AssetResult::makeReady({child.begin(), child.end()});
    }
    CHECK(url == libraryUrl);
    CHECK(kind == AssetKind::ExternProto);
    ++libraryRequests;
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({library.begin(), library.end()});
  }, x3d::codec::Encoding::Unknown, {}, x3d::codec::InlineExternProtos::Defer);
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <Inline DEF='Child' url='"sub/child.x3d"'/>
    <IMPORT inlineDEF='Child' importedDEF='Waiting' AS='Imported'/>
    <Transform DEF='RootSink'/>
    <ROUTE fromNode='Imported' fromField='reported' toNode='RootSink' toField='set_translation'/>
  </Scene></X3D>)";
  auto doc = x3d::codec::parseDocument(world, x3d::codec::Encoding::XML, base,
                                       loaders.proto, loaders.inlineScene);
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  const auto inlineNode = doc.scene.resolve("Child");
  REQUIRE(inlineNode);
  const auto scope = doc.scene.expandedInlineScenes.at(inlineNode);
  const auto ready = scope->resolve("Ready");
  const auto childSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(scope->resolve("ChildSink"));
  REQUIRE(ready);
  REQUIRE(childSink);
  SessionOptions options;
  options.inlineResolver = loaders.inlineScene;
  auto session = RuntimeSession::create(std::move(doc), options);
  const auto pending = session->scene().resolve("Imported");
  REQUIRE(pending);
  CHECK(pending == scope->resolve("Waiting"));
  const auto identity = session->idOf(pending);
  const auto readyId = session->idOf(ready);
  REQUIRE(identity);
  REQUIRE(readyId);
  const auto rootSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("RootSink"));
  REQUIRE(rootSink);
  unsigned events = 0;
  auto &ctx = session->context();
  const auto listener = ctx.observe(pending.get(), "reported", [&](const auto &) { ++events; });
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*pending, "reported")) == SFVec3f{});
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*pending, "position")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*pending, "gain")) == 0);
  session->tick(0);
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(childRequests == 1);
  CHECK(libraryRequests == 2);
  arrived = true;
  session->tick(1);
  const auto active = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Imported"));
  REQUIRE(active);
  CHECK(scope->resolve("Waiting") == active);
  CHECK(session->nodeById(identity) == active.get());
  CHECK(session->nodeById(readyId) == ready.get());
  CHECK(active->getScale() == SFVec3f{1, 1, 1});
  CHECK(active->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*active, "gain")) == 2);
  CHECK(events == 0);
  CHECK(rootSink->getTranslation() == SFVec3f{});
  CHECK(childSink->getTranslation() == SFVec3f{});
  CHECK(session->fullSnapshot().added.size() == 2);
  REQUIRE(ctx.postEvent(active.get(), "scale", SFVec3f{4, 5, 6}) == FieldWriteResult::Ok);
  session->tick(2);
  CHECK(events == 1);
  CHECK(rootSink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(childSink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(childRequests == 1);
  CHECK(libraryRequests == 3);
  CHECK(ctx.removeListener(listener));
  REQUIRE(ctx.writeField(inlineNode.get(), "load", false) == FieldWriteResult::Ok);
  session->tick(3);
  CHECK(session->fullSnapshot().added.empty());
  CHECK(session->nodeById(identity) == nullptr);

  arrived = false;
  auto removable = x3d::codec::parseDocument(world, x3d::codec::Encoding::XML, base,
                                             loaders.proto, loaders.inlineScene);
  auto cancelled = RuntimeSession::create(std::move(removable), options);
  const auto childToUnload = cancelled->scene().resolve("Child");
  REQUIRE(childToUnload);
  REQUIRE(cancelled->context().writeField(childToUnload.get(), "load", false) == FieldWriteResult::Ok);
  const auto before = libraryRequests;
  cancelled->tick(0);
  CHECK(libraryRequests == before);
  CHECK(cancelled->fullSnapshot().added.empty());
}

TEST_CASE("Session: a pending EXTERNPROTO attaches inside each active PROTO body") {
  const std::string base = "memory://project";
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Outer'><ProtoInterface>
      <field name='status' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <ExternProtoDeclare name='External' url='"library.x3d#Item"'>
        <field name='position' type='SFVec3f' accessType='inputOutput'/>
        <field name='gain' type='SFFloat' accessType='inputOutput'/>
        <field name='reported' type='SFVec3f' accessType='outputOnly'/>
      </ExternProtoDeclare>
      <Group><Transform DEF='Sink'/><ProtoInstance DEF='Waiting' name='External'>
        <fieldValue name='position' value='7 8 9'/>
        <IS><connect nodeField='reported' protoField='status'/></IS>
      </ProtoInstance></Group>
      <ROUTE fromNode='Waiting' fromField='reported' toNode='Sink' toField='set_translation'/>
    </ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='First' name='Outer'/>
    <ProtoInstance DEF='Second' name='Outer'/>
  </Scene></X3D>)";
  const std::string library = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>
      <field name='gain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
    </Transform></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  bool arrived = false;
  AssetResolver asset = [&](const std::string &url, AssetKind kind) {
    CHECK(url == base + "/library.x3d");
    CHECK(kind == AssetKind::ExternProto);
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({library.begin(), library.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(asset);
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == x3d::codec::LoadResult::Status::Pending);
  REQUIRE(loaded.document.scene.canResumeExternProtos());
  SessionOptions options;
  options.assetResolver = asset;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto first = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("First"));
  const auto second = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Second"));
  REQUIRE(first);
  REQUIRE(second);
  REQUIRE(first->getChildren().size() == 2);
  REQUIRE(second->getChildren().size() == 2);
  const auto firstPending = first->getChildren()[1];
  const auto secondPending = second->getChildren()[1];
  const auto firstId = session->idOf(firstPending);
  const auto secondId = session->idOf(secondPending);
  CHECK(firstId != secondId);
  CHECK_FALSE(session->scene().resolve("Waiting"));
  auto &ctx = session->context();
  unsigned events = 0;
  const auto listener = ctx.observe(firstPending.get(), "reported", [&](const auto &) { ++events; });
  unsigned outerEvents = 0;
  const auto outerBefore = ctx.observe(first.get(), "status", [&](const auto &) { ++outerEvents; });
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*firstPending, "reported")) == SFVec3f{});
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*firstPending, "position")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*firstPending, "gain")) == 0);

  arrived = true;
  session->tick(0);
  const auto firstActive = std::dynamic_pointer_cast<x3d::nodes::Transform>(first->getChildren()[1]);
  const auto secondActive = std::dynamic_pointer_cast<x3d::nodes::Transform>(second->getChildren()[1]);
  REQUIRE(firstActive);
  REQUIRE(secondActive);
  CHECK(session->nodeById(firstId) == firstActive.get());
  CHECK(session->nodeById(secondId) == secondActive.get());
  CHECK(firstActive->getScale() == SFVec3f{1, 1, 1});
  CHECK(firstActive->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*firstActive, "gain")) == 2);
  CHECK(events == 0);
  CHECK(outerEvents == 0);
  const auto outerAfter = ctx.observe(first.get(), "status", [&](const auto &) { ++outerEvents; });
  const auto firstSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(first->getChildren()[0]);
  const auto secondSink = std::dynamic_pointer_cast<x3d::nodes::Transform>(second->getChildren()[0]);
  REQUIRE(firstSink);
  REQUIRE(secondSink);
  CHECK(firstSink->getTranslation() == SFVec3f{});
  CHECK(secondSink->getTranslation() == SFVec3f{});
  REQUIRE(ctx.postEvent(firstActive.get(), "scale", SFVec3f{4, 5, 6}) == FieldWriteResult::Ok);
  session->tick(1);
  CHECK(events == 1);
  CHECK(outerEvents == 2);
  CHECK(firstSink->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(secondSink->getTranslation() == SFVec3f{});
  CHECK(ctx.removeListener(listener));
  CHECK(ctx.removeListener(outerBefore));
  CHECK(ctx.removeListener(outerAfter));
}

TEST_CASE("Session: one PROTO input initializes and updates both IS targets") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Pair'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>
    </ProtoInterface><ProtoBody><Group>
      <Transform><IS><connect nodeField='translation' protoField='position'/></IS></Transform>
      <Transform><IS><connect nodeField='translation' protoField='position'/></IS></Transform>
    </Group></ProtoBody></ProtoDeclare>
    <Transform DEF='Driver'/>
    <ProtoInstance name='Pair' DEF='Both'><fieldValue name='position' value='4 5 6'/></ProtoInstance>
    <ROUTE fromNode='Driver' fromField='translation_changed' toNode='Both' toField='set_position'/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc), {});
  const auto pair = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Both"));
  const auto driver = session->scene().resolve("Driver");
  REQUIRE(pair);
  REQUIRE(driver);
  REQUIRE(pair->getChildren().size() == 2);
  const auto first = std::dynamic_pointer_cast<x3d::nodes::Transform>(pair->getChildren()[0]);
  const auto second = std::dynamic_pointer_cast<x3d::nodes::Transform>(pair->getChildren()[1]);
  REQUIRE(first);
  REQUIRE(second);
  CHECK(first->getTranslation() == SFVec3f{4, 5, 6});
  CHECK(second->getTranslation() == SFVec3f{4, 5, 6});
  REQUIRE(session->context().postEvent(driver.get(), "translation", SFVec3f{7, 8, 9}) == FieldWriteResult::Ok);
  session->tick(0);
  CHECK(first->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(second->getTranslation() == SFVec3f{7, 8, 9});
}

TEST_CASE("Session: a pending first body node attaches the enclosing PROTO silently") {
  const std::string base = "memory://project";
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='External' url='"missing.x3d#Item" "library.x3d#Item"'>
      <field name='position' type='SFVec3f' accessType='inputOutput'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ExternProtoDeclare>
    <ProtoDeclare name='Inner'><ProtoInterface>
      <field name='offset' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>
      <field name='status' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <ProtoInstance DEF='Private' name='External'><IS>
        <connect nodeField='position' protoField='offset'/>
        <connect nodeField='reported' protoField='status'/>
      </IS></ProtoInstance>
    </ProtoBody></ProtoDeclare>
    <ProtoDeclare name='Outer'><ProtoInterface>
      <field name='location' type='SFVec3f' accessType='inputOutput' value='4 5 6'/>
      <field name='localGain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='result' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <ProtoInstance name='Inner'><IS>
        <connect nodeField='offset' protoField='location'/>
        <connect nodeField='status' protoField='result'/>
      </IS></ProtoInstance>
      <Shape DEF='Peer'><Box/></Shape>
    </ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='Waiting' name='Outer'><fieldValue name='location' value='7 8 9'/></ProtoInstance>
    <Group DEF='Copies'><ProtoInstance USE='Waiting'/></Group>
    <Transform DEF='Sink'/>
    <ROUTE fromNode='Waiting' fromField='result' toNode='Sink' toField='set_translation'/>
  </Scene></X3D>)";
  const std::string library = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='-1 -2 -3'/>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS>
      <Shape><Sphere/></Shape>
    </Transform></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  unsigned missing = 0;
  unsigned requests = 0;
  bool arrived = false;
  AssetResolver asset = [&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::ExternProto);
    if (url == base + "/missing.x3d") {
      ++missing;
      return AssetResult::makeFailed();
    }
    CHECK(url == base + "/library.x3d");
    ++requests;
    if (!arrived) return AssetResult::makePending();
    return AssetResult::makeReady({library.begin(), library.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(asset);
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == x3d::codec::LoadResult::Status::Pending);
  REQUIRE(loaded.document.scene.canResumeExternProtos());
  REQUIRE(loaded.document.scene.protoPeerPlacements.empty());
  SessionOptions options;
  options.assetResolver = asset;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto placeholder = session->scene().resolve("Waiting");
  const auto copies = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Copies"));
  const auto sink = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Sink"));
  REQUIRE(placeholder);
  REQUIRE(copies);
  REQUIRE(sink);
  const auto id = session->idOf(placeholder);
  REQUIRE(id);
  auto &ctx = session->context();
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*placeholder, "location")) == SFVec3f{7, 8, 9});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*placeholder, "localGain")) == 2);
  CHECK(std::any_cast<SFVec3f>(ctx.authorFields().getValue(*placeholder, "result")) == SFVec3f{});
  unsigned events = 0;
  const auto observer = ctx.observe(placeholder.get(), "result", [&](const auto &) { ++events; });
  session->tick(0);
  CHECK(requests == 2);
  CHECK(missing == 1);
  CHECK(session->fullSnapshot().added.empty());

  arrived = true;
  session->tick(1);
  const auto active = std::dynamic_pointer_cast<x3d::nodes::Transform>(session->scene().resolve("Waiting"));
  REQUIRE(active);
  CHECK(requests == 3);
  CHECK(missing == 1);
  CHECK(session->nodeById(id) == active.get());
  CHECK(copies->getChildren() == MFNode{active});
  CHECK_FALSE(session->scene().resolve("Private"));
  CHECK(active->getTranslation() == SFVec3f{7, 8, 9});
  CHECK(active->getScale() == SFVec3f{1, 1, 1});
  CHECK(std::any_cast<float>(ctx.authorFields().getValue(*active, "localGain")) == 2);
  CHECK(session->scene().protoPeerPlacements.size() == 1);
  CHECK(session->fullSnapshot().added.size() == 2);
  CHECK(events == 0);
  CHECK(sink->getTranslation() == SFVec3f{});
  REQUIRE(ctx.postEvent(active.get(), "scale", SFVec3f{3, 4, 5}) == FieldWriteResult::Ok);
  session->tick(2);
  CHECK(events == 1);
  CHECK(sink->getTranslation() == SFVec3f{3, 4, 5});
  CHECK(ctx.removeListener(observer));
}

TEST_CASE("Session: an EXTERNPROTO rejects an ancestor after eager or deferred resolution") {
  bool defer = false;
  SUBCASE("available during parse") {}
  SUBCASE("available during a tick") { defer = true; }
  const std::string base = "memory://project";
  const auto aUrl = base + "/library/a.x3d";
  const auto bUrl = base + "/library/b.x3d";
  const auto leafUrl = base + "/library/leaf.x3d";
  const std::string a = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='Bridge' url='"b.x3d#Other"'/>
    <ProtoDeclare name='Model'><ProtoBody><Group>
      <Shape><Box/></Shape><ProtoInstance DEF='Private' name='Bridge'/>
    </Group></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  const std::string b = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='Repeated' url='"./a.x3d" "leaf.x3d#Leaf"'/>
    <ProtoDeclare name='Other'><ProtoBody>
      <ProtoInstance name='Repeated'/>
    </ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  const std::string leaf = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Leaf'><ProtoBody><Shape><Sphere/></Shape></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  unsigned aRequests = 0;
  unsigned bRequests = 0;
  unsigned leafRequests = 0;
  bool arrived = !defer;
  const AssetResolver asset = [&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::ExternProto);
    if (url == aUrl) {
      ++aRequests;
      return AssetResult::makeReady({a.begin(), a.end()});
    }
    if (url == bUrl) {
      ++bRequests;
      if (!arrived) return AssetResult::makePending();
      return AssetResult::makeReady({b.begin(), b.end()});
    }
    CHECK(url == leafUrl);
    ++leafRequests;
    return AssetResult::makeReady({leaf.begin(), leaf.end()});
  };
  const auto loaders = x3d::codec::assetResolversFrom(asset);
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='Entry' url='"library/a.x3d#Model"'/>
    <ProtoInstance DEF='Instance' name='Entry'/>
  </Scene></X3D>)";
  auto loaded = x3d::codec::loadDocument(world, x3d::codec::Encoding::XML, base,
                                        loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.status == (defer ? x3d::codec::LoadResult::Status::Pending
                                  : x3d::codec::LoadResult::Status::Ok));
  if (defer) REQUIRE(loaded.document.scene.canResumeExternProtos());
  SessionOptions options;
  options.assetResolver = asset;
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  const auto root = std::dynamic_pointer_cast<x3d::nodes::Group>(session->scene().resolve("Instance"));
  REQUIRE(root);
  REQUIRE(root->getChildren().size() == 2);
  const auto childId = session->idOf(root->getChildren()[1]);
  REQUIRE(childId);
  if (defer) CHECK(session->fullSnapshot().added.size() == 1);
  arrived = true;
  session->tick(0);
  REQUIRE(root->getChildren().size() == 2);
  CHECK(root->getChildren()[1]->nodeTypeName() == "Shape");
  CHECK(session->nodeById(childId) == root->getChildren()[1].get());
  CHECK(session->scene().expandedSources.size() == 2);
  CHECK(session->fullSnapshot().added.size() == 2);
  CHECK(aRequests == (defer ? 2 : 1)); // eager parse reuses bytes for the repeated declaration
  CHECK(bRequests == (defer ? 2 : 1));
  CHECK(leafRequests == 1);
  const auto &warnings = session->document().protoWarnings;
  REQUIRE(warnings.size() == 1);
  CHECK(warnings.front().resource.reason == ResourceDiagnostic::Reason::Cycle);
  CHECK(warnings.front().resource.url == aUrl);
  const auto report = validate(session->document());
  CHECK(std::ranges::any_of(report.diagnostics, [&](const auto &diagnostic) {
    return diagnostic.category == DiagnosticCategory::Proto && diagnostic.severity == DiagnosticSeverity::Error &&
           diagnostic.resource && diagnostic.resource->reason == ResourceDiagnostic::Reason::Cycle &&
           diagnostic.resource->url == aUrl;
  }));
}

TEST_SUITE_END();
