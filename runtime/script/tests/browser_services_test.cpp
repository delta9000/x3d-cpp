// Script Browser services (ISO/IEC 19777-1 clause 6) under every linked
// engine: the name/version/currentSpeed properties, currentScene,
// createX3DFromURL, and loadURL/replaceWorld handed to the host.
#include "AssetDocumentResolvers.hpp"
#include "FieldValueIO.hpp"
#include "JsonWriter.hpp"
#include "NodeTypes.hpp"
#include "ProtoNameMaps.hpp"
#include "RuntimeSession.hpp"
#include "VrmlWriter.hpp"
#include "X3DParse.hpp"
#include "PatientEngine.hpp"
#include "QuickJsBackend.hpp"
#include "doctest/doctest.h"
#ifdef X3D_TEST_HAVE_DUKTAPE
#include "EcmaScriptBackend.hpp"
#endif

#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/IntegerTrigger.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/WorldInfo.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;

namespace {

struct Engine {
  const char *name;
  std::function<std::shared_ptr<ScriptEngine>()> make;
};

const std::vector<Engine> &engines() {
  static const std::vector<Engine> list = {
      {"quickjs", [] { return x3d::test::makePatientEngine<QuickJsBackend>(); }},
#ifdef X3D_TEST_HAVE_DUKTAPE
      {"duktape", [] { return x3d::test::makePatientEngine<EcmaScriptBackend>(); }},
#endif
  };
  return list;
}

std::string scene(const std::string &body) {
  return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

// A Script whose initialize() runs `code`, with an SFString output `out`
// routed to WorldInfo W's title and an SFVec3f output `v` routed to T.
std::string probe(const std::string &code, const std::string &extra = "",
                  bool directOutput = true) {
  return "<WorldInfo DEF='W'/><Transform DEF='T'/>" + extra +
         "<Script DEF='S' directOutput='" + (directOutput ? "true" : "false") +
         "'><field name='out' type='SFString' accessType='outputOnly'/>"
         "<field name='v' type='SFVec3f' accessType='outputOnly'/>"
         "<field name='ticks' type='SFInt32' accessType='initializeOnly' value='0'/>"
         "<![CDATA[ecmascript:" +
         code +
         "]]></Script>"
         "<ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>"
         "<ROUTE fromNode='S' fromField='v' toNode='T' toField='translation'/>";
}

struct Host {
  std::map<std::string, std::string> files;
  std::vector<BrowserRequest> requests;
  extract::AssetResolverWithBase resolver;
  extract::AssetResolverWithBase withBase() {
    if (resolver) return resolver;
    return [this](const std::string &url, extract::AssetKind, const std::string &base) {
      const auto it = files.find(base.empty() ? url : base + "/" + url);
      if (it == files.end()) return extract::AssetResult::makePending();
      return extract::AssetResult::makeReady({it->second.begin(), it->second.end()});
    };
  }
};

std::unique_ptr<RuntimeSession> start(const Engine &engine, const std::string &body,
                                      Host *host = nullptr) {
  SessionOptions options;
  options.scripts.engines.push_back(engine.make());
  options.scripts.sceneFactory = codec::makeStringSceneFactory();
  options.scripts.browserName = "TestBrowser";
  options.scripts.browserVersion = "9.1";
  options.scripts.worldUrl = "http://example.test/world.x3d";
  options.baseUrl = "http://example.test";
  if (host) {
    options.assetResolverWithBase = host->withBase();
    options.inlineResolver = codec::assetResolversFrom([fetch = host->withBase()](const std::string &url, extract::AssetKind kind) {
                               return fetch(url, kind, "");
                             }).inlineScene;
    options.scripts.browserHandler = [host](BrowserRequest r) {
      host->requests.push_back(std::move(r));
    };
  }
  return RuntimeSession::create(codec::parseDocument(scene(body)), options);
}

std::string title(RuntimeSession &session) {
  auto *w = dynamic_cast<nodes::WorldInfo *>(session.scene().resolve("W").get());
  REQUIRE(w);
  return w->getTitle();
}

core::SFVec3f translation(RuntimeSession &session, const std::string &def = "T") {
  auto *t = dynamic_cast<nodes::Transform *>(session.scene().resolve(def).get());
  REQUIRE(t);
  return t->getTranslation();
}

} // namespace

TEST_CASE("Full profile: ECMAScript routes 30000-octet SFString and MFString values") {
  std::string text;
  text.reserve(30000);
  for (int i = 0; i < 15000; ++i) text += "\xc3\xa9";
  core::MFString input(10, text);
  input.back().replace(0, 2, "ab");

  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, R"(<WorldInfo DEF='Sink'/>
      <Script DEF='Echo'>
        <field name='send' type='MFString' accessType='inputOnly'/>
        <field name='out' type='MFString' accessType='outputOnly'/>
        <field name='sendTitle' type='SFString' accessType='inputOnly'/>
        <field name='outTitle' type='SFString' accessType='outputOnly'/>
        <![CDATA[ecmascript:
          function send(values) { out = values; }
          function sendTitle(value) { outTitle = value; }
        ]]>
      </Script>
      <ROUTE fromNode='Echo' fromField='out' toNode='Sink' toField='set_info'/>
      <ROUTE fromNode='Echo' fromField='outTitle' toNode='Sink' toField='set_title'/>)");
    const auto echo = session->scene().resolve("Echo");
    const auto sink = std::dynamic_pointer_cast<nodes::WorldInfo>(session->scene().resolve("Sink"));
    REQUIRE(echo);
    REQUIRE(sink);
    session->tick(0);
    CHECK(sink->getInfo().empty());
    CHECK(sink->getTitle().empty());
    REQUIRE(session->context().postEvent(echo.get(), "send", input) == FieldWriteResult::Ok);
    REQUIRE(session->context().postEvent(echo.get(), "sendTitle", text) == FieldWriteResult::Ok);
    session->tick(1);
    const auto result = sink->getInfo();
    REQUIRE(result.size() == input.size());
    CHECK(std::equal(result.begin(), result.end(), input.begin()));
    CHECK(sink->getTitle() == text);
  }
}

TEST_CASE("Full profile: scalar and image fields survive codecs and ECMAScript ROUTEs") {
  using enum core::X3DFieldType;
  const struct {
    core::X3DFieldType type;
    const char *value;
  } cases[] = {
      {SFBool, "true"},
      {SFBool, "false"},
      {SFColor, "0.125 1 0"},
      {SFColorRGBA, "1 0 0.125 0.5"},
      {SFDouble, "1000000000000"},
      {SFDouble, "-1000000000000"},
      {SFDouble, "1e-12"},
      {SFDouble, "-1e-12"},
      {SFDouble, "1.0000001"},
      {SFFloat, "-3.4028235e38"},
      {SFFloat, "1.17549435e-38"},
      {SFInt32, "2147483647"},
      {SFInt32, "-2147483648"},
      {SFMatrix3d, "1e-12 2 -3 4 5 6 7 8 9"},
      {SFMatrix3f, "1.25 2 -3 4 5 6 7 8 9"},
      {SFMatrix4d, "1e-12 2 -3 4 5 6 7 8 9 10 11 12 13 14 15 16"},
      {SFMatrix4f, "1.25 2 -3 4 5 6 7 8 9 10 11 12 13 14 15 16"},
      {SFRotation, "0 1 0 1.25"},
      {SFTime, "-0.125"},
      {SFTime, "1700000000.125"},
      {SFVec2d, "1e-12 -2"},
      {SFVec2f, "1.25 -2"},
      {SFVec3d, "1e-12 -2 3"},
      {SFVec3f, "1.25 -2 3"},
      {SFVec4d, "1e-12 -2 3 4"},
      {SFVec4f, "1.25 -2 3 4"},
      {MFImage, "1 1 3 16711680 2 1 4 4278255360 255"},
  };
  for (const auto &example : cases) {
    const auto type = example.type;
    const std::string name = codec::fieldTypeName(type);
    CAPTURE(name);
    CAPTURE(example.value);
    const auto source = scene(
        "<ProtoDeclare name='Receiver'><ProtoInterface>"
        "<field name='sample' accessType='inputOutput' type='" + name +
        "'/></ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
        "<ProtoInstance DEF='Sink' name='Receiver'/>"
        "<Script DEF='Echo'>"
        "<field name='authored' accessType='initializeOnly' type='" + name +
        "' value='" + example.value + "'/>"
        "<field name='send' accessType='inputOnly' type='" + name + "'/>"
        "<field name='out' accessType='outputOnly' type='" + name + "'/>"
        "<![CDATA[ecmascript: function send(value) { out = value; }]]>"
        "</Script><ROUTE fromNode='Echo' fromField='out' toNode='Sink' toField='set_sample'/>");
    const auto authoredDoc = codec::parseDocument(source, codec::Encoding::XML);
    const std::pair<codec::Encoding, std::string> documents[] = {
        {codec::Encoding::XML, source},
        {codec::Encoding::ClassicVRML, codec::VrmlWriter().writeDocument(authoredDoc)},
        {codec::Encoding::JSON, codec::JsonWriter().writeDocument(authoredDoc)},
    };
    const auto expected = codec::formatValue(type, codec::parseValue(type, example.value));
    REQUIRE_FALSE(expected.empty());

    for (const auto &encoded : documents) {
      CAPTURE(static_cast<int>(encoded.first));
      for (const auto &engine : engines()) {
        CAPTURE(engine.name);
        SessionOptions options;
        options.scripts.engines.push_back(engine.make());
        auto session = RuntimeSession::create(codec::parseDocument(encoded.second, encoded.first), options);
        const auto script = session->scene().resolve("Echo");
        const auto sink = session->scene().resolve("Sink");
        REQUIRE(script);
        REQUIRE(sink);
        auto &ctx = session->context();
        const auto input = ctx.authorFields().getValue(*script, "authored");
        REQUIRE(input.has_value());
        CHECK(codec::formatValue(type, input) == expected);
        if (type == SFDouble)
          CHECK(std::any_cast<double>(input) == std::stod(example.value));
        session->tick(0);
        int deliveries = 0;
        ctx.observe(sink.get(), "sample", [&](const auto &event) {
          ++deliveries;
          CHECK(event.time == 1);
          CHECK(event.type() == type);
          CHECK(codec::formatValue(type, event.value) == expected);
        });
        REQUIRE(ctx.postEvent(script.get(), "send", input) == FieldWriteResult::Ok);
        session->tick(1);
        CHECK(deliveries == 1);
        const auto sampled = ctx.authorFields().getValue(*sink, "sample");
        REQUIRE(sampled.has_value());
        CHECK(codec::formatValue(type, sampled) == expected);
      }
    }
  }
}

TEST_CASE("Full profile: ECMAScript routes SFNode references and NULL") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, R"(<Script DEF='Echo'>
      <field name='target' type='SFNode' accessType='initializeOnly'>
        <MetadataString DEF='Value' name='sample'/>
      </field>
      <field name='send' type='SFNode' accessType='inputOnly'/>
      <field name='out' type='SFNode' accessType='outputOnly'/>
      <![CDATA[ecmascript: function send(value) { out = value; }]]>
    </Script>
    <Group DEF='Sink'/>
    <ROUTE fromNode='Echo' fromField='out' toNode='Sink' toField='set_metadata'/>)");
    const auto script = session->scene().resolve("Echo");
    const auto sink = std::dynamic_pointer_cast<nodes::Group>(session->scene().resolve("Sink"));
    REQUIRE(script);
    REQUIRE(sink);
    auto &ctx = session->context();
    const auto target = std::any_cast<core::SFNode>(ctx.authorFields().getValue(*script, "target"));
    REQUIRE(target);
    CHECK(target == session->scene().resolve("Value"));
    session->tick(0);
    CHECK_FALSE(sink->getMetadata());

    std::vector<core::SFNode> delivered;
    ctx.observe(sink.get(), "metadata", [&](const auto &event) {
      CHECK(event.type() == core::X3DFieldType::SFNode);
      delivered.push_back(std::any_cast<core::SFNode>(event.value));
    });
    REQUIRE(ctx.postEvent(script.get(), "send", target) == FieldWriteResult::Ok);
    session->tick(1);
    CHECK(sink->getMetadata() == target);
    REQUIRE(ctx.postEvent(script.get(), "send", core::SFNode{}) == FieldWriteResult::Ok);
    session->tick(2);
    CHECK_FALSE(sink->getMetadata());
    CHECK(delivered == std::vector<core::SFNode>{target, nullptr});
  }
}

TEST_CASE("script output readback matches its single delivered value in a timestamp") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<Script DEF='S'>"
        "<field name='send' type='SFInt32' accessType='inputOnly'/>"
        "<field name='out' type='SFInt32' accessType='outputOnly'/>"
        "<![CDATA[ecmascript: function send(value) { out = value; }"
        " function eventsProcessed() { out += 1; }]]></Script>"
        "<IntegerTrigger DEF='T'/>"
        "<ROUTE fromNode='S' fromField='out' toNode='T' toField='integerKey'/>");
    const auto script = session->scene().resolve("S");
    const auto sink = std::dynamic_pointer_cast<nodes::IntegerTrigger>(session->scene().resolve("T"));
    REQUIRE(script);
    REQUIRE(sink);
    std::size_t outputs = 0;
    auto &ctx = session->context();
    ctx.addFieldWriteListener([&](const FieldAddress &addr) {
      if (addr.node == script.get() && addr.field == "out") ++outputs;
    });
    ctx.postEvent(script.get(), "send", core::SFInt32{17});
    session->tick(0.2);
    CHECK(outputs == 1);
    CHECK(sink->getIntegerKey() == 17);
    CHECK(std::any_cast<core::SFInt32>(ctx.authorFields().getValue(*script, "out")) == 17);
  }
}

