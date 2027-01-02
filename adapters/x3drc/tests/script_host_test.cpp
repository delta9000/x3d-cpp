// Smoke tests for external Script hosts over the X3DRC wire: a real JVM runs
// each Script program, written against org.web3d.x3d.sai, and the runtime
// blocks in the cascade on it. Built when CMake finds Java 17+.
#include "doctest/doctest.h"

#include "harness.hpp"
#include "version_link.hpp"
#include "x3drc/script_host.hpp"

#include <x3d/sdk.hpp>

#include <QuickJsBackend.hpp>
#include <x3d/nodes/Group.hpp>
#include <FieldRead.hpp>
#include <io/file/FileResolver.hpp>
#include <ScriptSystem.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <iterator>
#include <memory>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

using namespace x3d;
using namespace x3d::core;
using x3d::x3drc::ProxyScriptEngine;
using x3d::x3drc::ScriptHostLink;
using x3d::x3drc::ScriptHostOptions;
using x3drc_test::waitUntil;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

namespace {

// Hold reads from the real JVM until the test has checked the busy path.
struct HeldReplies final : ScriptHostLink {
  std::unique_ptr<ScriptHostLink> process;
  const bool &held;

  HeldReplies(const std::vector<std::string> &command, const bool &hold)
      : process(x3d::x3drc::makeProcessLink(command)), held(hold) {}

  bool open(std::string &error) override { return process->open(error); }
  Io write(std::string_view bytes, Clock::time_point deadline) override { return process->write(bytes, deadline); }
  Io read(std::string &into, Clock::time_point deadline) override {
    if (!held) return process->read(into, deadline);
    std::this_thread::sleep_until(deadline);
    return Io::Timeout;
  }
  std::string close(bool kill) override { return process->close(kill); }
};

/// Script url entries that are files resolve against the scene class directory.
const runtime::extract::AssetResolver resolve = runtime::io::file::makeFileResolver(X3DRC_SCENE_CLASSES);

/// The per-call budget of a Script that is meant to finish. A handler's first
/// call loads classes, which takes seconds when the machine is busy; tests of
/// the budget itself pass their own.
constexpr milliseconds kGenerousBudget{30000};

/// One scene, one ScriptSystem with two engines: the external JVM first, then
/// QuickJS for ECMAScript. Each Script runs on the engine that loads the first
/// usable entry of its url.
struct World {
  std::unique_ptr<sdk::RuntimeSession> rt;
  std::shared_ptr<ProxyScriptEngine> engine;
  std::shared_ptr<runtime::QuickJsBackend> ecma = std::make_shared<runtime::QuickJsBackend>();
  std::shared_ptr<runtime::ScriptSystem> scripts;
  std::vector<std::string> log;

  explicit World(const std::string &body, const std::function<void(ScriptHostOptions &)> &tune = {},
                 milliseconds budget = kGenerousBudget, const std::string &baseUrl = "") {
    const std::string doc = "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
    // A scene with a base directory loads its Inlines from there.
    rt = sdk::RuntimeSession::create(sdk::parseDocument(doc, sdk::Encoding::XML, baseUrl, codec::localFileProtoResolver,
                                                        codec::localFileInlineResolver, baseUrl));
    ScriptHostOptions o;
    o.command = x3drc::javaHostCommand({X3DRC_JAVA_HOST_JAR, X3DRC_TEST_CLASSES});
    o.command[0] = X3DRC_JAVA;
    o.scene = &rt->scene();
    o.document = &rt->document();
    o.resolver = resolve;
    o.log = [this](const std::string &line) { log.push_back(line); };
    if (tune) tune(o);
    engine = std::make_shared<ProxyScriptEngine>(o);
    engine->setCallBudget(budget);
    scripts = std::make_shared<runtime::ScriptSystem>(engine, "x3d-cpp", "4.0", resolve);
    scripts->addEngine(ecma);
    scripts->setScene(&rt->scene());
    scripts->setSceneFactory(codec::makeStringSceneFactory());
    sdk::forEachNode(rt->scene(), [&](nodes::X3DNode *n) {
      if (dynamic_cast<nodes::Script *>(n)) scripts->attach(n, rt->context());
    });
    rt->context().addScriptSystem(scripts);
  }

  nodes::X3DNode *node(const std::string &def) { return rt->scene().defs.at(def).get(); }

  /// The engine running Script `def`: "java", "ecmascript" or "none".
  std::string engineOf(const std::string &def) {
    runtime::ScriptEngine *e = scripts->engineFor(dynamic_cast<nodes::Script *>(node(def)));
    return e == engine.get() ? "java" : e == ecma.get() ? "ecmascript" : "none";
  }

  SFVec3f translation(const std::string &def) {
    return std::any_cast<SFVec3f>(runtime::findField(*node(def), "translation")->get(*node(def)));
  }

  /// Read a Script field through the runtime SAI.
  template <class T> T scriptField(const std::string &def, const std::string &field) {
    auto *s = dynamic_cast<nodes::Script *>(node(def));
    return std::any_cast<T>(scripts->saiFor(s)->getField(s, field));
  }

  void set(const std::string &def, SFVec3f v) { rt->context().postEvent(node(def), "set_translation", std::any(v)); }

  bool logged(const std::string &text) const {
    return std::any_of(log.begin(), log.end(), [&](const std::string &l) { return l.find(text) != std::string::npos; });
  }

