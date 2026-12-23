// SessionOptions::scripts: a session runs its Scripts, those an Inline brings
// in later, and Script urls its asset resolver answers Pending at first.
#include "AssetDocumentResolvers.hpp"
#include "PatientEngine.hpp"
#include "QuickJsBackend.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;

namespace {

std::string scene(const std::string &body) {
  return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

const std::string kMover =
    "<Transform DEF='T'/>"
    "<Script DEF='S' url='\"ecmascript:"
    " function initialize() { out = new SFVec3f(1, 2, 3); }\"'>"
    "<field name='out' type='SFVec3f' accessType='outputOnly'/></Script>"
    "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>";

core::SFVec3f translation(RuntimeSession &session, const std::string &def) {
  auto *t =
      dynamic_cast<nodes::Transform *>(session.scene().resolve(def).get());
  REQUIRE(t);
  return t->getTranslation();
}

ScriptOptions ecmascript() {
  ScriptOptions options;
  options.engines.push_back(x3d::test::makePatientEngine<QuickJsBackend>());
  options.sceneFactory = codec::makeStringSceneFactory();
  return options;
}

// Serves documents and Script sources by URL; absent URLs answer Pending.
struct Host {
  std::map<std::string, std::string> files;
  std::vector<std::pair<std::string, std::string>> scriptAsks; // url, base
  extract::AssetResolverWithBase withBase() {
    return [this](const std::string &url, extract::AssetKind kind,
                  const std::string &base) {
      if (kind == extract::AssetKind::Script)
        scriptAsks.emplace_back(url, base);
      return resolver()(base + "/" + url, kind);
    };
  }
  extract::AssetResolver resolver() {
    return [this](const std::string &url, extract::AssetKind) {
      const auto it = files.find(url);
      if (it == files.end())
        return extract::AssetResult::makePending();
      return extract::AssetResult::makeReady(
          {it->second.begin(), it->second.end()});
    };
  }
};

} // namespace

TEST_CASE("session scripts: a reference read from children controls the same Inline after reload") {
  Host host;
  host.files["memory://world/first.x3d"] = scene("<Shape><Box/></Shape>");
  host.files["memory://world/second.x3d"] = scene("<Shape><Box/></Shape><Shape><Sphere/></Shape>");
  const auto loaders = codec::assetResolversFrom(host.resolver());
  const auto xml = scene(R"(
    <Group DEF="Mount"><Inline DEF="Asset" url='"first.x3d"'/></Group>
    <Transform translation="5 0 0"><Inline USE="Asset"/></Transform>
    <Script DEF="Controller" directOutput="true">
      <field name="step" type="SFInt32" accessType="inputOnly"/>
      <![CDATA[ecmascript:
        var placed;
        function initialize() { placed = Browser.currentScene.getNamedNode('Mount').children[0]; }
        function step(n) {
          if (n == 1) placed.url = new MFString('second.x3d');
          if (n == 2) Browser.currentScene.getNamedNode('Asset').load = false;
          if (n == 3) placed.load = true;
        }
      ]]>
    </Script>)");
  SessionOptions options;
  options.scripts = ecmascript();
  options.inlineResolver = loaders.inlineScene;
  auto session = RuntimeSession::create(codec::parseDocument(xml, codec::Encoding::XML,
      "memory://world", loaders.proto, loaders.inlineScene), options);
  const auto asset = session->scene().resolve("Asset");
  const auto controller = session->scene().resolve("Controller");
  session->tick(0);
  REQUIRE(session->fullSnapshot().added.size() == 2);
  int step = 0;
  for (unsigned items : {4u, 0u, 4u}) {
    session->context().postEvent(controller.get(), "step", ++step);
    session->tick(step);
    // The Script writes during the cascade. The Inline system handles the
    // resulting fields on its next update.
    session->tick(step + 0.1);
    CHECK(session->fullSnapshot().added.size() == items);
    CHECK(session->scene().resolve("Asset") == asset);
  }
}

TEST_CASE("session scripts: no engine leaves Scripts inert") {
  auto session = RuntimeSession::create(codec::parseDocument(scene(kMover)));
  CHECK(session->scripts() == nullptr);
  session->tick(0);
  CHECK(translation(*session, "T").x == 0);
}

TEST_CASE(
    "session scripts: an engine runs the scene's Scripts and their ROUTEs") {
  SessionOptions options;
  options.scripts = ecmascript();
  auto session =
      RuntimeSession::create(codec::parseDocument(scene(kMover)), options);
  REQUIRE(session->scripts() != nullptr);
  session->tick(0);
  const auto t = translation(*session, "T");
  CHECK(t.x == 1);
  CHECK(t.y == 2);
  CHECK(t.z == 3);
}

TEST_CASE(
    "session scripts: createX3DFromString uses the supplied scene factory") {
  const std::string body =
      "<Transform DEF='T'/>"
      "<Script DEF='S'>"
      "<field name='out' type='SFVec3f' "
      "accessType='outputOnly'/><![CDATA[ecmascript:"
      " function initialize() { var n = "
      "Browser.createX3DFromString('<Shape/><Group/>');"
      " out = new SFVec3f(n.length, 0, 0); }]]></Script>"
      "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>";
  SessionOptions options;
  options.scripts = ecmascript();
  auto session =
      RuntimeSession::create(codec::parseDocument(scene(body)), options);
  session->tick(0);
  CHECK(translation(*session, "T").x == 2);
}

TEST_CASE("session scripts: omitted time and homogeneous vectors use X3D defaults") {
  const std::string body = R"(
    <Transform DEF='T'/>
    <Script DEF='S'>
      <field name='start' type='SFTime' accessType='initializeOnly'/>
      <field name='pointFloat' type='SFVec4f' accessType='initializeOnly'/>
      <field name='pointDouble' type='SFVec4d' accessType='initializeOnly'/>
      <field name='out' type='SFVec3f' accessType='outputOnly'/>
      <![CDATA[ecmascript:
        function initialize() {
          out = new SFVec3f(start, pointFloat.w, pointDouble.w);
        }
      ]]>
    </Script>
    <ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>
  )";
  SessionOptions options;
  options.scripts = ecmascript();
  auto session = RuntimeSession::create(codec::parseDocument(scene(body)), options);
  session->tick(0);
  CHECK(translation(*session, "T") == core::SFVec3f{-1, 1, 1});
}