TEST_CASE("HAnimMotion delivers frame and timing outputs to ECMAScript SAI") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, R"(
      <HAnimHumanoid name="human">
        <HAnimJoint containerField="skeleton" name="humanoid_root"/>
        <HAnimMotion DEF="Motion" name="walk" joints="humanoid_root"
                     channels="1 Xposition" values="1 2 3" frameDuration="0.25" loop="true"/>
      </HAnimHumanoid>
      <WorldInfo DEF="Count"/><WorldInfo DEF="Cycle"/><WorldInfo DEF="Elapsed"/>
      <Script DEF="S" directOutput="true">
        <field name="count" type="SFInt32" accessType="inputOnly"/>
        <field name="cycle" type="SFTime" accessType="inputOnly"/>
        <field name="elapsed" type="SFTime" accessType="inputOnly"/>
        <![CDATA[ecmascript:
          function record(name, value, time) {
            Browser.currentScene.getNamedNode(name).title = value + "@" + time;
          }
          function count(value, time) { record("Count", value, time); }
          function cycle(value, time) { record("Cycle", value, time); }
          function elapsed(value, time) { record("Elapsed", value, time); }
        ]]>
      </Script>
      <ROUTE fromNode="Motion" fromField="frameCount" toNode="S" toField="count"/>
      <ROUTE fromNode="Motion" fromField="cycleTime" toNode="S" toField="cycle"/>
      <ROUTE fromNode="Motion" fromField="elapsedTime" toNode="S" toField="elapsed"/>
    )");
    REQUIRE(session);
    const auto count = std::dynamic_pointer_cast<nodes::WorldInfo>(session->scene().resolve("Count"));
    const auto cycle = std::dynamic_pointer_cast<nodes::WorldInfo>(session->scene().resolve("Cycle"));
    const auto elapsed = std::dynamic_pointer_cast<nodes::WorldInfo>(session->scene().resolve("Elapsed"));
    const auto motion = session->scene().resolve("Motion");
    REQUIRE(count);
    REQUIRE(cycle);
    REQUIRE(elapsed);
    REQUIRE(motion);

    auto &ctx = session->context();
    session->tick(1);
    CHECK(count->getTitle() == "3@1");
    CHECK(cycle->getTitle() == "1@1");
    CHECK(elapsed->getTitle() == "0@1");

    session->tick(2.125);
    CHECK(count->getTitle() == "3@1");
    CHECK(cycle->getTitle() == "1.75@2.125");
    CHECK(elapsed->getTitle() == "1@2.125");

    REQUIRE(ctx.postEvent(motion.get(), "frameIncrement", core::SFInt32{0}) == FieldWriteResult::Ok);
    session->tick(2.25);
    CHECK(elapsed->getTitle() == "1@2.125");
    REQUIRE(ctx.postEvent(motion.get(), "frameIncrement", core::SFInt32{-1}) == FieldWriteResult::Ok);
    session->tick(2.375);
    CHECK(elapsed->getTitle() == "1.25@2.375");
    CHECK(cycle->getTitle() == "1.75@2.125");

    REQUIRE(ctx.postEvent(motion.get(), "enabled", core::SFBool{false}) == FieldWriteResult::Ok);
    session->tick(2.5);
    CHECK(elapsed->getTitle() == "1.25@2.375");
    REQUIRE(ctx.postEvent(motion.get(), "enabled", core::SFBool{true}) == FieldWriteResult::Ok);
    session->tick(2.75);
    CHECK(cycle->getTitle() == "2.75@2.75");
    CHECK(elapsed->getTitle() == "0@2.75");

    REQUIRE(ctx.postEvent(motion.get(), "values", core::MFFloat{9}) == FieldWriteResult::Ok);
    REQUIRE(ctx.postEvent(motion.get(), "loop", core::SFBool{false}) == FieldWriteResult::Ok);
    REQUIRE(ctx.postEvent(motion.get(), "frameIncrement", core::SFInt32{1}) == FieldWriteResult::Ok);
    session->tick(3);
    CHECK(count->getTitle() == "1@3");
    CHECK(elapsed->getTitle() == "0.25@3");
    session->tick(3.25);
    CHECK(elapsed->getTitle() == "0.25@3");
    CHECK(cycle->getTitle() == "2.75@2.75");
  }
}

TEST_CASE("browser services: loadURL binds a local Viewpoint without a host request") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto s = start(engine, probe(
        "function initialize() { Browser.loadURL(['#Missing', '#Target']); }",
        "<NavigationInfo type='\"NONE\"'/><Viewpoint position='0 0 10'/>"
        "<Viewpoint DEF='Target' position='0 0 40' jump='false'/>", false));
    s->tick(0.5);
    const auto target = s->scene().resolve("Target");
    REQUIRE(target);
    CHECK(s->context().boundViewpoint() == target.get());
    CHECK(s->context().cameraWorldPosition().z == doctest::Approx(40));
    CHECK_FALSE(geombounds::getField<bool>(*target, "jump", true));
  }
}

TEST_CASE("browser services: inserted bindables do not become startup defaults") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    host.files["http://example.test/views.x3d"] = scene("<Viewpoint position='0 0 30'/>");
    auto s = start(engine, probe(
        "function initialize() {"
        R"( var made = Browser.createX3DFromString('<Viewpoint position="0 0 20"/>');)"
        " Browser.currentScene.addRootNode(made.rootNodes[0]);"
        " Browser.createX3DFromURL('views.x3d', Browser.currentScene.getNamedNode('G'), 'children');"
        "}", "<Group DEF='G'/>"), &host);
    s->tick(0);
    s->tick(1);
    const auto group = s->scene().resolve("G");
    REQUIRE(group);
    auto inserted = geombounds::getField<MFNode>(*group, "children", {});
    REQUIRE(inserted.size() == 1);
    CHECK(inserted.front()->nodeTypeName() == "Viewpoint");
    CHECK(std::count_if(s->scene().rootNodes.begin(), s->scene().rootNodes.end(),
                       [](const auto &node) { return node->nodeTypeName() == "Viewpoint"; }) == 1);
    CHECK(s->context().boundViewpoint() == nullptr);
    s->context().postEvent(inserted.front().get(), "set_bind", SFBool{true});
    s->tick(2);
    CHECK(s->context().boundViewpoint() == inserted.front().get());
  }
}

TEST_CASE("browser services: name, version, worldURL and currentSpeed") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "function initialize() {"
        " out = Browser.name + '|' + Browser.version + '|' + Browser.getWorldURL() + '|' +"
        "  Browser.currentScene.worldURL;"
        " v = new SFVec3f(Browser.currentSpeed, Browser.getCurrentSpeed(),"
        "  typeof Browser.getCurrentFrameRate()); }"));
    session->tick(0);
    CHECK(title(*session) ==
          "TestBrowser|9.1|http://example.test/world.x3d|http://example.test/world.x3d");
    CHECK(translation(*session).x == 0);
    CHECK(translation(*session).y == 0);
  }
}

TEST_CASE("browser services: currentSpeed follows the viewer between ticks") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<Viewpoint DEF='VP' position='0 0 0'/>" +
        probe("function prepareEvents() { v = new SFVec3f(Browser.currentSpeed,"
              " Browser.currentFrameRate, 0); }"));
    session->tick(0);
    session->tick(0.5);
    CHECK(translation(*session).x == 0);
    CHECK(translation(*session).y == doctest::Approx(2.0));
    auto *vp = dynamic_cast<nodes::Viewpoint *>(session->scene().resolve("VP").get());
    REQUIRE(vp);
    vp->setPosition({3, 4, 0});
    session->tick(1.0);
    CHECK(translation(*session).x == doctest::Approx(10.0));
  }
}

TEST_CASE("browser services: currentScene names, reads and writes nodes") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "function initialize() {"
        " var s = Browser.currentScene;"
        " s.getNamedNode('T').translation = new SFVec3f(s.rootNodes.length, 7, 0);"
        " try { s.getNamedNode('Missing'); out = 'found'; }"
        " catch (e) { out = 'missing'; } }"));
    session->tick(0);
    CHECK(title(*session) == "missing");
    // WorldInfo, Transform and the Script itself.
    CHECK(translation(*session).x == 3);
    CHECK(translation(*session).y == 7);
  }
}

TEST_CASE("browser services: StaticGroup descendants are hidden from SAI names and fields") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    options.inlineResolver = [](const std::vector<std::string> &,
                                const std::string &) -> std::shared_ptr<Scene> {
      auto child = codec::parseDocument(scene(
          "<StaticGroup><Transform DEF='Private'/></StaticGroup><Group DEF='Public'/>"
          "<EXPORT localDEF='Private' AS='HiddenOut'/><EXPORT localDEF='Public' AS='VisibleOut'/>"));
      return std::make_shared<Scene>(std::move(child.scene));
    };
    const auto body = probe(
        "var n = 0;"
        "function hidden(f) { try { f(); return 'exposed'; } catch (e) { return 'hidden'; } }"
        "function prepareEvents() { if (++n !== 2) return;"
        " var s = Browser.currentScene, fixed = s.getNamedNode('Fixed');"
        " out = [typeof fixed.children, fixed.visible,"
        " hidden(function () { return s.getNamedNode('Private'); }),"
        " hidden(function () { return s.getExportedNode('HiddenLocal'); }),"
        " hidden(function () { return s.getImportedNode('HiddenIn'); }),"
        " hidden(function () { return s.getNamedNode('HiddenIn'); }),"
        " hidden(function () { s.updateImportedNode(s.getNamedNode('I'), 'HiddenOut', 'Another'); }),"
        " s.getImportedNode('VisibleIn') ? 'visible' : 'missing'].join(','); }",
        "<StaticGroup DEF='Fixed'><Transform DEF='Private'/></StaticGroup>"
        "<EXPORT localDEF='Private' AS='HiddenLocal'/>"
        "<Inline DEF='I' url='&quot;child.x3d&quot;'/><IMPORT inlineDEF='I' importedDEF='HiddenOut' AS='HiddenIn'/>"
        "<IMPORT inlineDEF='I' importedDEF='VisibleOut' AS='VisibleIn'/>");
    auto session = RuntimeSession::create(codec::parseDocument(scene(body)), options);
    session->tick(0);
    session->tick(1);
    CHECK(title(*session) == "undefined,true,hidden,hidden,hidden,hidden,hidden,visible");
    CHECK_FALSE(session->scene().resolve("Another"));
  }
}

TEST_CASE("browser services: createNode, addRootNode and removeRootNode change the "
          "rendered scene") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "var made;"
        "function initialize() {"
        " var s = Browser.currentScene;"
        " made = s.createNode('Shape'); made.geometry = s.createNode('Box');"
        " try { s.createNode('NoSuchNode'); } catch (e) { out = 'unknown'; } }"
        "function prepareEvents() {"
        " ticks = ticks + 1;"
        " if (ticks == 2) Browser.currentScene.addRootNode(made);"
        " if (ticks == 3) Browser.currentScene.removeRootNode(made); }"));
    const auto before = session->scene().rootNodes.size();
    session->tick(0);
    CHECK(title(*session) == "unknown");
    CHECK(session->fullSnapshot().added.empty());
    session->tick(0.1);
    REQUIRE(session->scene().rootNodes.size() == before + 1);
    const auto added = session->scene().rootNodes.back();
    CHECK(added->nodeTypeName() == "Shape");
    CHECK(session->idOf(added) != NodeId{});
    CHECK(session->delta().added.size() == 1);
    session->tick(0.2);
    CHECK(session->scene().rootNodes.size() == before);
    CHECK(session->delta().removed.size() == 1);
  }
}

TEST_CASE("browser services: directOutput FALSE forbids scene changes") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
                         probe("function initialize() {"
                               " var s = Browser.currentScene;"
                               " var n = s.createNode('Group');"
                               " try { s.addRootNode(n); out = 'added'; }"
                               " catch (e) { out = 'refused'; } }",
                               "", false));
    const auto before = session->scene().rootNodes.size();
    session->tick(0);
    CHECK(title(*session) == "refused");
    CHECK(session->scene().rootNodes.size() == before);
  }
}

TEST_CASE("Script URL fetches use their Inline and EXTERNPROTO document bases") {
  using extract::AssetKind;
  using extract::AssetResult;
  const std::string base = "memory://scripts";
  const std::string childBase = base + "/worlds";
  const std::string protoBase = base + "/library";
  const auto authoredScript = [](const std::string &name) {
    return "<Script DEF='" + name + "' url='&quot;entry.js&quot;'/>";
  };
  const std::map<std::string, std::string> documents{
      {childBase + "/child.x3d", scene(authoredScript("InlineScript") +
          "<ExternProtoDeclare name='Worker' url='&quot;../library/worker.x3d#Worker&quot;'/>"
          "<ProtoInstance name='Worker'/>")},
      {protoBase + "/worker.x3d", scene("<ProtoDeclare name='Worker'><ProtoBody><Group>" +
          authoredScript("PrototypeScript") + "</Group></ProtoBody></ProtoDeclare>")}};
  const std::map<std::string, std::string> expected{
      {"InlineScript", childBase}, {"PrototypeScript", protoBase}, {"RootScript", base}};
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto loaders = codec::assetResolversFrom([&](const std::string &url, AssetKind) {
      const auto found = documents.find(url);
      if (found == documents.end()) return AssetResult::makeFailed();
      const auto &body = found->second;
      return AssetResult::makeReady({body.begin(), body.end()});
    });
    auto doc = codec::parseDocument(scene(authoredScript("RootScript") +
        "<Inline url='&quot;worlds/child.x3d&quot;'/>"), codec::Encoding::XML, base,
        loaders.proto, loaders.inlineScene);
    CHECK(doc.inlineWarnings.empty());
    SessionOptions options;
    options.baseUrl = base;
    options.scripts.engines.push_back(engine.make());
    std::vector<std::string> fetched;
    options.assetResolverWithBase = [&](const std::string &url, AssetKind kind,
                                        const std::string &sourceBase) {
      CHECK(kind == AssetKind::Script);
      CHECK(url == "entry.js");
      fetched.push_back(sourceBase);
      const std::string source = "function initialize() { Browser.print('" + sourceBase + "'); }";
      return AssetResult::makeReady({source.begin(), source.end()});
    };
    auto session = RuntimeSession::create(std::move(doc), options);
    session->tick(0);
    std::sort(fetched.begin(), fetched.end());
    CHECK(fetched == std::vector<std::string>{base, protoBase, childBase});
    std::size_t scripts = 0;
    detail::forEachNode(session->scene(), [&](nodes::X3DNode *node) {
      auto *script = dynamic_cast<nodes::Script *>(node);
      if (!script) return;
      ++scripts;
      const auto origin = expected.find(script->getDEF());
      REQUIRE(origin != expected.end());
      const auto *context = session->scripts()->saiFor(script);
      REQUIRE(context);
      CHECK(context->log() == origin->second);
    });
    CHECK(scripts == expected.size());
  }
}