  /// Tick at `t` and return the wall time it took, in seconds.
  double tick(double t) {
    const auto t0 = Clock::now();
    rt->tick(t);
    return std::chrono::duration<double>(Clock::now() - t0).count();
  }
};

bool near(const SFVec3f &v, float x, float y, float z) {
  return std::abs(v.x - x) < 1e-6f && std::abs(v.y - y) < 1e-6f && std::abs(v.z - z) < 1e-6f;
}

std::string script(const std::string &def, const std::string &url, const std::string &fields, bool directOutput = false,
                   bool mustEvaluate = false) {
  return "<Script DEF='" + def + "' url='\"" + url + "\"'" + (directOutput ? " directOutput='true'" : "") +
         (mustEvaluate ? " mustEvaluate='true'" : "") + ">" + fields + "</Script>";
}

/// A Script whose url lists `urls` in order. Entries must not hold quotes.
std::string scriptUrls(const std::string &def, const std::vector<std::string> &urls, const std::string &fields) {
  std::string url;
  for (const auto &u : urls) url += (url.empty() ? "\"" : " \"") + u + "\"";
  return "<Script DEF='" + def + "' url='" + url + "'>" + fields + "</Script>";
}

std::string field(const std::string &name, const std::string &type, const std::string &access,
                  const std::string &value = "") {
  return "<field name='" + name + "' type='" + type + "' accessType='" + access + "'" +
         (value.empty() ? std::string() : " value='" + value + "'") + "/>";
}

const std::string kVecIO = field("set_in", "SFVec3f", "inputOnly") + field("out", "SFVec3f", "outputOnly");

std::string route(const std::string &a, const std::string &af, const std::string &b, const std::string &bf) {
  return "<ROUTE fromNode='" + a + "' fromField='" + af + "' toNode='" + b + "' toField='" + bf + "'/>";
}

double percentile(std::vector<double> v, double p) {
  std::sort(v.begin(), v.end());
  return v[static_cast<std::size_t>(p * static_cast<double>(v.size() - 1))];
}

} // namespace

TEST_CASE("external Java Scripts chain inside one cascade at one timestamp") {
  for (bool eager : {false, true}) {
    CAPTURE(eager);
    // Source -> Adder (JVM) -> Doubler (JVM) -> Sink in one tick.
    World w("<Transform DEF='Source'/><Transform DEF='Sink'/>" +
            script("A", "java:Adder",
                   kVecIO + field("stamp", "SFTime", "inputOutput", "0") + field("count", "SFInt32", "inputOutput", "0"),
                   false, eager) +
            script("D", "java:Doubler", kVecIO + field("stamp", "SFTime", "inputOutput", "0"), false, eager) +
            route("Source", "translation_changed", "A", "set_in") + route("A", "out", "D", "set_in") +
            route("D", "out", "Sink", "set_translation"));
    REQUIRE(w.engine->hostAlive());

    w.set("Source", SFVec3f{1, 2, 3});
    w.rt->tick(1.5);
    CHECK(near(w.translation("Sink"), 4, 4, 6));
    CHECK(w.scriptField<SFTime>("A", "stamp") == 1.5);
    CHECK(w.scriptField<SFTime>("D", "stamp") == 1.5);
    // eventsProcessed ran in the same tick and its output landed.
    CHECK(w.scriptField<SFInt32>("A", "count") == 1);

    w.set("Source", SFVec3f{0, 0, 0});
    w.rt->tick(1.6);
    CHECK(near(w.translation("Sink"), 2, 0, 0));
    CHECK(w.scriptField<SFTime>("D", "stamp") == doctest::Approx(1.6));
    CHECK(w.log.empty());
  }
}

TEST_CASE("Full profile runs Java and ECMAScript at 25 Script fields per access type") {
  std::string interface;
  for (const std::string access : {"initializeOnly", "inputOnly", "outputOnly", "inputOutput"})
    for (int index = 1; index < 25; ++index)
      interface += field(access + std::to_string(index), "SFVec3f", access);
  interface += field("boundaryInitial", "SFVec3f", "initializeOnly", "2 0 0") +
               field("boundaryInput", "SFVec3f", "inputOnly") +
               field("boundaryOutput", "SFVec3f", "outputOnly") +
               field("boundaryState", "SFVec3f", "inputOutput", "3 0 0");
  const std::string ecma = "ecmascript:function boundaryInput(v) { boundaryOutput = "
      "new SFVec3f(v.x + boundaryInitial.x + boundaryState.x, v.y, v.z); }";
  World world("<Transform DEF='Driver'/><Transform DEF='StateInput'/>"
              "<Transform DEF='FromJava'/><Transform DEF='FromEcma'/>" +
              script("Java", "java:WideFields", interface) + script("Ecma", ecma, interface) +
              route("Driver", "translation_changed", "Java", "boundaryInput") +
              route("Driver", "translation_changed", "Ecma", "boundaryInput") +
              route("StateInput", "translation_changed", "Java", "set_boundaryState") +
              route("StateInput", "translation_changed", "Ecma", "set_boundaryState") +
              route("Java", "boundaryOutput", "FromJava", "set_translation") +
              route("Ecma", "boundaryOutput", "FromEcma", "set_translation"));
  REQUIRE(world.engineOf("Java") == "java");
  REQUIRE(world.engineOf("Ecma") == "ecmascript");
  world.set("Driver", SFVec3f{1, 4, 5});
  world.rt->tick(1.0);
  CHECK(near(world.translation("FromJava"), 6, 4, 5));
  CHECK(near(world.translation("FromEcma"), 6, 4, 5));
  world.set("StateInput", SFVec3f{7, 0, 0});
  world.rt->tick(2.0);
  world.set("Driver", SFVec3f{2, 4, 5});
  world.rt->tick(3.0);
  CHECK(near(world.translation("FromJava"), 11, 4, 5));
  CHECK(near(world.translation("FromEcma"), 11, 4, 5));
}

TEST_CASE("prototype interface events reach a Java Script and return to the scene") {
  const std::string protoFields = field("input", "SFVec3f", "inputOnly") +
                                  field("result", "SFVec3f", "outputOnly");
  const std::string workerFields = kVecIO + field("stamp", "SFTime", "outputOnly") +
      "<IS><connect nodeField='set_in' protoField='input'/>"
      "<connect nodeField='out' protoField='result'/></IS>";
  const std::string body = "<ProtoDeclare name='Processor'><ProtoInterface>" + protoFields +
      "</ProtoInterface><ProtoBody><Group/>" + script("Worker", "java:Doubler", workerFields, false, true) +
      "</ProtoBody></ProtoDeclare>"
      "<Transform DEF='Source'/><ProtoInstance name='Processor' DEF='Process'/><Transform DEF='Sink'/>" +
      route("Source", "translation_changed", "Process", "input") +
      route("Process", "result", "Sink", "set_translation");
  World world(body);
  world.set("Source", SFVec3f{1, 2, -3});
  world.rt->tick(1.0);
  CHECK(near(world.translation("Sink"), 2, 4, -6));
  world.set("Source", SFVec3f{-4, 0, 2});
  world.rt->tick(2.0);
  CHECK(near(world.translation("Sink"), -8, 0, 4));
}