TEST_CASE("session scripts: a Script url fetched Pending runs once its bytes "
          "arrive") {
  Host host;
  const std::string body =
      "<Transform DEF='T'/>"
      "<Script DEF='S' url='\"mover.js\"'>"
      "<field name='out' type='SFVec3f' accessType='outputOnly'/></Script>"
      "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>";
  SessionOptions options;
  options.scripts = ecmascript();
  options.assetResolverWithBase = host.withBase();
  options.baseUrl = "https://example.test";
  auto session =
      RuntimeSession::create(codec::parseDocument(scene(body)), options);
  session->tick(0);
  CHECK(translation(*session, "T").x == 0);
  REQUIRE(!host.scriptAsks.empty());
  CHECK(host.scriptAsks.front() == std::pair<std::string, std::string>{
                                       "mover.js", "https://example.test"});
  host.files["https://example.test/mover.js"] =
      "function initialize() { out = new SFVec3f(4, 5, 6); }";
  session->tick(0.1);
  CHECK(translation(*session, "T").x == 4);
}

TEST_CASE("session scripts: a Script inside a late Inline runs and fetches "
          "from its own directory") {
  Host host;
  const auto loaders = codec::assetResolversFrom(host.resolver());
  auto loaded = codec::loadDocument(
      scene("<Inline DEF='I' url='\"sub/child.x3d\"'/>"), codec::Encoding::XML,
      "https://example.test", loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.ok());
  SessionOptions options;
  options.scripts = ecmascript();
  options.assetResolverWithBase = host.withBase();
  options.inlineResolver = loaders.inlineScene;
  options.baseUrl = "https://example.test";
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  session->tick(0);
  host.files["https://example.test/sub/child.x3d"] = scene(
      "<Transform DEF='T'/><Script DEF='S' url='\"mover.js\"'>"
      "<field name='out' type='SFVec3f' accessType='outputOnly'/></Script>"
      "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>");
  host.files["https://example.test/sub/mover.js"] =
      "function initialize() { out = new SFVec3f(1, 2, 3); }";
  session->tick(0.1);
  session->tick(0.2);
  bool moved = false;
  detail::forEachNode(session->scene(), [&](nodes::X3DNode *n) {
    if (auto *t = dynamic_cast<nodes::Transform *>(n))
      moved |= t->getTranslation().x == 1 && t->getTranslation().y == 2;
  });
  CHECK(moved);
  CHECK(std::find(host.scriptAsks.begin(), host.scriptAsks.end(),
                  std::pair<std::string, std::string>{
                      "mover.js", "https://example.test/sub"}) !=
        host.scriptAsks.end());
}