TEST_CASE("browser services: createX3DFromURL sends the roots once the fetch is ready") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    auto session = start(engine,
                         probe("function initialize() {"
                               " Browser.createX3DFromURL(new MFString('missing.x3d', 'kids.x3d'),"
                               "  Browser.currentScene.getNamedNode('G'), 'children'); }",
                               "<Group DEF='G'/>"),
                         &host);
    auto *g = dynamic_cast<nodes::Group *>(session->scene().resolve("G").get());
    REQUIRE(g);
    session->tick(0);
    session->tick(0.1);
    CHECK(g->getChildren().empty()); // both urls Pending
    host.files["http://example.test/missing.x3d"] = "not a scene";
    host.files["http://example.test/kids.x3d"] = scene("<Shape/><Transform/>");
    session->tick(0.2);
    REQUIRE(g->getChildren().size() == 2);
    CHECK(g->getChildren()[0]->nodeTypeName() == "Shape");
    auto *script = dynamic_cast<nodes::Script *>(session->scene().resolve("S").get());
    REQUIRE(script);
    CHECK(session->scripts()->saiFor(script)->log().find("missing.x3d") != std::string::npos);
  }
}

TEST_CASE("browser services: scene creation uses the containing profile and falls back on URL mismatch") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    host.files["http://example.test/high.x3d"] =
        "<X3D version='4.0' profile='Interchange'><head><component name='Sound' level='2'/>"
        "</head><Scene><Transform translation='99 0 0'/></Scene></X3D>";
    host.files["http://example.test/fit.x3d"] =
        "<X3D version='4.0' profile='Core'><Scene><WorldInfo title='allowed'/></Scene></X3D>";
    const auto body = probe(R"JS(
      function initialize() {
        var result = [];
        try { Browser.createX3DFromString("<X3D version='4.0' profile='Full'><Scene><WorldInfo/></Scene></X3D>"); }
        catch (e) { result.push(String(e).indexOf("exceeds containing X3D capabilities") >= 0); }
        try { Browser.createX3DFromString("<RigidBodyCollection/>"); }
        catch (e) { result.push(String(e).indexOf("RigidBodyPhysics:2") >= 0); }
        result.push(Browser.createX3DFromString("<Group/>").length);
        result.push(Browser.createX3DFromString("Group {}").length);
        result.push(Browser.createX3DFromString("<Sound/>").length);
        result.push(Browser.createVrmlFromString("#VRML V2.0 utf8\nGroup {}").length);
        out = result.join(",");
        Browser.createX3DFromURL(["high.x3d", "fit.x3d"], Browser.currentScene.getNamedNode("G"), "children");
      })JS", "<Group DEF='G'/>");
    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    options.scripts.sceneFactory = codec::makeStringSceneFactory();
    options.assetResolverWithBase = host.withBase();
    options.baseUrl = "http://example.test";
    auto doc = codec::parseDocument("<X3D version='4.0' profile='Interchange'><head>"
        "<component name='Scripting' level='1'/><component name='Sound' level='1'/>"
        "</head><Scene>" + body + "</Scene></X3D>");
    auto session = RuntimeSession::create(std::move(doc), options);
    session->tick(0);
    const auto world = std::dynamic_pointer_cast<nodes::WorldInfo>(session->scene().resolve("W"));
    REQUIRE(world);
    CHECK(world->getTitle() == "true,true,1,1,1,1");
    const auto group = std::dynamic_pointer_cast<nodes::Group>(session->scene().resolve("G"));
    REQUIRE(group);
    REQUIRE(group->getChildren().size() == 1);
    const auto allowed = std::dynamic_pointer_cast<nodes::WorldInfo>(group->getChildren().front());
    REQUIRE(allowed);
    CHECK(allowed->getTitle() == "allowed");
    auto *script = dynamic_cast<nodes::Script *>(session->scene().resolve("S").get());
    REQUIRE(script);
    CHECK(session->scripts()->saiFor(script)->log().find("Sound:2") != std::string::npos);
  }
}

TEST_CASE("browser services: Inline scripts use their own document capabilities") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    const auto childText = "<X3D version='4.0' profile='Interchange'><head>"
        "<component name='Scripting' level='1'/></head><Scene>" +
        probe(R"JS(
          function initialize() {
            try {
              Browser.createX3DFromString("<X3D version='4.0' profile='Full'><Scene><WorldInfo/></Scene></X3D>");
              out = "accepted";
            } catch (error) {
              out = String(error).indexOf("exceeds containing X3D capabilities") >= 0 ? "rejected" : "error";
            }
          })JS") + "<EXPORT localDEF='W'/></Scene></X3D>";
    const InlineResolver child = [&](const auto &, const auto &) {
      auto doc = codec::parseDocument(childText, codec::Encoding::XML, "http://example.test/library");
      return std::make_shared<Scene>(std::move(doc.scene));
    };
    auto doc = codec::parseDocument(scene("<Inline DEF='I' url='&quot;child.x3d&quot;'/>"
        "<IMPORT inlineDEF='I' importedDEF='W' AS='Result'/>"),
        codec::Encoding::XML, "http://example.test", {}, child);
    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    options.scripts.sceneFactory = codec::makeStringSceneFactory();
    auto session = RuntimeSession::create(std::move(doc), options);
    session->tick(0);
    const auto result = std::dynamic_pointer_cast<nodes::WorldInfo>(session->scene().resolve("Result"));
    REQUIRE(result);
    CHECK(result->getTitle() == "rejected");
  }
}

TEST_CASE("browser services: a failed fetch gives way to the tenth URL without losing order") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    std::vector<std::string> urls, fetched;
    std::string list;
    for (int i = 0; i < 10; ++i) {
      urls.push_back("candidate-" + std::to_string(i) + ".x3d");
      if (i) list += ", ";
      list += "'" + urls.back() + "'";
    }
    bool available = false;
    host.resolver = [&](const std::string &url, extract::AssetKind kind, const std::string &base) {
      CHECK(kind == extract::AssetKind::Inline);
      CHECK(base == "http://example.test");
      fetched.push_back(url);
      if (url == urls[1]) throw std::runtime_error("fixture resolver rejected the request");
      if (url == urls[8] && !available) return extract::AssetResult::makePending();
      if (url != urls[9]) return extract::AssetResult::makeFailed();
      const auto world = scene("<Transform translation='10 0 0'/>");
      return extract::AssetResult::makeReady({world.begin(), world.end()});
    };
    auto session = start(engine, probe("function initialize() {"
            " Browser.createX3DFromURL([" + list + "],"
            " Browser.currentScene.getNamedNode('G'), 'children'); }", "<Group DEF='G'/>"), &host);
    REQUIRE_NOTHROW(session->tick(0));
    REQUIRE_NOTHROW(session->tick(0.1));
    REQUIRE(fetched.size() >= urls.size() - 1);
    CHECK(std::equal(urls.begin(), urls.end() - 1, fetched.begin()));
    CHECK(std::all_of(fetched.begin() + 9, fetched.end(), [&](const auto &url) { return url == urls[8]; }));
    const auto beforeReady = fetched.size();
    const auto group = std::dynamic_pointer_cast<nodes::Group>(session->scene().resolve("G"));
    REQUIRE(group);
    CHECK(group->getChildren().empty());

    available = true;
    REQUIRE_NOTHROW(session->tick(0.2));
    CHECK(std::vector<std::string>(fetched.begin() + beforeReady, fetched.end()) ==
          std::vector<std::string>{urls[8], urls[9]});
    REQUIRE(group->getChildren().size() == 1);
    const auto transform = std::dynamic_pointer_cast<nodes::Transform>(group->getChildren().front());
    REQUIRE(transform);
    CHECK(transform->getTranslation().x == 10);
  }
}

TEST_CASE("browser services: createX3DFromURL rejects a field that is not an MFNode input") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    auto session = start(engine,
                         probe("function initialize() {"
                               " try { Browser.createX3DFromURL('a.x3d',"
                               "  Browser.currentScene.getNamedNode('T'), 'translation');"
                               "  out = 'sent'; } catch (e) { out = 'refused'; } }"),
                         &host);
    session->tick(0);
    CHECK(title(*session) == "refused");
  }
}

TEST_CASE("browser services: loadURL and replaceWorld reach the host after the tick") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    core::MFString urls;
    std::string candidates;
    for (int i = 0; i < 10; ++i) {
      urls.push_back("world-" + std::to_string(i) + ".x3d");
      if (i) candidates += ", ";
      candidates += "'" + urls.back() + "'";
    }
    auto session = start(engine,
                         probe("function initialize() {"
                               " Browser.loadURL([" + candidates + "], 'target=_self');"
                               " var g = Browser.currentScene.createNode('Group');"
                               " g.children = new MFNode(Browser.currentScene.getNamedNode('T'));"
                               " Browser.replaceWorld(new MFNode(g)); }"),
                         &host);
    session->tick(0);
    REQUIRE(host.requests.size() == 2);
    const auto &load = host.requests[0];
    CHECK(load.kind == BrowserRequest::Kind::LoadUrl);
    CHECK(load.url == urls);
    CHECK(load.parameter == std::vector<std::string>{"target=_self"});
    CHECK(load.baseUrl == "http://example.test");
    CHECK(load.script == session->scene().resolve("S").get());

    const auto &replace = host.requests[1];
    CHECK(replace.kind == BrowserRequest::Kind::ReplaceWorld);
    REQUIRE(replace.nodes.size() == 1);
    CHECK(replace.nodes[0]->nodeTypeName() == "Group");

    // The next world is a copy: it shares no node with the running one.
    auto next = codec::documentFromNodes(replace.nodes, replace.authorFields, replace.baseUrl,
                                         codec::localFileProtoResolver,
                                         codec::localFileInlineResolver);
    REQUIRE(next.scene.rootNodes.size() == 1);
    auto *copy = dynamic_cast<nodes::Group *>(next.scene.rootNodes[0].get());
    REQUIRE(copy);
    CHECK(copy != replace.nodes[0].get());
    REQUIRE(copy->getChildren().size() == 1);
    CHECK(copy->getChildren()[0].get() != session->scene().resolve("T").get());
    auto nextSession = RuntimeSession::create(std::move(next));
    nextSession->tick(0);
    CHECK(nextSession->scene().resolve("T") != nullptr);
  }
}

TEST_CASE("browser services: without a handler loadURL and replaceWorld throw") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "function initialize() {"
        " var r = '';"
        " try { Browser.loadURL('next.x3d'); r += 'loaded'; } catch (e) { r += 'L'; }"
        " try { Browser.replaceWorld(new MFNode()); r += 'replaced'; }"
        " catch (e) { r += 'R'; }"
        " out = r; }"));
    session->tick(0);
    CHECK(title(*session) == "LR");
  }
}

TEST_CASE("browser services: documentFromNodes keeps Script author fields") {
  const std::string text = scene(
      "<Script DEF='S'><field name='k' type='SFInt32' accessType='initializeOnly' "
      "value='42'/></Script>");
  auto doc = codec::parseDocument(text);
  auto copy = codec::documentFromNodes(doc.scene.rootNodes, doc.scene.authorFields, "",
                                       codec::localFileProtoResolver,
                                       codec::localFileInlineResolver);
  REQUIRE(copy.scene.rootNodes.size() == 1);
  CHECK(std::any_cast<core::SFInt32>(
            copy.scene.authorFields->getValue(*copy.scene.rootNodes[0], "k")) == 42);
  const auto empty = codec::documentFromNodes({nullptr}, doc.scene.authorFields, "",
                                             codec::localFileProtoResolver,
                                             codec::localFileInlineResolver);
  CHECK(empty.scene.rootNodes.empty());
}

TEST_CASE("script errors go to the Script's SaiContext log, not stderr") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe("function initialize() { throw new Error('boom'); }"));
    auto *script = dynamic_cast<nodes::Script *>(session->scene().resolve("S").get());
    REQUIRE(script);
    session->tick(0);
    const std::string &log = session->scripts()->saiFor(script)->log();
    CHECK(log.find("error") != std::string::npos);
    CHECK(log.find("boom") != std::string::npos);
    auto broken = start(engine, "<Script DEF='S'><![CDATA[ecmascript: function (]]></Script>");
    auto *bad = dynamic_cast<nodes::Script *>(broken->scene().resolve("S").get());
    REQUIRE(bad);
    broken->tick(0);
    auto *sai = broken->scripts()->saiFor(bad);
    REQUIRE(sai);
    CHECK(sai->log().find("error") != std::string::npos);
  }
}

namespace {

std::string scriptLog(RuntimeSession &session, const std::string &def = "S") {
  auto *script = dynamic_cast<nodes::Script *>(session.scene().resolve(def).get());
  REQUIRE(script);
  auto *sai = session.scripts()->saiFor(script);
  return sai ? sai->log() : std::string();
}

// A TimeSensor that sends `tick` to Script S on every tick.
const std::string kTicker =
    "<TimeSensor DEF='TS' loop='true' cycleInterval='1'/>"
    "<ROUTE fromNode='TS' fromField='time' toNode='S' toField='tick'/>";

} // namespace

TEST_CASE("browser services: a write to a node the function then removes is dropped") {
  // The written node's only owner is the root list; removing it destroys it
  // before the function's directOutput writes are sent.
  const std::string code =
      " var t = Browser.currentScene.rootNodes[0];"
      " t.translation = new SFVec3f(1, 2, 3);"
      " Browser.currentScene.removeRootNode(t); out = 'removed';";
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto atLoad = start(engine, "<Transform/><WorldInfo DEF='W'/>"
        "<Script DEF='S' directOutput='true'>"
        "<field name='out' type='SFString' accessType='outputOnly'/>"
        "<![CDATA[ecmascript: function initialize() {" + code + "}]]></Script>"
        "<ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>");
    atLoad->tick(0);
    CHECK(title(*atLoad) == "removed");
    auto inTick = start(engine, "<Transform/><WorldInfo DEF='W'/>"
        "<Script DEF='S' directOutput='true'>"
        "<field name='tick' type='SFTime' accessType='inputOnly'/>"
        "<field name='out' type='SFString' accessType='outputOnly'/>"
        "<![CDATA[ecmascript: var n = 0; function tick() { if (n++) return;" + code +
        "}]]></Script>"
        "<ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>" + kTicker);
    for (int i = 0; i < 3; ++i) inTick->tick(i * 0.1);
    CHECK(title(*inTick) == "removed");
    CHECK(inTick->scene().rootNodes.size() == 3);
  }
}