TEST_CASE("nested calls read the live cascade and keep the directOutput gate") {
  const std::string fields = kVecIO + field("writeStatus", "SFString", "inputOutput", "-") +
                             field("routeStatus", "SFString", "inputOutput", "-") +
                             field("routeTypeStatus", "SFString", "inputOutput", "-") +
                             field("missingStatus", "SFString", "inputOutput", "-") +
                             field("escalateStatus", "SFString", "inputOutput", "-");
  const std::string scene = "<Transform DEF='Probe'/><Transform DEF='Target'/><Transform DEF='Follower'/>"
                            "<Transform DEF='Seen'/>";
  const std::string routes =
      route("Probe", "translation_changed", "P", "set_in") + route("P", "out", "Seen", "set_translation");

  for (bool eager : {false, true}) {
    CAPTURE(eager);
    {
      // directOutput FALSE: reads work; writes, routes and self-escalation are refused.
      World w(scene + script("P", "java:Prober", fields, false, eager) + routes);
      w.set("Probe", SFVec3f{5, 6, 7});
      w.rt->tick(1.0);
      // The nested read saw the value written earlier in this same cascade.
      CHECK(near(w.translation("Seen"), 5, 6, 7));
      CHECK(w.scriptField<SFString>("P", "writeStatus") == "InvalidWritableFieldException");
      CHECK(w.scriptField<SFString>("P", "routeStatus") == "InvalidWritableFieldException");
      CHECK(w.scriptField<SFString>("P", "missingStatus") == "InvalidNodeException");
      CHECK(w.scriptField<SFString>("P", "escalateStatus") == "InvalidWritableFieldException");
      auto *p = dynamic_cast<nodes::Script *>(w.node("P"));
      CHECK_FALSE(p->getDirectOutput());
      CHECK(near(w.translation("Target"), 0, 0, 0));
      CHECK(w.scripts->saiFor(p)->log().find("probed at 1.0 in x3d-cpp") != std::string::npos);
    }
    {
      // directOutput TRUE: the write lands and the new ROUTE carries later events.
      World w(scene + script("P", "java:Prober", fields, true, eager) + routes);
      w.set("Probe", SFVec3f{5, 6, 7});
      w.rt->tick(1.0);
      CHECK(w.scriptField<SFString>("P", "writeStatus") == "ok");
      CHECK(w.scriptField<SFString>("P", "routeStatus") == "ok");
      CHECK(w.scriptField<SFString>("P", "routeTypeStatus") == "InvalidRouteException");
      CHECK(w.rt->context().graph().routeCount() == 3);
      CHECK(w.scriptField<SFString>("P", "escalateStatus") == "InvalidWritableFieldException");
      CHECK(near(w.translation("Target"), 7, 8, 9));
      w.set("Probe", SFVec3f{1, 1, 1});
      w.rt->tick(2.0);
      CHECK(near(w.translation("Follower"), 1, 1, 1));
    }
  }
}

/// "name=value;" entries of a Browsing report.
std::map<std::string, std::string> entries(const std::string &report) {
  std::map<std::string, std::string> out;
  std::size_t at = 0;
  while (at < report.size()) {
    const auto semi = report.find(';', at);
    const std::string e = report.substr(at, semi - at);
    const auto eq = e.find('=');
    out[e.substr(0, eq)] = e.substr(eq + 1);
    at = semi == std::string::npos ? report.size() : semi + 1;
  }
  return out;
}