TEST_CASE("session scripts: a directOutput write is an input event to the "
          "target (§29.2.6)") {
  const std::string body =
      "<Transform DEF='T'/><Transform DEF='Copy'/><Transform DEF='Echo'/>"
      "<Transform DEF='Moved'/><Transform DEF='Relayed'/>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 10 0 0'/>"
      "<Script DEF='B'>"
      "<field name='set_v' type='SFVec3f' accessType='inputOnly'/>"
      "<field name='out' type='SFVec3f' accessType='outputOnly'/>"
      "<![CDATA[ecmascript: function set_v(v) { out = v; }]]></Script>"
      "<Script DEF='A' directOutput='true'>"
      "<field name='t' type='SFNode' accessType='initializeOnly'>"
      "<Transform USE='T'/></field>"
      "<field name='p' type='SFNode' accessType='initializeOnly'>"
      "<PositionInterpolator USE='P'/></field>"
      "<field name='b' type='SFNode' accessType='initializeOnly'>"
      "<Script USE='B'/></field>"
      "<field name='echo' type='SFVec3f' accessType='outputOnly'/>"
      "<![CDATA[ecmascript: function initialize() {"
      " t.translation = new SFVec3f(1, 2, 3); echo = t.translation;"
      " p.set_fraction = 0.5; b.set_v = new SFVec3f(7, 8, 9); }]]></Script>"
      "<ROUTE fromNode='T' fromField='translation_changed' toNode='Copy' "
      "toField='set_translation'/>"
      "<ROUTE fromNode='A' fromField='echo' toNode='Echo' "
      "toField='translation'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Moved' "
      "toField='translation'/>"
      "<ROUTE fromNode='B' fromField='out' toNode='Relayed' "
      "toField='translation'/>";
  SessionOptions options;
  options.scripts = ecmascript();
  auto session =
      RuntimeSession::create(codec::parseDocument(scene(body)), options);
  session->tick(0);
  const auto is = [&](const std::string &def, float x, float y, float z) {
    const auto v = translation(*session, def);
    CHECK_MESSAGE((v.x == x && v.y == y && v.z == z), def);
  };
  is("T", 1, 2, 3);
  // The event is sent when initialize() completes, so the script read the
  // previous value (ISO/IEC 19777-1 §4.3.5.2.2).
  is("Echo", 0, 0, 0);
  // ROUTEs from the written field fan out in the same cascade.
  is("Copy", 1, 2, 3);
  // The interpolator handles set_fraction and its output routes on.
  is("Moved", 5, 0, 0);
  // Another Script's input handler runs.
  is("Relayed", 7, 8, 9);
}