TEST_CASE("browser services: a ROUTE to a node a Script created ends with the node") {
  // The created TimeSensor lives only as long as the Script that made it;
  // TS keeps sending time after that Script has removed itself.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, "<Script DEF='S' directOutput='true'>"
        "<field name='tick' type='SFTime' accessType='inputOnly'/>"
        "<![CDATA[ecmascript: var n = 0; function tick() { if (n++) return;"
        " var s = Browser.currentScene;"
        " var made = s.createNode('TimeSensor');"
        " Browser.addRoute(s.getNamedNode('TS'), 'time', made, 'startTime');"
        " s.removeRootNode(s.getNamedNode('S')); }]]></Script>" + kTicker);
    for (int i = 0; i < 4; ++i) session->tick(i * 0.1);
    CHECK(session->scripts()->saiFor(dynamic_cast<nodes::Script *>(
              session->scene().resolve("S").get())) == nullptr);
  }
}

TEST_CASE("browser services: a Script that removes itself is shut down when its function "
          "returns") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, "<Group DEF='G'/><WorldInfo DEF='W'/>"
        "<Script DEF='S' directOutput='true'>"
        "<field name='tick' type='SFTime' accessType='inputOnly'/>"
        "<field name='out' type='SFString' accessType='outputOnly'/>"
        "<![CDATA[ecmascript: var n = 0;"
        " function tick() { if (n++) return;"
        "  var s = Browser.currentScene; s.removeRootNode(s.getNamedNode('S'));"
        "  s.removeRootNode(s.getNamedNode('G'));"
        "  var junk = []; for (var i = 0; i < 2000; i++) junk.push({i: i});"
        "  s.getNamedNode('W').title = 'ran on ' + junk.length; }"
        " function shutdown() {"
        "  Browser.currentScene.getNamedNode('W').info = new MFString('shut down'); }]]></Script>"
        "<ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>" + kTicker);
    for (int i = 0; i < 3; ++i) session->tick(i * 0.1);
    CHECK(title(*session) == "ran on 2000");
    auto *w = dynamic_cast<nodes::WorldInfo *>(session->scene().resolve("W").get());
    REQUIRE(w);
    CHECK(w->getInfo() == MFString{"shut down"});
  }
}

TEST_CASE("browser services: a PROTO body Script can remove its own instance as it starts, "
          "takes an event or loads a new program") {
  // The instance's other body nodes leave when the function has returned, while
  // the Script's call is still being finished (the sanitizer builds check that).
  for (const auto &engine : engines()) {
    for (const std::string how : {"start", "event", "url"}) {
      CAPTURE(engine.name);
      CAPTURE(how);
      const std::string leave = " { Browser.currentScene.rootNodes = new MFNode(w); }"
                                " function shutdown() { w.title += &apos;shut down &apos;; }";
      const std::string starts = "ecmascript: function initialize()" + leave;
      const std::string program = how == "start"   ? starts
                                  : how == "event" ? "ecmascript: function set_go(v)" + leave
                                                   : "ecmascript: function set_go(v) { self.url = w.info; }";
      auto session = start(engine, "<WorldInfo DEF='W' info='\"" + starts + "\"'/><ProtoDeclare name='P'><ProtoInterface>"
          "<field name='w' type='SFNode' accessType='initializeOnly'/>"
          "<field name='go' type='SFTime' accessType='inputOnly'/></ProtoInterface><ProtoBody><Group/>"
          "<Script DEF='B' directOutput='true' mustEvaluate='true' url='\"" + program + "\"'>"
          "<field name='w' type='SFNode' accessType='initializeOnly'/>"
          "<field name='self' type='SFNode' accessType='initializeOnly'><Script USE='B'/></field>"
          "<field name='set_go' type='SFTime' accessType='inputOnly'/>"
          "<IS><connect nodeField='w' protoField='w'/><connect nodeField='set_go' protoField='go'/></IS></Script>"
          "</ProtoBody></ProtoDeclare><ProtoInstance name='P' DEF='PI'>"
          "<fieldValue name='w'><WorldInfo USE='W'/></fieldValue></ProtoInstance>"
          "<TimeSensor DEF='T' loop='true'/><ROUTE fromNode='T' fromField='time' toNode='PI' toField='go'/>");
      for (int i = 0; i < 4; ++i) session->tick(i * 0.1);
      CHECK(title(*session) == "shut down ");
      CHECK(session->scene().rootNodes.size() == 1);
    }
  }
}

TEST_CASE("browser services: a Script that changes its own url mid-function finishes the "
          "function on its old program") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, "<Group DEF='G'/><WorldInfo DEF='W'/>"
        "<Script DEF='S' directOutput='true' url='\"ecmascript:"
        " var n = 0; function tick() { if (n++) return; var s = Browser.currentScene;"
        "  s.getNamedNode(&apos;S&apos;).url = new MFString("
        "   &apos;ecmascript: function tick() { out = String(42); }&apos;);"
        "  s.removeRootNode(s.getNamedNode(&apos;G&apos;));"
        "  var junk = []; for (var i = 0; i < 2000; i++) junk.push({i: i});"
        "  out = &apos;old program&apos;; }\"'>"
        "<field name='tick' type='SFTime' accessType='inputOnly'/>"
        "<field name='out' type='SFString' accessType='outputOnly'/></Script>"
        "<ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>" + kTicker);
    session->tick(0);
    CHECK(title(*session) == "old program");
    session->tick(0.1);
    CHECK(title(*session) == "42");
    CHECK(scriptLog(*session) == "");
  }
}

TEST_CASE("browser services: an event reaching a running Script waits, and the call "
          "budget still ends the function") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    // The budget that ends tick() also covers poke(), which a stalled machine
    // can push past a short one: try again with a longer budget.
    std::string log;
    for (const int budget : {100, 1000, 10000}) {
      SessionOptions options;
      auto made = engine.make();
      made->setCallBudget(std::chrono::milliseconds(budget));
      options.scripts.engines.push_back(made);
      options.scripts.sceneFactory = codec::makeStringSceneFactory();
      // Removing G drains the cascade while tick() runs; poke, sent to S just
      // before, must not run inside tick() nor reset tick()'s deadline.
      auto session = RuntimeSession::create(codec::parseDocument(scene(
          "<Group DEF='G'/><Script DEF='S' directOutput='true' mustEvaluate='true'>"
          "<field name='tick' type='SFTime' accessType='inputOnly'/>"
          "<field name='poke' type='SFInt32' accessType='inputOnly'/>"
          "<![CDATA[ecmascript: var n = 0, inTick = false;"
          " function poke() { Browser.print(inTick ? 'nested ' : 'deferred '); }"
          " function tick() { if (n++) return; inTick = true;"
          "  var s = Browser.currentScene; s.getNamedNode('S').poke = 1;"
          "  s.removeRootNode(s.getNamedNode('G'));"
          "  inTick = false; for (;;) {} }]]></Script>" + kTicker)), options);
      for (int i = 0; i < 3; ++i) session->tick(i * 0.1);
      log = scriptLog(*session);
      CHECK(log.find("nested") == std::string::npos);
      if (log.find("deferred") != std::string::npos) break;
    }
    CHECK(log.find("deferred") != std::string::npos);
    CHECK((log.find("timeout") != std::string::npos ||
           log.find("interrupted") != std::string::npos));
  }
}

TEST_CASE("browser services: a program that sets its own url as it starts reloads a bounded "
          "number of times per tick") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<Script DEF='S' directOutput='true' url='\"ecmascript: function initialize() {"
        " var me = Browser.currentScene.getNamedNode(&apos;S&apos;); me.url = me.url;"
        " Browser.print(&apos;i&apos;); }\"'/>");
    session->tick(0);
    session->tick(0.1);
    // The first load, then at most 8 reloads in each of three timestamps: the
    // one initialize()'s url event has, and the two ticks.
    const std::string log = scriptLog(*session);
    CHECK(log.size() >= 2);
    CHECK(log.size() <= 1 + 3 * 8);
  }
}

TEST_CASE("browser services: nodes a Script adds in one callback all join the scene") {
  // Each write adds a node below the last; the scene learns the new subtrees
  // without re-walking itself per write (issue 348).
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, "<Group DEF='R'/><Script DEF='S' directOutput='true'>"
        "<![CDATA[ecmascript: var done = false; function prepareEvents() {"
        " if (done) return; done = true; var s = Browser.currentScene, prev = s.getNamedNode('R');"
        " for (var i = 0; i < 300; i++) { var n = s.createNode('Group');"
        "  prev.children = new MFNode(n); prev = n; }"
        " prev.children = new MFNode(s.createNode('TimeSensor')); }]]></Script>");
    session->tick(0);
    std::shared_ptr<X3DNode> node = session->scene().resolve("R");
    int depth = 0;
    while (auto *group = dynamic_cast<nodes::Group *>(node.get())) {
      REQUIRE(group->getChildren().size() == 1);
      node = group->getChildren().front();
      ++depth;
    }
    CHECK(depth == 301);
    REQUIRE(node);
    CHECK(node->nodeTypeName() == "TimeSensor");
    CHECK(session->idOf(node) != NodeId{});
  }
}

TEST_CASE("browser services: what Scripts make the host hold has one cap") {
  // Each prepareEvents() runs one step; `catch` prints what it was refused.
  const auto log = [](const Engine &engine, const std::string &step, std::size_t limit = std::size_t{8} << 20) {
    auto session = start(engine,
        "<Transform DEF='T'/><Script DEF='S' directOutput='true'>"
        "<field name='out' type='MFFloat' accessType='outputOnly'/>"
        "<field name='text' type='SFString' accessType='inputOutput'/><![CDATA[ecmascript:"
        " var s = 'aaaaaaaaaa', scene = Browser.currentScene, i = 0;"
        " for (var k = 0; k < 5; k++) s = s + s + s + s + s + s + s + s + s + s;"
        " function prepareEvents() { try { " + step + " i++; } catch (e) { Browser.print('refused after ' + i + ';'); } }"
        "]]></Script>");
    session->scripts()->setNativeMemoryLimit(limit);
    for (int tick = 0; tick < 20; ++tick) session->tick(tick * 0.1);
    CHECK(session->scripts()->nativeMemory().used() <= limit);
    return scriptLog(*session);
  };
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    CHECK(log(engine, "scene.createNode('WorldInfo').title = s;").find("refused after 8;") == 0);
    CHECK(log(engine, "scene.setMetaData('m' + i, s);").find("refused after 8;") == 0);
    CHECK(log(engine, "scene.updateNamedNode(s + i, scene.getNamedNode('T'));").find("refused after 4;") == 0);
    CHECK(log(engine, "Browser.createX3DFromString('<Group>' + new Array(1001).join('<Group/>') + '</Group>');")
              .find("refused after 8;") == 0);
    CHECK(log(engine, "var a = []; a.length = 300000; out = a;", std::size_t{1} << 20).find("bytes of field values") != std::string::npos);
    CHECK(log(engine, "text = s + s + s + s + s + s + s + s + s + i;").find("bytes of field values") !=
          std::string::npos);
    // Replacing a value, an entry or a small field gives the old bytes back.
    CHECK(log(engine, "scene.getNamedNode('T').children = [];"
                      " if (!i) { n = scene.createNode('WorldInfo'); } n.title = s + s + i;"
                      " scene.setMetaData('m', s + s + i); scene.setMetaData('k' + i, s);"
                      " scene.removeMetaData('k' + i); text = i % 2 ? s : '';") == "");
  }
}

TEST_CASE("browser services: a queued world request is bounded") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<Group DEF='G'/><Script DEF='S' directOutput='true'><![CDATA[ecmascript: function initialize() {"
        " var s = new Array(200001).join('a');"
        " try { Browser.createX3DFromURL(new MFString(s, s, s, s, s, s),"
        " Browser.currentScene.getNamedNode('G'), 'addChildren'); }"
        " catch (e) { Browser.print(String(e)); } }]]></Script>");
    INFO(scriptLog(*session));
    CHECK(scriptLog(*session).find("over 1 MiB") != std::string::npos);
  }
}

TEST_CASE("browser services: createX3DFromString stops at the call budget") {
  // 100,000 PROTO instances: far more parsing than a 200 ms call allows.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    SessionOptions options;
    auto made = engine.make();
    made->setCallBudget(std::chrono::milliseconds(200));
    options.scripts.engines.push_back(made);
    options.scripts.sceneFactory = codec::makeStringSceneFactory();
    const auto begin = std::chrono::steady_clock::now();
    auto session = RuntimeSession::create(codec::parseDocument(scene(
        "<Script DEF='S'><![CDATA[ecmascript: function initialize() {"
        " try { Browser.createX3DFromString('<ProtoDeclare name=\\'A0\\'><ProtoBody><Group/></ProtoBody></ProtoDeclare><ProtoDeclare name=\\'A1\\'><ProtoBody><Group><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/><ProtoInstance name=\\'A0\\'/></Group></ProtoBody></ProtoDeclare><ProtoDeclare name=\\'A2\\'><ProtoBody><Group><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/><ProtoInstance name=\\'A1\\'/></Group></ProtoBody></ProtoDeclare><ProtoDeclare name=\\'A3\\'><ProtoBody><Group><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/><ProtoInstance name=\\'A2\\'/></Group></ProtoBody></ProtoDeclare><ProtoDeclare name=\\'A4\\'><ProtoBody><Group><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/><ProtoInstance name=\\'A3\\'/></Group></ProtoBody></ProtoDeclare><ProtoDeclare name=\\'A5\\'><ProtoBody><Group><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/><ProtoInstance name=\\'A4\\'/></Group></ProtoBody></ProtoDeclare><ProtoInstance name=\\'A5\\'/>'); Browser.print('made'); }"
        " catch (e) { Browser.print('stopped'); } }]]></Script>")), options);
    session->tick(0);
    const auto took = std::chrono::steady_clock::now() - begin;
    CHECK(scriptLog(*session).find("made") == std::string::npos);
    CHECK(took < std::chrono::seconds(30));
  }
}

TEST_CASE("browser services: a Script an initialize() adds at session start runs") {
  // The nodes a Script adds while the session starts are enrolled like any
  // node added later.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<Transform DEF='T'/><Script DEF='S' directOutput='true'><![CDATA[ecmascript:"
        " function initialize() { var made = Browser.createX3DFromString(\"<Script"
        " directOutput='true' url='&quot;ecmascript:function initialize() {"
        " Browser.currentScene.getNamedNode(&apos;T&apos;).translation = new SFVec3f(3, 4, 5);"
        " }&quot;'/>\"); Browser.currentScene.addRootNode(made.rootNodes[0]); }]]></Script>");
    session->tick(0);
    CHECK(translation(*session) == core::SFVec3f{3, 4, 5});
  }
}