TEST_CASE("the Java Browser, execution context and scene services reach the running scene") {
  const auto dir = std::filesystem::temp_directory_path() / "x3drc-browsing-test";
  std::filesystem::create_directories(dir);
  const std::string base = dir.string() + "/";
  std::ofstream(dir / "inlined.x3d") << "<X3D profile='Interchange' version='4.0'><Scene><Transform DEF='In'/>"
                            "<EXPORT localDEF='In' AS='Out'/></Scene></X3D>";
  const std::string fields = kVecIO + field("report", "SFString", "inputOutput", "-") +
                             field("m", "SFMatrix3f", "inputOutput") + field("quads", "MFVec4f", "inputOutput") +
                             field("pics", "MFImage", "inputOutput");
  const std::string scene =
      "<ProtoDeclare name='Thing'><ProtoInterface>"
      "<field name='size' type='SFFloat' accessType='inputOutput' value='1'/>"
      "<field name='translation' type='SFColor' accessType='inputOutput' value='0 1 0'/></ProtoInterface>"
      "<ProtoBody><Transform translation='1 2 3'/></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='Thing' DEF='Relay'/>"
      "<ExternProtoDeclare name='Far' url='\"far.x3d\"'>"
      "<field name='x' type='SFInt32' accessType='inputOutput'/></ExternProtoDeclare>"
      "<Viewpoint DEF='V1' description='one'/><Viewpoint DEF='V2' description='two'/>"
      "<DirectionalLight DEF='ColorSink'/>"
      "<ROUTE fromNode='Relay' fromField='translation_changed' toNode='ColorSink' toField='set_color'/>"
      "<Transform DEF='Source'/><Transform DEF='Probe' translation='4 0 0'/>"
      "<Shape><Appearance><PixelTexture DEF='Pix' image='2 1 3 0xFF0000 0x00FF00'/></Appearance><Box/></Shape>"
      "<Inline DEF='Inl' url='\"inlined.x3d\"'/>"
      "<IMPORT inlineDEF='Inl' importedDEF='Out' AS='Imp'/>"
      "<EXPORT localDEF='Probe' AS='P'/>";

  {
    World w(scene + script("B", "java:Browsing", fields, true) + route("Source", "translation_changed", "B", "set_in"),
            {}, kGenerousBudget, base);
    const std::size_t roots = w.rt->scene().rootNodes.size();
    w.rt->context().browser().setDescription("from the host");
    runtime::RenderingProperties drawn;
    drawn.maxTextureWidth = drawn.maxTextureHeight = 1024;
    drawn.textureUnits = 7;
    drawn.antialiased = true;
    w.rt->context().browser().setRenderingProperties(drawn);
    w.set("Source", SFVec3f{1, 0, 0});
    w.rt->tick(1.0);
    auto r = entries(w.scriptField<SFString>("B", "report"));
    CAPTURE(w.scriptField<SFString>("B", "report"));
    CHECK(r["speed"] == "0.0"); // the viewer is not moving
    CHECK(r["frameRate"] == "true");
    CHECK(r["profiles"] == "7");
    CHECK(r["interchangeHasCore"] == "true");
    CHECK(r["unknownProfile"] == "!NotSupportedException");
    CHECK(r["component"] == "<component name='Grouping' level='1'/>");
    CHECK(r["componentTooHigh"] == "!NotSupportedException");
    CHECK(r["properties"] == "true");
    CHECK(r["external"] == "false");
    CHECK(r["rendering"] == "1024x1024|8|true");
    CHECK(r["description"] == "from the host|from Java");
    CHECK(w.rt->context().browser().description() == "from Java");
    CHECK(r["profile"] == "Full");
    CHECK(r["version"] == "4.0");
    CHECK(r["named"].find("Probe") != std::string::npos);
    CHECK(r["routes"].find("Transform.translation->set_in") != std::string::npos);
    CHECK(r["routes"].find("Thing.translation->color") != std::string::npos);
    CHECK(r["routes"].find("@proto:") == std::string::npos);
    CHECK(r["probeFields"] == "true");
    CHECK(r["selfFields"] == "true");
    CHECK(r["protos"] == "Thing");
    CHECK(r["protoFields"].starts_with("size:7:3 translation:"));
    CHECK(r["prototypeCollision"] == "1|1.0");
    const auto *colorSink = w.node("ColorSink");
    CHECK(std::any_cast<SFColor>(runtime::findField(*colorSink, "color")->get(*colorSink)) == SFColor{1, 0, 0});
    CHECK(r["externs"] == "Far");
    CHECK(r["externState"] == "1"); // NOT_STARTED: no instance names it
    CHECK(r["externUrl"] == "far.x3d");
    CHECK(r["createProto"] == "Thing 1.0 1.0");
    CHECK(r["editProtos"] == "Thing,Made,Other Made 7 Thing,Made");
    CHECK(r["exports"] == "P");
    CHECK(r["exported"] == "Transform");
    CHECK(r["updateExport"] == "P,S2|P");
    CHECK(r["alias"] == "4.0");
    CHECK(r["aliasGone"] == "!InvalidNodeException");
    CHECK(r["meta"] == "v|false");
    CHECK(r["imported"] == "Transform");
    CHECK(r["importUpdate"] == "Transform");
    CHECK(r["fromString"] == "Transform|1|In,T|Group");
    CHECK(r["fromStringNames"] == "Group|E|waiting|Transform");
    CHECK(r["fromStream"] == "Group");
    CHECK(r["fromStreamCapabilities"] == "true");
    CHECK(r["importDocument"] == "Shape");
    CHECK(r["unreadable"] == "!InvalidReadableFieldException");
    CHECK(r["notWritable"] == "!InvalidWritableFieldException");
    CHECK(r["sendable"] == "true");
    CHECK(r["insideInline"] == "!InvalidNodeException");
    CHECK(r["fromUrlSync"] == "!NotSupportedException");
    CHECK(r["createNode"] == "Group");
    CHECK(r["createScene"] == "Interchange|1|Group");
    CHECK(r["redundantRoutes"] == "2|1|2");
    CHECK(r["selfRouteAliases"] == "1|0|1|0");
    CHECK(r["image"] == "2x1x3|ff00|ff00ff00");
    CHECK(r["matrix"] == "37");
    CHECK(r["vec4s"] == "2");
    CHECK(r["images"] == "!InvalidFieldValueException");
    CHECK(r["imagesFlat"] == "2|9|2");
    CHECK(r["nodeType"] == "!NotSupportedException");
    CHECK(r["metadata"] == "null");
    CHECK(r["disposed"] == "!InvalidNodeException");
    CHECK(r["missingLayer"] == "!InvalidOperationTimingException");
    CHECK(r["nextViewpoint"] == "ok");

    // The scene saw the changes.
    CHECK(w.rt->scene().rootNodes.size() == roots + 1);
    CHECK_FALSE(w.rt->scene().defs.contains("Alias"));
    CHECK_FALSE(w.rt->scene().defs.contains("Mine"));
    auto *pix = w.node("Pix");
    const auto img = std::any_cast<SFImage>(runtime::findField(*pix, "image")->get(*pix));
    CHECK(img.width == 1);
    CHECK(img.height == 2);
    CHECK(img.numComponents == 4);
    // X3D rows run bottom to top: the image's top row (blue) is the last pixel.
    CHECK(std::vector<unsigned char>(img.data.begin() + 4, img.data.end()) ==
          std::vector<unsigned char>{0, 0, 255, 255});
    CHECK(w.scriptField<SFMatrix3f>("B", "m").matrix[1][1] == 2.0f);
    CHECK(w.scriptField<MFVec4f>("B", "quads").size() == 2);
    auto *v2 = w.node("V2");
    CHECK(std::any_cast<SFBool>(runtime::findField(*v2, "isBound")->get(*v2)));
  }
  {
    // directOutput FALSE: reads work; changes to the scene's tables are refused.
    World w(scene + script("B", "java:Browsing", fields, false) + route("Source", "translation_changed", "B", "set_in"),
            {}, kGenerousBudget, base);
    w.set("Source", SFVec3f{1, 0, 0});
    w.rt->tick(1.0);
    auto r = entries(w.scriptField<SFString>("B", "report"));
    CAPTURE(w.scriptField<SFString>("B", "report"));
    CHECK(r["exports"] == "P");
    CHECK(r["updateExport"] == "!InvalidWritableFieldException");
    CHECK(r["alias"] == "!InvalidWritableFieldException");
    CHECK(r["meta"] == "!InvalidWritableFieldException");
    CHECK(r["importUpdate"] == "!InvalidWritableFieldException");
    CHECK(r["fromString"] == "!InvalidWritableFieldException");
    CHECK(r["createScene"] == "Interchange|1|Group");
  }
  std::filesystem::remove_all(dir);
}

