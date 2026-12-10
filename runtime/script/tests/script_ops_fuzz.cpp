// libFuzzer harness for Script-driven scene edits (ECMAScript on Duktape).
//
// The input picks statements from a fixed table of Browser and scene calls
// (create, add and remove root nodes, children edits, ROUTE edits, url swaps,
// re-entrant calls, dropped references) and assembles them into a Script's
// initialize(), set_fraction() and eventsProcessed() functions. The session then
// ticks. Random bytes rarely form valid JavaScript, so the table keeps every
// program well formed and the mutation goes into the order and mix of edits,
// which is where the event runtime's lifetime bugs were found.
// Script and runtime exceptions are expected; crashes and sanitizer reports fail.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <utility>

#include "EcmaScriptBackend.hpp"
#include "X3DParse.hpp"
#include "x3d/sdk.hpp"

namespace {

// `pick()` returns a node from `pool`; `k` is a small number from the input.
const char *const kStatements[] = {
    "pool.push(Browser.currentScene.createNode('Transform'));",
    "pool.push(Browser.currentScene.createNode('Group'));",
    "pool.push(Browser.currentScene.createNode('Shape'));",
    "pool.push(Browser.currentScene.createNode('TimeSensor'));",
    "pool.push(Browser.currentScene.createNode('Script'));",
    "Browser.currentScene.addRootNode(pick());",
    "Browser.currentScene.removeRootNode(pick());",
    "Browser.currentScene.removeRootNode(self);",
    "pick().children = new MFNode(pick(), pick());",
    "pick().addChildren = new MFNode(pick());",
    "pick().removeChildren = new MFNode(pick());",
    "pick().children = new MFNode();",
    "pick().children[k] = pick();",
    "pick().geometry = Browser.currentScene.createNode('Box');",
    "pick().translation = new SFVec3f(k, k, k);",
    "pick().translation.x = k;",
    "Browser.addRoute(pick(), 'translation_changed', pick(), 'set_translation');",
    "Browser.addRoute(pick(), 'fraction_changed', self, 'set_fraction');",
    "Browser.deleteRoute(pick(), 'translation_changed', pick(), 'set_translation');",
    "out = pick();",
    "target = pick();",
    "url = new MFString('ecmascript: function initialize() {}');",
    "url = new MFString('ecmascript: function set_fraction(v) { out = target; }');",
    "pick().url = new MFString('ecmascript: function initialize() { Browser.currentScene.removeRootNode(g); }');",
    "if (reentry++ < 4) set_fraction(k);",
    "if (reentry++ < 4) eventsProcessed();",
    "pool.length = 0; pool.push(g, a, b, c, s2);",
    "pool.splice(k % (pool.length + 1), 1);",
    "Browser.currentScene.updateNamedNode('N' + k, pick());",
    "Browser.currentScene.removeNamedNode('N' + k);",
    "pool.push(Browser.currentScene.getNamedNode('N' + k));",
    "var sc = Browser.createX3DFromString('<X3D><Scene><Transform DEF=\"X\"><Group/></Transform></Scene></X3D>');"
    " if (sc) for (var i = 0; i < sc.rootNodes.length; ++i) pool.push(sc.rootNodes[i]);",
    "pick().set_bind = true;",
    "pick().enabled = false;",
    "pick().loop = true; pick().startTime = 0;",
};
constexpr std::size_t kStatementCount = sizeof(kStatements) / sizeof(kStatements[0]);
constexpr std::size_t kMaxStatements = 64;

const char kScenePrefix[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Full" version="4.0"><Scene>
<Group DEF="G"><Transform DEF="A"><Shape><Box/></Shape></Transform><Transform DEF="B"/></Group>
<TimeSensor DEF="C" loop="true" cycleInterval="0.2"/>
<PositionInterpolator DEF="P" key="0 1" keyValue="0 0 0 1 1 1"/>
<Viewpoint DEF="V"/>
<Script DEF="S2" directOutput="true"><field name="t" type="SFNode" accessType="inputOutput"><Transform USE="B"/></field><![CDATA[ecmascript:
function initialize() {}
]]></Script>
<Script DEF="S" directOutput="true" mustEvaluate="true">
<field name="g" type="SFNode" accessType="initializeOnly"><Group USE="G"/></field>
<field name="a" type="SFNode" accessType="initializeOnly"><Transform USE="A"/></field>
<field name="b" type="SFNode" accessType="initializeOnly"><Transform USE="B"/></field>
<field name="c" type="SFNode" accessType="initializeOnly"><TimeSensor USE="C"/></field>
<field name="s2" type="SFNode" accessType="initializeOnly"><Script USE="S2"/></field>
<field name="self" type="SFNode" accessType="initializeOnly"><Script USE="S"/></field>
<field name="target" type="SFNode" accessType="inputOutput"/>
<field name="set_fraction" type="SFFloat" accessType="inputOnly"/>
<field name="out" type="SFNode" accessType="outputOnly"/>
<![CDATA[ecmascript:
var pool = [], seed = 1, reentry = 0;
function pick() {
  if (pool.length === 0) pool.push(g, a, b, c, s2);
  seed = (seed * 1103515245 + 12345) % 2147483648;
  return pool[seed % pool.length];
}
)";

const char kSceneSuffix[] = R"(]]></Script>
<ROUTE fromNode="C" fromField="fraction_changed" toNode="S" toField="set_fraction"/>
<ROUTE fromNode="C" fromField="fraction_changed" toNode="P" toField="set_fraction"/>
<ROUTE fromNode="P" fromField="value_changed" toNode="A" toField="set_translation"/>
<ROUTE fromNode="S" fromField="out" toNode="S2" toField="t"/>
</Scene></X3D>
)";

// Three function bodies; byte 0xFF moves to the next function. Every other byte
// picks a statement and the following byte supplies `k`.
std::string buildScene(const std::uint8_t *data, std::size_t size) {
  static const char *const kHeads[] = {"function initialize() {\n  var k = 0;\n",
                                       "function set_fraction(v) {\n  var k = 0;\n",
                                       "function eventsProcessed() {\n  var k = 0;\n"};
  std::string body[3];
  std::size_t fn = 0, count = 0;
  for (std::size_t i = 0; i < size && count < kMaxStatements; ++i) {
    if (data[i] == 0xFF) {
      if (++fn == 3) break;
      continue;
    }
    const std::size_t op = data[i] % kStatementCount;
    const unsigned k = i + 1 < size ? data[++i] % 8 : 0;
    body[fn] += "  try { k = " + std::to_string(k) + "; " + kStatements[op] + " } catch (e) {}\n";
    ++count;
  }
  std::string scene = kScenePrefix;
  for (std::size_t f = 0; f < 3; ++f)
    scene += std::string(kHeads[f]) + body[f] + "}\n";
  return scene + kSceneSuffix;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  const std::string text = buildScene(data, size);
  try {
    x3d::sdk::SessionOptions options;
    auto engine = std::make_shared<x3d::runtime::EcmaScriptBackend>();
    engine->setCallBudget(std::chrono::milliseconds(200)); // keep runs short under ASan
    options.scripts.engines.push_back(engine);
    options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
    auto session = x3d::sdk::RuntimeSession::create(
        x3d::sdk::parseDocument(text, x3d::sdk::Encoding::XML), std::move(options));
    for (int tick = 0; tick < 8; ++tick) {
      session->tick(tick * 0.05);
      (void)session->delta();
    }
  } catch (const std::bad_alloc &) {
    throw; // allocation failure is a finding, not an expected script error
  } catch (const std::exception &) {
    // Parse, script and runtime errors are reported as exceptions by contract.
  }
  return 0;
}