TEST_CASE("browser services: initialize() events come before the first tick's") {
  // §29.2.3: what initialize() sends has a timestamp less than any other
  // event, so a set_integerKey in the first tick is a second key, not a
  // second event in one timestamp: both keys send triggerValue.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<IntegerTrigger DEF='K' integerKey='-7'/><Script DEF='S' directOutput='true'>"
        "<field name='target' type='SFNode' accessType='initializeOnly'>"
        "<IntegerTrigger USE='K'/></field><![CDATA[ecmascript:"
        " function initialize() { target.set_integerKey = 4; }]]></Script>");
    auto key = std::dynamic_pointer_cast<nodes::IntegerTrigger>(session->scene().resolve("K"));
    REQUIRE(key);
    CHECK(key->getIntegerKey() == 4);
    CHECK(key->getTriggerValue() == 4);
    session->context().postEvent(key.get(), "set_integerKey", std::any(core::SFInt32{3}));
    session->tick(0);
    CHECK(key->getIntegerKey() == 3);
    CHECK(key->getTriggerValue() == 3);
  }
}

TEST_CASE("browser services: initialize() timestamps precede a first tick at the same time") {
  // §29.2.3: the events initialize() sends have timestamps less than any other
  // event of the Script, also when the host's first tick comes at now() itself.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<TimeSensor DEF='C' loop='true'/><Transform DEF='T'/>"
        "<Script DEF='A'><field name='tick' type='SFTime' accessType='inputOnly'/>"
        "<field name='out' type='SFInt32' accessType='outputOnly'/><![CDATA[ecmascript:"
        " var sent = false; function initialize() { out = 1; }"
        " function tick(v, ts) { if (!sent) { sent = true; out = 2; } }]]></Script>"
        "<Script DEF='B'><field name='inp' type='SFInt32' accessType='inputOnly'/>"
        "<field name='v' type='SFVec3f' accessType='outputOnly'/><![CDATA[ecmascript:"
        " var first = NaN; function inp(value, ts) { if (value == 1) first = ts;"
        " else v = new SFVec3f(first < ts ? 1 : 0, ts, 0); }]]></Script>"
        "<ROUTE fromNode='C' fromField='time' toNode='A' toField='tick'/>"
        "<ROUTE fromNode='A' fromField='out' toNode='B' toField='inp'/>"
        "<ROUTE fromNode='B' fromField='v' toNode='T' toField='translation'/>");
    session->tick(session->context().now());
    CHECK(translation(*session) == core::SFVec3f{1, 0, 0});
  }
}

TEST_CASE("browser services: X3DException constants and exception objects") {
  // ISO/IEC 19777-1 6.4: every SAI error is an integer constant of
  // X3DException, and a failing service throws the named exception object.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "function initialize() {"
        " var X = X3DException, names = ['SAI_BROWSER_UNAVAILABLE', 'SAI_DISPOSED',"
        "  'SAI_INVALID_NAME', 'SAI_INVALID_NODE', 'SAI_INVALID_FIELD', 'SAI_NODE_IN_USE',"
        "  'SAI_URL_UNAVAILABLE'], ints = true;"
        " for (var i = 0; i < names.length; i++)"
        "  ints = ints && typeof X[names[i]] == 'number' && X[names[i]] % 1 == 0;"
        " X.SAI_INVALID_NODE = 99; ints = ints && X.SAI_INVALID_NODE != 99;"
        " var name = 0, field = 0, access = 0, capability = 0, other = 0;"
        " try { Browser.currentScene.getNamedNode('missing'); } catch (e) {"
        "  name = e instanceof InvalidNodeException && e instanceof Error &&"
        "   e.code === X.SAI_INVALID_NAME && e.name == 'InvalidNodeException' ? 1 : 2; }"
        " var t = Browser.currentScene.getNamedNode('T');"
        " try { t.missing = 1; t.missing; field = 3; } catch (e) {"
        "  field = e instanceof InvalidFieldException && e.code === X.SAI_INVALID_FIELD ? 1 : 2; }"
        " try { t.bboxSize = new SFVec3f(1, 1, 1); access = 3; } catch (e) {"
        "  access = e instanceof InvalidFieldException &&"
        "   e.code === X.SAI_INVALID_ACCESS_TYPE ? 1 : 2; }"
        " try { Browser.getComponent('Core', 99); } catch (e) {"
        "  capability = e instanceof InvalidInsufficientCapabilityException &&"
        "   e.code === X.SAI_INSUFFICIENT_CAPABILITY ? 1 : 2; }"
        " try { throw new InvalidURLException('mine'); } catch (e) {"
        "  other = e.code === X.SAI_INVALID_URL && e.message == 'mine' ? 1 : 2; }"
        " out = (ints ? 'ints ' : 'no-ints ') + [name, field, access, capability, other].join(' ');"
        "}"));
    CHECK(title(*session) == "ints 1 1 1 1 1");
  }
}

TEST_CASE("browser services: a Script that removes nodes as the session starts") {
  // An initialize() that removes a subtree holding another Script must not
  // leave the start-up walk on freed nodes; the removed Script never starts.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<Transform DEF='T'/><Script DEF='S' directOutput='true'><![CDATA[ecmascript:"
        " function initialize() { var s = Browser.currentScene;"
        " s.removeRootNode(s.rootNodes[2]); }]]></Script>"
        "<Group><Transform><Shape><Box/></Shape></Transform><Script directOutput='true'>"
        "<![CDATA[ecmascript: function initialize() {"
        " Browser.currentScene.getNamedNode('T').translation = new SFVec3f(1, 1, 1); }]]>"
        "</Script><Transform/></Group>");
    session->tick(0);
    CHECK(session->scene().rootNodes.size() == 2);
    CHECK(translation(*session) == core::SFVec3f{0, 0, 0});
  }
}

TEST_CASE("browser services: currentScene reads and changes named, imported and exported "
          "nodes") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    options.inlineResolver = [](const std::vector<std::string> &,
                                const std::string &) -> std::shared_ptr<Scene> {
      auto child = codec::parseDocument(scene(
          "<Transform DEF='Inner' translation='1 2 3'/><Group DEF='Other'/>"
          "<EXPORT localDEF='Inner' AS='Out'/><EXPORT localDEF='Other'/>"));
      return std::make_shared<Scene>(std::move(child.scene));
    };
    const std::string code =
        "var s = Browser.currentScene, log = [];"
        "function tryIt(f) { try { return f(); } catch (e) { return 'threw'; } }"
        "var ticks = 0;"
        // The Inline loads on the first tick.
        "function prepareEvents() { if (++ticks != 2) return;"
        // IMPORT as authored, then re-imported under another name.
        " log.push(s.getImportedNode('In').translation.x);"
        " log.push(tryIt(function () { s.updateExportedNode('Leak', s.getImportedNode('In')); }));"
        " log.push(tryIt(function () { s.updateImportedNode(s.getNamedNode('I'), 'Out', 'T'); }));"
        " log.push(tryIt(function () { s.updateExportedNode('W', s.getNamedNode('T')); }));"
        " log.push(tryIt(function () { s.updateNamedNode('In', s.getNamedNode('T')); }));"
        " log.push(s.getNamedNode('T').translation.y);"
        " s.updateImportedNode(s.getNamedNode('I'), 'Other', 'O2');"
        " log.push(s.getImportedNode('O2') ? 'node' : 'none');"
        " log.push(tryIt(function () { s.updateImportedNode(s.getNamedNode('I'), 'Nope'); }));"
        " s.removeImportedNode('In');"
        " log.push(tryIt(function () { return s.getImportedNode('In'); }));"
        // EXPORT of this scene.
        " log.push(s.getExportedNode('E').translation.y);"
        " s.updateExportedNode('E2', s.getNamedNode('T'));"
        " log.push(s.getExportedNode('E2').translation.y);"
        " s.removeExportedNode('E');"
        " log.push(tryIt(function () { return s.getExportedNode('E'); }));"
        " log.push(tryIt(function () { s.updateExportedNode('X', s.createNode('Group')); }));"
        // DEF names.
        " s.updateNamedNode('Again', s.getNamedNode('T'));"
        " log.push(s.getNamedNode('Again').translation.y);"
        " s.removeNamedNode('Again');"
        " log.push(tryIt(function () { return s.getNamedNode('Again'); }));"
        " out = log.join(',');"
        "}";
    auto session = RuntimeSession::create(
        codec::parseDocument(scene(
            "<WorldInfo DEF='W'/><Transform DEF='T' translation='0 5 0'/>"
            "<Inline DEF='I' url='&quot;child.x3d&quot;'/>"
            "<IMPORT inlineDEF='I' importedDEF='Out' AS='In'/><EXPORT localDEF='T' AS='E'/>"
            "<Script DEF='S' directOutput='true'>"
            "<field name='out' type='SFString' accessType='outputOnly'/><![CDATA[ecmascript:" +
            code + "]]></Script>"
            "<ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>")),
        options);
    session->tick(0);
    session->tick(1);
    CHECK(title(*session) == "1,threw,threw,threw,threw,5,node,threw,threw,5,5,threw,threw,5,threw");
    CHECK(session->scene().exports.size() == 1);
  }
}

TEST_CASE("browser services: DEF, IMPORT and EXPORT edits need directOutput") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "function t(f) { try { f(); log.push('ok'); } catch (e) { log.push('denied'); } }"
        "var s, log = []; function initialize() { s = Browser.currentScene;"
        "t(function () { s.updateNamedNode('N', s.getNamedNode('T')); });"
        "t(function () { s.removeNamedNode('T'); });"
        "t(function () { s.updateExportedNode('E', s.getNamedNode('T')); });"
        "t(function () { s.removeExportedNode('E'); });"
        "t(function () { s.removeImportedNode('I'); });"
        "out = log.join(','); }", "", false));
    session->tick(0);
    CHECK(title(*session) == "denied,denied,denied,denied,denied");
    CHECK(session->scene().resolve("T"));
  }
}

TEST_CASE("browser services: currentScene reports routes, profile, components and metadata") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    options.scripts.worldUrl = "http://example.test/world.x3d.gz?v=1";
    const std::string code =
        "var s = Browser.currentScene, log = [];"
        "function tryIt(f) { try { return f(); } catch (e) { return 'threw'; } }"
        "function initialize() {"
        " log.push(s.specificationVersion, s.encoding, s.profile.name);"
        " log.push(s.components.map(function (c) { return c.name + c.level; }).join('+'));"
        " var r = s.routes[0];"
        " log.push(s.routes.length + ':' + String(r.sourceNode) + '.' + r.sourceField + '>' +"
        "  String(r.destinationNode) + '.' + r.destinationField);"
        " log.push(s.getMetaData('creator'), typeof s.getMetaData('none'));"
        " s.setMetaData('k', 'v'); log.push(s.getMetaData().k);"
        " s.removeMetaData('k'); log.push(typeof s.getMetaData('k'));"
        " var p = Browser.getProfile('Interchange');"
        " log.push(p.components.some(function (c) { return c.name === 'Core'; }));"
        " log.push(tryIt(function () { Browser.getProfile('Nope'); }));"
        " log.push(Browser.supportedProfiles.length, Browser.getComponent('Grouping', 1).level);"
        " log.push(tryIt(function () { Browser.getComponent('Grouping', 99); }));"
        " log.push(Browser.getComponent('Sound', 3).level, Browser.getComponent('HAnim').level);"
        " out = log.join(',');"
        "}";
    auto session = RuntimeSession::create(
        codec::parseDocument(
            "<X3D profile='Interchange' version='4.0'><head>"
            "<component name='Scripting' level='1'/><component name='Sound' level='2'/>"
            "<meta name='creator' content='me'/></head><Scene>"
            "<WorldInfo DEF='W'/><TimeSensor DEF='Clock'/><Transform DEF='T'/>"
            "<Script DEF='S' directOutput='true'>"
            "<field name='out' type='SFString' accessType='outputOnly'/><![CDATA[ecmascript:" +
            code + "]]></Script>"
            "<ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>"
            "</Scene></X3D>"),
        options);
    session->tick(0);
    CHECK(title(*session) ==
          "4.0,XML,Interchange,Scripting1+Sound2,1:[SFNode Script].out>[SFNode WorldInfo].title,me,undefined,v,"
          "undefined,true,threw,7,1,threw,3,3");
    CHECK(session->document().head.meta.size() == 1);
  }
}

TEST_CASE("browser services: metadata edits need directOutput") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "function initialize() { var s = Browser.currentScene;"
        " try { s.setMetaData('k', 'v'); out = 'set'; } catch (e) { out = 'denied'; } }",
        "", false));
    session->tick(0);
    CHECK(title(*session) == "denied");
    CHECK(session->document().head.meta.empty());
  }
}

TEST_CASE("browser services: references to one node are equal, and only those") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "var kept;"
        "function initialize() {"
        " var s = Browser.currentScene, g = s.getNamedNode('G'), a = s.getNamedNode('A');"
        " kept = a;"
        " out = [g == s.getNamedNode('G'), g === s.getNamedNode('G'), g.children[0] === a,"
        "        g.children[1] === g.children[2], g.children.indexOf(a), a == g.children[1],"
        "        s.rootNodes.indexOf(g) >= 0].join(); }"
        "function prepareEvents() {"
        " var s = Browser.currentScene; ticks = ticks + 1;"
        " if (ticks == 2) out = String(kept === s.getNamedNode('A'));"
        // Garbage handles and dead nodes leave the live reference alone.
        " if (ticks == 3) for (var i = 0; i < 3000; i++) { var n = s.createNode('Group');"
        "   n = s.getNamedNode('G').children[1]; }"
        " if (ticks == 4) out = [kept === s.getNamedNode('G').children[0], String(kept)].join(); }",
        "<Group DEF='G'><Group DEF='A'/><Group DEF='B'/><Group USE='B'/></Group>"));
    session->tick(0);
    CHECK(title(*session) == "true,true,true,true,0,false,true");
    session->tick(0.1);
    CHECK(title(*session) == "true");
    session->tick(0.2);
    session->tick(0.3);
    CHECK(title(*session) == "true,[SFNode Group]");
  }
}