TEST_CASE("a listener on another node's field hears each event at its timestamp") {
  const std::string fields = field("out", "SFVec3f", "outputOnly") + field("seen", "SFInt32", "inputOutput", "0") +
                             field("set_stop", "SFBool", "inputOnly");
  World w("<Transform DEF='Probe'/><Transform DEF='Seen'/>" + script("W", "java:Watcher", fields) +
          route("W", "out", "Seen", "set_translation"));
  w.rt->tick(0.5); // initialize adds the listener
  w.set("Probe", SFVec3f{1, 2, 3});
  w.rt->tick(1.0);
  // The copy joined the cascade that carried the event.
  CHECK(near(w.translation("Seen"), 1, 2, 3));
  CHECK(w.scriptField<SFInt32>("W", "seen") == 1);
  w.set("Probe", SFVec3f{4, 5, 6});
  w.rt->tick(2.0);
  CHECK(near(w.translation("Seen"), 4, 5, 6));
  CHECK(w.scriptField<SFInt32>("W", "seen") == 2);
  w.rt->context().postEvent(w.node("W"), "set_stop", std::any(SFBool{true}));
  w.rt->tick(3.0);
  w.set("Probe", SFVec3f{7, 8, 9});
  w.rt->tick(4.0);
  CHECK(near(w.translation("Seen"), 4, 5, 6));
  CHECK(w.scriptField<SFInt32>("W", "seen") == 2);
}

TEST_CASE("unsent outputs read as defaults, and the wire and node identity stay intact") {
  const std::string fields = field("vector", "SFVec3f", "outputOnly") + field("count", "SFInt32", "outputOnly") +
                             field("list", "MFInt32", "inputOutput") + field("report", "SFString", "inputOutput", "-") +
                             "<field name='me' type='SFNode' accessType='initializeOnly'><Script USE='U'/></field>";
  World w(script("U", "java:Unset", fields));
  w.rt->tick(0.5);
  CHECK(w.scriptField<SFString>("U", "report") == "0.0,0.0,0.0 1 refused -1 true true");
  CHECK(w.engine->hostAlive());
}

TEST_CASE("a Java failure names the Script, the source line and the cause") {
  const std::string fields = field("mode", "SFString", "initializeOnly", "MODE") + field("out", "SFVec3f", "outputOnly");
  auto run = [&](const std::string &mode) {
    std::string f = fields;
    f.replace(f.find("MODE"), 4, mode);
    World w(script("Bad", "java:Failing", f));
    std::string all;
    for (const std::string &line : w.log) all += line + "\n";
    CHECK(w.engine->hostAlive());
    return all;
  };
  const auto has = [](const std::string &log, const char *text) {
    CAPTURE(log);
    CHECK(log.find(text) != std::string::npos);
  };
  std::string log = run("cause");
  has(log, "script Bad script.initialize: java.lang.IllegalStateException: outer at Failing.cause(Failing.java:");
  has(log, "; caused by java.lang.ArithmeticException: / by zero at Failing.cause(Failing.java:");
  log = run("cast");
  has(log, "the field is not an SFVec3d at Failing.initialize(Failing.java:");
  log = run("broken"); // its getMessage and getCause throw: the class name is left
  has(log, "script Bad script.initialize: Failing$Broken at Failing.initialize(");
}

TEST_CASE("a Java class the host cannot make says what to change") {
  World w(script("A", "java:NoSuchClass", "") + script("B", "java:Hidden", ""));
  CHECK(w.logged("script A script.load: no class NoSuchClass on the host's classpath"));
  CHECK(w.logged("script B script.load: Hidden must be a public, non-abstract class with a public constructor"));
  CHECK(w.engineOf("A") == "none");
  CHECK(w.engineOf("B") == "none");
}

TEST_CASE("Java output uses the last assignment in the first admitted callback") {
  World w("<Transform DEF='Source'/><Transform DEF='Sink'/><Transform DEF='Sink2'/>" +
          script("T", "java:Twice", kVecIO + field("bad", "SFFloat", "outputOnly")) +
          script("D", "java:Doubler", kVecIO + field("stamp", "SFTime", "inputOutput", "0")) +
          route("Source", "translation_changed", "T", "set_in") + route("T", "out", "Sink", "set_translation") +
          route("Source", "translation_changed", "D", "set_in") + route("D", "out", "Sink2", "set_translation"));
  std::size_t outputs = 0;
  auto *script = w.node("T");
  w.rt->context().addFieldWriteListener([&](const runtime::FieldAddress &addr) {
    if (addr.node == script && addr.field == "out") ++outputs;
  });
  w.set("Source", SFVec3f{3, 0, 0});
  w.rt->tick(1.0);
  // The input callback sends 2; eventsProcessed tries to send 3 in the same tick.
  CHECK(outputs == 1);
  CHECK(near(w.translation("Sink"), 2, 0, 0));
  CHECK(near(w.scriptField<SFVec3f>("T", "out"), 2, 0, 0));
  CHECK(w.logged("output bad"));
  CHECK(w.engine->hostAlive());
  CHECK(near(w.translation("Sink2"), 6, 0, 0));
}

TEST_CASE("class files come through the runtime's resolver, and only Scripts are instantiated") {
  World w("<Transform DEF='Source'/><Transform DEF='Sink'/>" + script("S", "pkg/Spinner.class", kVecIO) +
          script("J", "java:pkg.Spinner", kVecIO) + script("N", "java:NotAScript", kVecIO) +
          route("Source", "translation_changed", "S", "set_in") + route("S", "out", "Sink", "set_translation"));
  CHECK(w.scripts->handleFor(dynamic_cast<nodes::Script *>(w.node("S"))) != runtime::kInvalidScriptHandle);
  // Not on the host's classpath: only the runtime can supply it.
  CHECK(w.scripts->handleFor(dynamic_cast<nodes::Script *>(w.node("J"))) == runtime::kInvalidScriptHandle);
  // Refused before its static initializer (which would halt the JVM) ran.
  CHECK(w.scripts->handleFor(dynamic_cast<nodes::Script *>(w.node("N"))) == runtime::kInvalidScriptHandle);
  CHECK(w.logged("script N script.load: NotAScript does not implement X3DScriptImplementation"));
  CHECK_FALSE(w.logged("unknown script")); // shutting down what never loaded is no error
  CHECK(w.engine->hostAlive());
  w.rt->tick(1.0);
  w.rt->tick(2.0);
  w.set("Source", SFVec3f{1, 2, 3});
  w.rt->tick(3.0); // prepareEvents ran for three timestamps; Vec and Spinner$Scale were fetched
  CHECK(near(w.translation("Sink"), 3, 6, 9));
  CHECK(w.engine->stats().nested >= 2);
}