TEST_CASE("session scripts: an SFNode USE reference can bind a viewpoint") {
  SessionOptions options;
  options.scripts = ecmascript();
  auto session = RuntimeSession::create(codec::parseDocument(scene(R"(
    <Viewpoint DEF='First'/><Viewpoint DEF='Target' position='1 2 3'/>
    <BooleanFilter DEF='Observer'/>
    <Script DEF='S' directOutput='true'>
      <field name='target' type='SFNode' accessType='initializeOnly'><Viewpoint USE='Target'/></field>
      <field name='bindTarget' type='SFBool' accessType='inputOnly'/>
      <![CDATA[ecmascript: function bindTarget(value) { target.set_bind = value; }]]>
    </Script>
    <ROUTE fromNode='Target' fromField='isBound' toNode='Observer' toField='set_boolean'/>
  )")), options);
  auto &ctx = session->context();
  const auto script = session->scene().resolve("S");
  const auto first = session->scene().resolve("First");
  const auto target = session->scene().resolve("Target");
  const auto observer = session->scene().resolve("Observer");
  std::vector<bool> routed;
  ctx.addDeliveryTap([&](const auto &addr, const std::any &value, bool) {
    if (addr.node == observer.get() && addr.field == "set_boolean")
      routed.push_back(std::any_cast<core::SFBool>(value));
  });
  session->tick(0);
  REQUIRE(ctx.boundViewpoint() == first.get());
  ctx.postEvent(script.get(), "bindTarget", core::SFBool{true});
  session->tick(1);
  CHECK(ctx.boundViewpoint() == target.get());
  ctx.postEvent(script.get(), "bindTarget", core::SFBool{false});
  session->tick(2);
  CHECK(ctx.boundViewpoint() == first.get());
  CHECK(routed == std::vector<bool>{true, false});
}

namespace {

SessionOptions scripted() {
  SessionOptions options;
  options.scripts = ecmascript();
  return options;
}

// A root Script "S" running `program`, which can name itself `self`, beside a Group "G".
std::string selfScript(const std::string &program) {
  return scene("<Group DEF='G'/><Script DEF='S' directOutput='true' url='\"ecmascript:" + program +
               "\" \"later.js\"'><field name='self' type='SFNode' accessType='initializeOnly'>"
               "<Script USE='S'/></field></Script>");
}

} // namespace

TEST_CASE("session scripts: a shutdown() write to a node only the Script holds outlives the Script") {
  auto session = RuntimeSession::create(codec::parseDocument(scene(R"(
    <Script DEF='S' directOutput='true'><![CDATA[ecmascript:
      var made = Browser.currentScene.createNode('Transform');
      function shutdown() { made.translation = new SFVec3f(1, 2, 3); }
    ]]></Script>)")), scripted());
  std::vector<core::SFVec3f> delivered;
  session->context().addDeliveryTap([&](const auto &addr, const std::any &value, bool) {
    if (addr.field == "translation") delivered.push_back(std::any_cast<core::SFVec3f>(value));
  });
  session->tick(0);
  SUBCASE("world unloaded") { session.reset(); }
  SUBCASE("Script removed between ticks") {
    session->removeNode(nullptr, "", 0);
    session->tick(1);
  }
  CHECK(delivered == std::vector<core::SFVec3f>{{1, 2, 3}});
}

TEST_CASE("session scripts: top-level code that fails after it replaced its url or removed its Script") {
  const std::string me = "var me = Browser.currentScene.getNamedNode(&apos;S&apos;);";
  SUBCASE("replaced url") {
    // removeRootNode delivers the queued url while the program still loads.
    auto session = RuntimeSession::create(codec::parseDocument(selfScript(
        me + "me.url = new MFString(&apos;ecmascript:function initialize() { Browser.print(2); }&apos;);"
             "Browser.currentScene.removeRootNode(Browser.currentScene.getNamedNode(&apos;G&apos;)); throw 1;")),
        scripted());
    session->tick(0);
    std::string log;
    session->scripts()->forEachScript([&](const auto &, const SaiContext &sai) { log += sai.log(); });
    INFO(log);
    CHECK(log.find("2") != std::string::npos);
    CHECK(log.find("no entry could be loaded") == std::string::npos);
  }
  SUBCASE("removed Script") {
    auto options = scripted();
    options.scripts.engines.push_back(x3d::test::makePatientEngine<QuickJsBackend>());
    auto session = RuntimeSession::create(codec::parseDocument(selfScript(
        me + "Browser.currentScene.removeRootNode(me); throw 1;")), std::move(options));
    session->tick(0);
    CHECK(session->scene().rootNodes.size() == 1);
  }
}

TEST_CASE("session scripts: a program whose shutdown() removes its Script can be replaced") {
  auto session = RuntimeSession::create(codec::parseDocument(selfScript(
      "function shutdown() { Browser.currentScene.removeRootNode(self); }")), scripted());
  session->tick(0);
  const auto script = session->scene().resolve("S");
  REQUIRE(session->context().writeField(script.get(), "url", std::any(core::MFString{"ecmascript:Browser.print(1);"})) ==
          FieldWriteResult::Ok);
  session->tick(1);
  CHECK(session->scene().rootNodes.size() == 1);
  CHECK_FALSE(session->scripts()->saiFor(dynamic_cast<nodes::Script *>(script.get())));
}

TEST_CASE("session scripts: an engine that throws from shutdown() does not stop the world unloading") {
  struct Throwing : QuickJsBackend {
    int calls = 0;
    void shutdown(ScriptHandle handle) override {
      QuickJsBackend::shutdown(handle);
      ++calls;
      throw std::runtime_error("shutdown");
    }
  };
  auto engine = std::make_shared<Throwing>();
  auto options = scripted();
  options.scripts.engines = {engine};
  auto session = RuntimeSession::create(
      codec::parseDocument(scene("<Script url='\"ecmascript:var a;\"'/><Script url='\"ecmascript:var b;\"'/>")),
      std::move(options));
  session.reset();
  CHECK(engine->calls == 2);
}