TEST_CASE("browser services: a handle does not stand for a later node") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "var old, seen = 0;"
        "function prepareEvents() {"
        " var g = Browser.currentScene.getNamedNode('G'); ticks = ticks + 1;"
        " if (g.children.length && g.children[0] === old) seen++;"
        " if (g.children.length) old = g.children[0];"
        " out = [seen, String(old)].join(); }",
        "<Group DEF='G'/>"));
    const auto group = session->scene().resolve("G");
    for (int i = 0; i < 1000; ++i) {
      session->context().postEvent(group.get(), "children",
                                   core::MFNode{std::make_shared<nodes::Transform>()});
      session->tick(0.1 * i);
    }
    CHECK(title(*session) == "0,[SFNode Transform]");
  }
}

TEST_CASE("browser services: a node reports its name, types and fields") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(R"(
        function initialize() {
          var s = Browser.currentScene, C = X3DConstants, t = s.getNamedNode('T'), p = s.getNamedNode('P');
          function has(n, type) { return n.getNodeType().indexOf(type) >= 0; }
          function field(n, name) {
            var d = n.getFieldDefinitions();
            for (var i = 0; i < d.length; i++) if (d[i].name == name) return d[i];
          }
          var f = field(t, 'translation'), size = field(p, 'size');
          out = [t.getNodeName(), has(t, C.X3DGroupingNode), has(t, C.X3DChildNode), has(t, C.Transform),
                 has(t, C.X3DGeometryNode), has(t, undefined),
                 f.accessType == C.inputOutput, f.dataType == C.SFVec3f,
                 p.getNodeName(), has(p, C.X3DProtoInstance), has(p, C.X3DGroupingNode), has(p, C.Transform),
                 size.accessType == C.inputOutput, size.dataType == C.SFVec3f, field(p, 'scale') === undefined,
                 field(s.getNamedNode('S'), 'ticks').accessType == C.initializeOnly,
                 typeof t.nothing, typeof t.constructor].join();
        })",
        "<ProtoDeclare name='Sized'><ProtoInterface><field name='size' type='SFVec3f' "
        "accessType='inputOutput' value='1 1 1'/></ProtoInterface><ProtoBody><Transform><IS>"
        "<connect nodeField='scale' protoField='size'/></IS></Transform></ProtoBody></ProtoDeclare>"
        "<ProtoInstance name='Sized' DEF='P'/>"));
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "Transform,true,true,true,false,false,true,true,"
                             "Sized,true,true,false,true,true,true,true,undefined,undefined");
  }
}

TEST_CASE("browser services: every built-in node type has a constant and abstract types") {
  const auto &names = node_types::constantNames();
  const std::set<std::string> known(names.begin(), names.end());
  CHECK(known.size() == names.size());
  for (const auto &entry : nodes::X3DNodeFactory::registry()) {
    const auto &name = entry.first; // not a structured binding: clang 14 cannot capture them
    CAPTURE(name);
    const auto types = node_types::typesOf(nullptr, *entry.second());
    CHECK(types.back() == name);
    CHECK(types.size() > 1); // at least X3DNode
    for (const auto &type : types) CHECK(known.count(type) == 1);
  }
}

TEST_CASE("browser services: node text parses back into the node") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(R"(
        function initialize() {
          var g = Browser.currentScene.getNamedNode('G'), texts = [g.toXMLString(), g.toVRMLString()], r = [];
          for (var i = 0; i < 2; i++) {
            var made = Browser.createX3DFromString(texts[i]), copy = made.rootNodes[0];
            r.push(made.length, copy.equals(g), copy.children[0].translation.y,
                   copy.children[0].children[0].equals(copy.children[2].children[0]),
                   made.getNamedNode('B').equals(copy.children[0].children[0]));
            Browser.print(texts[i]);
          }
          out = r.join();
        })",
        "<Group DEF='G'><Transform translation='1 2.5 3'><Shape DEF='B'><Box size='1 2 3'/></Shape></Transform>"
        "<Script><field name='k' type='SFInt32' accessType='inputOutput' value='42'/></Script>"
        "<Transform><Shape USE='B'/></Transform></Group>"));
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "1,false,2.5,true,true,1,false,2.5,true,true");
  }
}

TEST_CASE("browser services: a PROTO instance's text is the instance with its present values") {
  const std::string proto =
      "<ProtoDeclare name='Sized'><ProtoInterface>"
      "<field name='size' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>"
      "<field name='scale' type='SFInt32' accessType='inputOutput' value='3'/>"
      "<field name='extra' type='SFInt32' accessType='initializeOnly' value='4'/>"
      "<field name='parts' type='MFNode' accessType='inputOutput'/>"
      "</ProtoInterface><ProtoBody><Transform><IS><connect nodeField='translation' protoField='size'/>"
      "<connect nodeField='children' protoField='parts'/></IS></Transform></ProtoBody></ProtoDeclare>";
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(R"(
        function initialize() {
          var s = Browser.currentScene, p = s.getNamedNode('P');
          p.size = new SFVec3f(5, 6, 7); p.scale = 9; p.parts = new MFNode(s.createNode('Group'));
        }
        function prepareEvents() {
          if (Browser.currentScene.getNamedNode('P').scale != 9 || out) return;
          var g = Browser.currentScene.getNamedNode('G');
          out = [g.toXMLString(), g.toVRMLString()].join('').replace(/\s+/g, ' ').trim();
        })",
        proto + "<Group DEF='G'><ProtoInstance name='Sized' DEF='P'><fieldValue name='extra' value='8'/>"
        "</ProtoInstance><ProtoInstance name='Sized'/></Group>"));
    for (int i = 0; i < 3; ++i) session->tick(i);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) ==
          "<Group DEF=\"G\"> <ProtoInstance name=\"Sized\" DEF=\"P\" containerField=\"children\"> "
          "<fieldValue name=\"size\" value=\"5 6 7\"/> <fieldValue name=\"scale\" value=\"9\"/> "
          "<fieldValue name=\"extra\" value=\"8\"/> <fieldValue name=\"parts\"> <Group/> </fieldValue> "
          "</ProtoInstance> <ProtoInstance name=\"Sized\" containerField=\"children\"/> </Group> "
          "DEF G Group { children [ DEF P Sized { size 5 6 7 scale 9 extra 8 parts Group { } } Sized { } ] }");
  }
}

TEST_CASE("browser services: a disposed node's functions throw SAI_DISPOSED") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, "<WorldInfo DEF='W'/><Group DEF='Gone'/>" R"(
        <Script DEF='S' directOutput='true'><field name='go' type='SFInt32' accessType='inputOnly'/>
        <field name='out' type='SFString' accessType='outputOnly'/><![CDATA[ecmascript:
          var kept;
          function initialize() { kept = Browser.currentScene.getNamedNode('Gone'); }
          function go() {
            try { out = kept.getNodeName(); } catch (e) {
              out = e.name + (e.code == X3DException.SAI_DISPOSED) + kept.equals(kept);
            }
          }]]></Script><ROUTE fromNode='S' fromField='out' toNode='W' toField='title'/>)");
    session->tick(0);
    auto &live = session->scene();
    session->context().removeRootNode(live, live.resolve("Gone").get());
    live.defs.erase("Gone");
    session->tick(1);
    REQUIRE(session->context().postEvent(live.resolve("S").get(), "go", core::SFInt32{1}) == FieldWriteResult::Ok);
    session->tick(2);
    CHECK(title(*session) == "InvalidNodeExceptiontruefalse");
  }
}

TEST_CASE("browser services: createX3DFromURL calls back with the scene") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    auto session = start(engine, probe(R"(
        var got = [];
        function named(s, data) {
          got.push(data.tag + ':' + s.rootNodes.length + s.getNamedNode('In').translation.x);
          out = got.join();
        }
        function initialize() {
          got.push(Browser.createX3DFromURL('late.x3d', 'named', { tag: 'name' }));
          Browser.createX3DFromURL(new MFString('bad.x3d', 'late.x3d'),
                                   function (s) { got.push('f' + s.length); out = got.join(); });
        })"), &host);
    session->tick(0);
    CHECK(title(*session) == "");
    host.files["http://example.test/late.x3d"] = scene("<Transform DEF='In' translation='4 0 0'/><Group/>");
    session->tick(1);
    CHECK(title(*session) == ",name:24"); // join() writes the null result as nothing
    host.files["http://example.test/bad.x3d"] = "<X3D";
    session->tick(2);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == ",name:24,f2");
  }
}

TEST_CASE("browser services: a createX3DFromURL callback gets null when no url loads") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    host.files["http://example.test/bad.x3d"] = "<X3D";
    auto session = start(engine, probe(
        "function initialize() {"
        "  Browser.createX3DFromURL('bad.x3d', function (s, d) { out = String(s) + d; }, 7);"
        "  Browser.createX3DFromURL('bad.x3d', 'missing'); }"), &host);
    session->tick(0);
    session->tick(1);
    CHECK(title(*session) == "null7");
    CHECK(scriptLog(*session).find("no function missing") != std::string::npos);
  }
}

TEST_CASE("browser services: createX3DFromURL without a callback returns a scene that is ready") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    host.files["http://example.test/now.x3d"] = scene("<Group DEF='A'/><Group/>");
    host.files["http://example.test/bad.x3d"] = "<X3D";
    auto session = start(engine, probe(R"(
        function fails(url) {
          try { Browser.createX3DFromURL(url); return 'no'; }
          catch (e) { return e.name + (e.code == X3DException.SAI_URL_UNAVAILABLE); }
        }
        function initialize() {
          var s = Browser.createX3DFromURL(new MFString('bad.x3d', 'now.x3d'));
          out = [s.rootNodes.length, s.getNamedNode('A').equals(s[0]), fails('later.x3d'), fails('bad.x3d')].join();
        })"), &host);
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "2,true,URLUnavailableExceptiontrue,URLUnavailableExceptiontrue");
  }
}

TEST_CASE("browser services: createX3DFromString rejects text that is not X3D") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(R"JS(
        function code(text) {
          try { return Browser.createX3DFromString(text).length; }
          catch (e) { return e.code == X3DException.SAI_INVALID_X3D ? 'X' : String(e); }
        }
        function initialize() {
          out = [code('<Grupo/>'), code('<Group><Nope/></Group>'), code('Grupo { }'), code('Group { children Nope { } }'),
                 code("<Group sise='1'/>"), code('Group { sise 1 }'), code("<Transform translation='1 x 3'/>"),
                 code("<ProtoInstance name='Nope'/>"), code('Group { } }'),
                 code("<Group class='a' id='b'/>"), code('Group { } Transform { translation 1, 2, 3 }')].join();
        })JS"));
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "X,X,X,X,X,X,X,X,X,1,2");
  }
}

namespace {

// A clock-like PROTO: `on` starts a body peer, whose output comes back out.
const std::string kPulse = R"(
    <ProtoDeclare name='Pulse'><ProtoInterface>
      <field name='on' type='SFBool' accessType='inputOnly'/>
      <field name='size' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>
      <field name='label' type='SFString' accessType='initializeOnly' value='p'/>
      <field name='off' type='SFBool' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <Transform><IS><connect nodeField='translation' protoField='size'/></IS></Transform>
      <BooleanFilter DEF='F'><IS><connect nodeField='set_boolean' protoField='on'/>
        <connect nodeField='inputNegate' protoField='off'/></IS></BooleanFilter>
    </ProtoBody></ProtoDeclare>)";

} // namespace

TEST_CASE("browser services: a Script lists PROTO declarations and makes instances") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(R"JS(
        var made = [];
        function code(f) { try { f(); return 0; } catch (e) { return e.code; } }
        function initialize() {
          var s = Browser.currentScene, C = X3DConstants, d = s.protos[0], X = X3DException;
          var a = d.newInstance(), b = s.createProto('Pulse');
          a.size = new SFVec3f(4, 5, 6);
          s.addRootNode(a); s.addRootNode(b);
          s.updateNamedNode('A', a); s.updateNamedNode('B', b);
          s.addRoute(a, 'off', s.getNamedNode('Seen'), 'set_boolean');
          s.addRoute(s.getNamedNode('Go'), 'triggerTrue', a, 'on');
          out = [s.protos.length, s.externprotos.length, d.name, d.isExternProto, d.fields.length,
                 d.fields[1].name, d.fields[1].dataType == C.SFVec3f, d.fields[1].accessType == C.inputOutput,
                 d === s.getProtoDeclaration('Pulse'), a.getNodeName(), a.equals(b), b.size.y, a.label,
                 code(function () { s.getProtoDeclaration('No'); }) == X.SAI_INVALID_NAME,
                 code(function () { s.getExternProtoDeclaration('Pulse'); }) == X.SAI_INVALID_NAME,
                 code(function () { s.createProto('No'); }) == X.SAI_INVALID_NAME, d.loadState].join();
        })JS", kPulse + "<BooleanTrigger DEF='Go'/><BooleanFilter DEF='Seen'/>"));
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "1,0,Pulse,false,4,size,true,true,true,Pulse,false,2,p,true,true,true,");
    session->tick(1);
    auto &live = session->scene();
    const auto place = [&](const char *def) {
      return std::any_cast<core::SFVec3f>(findField(*live.resolve(def), "translation")->get(*live.resolve(def)));
    };
    CHECK(place("A").x == 4);
    CHECK(place("B").x == 1);
    // The ROUTEs reach the body peer of the instance.
    bool negated = false, seen = false;
    session->context().observe(live.resolve("Seen").get(), "inputFalse", [&](const X3DExecutionContext::FieldEvent &) { seen = true; });
    session->context().observe(live.resolve("Seen").get(), "inputNegate", [&](const X3DExecutionContext::FieldEvent &) { negated = true; });
    REQUIRE(session->context().postEvent(live.resolve("Go").get(), "set_triggerTime", core::SFTime{2}) == FieldWriteResult::Ok);
    session->tick(2);
    CHECK(seen);
    CHECK(negated);
  }
}