TEST_CASE("a Script names only nodes it was given, and loads classes only from its own tree") {
  const std::string fields = kVecIO +
                             // The scene root (one ".."), then above it, then a name before "..".
                             field("paths", "SFString", "inputOutput",
                                   "../Bump.class ../../Bump.class util/../../Bump.class") +
                             field("status", "SFString", "inputOutput", "-");
  World w("<Transform DEF='Source'/><Group DEF='G'><Transform translation='5 0 0'/></Group>" +
          script("F", "pkg/Forger.class", fields) + route("Source", "translation_changed", "F", "set_in"));
  REQUIRE(w.engineOf("F") == "java");
  auto group = std::dynamic_pointer_cast<nodes::Group>(w.rt->scene().defs.at("G"));
  REQUIRE(group);
  const runtime::NodeId hidden = w.rt->context().idOf(group->getChildren().at(0));
  REQUIRE(hidden);
  REQUIRE(hidden.slot < (1u << 24));
  REQUIRE(hidden.generation < (1u << 24));
  w.rt->tick(1.0);
  // The Script builds the handle n-<slot>-<generation> from the event's x and y.
  w.set("Source", SFVec3f{float(hidden.slot), float(hidden.generation), 0});
  w.rt->tick(2.0);
  CHECK(w.scriptField<SFString>("F", "status") == "InvalidNodeException loaded InvalidFieldException InvalidFieldException");
  CHECK(w.engine->hostAlive());
}

TEST_CASE("each Script runs on the engine that loads the first usable url entry") {
  // Adder (Java) adds 1 to x; the ECMAScript program adds 10.
  const std::string js = "ecmascript:function set_in(v, t) { out = new SFVec3f(v.x + 10, v.y, v.z); }";
  const std::string broken = "ecmascript:function set_in(v, t) {";
  const std::string fields =
      kVecIO + field("stamp", "SFTime", "inputOutput", "0") + field("count", "SFInt32", "inputOutput", "0");
  // Script S<i> with url `urls[i]`, routed Source -> S<i> -> Sink<i>.
  auto scene = [&](const std::vector<std::vector<std::string>> &urls) {
    std::string body = "<Transform DEF='Source'/>";
    for (std::size_t i = 0; i < urls.size(); ++i) {
      const std::string n = std::to_string(i);
      body += "<Transform DEF='Sink" + n + "'/>" + scriptUrls("S" + n, urls[i], fields) +
              route("Source", "translation_changed", "S" + n, "set_in") +
              route("S" + n, "out", "Sink" + n, "set_translation");
    }
    return body;
  };
  auto run = [](World &w) {
    w.set("Source", SFVec3f{1, 2, 3});
    w.rt->tick(1.0);
  };

  SUBCASE("with a JVM") {
    World w(scene({
        {"java:Adder", js},           // Java first
        {js, "java:Adder"},           // ECMAScript first
        {broken, "java:Adder"},       // ECMAScript fails to compile: Java
        {"Missing.class", js},        // the class file is not there: ECMAScript
        {"pkg/Spinner.class", js},    // a fetched class file
        {"java:NoSuchClass", js},     // the host cannot find the class: ECMAScript
        {"Spinner.js", "java:Adder"}, // a file neither engine takes, then Java
    }));
    CHECK(w.engineOf("S0") == "java");
    CHECK(w.engineOf("S1") == "ecmascript");
    CHECK(w.engineOf("S2") == "java");
    CHECK(w.engineOf("S3") == "ecmascript");
    CHECK(w.engineOf("S4") == "java");
    CHECK(w.engineOf("S5") == "ecmascript");
    CHECK(w.engineOf("S6") == "java");
    run(w);
    CHECK(near(w.translation("Sink0"), 2, 2, 3));
    CHECK(near(w.translation("Sink1"), 11, 2, 3));
    CHECK(near(w.translation("Sink2"), 2, 2, 3));
    CHECK(near(w.translation("Sink3"), 11, 2, 3));
    CHECK(near(w.translation("Sink5"), 11, 2, 3));
    CHECK(near(w.translation("Sink6"), 2, 2, 3));
    CHECK(w.engine->hostAlive());
  }

  SUBCASE("a url change can move a Script to the other engine") {
    World w(scene({{"java:Adder", js}}));
    REQUIRE(w.engineOf("S0") == "java");
    auto *s = dynamic_cast<nodes::Script *>(w.node("S0"));
    w.scripts->setUrl(s, MFString{js, "java:Adder"}, w.rt->context());
    CHECK(w.engineOf("S0") == "ecmascript");
    run(w);
    CHECK(near(w.translation("Sink0"), 11, 2, 3));
  }

  SUBCASE("without a JVM") {
    World w(scene({
                {"java:Adder", js},
                {"pkg/Spinner.class", js},
                {js, "java:Adder"},
                {"java:Adder"},
            }),
            [](ScriptHostOptions &o) { o.command = {"/nonexistent/java", "-cp", "x", "x3drc.script.ScriptHost"}; });
    CHECK(w.engineOf("S0") == "ecmascript");
    CHECK(w.engineOf("S1") == "ecmascript");
    CHECK(w.engineOf("S2") == "ecmascript");
    CHECK(w.engineOf("S3") == "none"); // Java only: inert, the scene runs on
    CHECK_FALSE(w.engine->hostAlive());
    // A child process may start and end at once, or not start at all (Windows).
    CHECK((w.logged("no session.hello") || w.logged("no program ")));
    const auto calls = w.engine->stats().calls;
    w.rt->tick(1.0);
    CHECK(w.engine->stats().calls == calls);
    run(w);
    CHECK(near(w.translation("Sink0"), 11, 2, 3));
    CHECK(near(w.translation("Sink1"), 11, 2, 3));
    CHECK(near(w.translation("Sink2"), 11, 2, 3));
    CHECK(near(w.translation("Sink3"), 0, 0, 0));
  }
}

TEST_CASE("the Java host ends when the runtime answers with a version it did not offer") {
  World w(script("A", "java:Adder", kVecIO), [](ScriptHostOptions &o) {
    o.link = [command = o.command] {
      return std::make_unique<x3d::x3drc::test::AnswersVersion>(x3d::x3drc::makeProcessLink(command), "0.2");
    };
  });
  CHECK(w.engineOf("A") == "none");
  CHECK_FALSE(w.engine->hostAlive());
  CHECK(w.logged("exited with status 1"));
}

TEST_CASE("a slow handler costs one budget and the host comes back") {
  bool holdReplies = false;
  World w("<Transform DEF='Source'/><Transform DEF='Moved'/><Transform DEF='Sink'/>" +
              script("S", "java:Sleeper",
                     kVecIO + field("sleepMs", "SFInt32", "initializeOnly", "600") +
                         field("inits", "SFInt32", "inputOutput", "0")) +
              route("Source", "translation_changed", "S", "set_in") + route("S", "out", "Sink", "set_translation") +
              route("Source", "translation_changed", "Moved", "set_translation"),
          [&](ScriptHostOptions &o) {
            o.hangLimit = kGenerousBudget; // never reached: the host is slow, not hung
            o.link = [command = o.command, &holdReplies] { return std::make_unique<HeldReplies>(command, holdReplies); };
          });
  w.rt->tick(0.5);
  holdReplies = true;
  w.engine->setCallBudget(milliseconds(200)); // for the held call only
  w.set("Source", SFVec3f{1, 0, 0});
  const double first = w.tick(1.0);
  MESSAGE("slow handler: tick took " << first * 1000 << " ms");
  CHECK(w.logged("script.invoke: no reply within 200 ms"));
  CHECK(w.engine->hostBusy());
  CHECK(near(w.translation("Moved"), 1, 0, 0)); // the rest of the cascade ran
  w.set("Source", SFVec3f{2, 0, 0});
  const auto dropped = w.engine->stats().dropped;
  w.rt->tick(2.0);
  CHECK(w.engine->stats().dropped > dropped);
  CHECK(near(w.translation("Sink"), 0, 0, 0));
  holdReplies = false;
  w.engine->setCallBudget(kGenerousBudget);
  double time = 2.0;
  const auto step = [&] {
    time += 1.0;
    w.set("Source", SFVec3f{3, float(time), 0});
    w.rt->tick(time);
    return w.logged("late reply");
  };
  REQUIRE(waitUntil(step));
  step(); // the reply can arrive after its tick has dropped the event
  CHECK(w.engine->hostAlive());
  CHECK(near(w.translation("Sink"), float(time), 0, 0));
  CHECK(w.engine->stats().restarts == 0);
  CHECK(w.scriptField<SFInt32>("S", "inits") == 1);
}

TEST_CASE("a hung host is killed after hangLimit and restarted with its Scripts") {
  World w("<Transform DEF='Source'/>" +
              script("S", "java:Sleeper",
                     kVecIO + field("sleepMs", "SFInt32", "initializeOnly", "30000") +
                         field("inits", "SFInt32", "inputOutput", "0")) +
              route("Source", "translation_changed", "S", "set_in"),
          [](ScriptHostOptions &o) { o.hangLimit = milliseconds(400); }, milliseconds(200));
  w.set("Source", SFVec3f{1, 0, 0});
  w.rt->tick(1.0);
  CHECK(w.engine->hostBusy());
  double time = 1.0;
  double t = 0;
  REQUIRE(waitUntil([&] {
    time += 1.0;
    w.set("Source", SFVec3f{2, float(time), 0});
    t = w.tick(time);
    return w.engine->stats().restarts > 0;
  }));
  MESSAGE("hung host: restart tick took " << t * 1000 << " ms");
  CHECK(w.engine->stats().restarts == 1);
  CHECK(w.logged("killed"));
  CHECK(w.logged("restarted"));
  CHECK(w.engine->hostAlive());
}

TEST_CASE("a crashed host is restarted; past maxRestarts it stays down") {
  World w("<Transform DEF='Source'/><Transform DEF='Sink'/>" +
              script("C", "java:Crasher", kVecIO + field("inits", "SFInt32", "inputOutput", "0")) +
              route("Source", "translation_changed", "C", "set_in") + route("C", "out", "Sink", "set_translation"),
          [](ScriptHostOptions &o) { o.maxRestarts = 1; });
  w.rt->tick(0.5);
  CHECK(w.scriptField<SFInt32>("C", "inits") == 1);
  w.set("Source", SFVec3f{1, 0, 0});
  const double crash = w.tick(1.0);
  MESSAGE("crash: tick took " << crash * 1000 << " ms");
  CHECK(w.logged("exited with status 3"));
  CHECK_FALSE(w.engine->hostAlive());
  w.set("Source", SFVec3f{2, 0, 0});
  w.tick(2.0); // restart: a fresh JVM, the Script reloaded and initialized again
  CHECK(w.engine->stats().restarts == 1);
  CHECK(near(w.translation("Sink"), 2, 0, 0));
  CHECK(w.scriptField<SFInt32>("C", "inits") == 1); // state is lost: a new instance counted 1
  w.set("Source", SFVec3f{1, 0, 0});
  w.tick(3.0); // crashes again
  const auto dropped = w.engine->stats().dropped;
  w.set("Source", SFVec3f{4, 0, 0});
  w.rt->tick(4.0);
  CHECK(w.engine->stats().dropped > dropped);
  CHECK(near(w.translation("Sink"), 2, 0, 0));
  CHECK(w.engine->stats().restarts == 1);
}