TEST_CASE("browser services: PROTO declarations move between scenes") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(R"JS(
        function code(f) { try { f(); return 0; } catch (e) { return e.code; } }
        function names(list) { var r = []; for (var i = 0; i < list.length; i++) r.push(list[i].name); return r.join('+'); }
        function initialize() {
          var s = Browser.currentScene, X = X3DException, r = [];
          var lib = Browser.createX3DFromString("PROTO Box2 [ inputOutput SFFloat w 2 ] { Transform { } } PROTO B [ ] { Group { } }");
          r.push(lib.rootNodes.length, names(lib.protos), lib.createProto('Box2').w);
          s.updateProtoDeclaration('Box2', lib.getProtoDeclaration('Box2'));
          s.updateProtoDeclaration('Crate', lib.protos[0]);
          r.push(names(s.protos), s.createProto('Crate').getNodeName());
          s.removeProtoDeclaration('Pulse');
          r.push(names(s.protos), code(function () { s.removeProtoDeclaration('Pulse'); }) == X.SAI_INVALID_NAME,
                 code(function () { s.updateProtoDeclaration('Box', lib.protos[0]); }) == X.SAI_INVALID_NAME,
                 code(function () { s.updateExternProtoDeclaration('E', lib.protos[0]); }) == X.SAI_INVALID_NODE,
                 code(function () { s.updateProtoDeclaration('E', {}); }) == X.SAI_INVALID_NODE);
          s.protos = [lib.protos[1]];
          lib.removeProtoDeclaration('B');
          r.push(names(s.protos), names(lib.protos));
          out = r.join();
        })JS", kPulse));
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "0,Box2+B,2,Pulse+Box2+Crate,Crate,Box2+Crate,true,true,true,true,B,Box2");
  }
}

TEST_CASE("browser services: an EXTERNPROTO loads when a Script asks") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    auto session = start(engine, probe(R"JS(
        var d, r = [];
        function state(d) {
          var C = X3DConstants, s = d.loadState;
          return s == C.NOT_STARTED_STATE ? 'new' : s == C.IN_PROGRESS_STATE ? 'loading' : s == C.COMPLETE_STATE ? 'ready'
              : s == C.FAILED_STATE ? 'failed' : String(s);
        }
        function tryIt() {
          try { return d.newInstance().size.z; } catch (e) { return e.name + (e.code == X3DException.SAI_INVALID_NODE); }
        }
        function initialize() {
          var s = Browser.currentScene; d = s.externprotos[0];
          r.push(s.protos.length, d.name, d.isExternProto, d.urls.length, state(d));
          d.loadNow(); r.push(state(d), tryIt()); out = r.join();
        }
        function prepareEvents() { ticks = ticks + 1; if (ticks == 2) { r.push(state(d), tryIt(), state(d)); out = r.join(); } }
        )JS", "<ExternProtoDeclare name='Pulse' url='\"lib.x3d#Pulse\"'>"
              "<field name='size' type='SFVec3f' accessType='inputOutput'/></ExternProtoDeclare>"), &host);
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "0,Pulse,true,1,new,loading,InvalidNodeExceptiontrue");
    host.files["http://example.test/lib.x3d"] = scene(kPulse); // the session has the base
    session->tick(1);
    CHECK(title(*session) == "0,Pulse,true,1,new,loading,InvalidNodeExceptiontrue,ready,3,ready");
  }
}

TEST_CASE("browser services: text a Script parses keeps its ROUTEs, Script fields and PROTO bodies") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    std::string text = R"JS(
        function initialize() {
          var made = Browser.createX3DFromString("PULSE" +
            "<BooleanTrigger DEF='Go'/><ProtoInstance name='Pulse' DEF='P'/><IntegerTrigger DEF='I' integerKey='5'/>" +
            "<Script DEF='In' directOutput='true'><field name='k' type='SFInt32' accessType='inputOutput' value='42'/>" +
            "<field name='got' type='SFInt32' accessType='outputOnly'/>" +
            "<![CDATA[ecmascript: function set_k(v) { got = v + 1; }]]" + "></Script><IntegerSequencer DEF='Q'/>" +
            "<ROUTE fromNode='Go' fromField='triggerTrue' toNode='P' toField='on'/>" +
            "<BooleanFilter DEF='N'/><ROUTE fromNode='P' fromField='off' toNode='N' toField='set_boolean'/>" +
            "<ROUTE fromNode='N' fromField='inputNegate' toNode='I' toField='set_boolean'/>" +
            "<ROUTE fromNode='I' fromField='triggerValue' toNode='In' toField='k'/>");
          out = [made.length, made.getNamedNode('In').k].join();
          for (var i = 0; i < made.length; i++) Browser.currentScene.addRootNode(made[i]);
          Browser.currentScene.updateNamedNode('Go', made.getNamedNode('Go'));
          Browser.currentScene.updateNamedNode('In', made.getNamedNode('In'));
        })JS";
    std::string pulse = kPulse;
    std::replace(pulse.begin(), pulse.end(), '\n', ' ');
    text.replace(text.find("PULSE"), 5, pulse);
    auto session = start(engine, probe(text));
    session->tick(0);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "6,42");
    auto &live = session->scene();
    int got = 0;
    session->context().observe(live.resolve("In").get(), "got",
                                        [&](const X3DExecutionContext::FieldEvent &e) { got = std::any_cast<core::SFInt32>(e.value); });
    REQUIRE(session->context().postEvent(live.resolve("Go").get(), "set_triggerTime", core::SFTime{1}) == FieldWriteResult::Ok);
    session->tick(1);
    CHECK(got == 6);
  }
}

TEST_CASE("browser services: a scene made from text imports, exports and loads EXTERNPROTOs") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    host.files["http://example.test/lib.x3d"] = scene(kPulse);
    host.files["http://example.test/bad.x3d"] = "no";
    host.files["http://example.test/sub/made.x3d"] =
        scene("<Inline DEF='Near' url='\"near.x3d\"'/><IMPORT inlineDEF='Near' importedDEF='N'/>");
    auto session = start(engine, probe(R"JS(
        var made, fetched, r = [];
        function code(f) { try { return String(f()); } catch (e) { return e.code == X3DException.SAI_INVALID_NAME ? 'none' : String(e); } }
        function initialize() {
          var s = Browser.currentScene;
          made = Browser.createX3DFromString("<ExternProtoDeclare name='Pulse' url='\"lib.x3d#Pulse\"'>" +
            "<field name='size' type='SFVec3f' accessType='inputOutput'/></ExternProtoDeclare>" +
            "<ExternProtoDeclare name='Gone' url='\"bad.x3d\"'/><ProtoInstance name='Gone'/>" +
            "<ProtoInstance name='Pulse' DEF='P'/><Inline DEF='In' url='\"part.x3d\"'/><Transform DEF='T'/>" +
            "<EXPORT localDEF='P' AS='Q'/><IMPORT inlineDEF='In' importedDEF='Arm' AS='A'/>" +
            "<ROUTE fromNode='A' fromField='translation' toNode='T' toField='translation'/>");
          r.push(made.getExportedNode('Q').size.z, code(function () { return made.getExportedNode('P'); }),
                 code(function () { return made.getImportedNode('A'); }));
          for (var i = 0; i < made.length; i++) s.addRootNode(made[i]);
          fetched = Browser.createX3DFromURL(new MFString('sub/made.x3d'));
          s.addRootNode(fetched[0]);
          out = r.join();
        }
        function prepareEvents() {
          ticks = ticks + 1;
          if (ticks == 3) made.getImportedNode('A').translation = new SFVec3f(0, 8, 0);
          if (ticks != 5) return;
          r.push(made.getNamedNode('T').translation.y, fetched.getImportedNode('N').translation.x,
                 code(function () { return Browser.currentScene.getImportedNode('A'); }));
          made.updateImportedNode(made.getNamedNode('In'), 'Arm', 'B');
          made.removeImportedNode('A');
          made.updateExportedNode('E', made.getNamedNode('T'));
          made.removeExportedNode('Q');
          r.push(made.getImportedNode('B').translation.y, code(function () { return made.getImportedNode('A'); }),
                 made.getExportedNode('E').translation.y, code(function () { return made.getExportedNode('Q'); }));
          out = r.join();
        }
        )JS"), &host);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "3,none,none");
    host.files["http://example.test/part.x3d"] = scene("<Transform DEF='Arm'/><EXPORT localDEF='Arm'/>");
    host.files["http://example.test/sub/near.x3d"] = scene("<Transform DEF='N' translation='4 0 0'/><EXPORT localDEF='N'/>");
    for (int now = 0; now < 7; ++now) session->tick(now);
    CAPTURE(scriptLog(*session));
    CHECK(title(*session) == "3,none,none,8,4,none,8,none,8,none");
  }
}

TEST_CASE("browser services: a Script that removes itself and returns from shutdown() leaves the tick its end") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    auto session = start(engine, R"(<TimeSensor DEF='TS' loop='true'/><WorldInfo DEF='W'/><Script DEF='S' directOutput='true'>
          <field name='tick' type='SFTime' accessType='inputOnly'/>
          <field name='w' type='SFNode' accessType='initializeOnly'><WorldInfo USE='W'/></field>
          <field name='self' type='SFNode' accessType='initializeOnly'><Script USE='S'/></field><![CDATA[ecmascript:
          function leave() { Browser.currentScene.removeRootNode(self); }
          function tick() { w.title = 'left'; leave(); }
          function initialize() { if (w.title) leave(); }
          function shutdown() { Browser.loadURL(new MFString('left'), new MFString()); Browser.currentScene.addRootNode(self); }
        ]]></Script><ROUTE fromNode='TS' fromField='time' toNode='S' toField='tick'/>)",
                         &host);
    session->tick(0);
    session->tick(1);
    const auto left = host.requests.size();
    CHECK(left > 1);
    CHECK(left < 100);
    session->tick(2); // goes on where the last tick stopped
    CHECK(host.requests.size() > left);
    CHECK(host.requests.size() < 200);
  }
}

TEST_CASE("browser services: a slow fetch leaves createX3DFromURL its time to parse") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    options.scripts.engines[0]->setCallBudget(std::chrono::seconds(1));
    options.scripts.sceneFactory = codec::makeStringSceneFactory();
    options.assetResolver = [](const std::string &, extract::AssetKind) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1100));
      const std::string text = "<X3D profile='Full' version='4.0'><Scene><Transform/></Scene></X3D>";
      return extract::AssetResult::makeReady({text.begin(), text.end()});
    };
    auto session = RuntimeSession::create(codec::parseDocument(scene(R"(<Group DEF='G'/><Script DEF='S' directOutput='true'>
          <field name='g' type='SFNode' accessType='initializeOnly'><Group USE='G'/></field><![CDATA[ecmascript:
          function initialize() { Browser.createX3DFromURL(new MFString('a.x3d'), g, 'set_children'); }]]></Script>)")),
                                          options);
    session->tick(0);
    session->tick(1);
    CAPTURE(scriptLog(*session));
    CHECK(session->childNodes(session->scene().resolve("G").get(), "children").size() == 1);
  }
}

TEST_CASE("browser services: a world that closes starts no Script that a shutdown() adds") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, R"(<WorldInfo DEF='W' title='-'/><ProtoDeclare name='Again'><ProtoBody>
          <Script directOutput='true'><![CDATA[ecmascript:
            var S = Browser.currentScene, W = S.getNamedNode('W');
            function initialize() { W.title += 'i'; }
            function shutdown() { W.title += 's'; if (W.title.length < 40) S.addRootNode(S.createProto('Again')); }
          ]]></Script></ProtoBody></ProtoDeclare><ProtoInstance name='Again'/>)");
    session->tick(0);
    REQUIRE(title(*session) == "-i");
    const auto info = std::dynamic_pointer_cast<nodes::WorldInfo>(session->scene().resolve("W"));
    session.reset();
    CHECK(info->getTitle() == "-is");
  }
}

TEST_CASE("browser services: instances a Script drops leave nothing for later nodes") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, "<WorldInfo DEF='W'/>" + kPulse + R"(<Script DEF='S' directOutput='true'><![CDATA[ecmascript:
          function initialize() { for (var i = 0; i < 50; i++) Browser.currentScene.createProto('Pulse'); }]]></Script>)");
    session->tick(0);
    auto &live = session->scene();
    CHECK(live.runtimeInstances.size() == 50);
    CHECK(live.pendingProtoPeers.size() == 50);
    CHECK(live.protoPeerNodes.empty());
  }
}

TEST_CASE("browser services: rootNodes is writable and a made scene knows its DEF names") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, R"(<WorldInfo DEF='W'/><Transform DEF='T'/><Transform DEF='U'/>
      <Script DEF='S' directOutput='true'>
        <field name='go' type='SFInt32' accessType='inputOnly'/>
        <field name='t' type='SFNode' accessType='initializeOnly'><Transform USE='T'/></field>
        <field name='w' type='SFNode' accessType='initializeOnly'><WorldInfo USE='W'/></field>
        <![CDATA[ecmascript:
          function code(f) { try { f(); return 0; } catch (e) { return e.code; } }
          function go(v) {
            var s = Browser.currentScene, r = s.rootNodes;
            if (v == 1) {
              var made = Browser.createX3DFromString("<Group DEF='G'><Transform DEF='In' translation='7 0 0'/></Group>");
              var inner = made.getNamedNode('In');
              made.updateNamedNode('Also', inner);
              made.removeNamedNode('In');
              w.title = [inner.translation.x, made.getNamedNode('Also').equals(inner),
                         made.getNamedNode('G').equals(made.rootNodes[0]), inner.equals(t),
                         t.equals(s.getNamedNode('T')), t.equals(null),
                         code(function () { made.getNamedNode('In'); }) == X3DException.SAI_INVALID_NAME,
                         code(function () { Browser.createX3DFromString('<X3D'); }) == X3DException.SAI_INVALID_X3D,
                         Browser.createX3DFromString("<X3D profile='Full' version='4.0'><Scene/></X3D>").rootNodes.length].join();
              s.rootNodes = new MFNode(r[3], made.rootNodes[0], t, r[0]);
            }
            if (v == 2) w.title = code(function () { s.rootNodes = new MFNode(null); }) == X3DException.SAI_INVALID_NODE;
          }
        ]]></Script>)");
    session->tick(0);
    const auto script = session->scene().resolve("S");
    auto &roots = session->scene().rootNodes;
    REQUIRE(roots.size() == 4);
    const auto before = roots;
    REQUIRE(session->context().postEvent(script.get(), "go", core::SFInt32{1}) == FieldWriteResult::Ok);
    session->tick(1);
    CHECK(title(*session) == "7,true,true,false,true,false,true,true,0");
    REQUIRE(roots.size() == 4);
    CHECK(roots[0] == before[3]);
    CHECK(roots[1]->nodeTypeName() == "Group");
    CHECK(roots[2] == before[1]);
    CHECK(roots[3] == before[0]);
    CHECK(session->context().sceneNodes().count(roots[1].get()) == 1);
    CHECK(session->context().sceneNodes().count(before[2].get()) == 0);
    REQUIRE(session->context().postEvent(script.get(), "go", core::SFInt32{2}) == FieldWriteResult::Ok);
    session->tick(2);
    CHECK(title(*session) == "true");
    CHECK(roots.size() == 4);
  }
}