namespace {
std::unique_ptr<World> rogue(const std::string &mode, const std::function<void(ScriptHostOptions &)> &tune = {},
                             milliseconds budget = kGenerousBudget) {
  return std::make_unique<World>(
      "<Transform DEF='Source'/><Transform DEF='Sink'/><Transform DEF='Target'/>" +
          script("R", "java:Rogue",
                 kVecIO + field("mode", "SFString", "initializeOnly", mode) +
                     field("status", "SFString", "inputOutput", "-"),
                 true) +
          route("Source", "translation_changed", "R", "set_in") + route("R", "out", "Sink", "set_translation"),
      tune, budget);
}
} // namespace

TEST_CASE("a nested request for a finished call is refused") {
  auto w = rogue("stray");
  w->set("Source", SFVec3f{1, 0, 0});
  w->rt->tick(1.0);
  w->set("Source", SFVec3f{2, 0, 0});
  w->rt->tick(2.0);
  CHECK(near(w->translation("Target"), 0, 0, 0)); // directOutput TRUE, but not that call's
  CHECK(near(w->translation("Sink"), 1, 1, 1));
  CHECK(w->engine->hostAlive());
}

TEST_CASE("a line that is not JSON ends that call only") {
  auto w = rogue("garbage");
  w->set("Source", SFVec3f{1, 0, 0});
  w->rt->tick(1.0);
  CHECK(w->logged("malformed message from host"));
  CHECK(w->engine->hostAlive());
}

TEST_CASE("ids and counts no integer holds are refused, not converted") {
  auto w = rogue("numbers");
  w->set("Source", SFVec3f{1, 0, 0});
  w->rt->tick(1.0);
  CHECK(near(w->translation("Sink"), 1, 1, 1));
  CHECK(w->engine->hostAlive());
}

TEST_CASE("a Browser call from another thread is refused") {
  auto w = rogue("thread");
  w->set("Source", SFVec3f{1, 0, 0});
  w->rt->tick(1.0);
  CHECK(w->scriptField<SFString>("R", "status") == "InvalidOperationTimingException");
}

TEST_CASE("a host that floods and stops reading cannot hold the runtime") {
  auto w = rogue("flood",
                 [](ScriptHostOptions &o) {
                   o.hangLimit = milliseconds(300);
                   o.maxRestarts = 0;
                 },
                 milliseconds(300));
  w->set("Source", SFVec3f{1, 0, 0});
  const double first = w->tick(1.0);
  MESSAGE("flood: tick took " << first * 1000 << " ms");
  CHECK((w->engine->hostBusy() || w->logged("killed")));
  double time = 1.0;
  REQUIRE(waitUntil([&] {
    time += 1.0;
    w->set("Source", SFVec3f{2, float(time), 0});
    w->rt->tick(time);
    return w->logged("killed");
  }));
  CHECK_FALSE(w->engine->hostAlive());
}

TEST_CASE("a url change runs shutdown() and its outputs land") {
  World w(script("R", "java:Retiring", field("bye", "SFBool", "inputOutput", "false") + kVecIO));
  auto *r = dynamic_cast<nodes::Script *>(w.node("R"));
  CHECK_FALSE(w.scriptField<SFBool>("R", "bye"));
  w.rt->context().postEvent(r, "set_url", std::any(MFString{"java:Doubler"}));
  w.rt->tick(1.0);
  CHECK(w.scriptField<SFBool>("R", "bye"));
}

TEST_CASE("round-trip latency per event") {
  for (bool loaded : {false, true}) {
    // Baselines: the Script replaced by a plain ROUTE, then also loaded but sent no events.
    World w("<Transform DEF='Probe'/><Transform DEF='Sink'/>" +
            route("Probe", "translation_changed", "Sink", "set_translation") +
            (loaded ? script("E", "java:Echo", kVecIO + field("reads", "SFInt32", "initializeOnly", "0")) : ""));
    double t = 0;
    const int n = 5000;
    const auto start = Clock::now();
    for (int i = 0; i < n; ++i) {
      w.set("Probe", SFVec3f{float(i), 0, 0});
      w.rt->tick(t += 0.01);
    }
    MESSAGE("baseline, " << std::string(loaded ? "an idle external Script loaded" : "no Script") << ": whole tick "
            << std::chrono::duration<double>(Clock::now() - start).count() / n * 1e6 << " us");
  }
  for (int reads : {0, 1}) {
    World w("<Transform DEF='Probe'/><Transform DEF='Sink'/>" +
                script("E", "java:Echo", kVecIO + field("reads", "SFInt32", "initializeOnly", std::to_string(reads))) +
                route("Probe", "translation_changed", "E", "set_in") + route("E", "out", "Sink", "set_translation"),
            [](ScriptHostOptions &o) { o.recordTimings = true; });
    const int warm = 2000, n = 5000;
    double t = 0;
    for (int i = 0; i < warm; ++i) {
      w.set("Probe", SFVec3f{float(i), 0, 0});
      w.rt->tick(t += 0.01);
    }
    std::vector<double> invokes;
    const auto calls0 = w.engine->stats().calls;
    const std::size_t secs0 = w.engine->stats().callSeconds.size();
    const auto start = Clock::now();
    for (int i = 0; i < n; ++i) {
      w.set("Probe", SFVec3f{float(i), 0, 0});
      w.rt->tick(t += 0.01);
      invokes.push_back(w.engine->stats().invokeSeconds.back());
    }
    const double wall = std::chrono::duration<double>(Clock::now() - start).count();
    CHECK(near(w.translation("Sink"), float(n - 1), 0, 0));
    const double perTick = double(w.engine->stats().calls - calls0) / n;
    const auto &cs = w.engine->stats().callSeconds;
    const double inCalls = std::accumulate(cs.begin() + static_cast<std::ptrdiff_t>(secs0), cs.end(), 0.0) / n;
    char line[320];
    std::snprintf(line, sizeof line,
                  "nested reads/event=%d: invoke round trip mean %.1f us, p50 %.1f us, p99 %.1f us, max %.1f us; "
                  "%.1f round trips per tick, %.1f us in them; whole tick %.1f us",
                  reads, std::accumulate(invokes.begin(), invokes.end(), 0.0) / n * 1e6,
                  percentile(invokes, 0.5) * 1e6, percentile(invokes, 0.99) * 1e6, percentile(invokes, 1.0) * 1e6,
                  perTick, inCalls * 1e6, wall / n * 1e6);
    MESSAGE(line);
  }
}