TEST_CASE("browser services: the description is one text for every Script and the host") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, probe(
        "function initialize() { Browser.setDescription('first'); Browser.description += ', second'; }") +
        "<WorldInfo DEF='W2'/><Script DEF='S2'><field name='out' type='SFString' accessType='outputOnly'/>"
        "<![CDATA[ecmascript:function initialize() { out = Browser.description + '|' + Browser.getDescription(); }]]></Script>"
        "<ROUTE fromNode='S2' fromField='out' toNode='W' toField='title'/>");
    session->tick(0);
    CHECK(session->context().browser().description() == "first, second");
    CHECK(title(*session) == "first, second|first, second");

    CHECK_THROWS_AS(session->context().browser().setDescription(std::string(BrowserState::kMaxDescription + 1, 'x')),
                    std::length_error);
    CHECK(session->context().browser().description() == "first, second");
  }
}

namespace {
const char *const kThreeViews = "<Viewpoint DEF='A' description='a'/><Viewpoint DEF='B' description='b'/>"
                                "<Viewpoint DEF='C' description='c'/>";
std::string bound(RuntimeSession &session) {
  const auto *vp = session.context().boundViewpoint();
  return vp ? vp->getDEF() : "";
}
} // namespace

TEST_CASE("browser services: changeViewpoint steps through the viewpoints without growing the stack") {
  const struct {
    const char *code, *expected;
  } cases[] = {
      {"Browser.nextViewpoint();", "B"},
      {"Browser.nextViewpoint(); Browser.nextViewpoint();", "C"},
      {"Browser.previousViewpoint();", "C"},
      {"Browser.lastViewpoint(); Browser.nextViewpoint(0);", "A"},
      {"Browser.changeViewpoint('Last'); Browser.changeViewpoint('PREVIOUS', 0);", "B"},
      {"Browser.changeViewpoint('Last'); Browser.changeViewpoint('First', -1);", "A"},
  };
  for (const auto &engine : engines())
    for (const auto &c : cases) {
      CAPTURE(engine.name);
      CAPTURE(c.code);
      auto session = start(engine, kThreeViews + probe("function initialize() {" + std::string(c.code) + "}"));
      session->tick(0);
      CHECK(bound(*session) == c.expected);
      // 19775-2 6.3.23: the old viewpoint left the stack when the new one was bound.
      if (bound(*session) != "A") {
        auto vp = session->scene().resolve(c.expected);
        session->context().postEvent(vp.get(), "set_bind", core::SFBool{false});
        session->tick(1);
        CHECK(bound(*session) == "");
      }
    }
}

TEST_CASE("browser services: changeViewpoint refuses an unknown action and layer") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, kThreeViews + probe(
        "function code(f) { try { f(); return 0; } catch (e) { return e.code; } }"
        "function initialize() { var X = X3DException; out = ["
        "code(function () { Browser.nextViewpoint(7); }) === X.SAI_INVALID_OPERATION_TIMING,"
        "code(function () { Browser.nextViewpoint('no'); }) === X.SAI_INVALID_OPERATION_TIMING,"
        "code(function () { Browser.changeViewpoint('sideways'); }) === X.SAI_INSUFFICIENT_CAPABILITY].join(); }"));
    session->tick(0);
    CHECK(title(*session) == "true,true,true");
    CHECK(bound(*session) == "A");
  }
}

TEST_CASE("browser services: rendering and browser properties") {
  const std::string code =
      "function list(o) { var s = []; for (var k in o) s.push(k + '=' + typeof o[k] + ':' + o[k]); return s.join(' '); }"
      "function initialize() { out = list(Browser.renderingProperties) + '|' + Browser.getRenderingProperty('TextureUnits') +"
      "  '|' + typeof Browser.getRenderingProperty('TextureUnits') + '|' + Browser.getRenderingProperty('toString') +"
      "  '|' + Browser.browserProperties.EXTERNAL_INTERACTIONS + Browser.getBrowserProperties().XML_ENCODING +"
      "  Browser.getBrowserProperty('PROTOTYPE_CREATE'); }";
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto none = start(engine, probe(code));
    none->tick(0);
    CHECK(title(*none) == "|undefined|undefined|undefined|falsetruetrue");

    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    RenderingProperties drawn;
    drawn.maxTextureWidth = 4096;
    drawn.maxTextureHeight = 2048;
    drawn.textureUnits = 16;
    drawn.antialiased = true;
    drawn.colorDepth = 32;
    drawn.textureMemory = 512.5f;
    options.browser.setRenderingProperties(drawn);
    auto session = RuntimeSession::create(codec::parseDocument(scene(probe(code))), options);
    session->tick(0);
    CHECK(title(*session) == "Shading=string:Phong MaxTextureSize=string:4096x2048 TextureUnits=number:16 "
                             "AntiAliased=boolean:true ColorDepth=number:32 TextureMemory=number:512.5"
                             "|16|string|undefined|falsetruetrue");
  }
}

TEST_CASE("browser services: a Script changes only the options the host honours") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    SessionOptions options;
    options.scripts.engines.push_back(engine.make());
    CHECK(options.browser.offerOption("TextureQuality", "HIGH"));
    CHECK(options.browser.offerOption("MotionBlur", "false"));
    CHECK_FALSE(options.browser.offerOption("TextureQuality", "Best"));
    CHECK_FALSE(options.browser.offerOption("Sparkles", "TRUE"));
    auto session = RuntimeSession::create(codec::parseDocument(scene(probe(
        "function initialize() { var B = Browser; out = [B.getBrowserOption('TextureQuality'),"
        "B.setBrowserOption('TextureQuality', 'low'), B.getBrowserOption('TextureQuality'),"
        "B.setBrowserOption('TextureQuality', 'best'), B.getBrowserOption('MotionBlur'),"
        "B.setBrowserOption('MotionBlur', true), B.getBrowserOption('MotionBlur'),"
        "B.setBrowserOption('Shading', 'Flat'), B.getBrowserOption('Shading'),"
        "B.setBrowserOption('Sparkles', true)].join(); }"))), options);
    session->tick(0);
    CHECK(title(*session) == "High,true,Low,false,false,true,true,false,,false");
    CHECK(session->context().browser().option("TextureQuality") == "Low");
    CHECK(session->context().browser().option("MotionBlur") == "TRUE");
    CHECK_FALSE(session->context().browser().option("Shading"));
  }
}

TEST_CASE("browser services: a Script sets PrimitiveQuality in every host") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine, "<Shape><Sphere/></Shape>" + probe(
        "function initialize() { var B = Browser; out = [B.getBrowserOption('PrimitiveQuality'),"
        "B.setBrowserOption('PrimitiveQuality', 'LOW'), B.getBrowserOption('PrimitiveQuality'),"
        "B.setBrowserOption('PrimitiveQuality', 'Best')].join(); }"));
    const auto vertices = [&] {
      const auto items = session->fullSnapshot().added;
      return session->extractor().item(items.at(0)).mesh->positions.size();
    };
    session->tick(0);
    CHECK(title(*session) == "Medium,true,Low,false");
    const auto low = vertices();
    CHECK(session->context().browser().setOption("PrimitiveQuality", "Medium"));
    CHECK(low < vertices());
  }
}

TEST_CASE("browser services: EnableInlineViewpoints takes an Inline's viewpoints off the list") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    Host host;
    host.files["http://example.test/more.x3d"] =
        scene("<Viewpoint DEF='I' description='inline'/>");
    auto session = start(engine, kThreeViews + std::string("<Inline url='\"more.x3d\"'/>") + probe(
        "function initialize() { out = String(Browser.getBrowserOption('EnableInlineViewpoints')); }"), &host);
    session->tick(0);
    CHECK(title(*session) == "true");
    CHECK(session->context().viewpoints().size() == 4);
    CHECK(session->context().stepViewpoint(X3DExecutionContext::ViewpointStep::Last));
    session->tick(0.5);
    CHECK(bound(*session) == "I");
    CHECK(session->context().browser().setOption("EnableInlineViewpoints", "FALSE"));
    CHECK(session->context().viewpoints().size() == 3);
    CHECK(session->context().stepViewpoint(X3DExecutionContext::ViewpointStep::Last));
    session->tick(1);
    CHECK(bound(*session) == "C");
  }
}

TEST_CASE("a Script that adds a node and a ROUTE back to itself on each event lets the tick end") {
  // One event per field and timestamp does not end these: each event comes from a new node.
  const std::string viaSensor =
      "var s = Browser.currentScene.createNode('TimeSensor'); s.cycleInterval = 100;"
      "Browser.addRoute(s, 'fraction_changed', self, 'go'); Browser.currentScene.addRootNode(s);";
  const std::string viaWrite =
      "var s = Browser.currentScene.createNode('Transform');"
      "Browser.addRoute(s, 'visible_changed', self, 'on'); s.visible = false;";
  for (const auto &engine : engines()) {
    for (const auto &code : {viaSensor, viaWrite}) {
      CAPTURE(engine.name);
      CAPTURE(code);
      const Engine quick{engine.name, [&] {
                           auto made = engine.make();
                           made->setCallBudget(std::chrono::milliseconds(200));
                           return made;
                         }};
      auto session = start(quick, "<Script DEF='S' directOutput='true' mustEvaluate='true'>"
                                  "<field name='self' type='SFNode' accessType='initializeOnly'><Script USE='S'/></field>"
                                  "<field name='go' type='SFFloat' accessType='inputOnly'/>"
                                  "<field name='on' type='SFBool' accessType='inputOnly'/>"
                                  "<![CDATA[ecmascript:"
                                  "function initialize() { more(); } function go() { more(); } function on() { more(); }"
                                  "function more() { " + code + " }]]></Script>");
      session->tick(1); // returns
      session->tick(2);
      const auto script = std::dynamic_pointer_cast<nodes::Script>(session->scene().resolve("S"));
      REQUIRE(script);
      CHECK(session->scripts()->saiFor(script.get())->log().find(
                "event functions used 200 ms of one tick; the other events wait for the next\n") != std::string::npos);
    }
  }
}

TEST_CASE("browser services: an output that is not sent is named in the log") {
  // ISO/IEC 19777-1 4.3.5.3: of several calls in one timestamp, only the
  // first event of an output field is sent.
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    auto session = start(engine,
        "<WorldInfo DEF='W'/><IntegerTrigger DEF='K'/>"
        "<Script DEF='S'>"
        "<field name='a' type='SFInt32' accessType='inputOnly'/>"
        "<field name='b' type='SFInt32' accessType='inputOnly'/>"
        "<field name='count' type='SFInt32' accessType='outputOnly'/>"
        "<field name='on' type='SFBool' accessType='outputOnly'/>"
        "<field name='kept' type='SFInt32' accessType='inputOutput' value='0'/>"
        "<field name='alone' type='SFInt32' accessType='inputOutput' value='0'/>"
        "<field name='text' type='SFString' accessType='outputOnly'/>"
        "<field name='list' type='MFFloat' accessType='outputOnly'/>"
        "<![CDATA[ecmascript: var n = 0;"
        " function add() { n++; count = n; on = true; kept = n; alone = n; list = new MFFloat(n, 7.5); text = n + '\\n' + Array(100).join('x'); }"
        " function a() { add(); } function b() { add(); }]]></Script>"
        "<ROUTE fromNode='S' fromField='kept' toNode='K' toField='integerKey'/>");
    auto *script = dynamic_cast<nodes::Script *>(session->scene().resolve("S").get());
    REQUIRE(script);
    const auto &log = session->scripts()->saiFor(script)->log();
    const auto send = [&](const char *field) { session->context().postEvent(script, field, std::any(core::SFInt32{1})); };
    send("a");
    session->tick(1);
    CHECK(log.empty());
    send("a");
    send("b");
    session->tick(2);
    CAPTURE(log);
    CHECK(log.find("count: the later value 3 is dropped, because a field sends one event per timestamp and this one sent 2") !=
          std::string::npos);
    CHECK(log.find("kept: the later value 3 is stored but goes to no ROUTE") != std::string::npos);
    CHECK(log.find("text: the later value 3 xx") != std::string::npos);
    CHECK(log.find("list: a later value is dropped, because a field sends one event per timestamp and this one had its event") !=
          std::string::npos);
    CHECK(log.find("7.5") == std::string::npos); // a list can be long
    CHECK(log.find("on:") == std::string::npos);    // sent with the same value
    CHECK(log.find("alone:") == std::string::npos); // no ROUTE misses it
    CHECK(std::ranges::count(log, '\n') == 4);
    CHECK(log.size() < 1200);
    auto key = std::dynamic_pointer_cast<nodes::IntegerTrigger>(session->scene().resolve("K"));
    CHECK(key->getIntegerKey() == 2);
    const auto size = log.size();
    send("a");
    send("b");
    session->tick(3);
    CHECK(log.size() == size);
  }
}

TEST_CASE("browser services: a Script that changes the value it was sent is told that its ROUTEs miss it") {
  for (const auto &engine : engines()) {
    CAPTURE(engine.name);
    const auto run = [&](const std::string &handler) {
      auto session = start(engine,
          "<IntegerTrigger DEF='K'/><IntegerTrigger DEF='In'/><Script DEF='S'>"
          "<field name='level' type='SFInt32' accessType='inputOutput' value='0'/>"
          "<![CDATA[ecmascript: function set_level(v) { " + handler + " }]]></Script>"
          "<ROUTE fromNode='S' fromField='level' toNode='K' toField='integerKey'/>");
      auto *script = dynamic_cast<nodes::Script *>(session->scene().resolve("S").get());
      session->context().postEvent(script, "level", std::any(core::SFInt32{12}));
      session->tick(1);
      session->context().postEvent(script, "level", std::any(core::SFInt32{4}));
      session->context().postEvent(script, "level", std::any(core::SFInt32{5}));
      session->tick(2);
      return session->scripts()->saiFor(script)->log();
    };
    CHECK(run("if (v > 10) level = 10;").find("level: the later value 10 is stored but goes to no ROUTE") == 0);
    CHECK(run("").empty()); // the host's own second event is not the Script's
  }
}
