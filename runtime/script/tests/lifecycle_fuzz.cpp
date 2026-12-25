// libFuzzer harness for what happens around the end of a node's life: Scripts
// that load, are replaced and shut down while they, their Inlines and PROTO
// instances come and go.
//
// script_ops_fuzz.cpp covers Script edits of a settled scene. Here the input also picks
// top-level code and shutdown() bodies, Inlines, an InlineGeometry and
// EXTERNPROTOs that stay pending for a while or fail, a load that the host
// cancels, node removals, returns and url changes by the host between ticks,
// and nodes that the host keeps, reads and writes after the session is gone.
// Script and runtime exceptions are expected; crashes, sanitizer reports and
// leaks fail.

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "AssetDocumentResolvers.hpp"
#include "QuickJsBackend.hpp"
#include "X3DParse.hpp"
#include "x3d/sdk.hpp"

namespace {

namespace rt = x3d::runtime;
namespace sdk = x3d::sdk;
using Node = std::shared_ptr<sdk::X3DNode>;

// The input as a stream of small choices; zeros once it has run out.
class Choices {
public:
  Choices(const std::uint8_t *data, std::size_t size) : at_(data), end_(data + size) {}
  unsigned below(unsigned n) { return at_ == end_ ? 0 : *at_++ % n; }

private:
  const std::uint8_t *at_, *end_;
};

// `pick()` returns a node from `pool`, `S` is the scene and `k` a small number.
const char *const kStatements[] = {
    "pool.push(S.createNode('Transform'));",
    "pool.push(S.createNode('Script'));",
    "pool.push(S.createNode('Inline'));",
    "pool.push(S.createNode('Shape'));",
    "pool.push(S.createNode('Viewpoint'));",
    "pool.push(S.createNode('TimeSensor'));",
    "S.addRootNode(pick());",
    "S.removeRootNode(pick());",
    "S.removeRootNode(self);",
    "S.removeRootNode(g);",
    "S.removeRootNode(s2);",
    "S.addRootNode(s2);",
    "S.removeRootNode(pi);",
    "S.rootNodes = new MFNode(self, g);",
    "S.rootNodes = new MFNode();",
    "pick().children = new MFNode(pick(), pick());",
    "pick().addChildren = new MFNode(pick());",
    "pick().removeChildren = new MFNode(pick());",
    "pick().children = new MFNode();",
    "g.children = new MFNode();",
    "g.addChildren = new MFNode(self);",
    "pi.kid = new MFNode(pick());",
    // Inlines and InlineGeometry.
    "pick().url = new MFString('a.x3d');",
    "pick().url = new MFString('missing.x3d', 'a.x3d');",
    "pick().load = false;",
    "pick().load = true;",
    "i.load = false;",
    "i.load = true;",
    "i.url = new MFString('missing.x3d');",
    "ig.load = false;",
    "ig.load = true;",
    "ig.url = new MFString('a.x3d');",
    "pool.push(sh.geometry);",
    "sh.geometry = null;",
    "sh.geometry = ig;",
    "pick().geometry = sh.geometry;",
    // ROUTEs and references.
    "Browser.addRoute(pick(), 'translation_changed', pick(), 'set_translation');",
    "Browser.addRoute(c, 'fraction_changed', self, 'set_fraction');",
    "Browser.deleteRoute(c, 'fraction_changed', self, 'set_fraction');",
    "out = pick();",
    "target = pick();",
    "target = self;",
    "s2.t = pick();",
    "held = new MFNode(self, pick(), pick());",
    "pool.length = 0;",
    "pick().set_bind = true;",
    "pick().enabled = false;",
    // Programs that replace themselves or remove their Script.
    "self.url = new MFString('ecmascript: function shutdown() { Browser.currentScene.removeRootNode(self); }');",
    "self.url = new MFString('a.js', 'ecmascript: Browser.currentScene.removeRootNode("
    "Browser.currentScene.getNamedNode(\\'S\\')); throw 3;');",
    "self.url = new MFString('ecmascript: function shutdown() { Browser.currentScene.removeRootNode(g); }');",
    "self.url = new MFString('ecmascript: function shutdown() { out = target;"
    " self.url = new MFString(\\'ecmascript:function initialize(){}\\'); }');",
    "pick().url = new MFString('ecmascript: function shutdown() { Browser.currentScene.rootNodes = new MFNode(); }');",
    "if (reentry++ < 4) set_fraction(k);",
    "throw 1;",
    // Documents and PROTO instances made by the Script.
    "Browser.createX3DFromURL(new MFString('a.x3d'), g, 'addChildren');",
    "Browser.createX3DFromURL(new MFString('late.x3d'), g, 'addChildren');",
    "Browser.createX3DFromURL(new MFString('late.x3d'), function (s) {"
    " if (s) { S.addRootNode(s.rootNodes[0]); pool.push(s.rootNodes[0]); } S.removeRootNode(self); });",
    "var made = Browser.createX3DFromURL(new MFString('a.x3d')); if (made) pool.push(made.rootNodes[0]);",
    "pool.push(S.protos.P.newInstance());",
    "var n = S.protos.P.newInstance(); S.addRootNode(n); pool.push(n);",
    "pool.push(S.externprotos.E.newInstance());",
    "S.updateNamedNode('N' + k, pick());",
    "S.removeNamedNode('N' + k);",
    "S.updateImportedNode('i', 'IA', 'N' + k); pool.push(S.getImportedNode('N' + k));",
    "pool.push(S.getImportedNode('IA'));",
    "var sc = Browser.createX3DFromString('<X3D version=\"4.0\"><Scene><Transform DEF=\"X\"><Inline url=\"late.x3d\"/>"
    "<Script DEF=\"Z\" directOutput=\"true\"><field name=\"m\" type=\"SFNode\" accessType=\"inputOutput\">"
    "<Transform USE=\"X\"/></field>ecmascript:function shutdown() { m.children = new MFNode();"
    " Browser.currentScene.addRootNode(m); }</Script></Transform></Scene></X3D>');"
    " pool.push(sc.rootNodes[0]); S.addRootNode(sc.rootNodes[0]);",
};

// What "a.x3d" and "late.x3d" hold.
const char kInlined[] = R"(<X3D profile="Full" version="4.0"><Scene>
<Transform DEF="IA"><Shape><Box/></Shape></Transform><Viewpoint DEF="IV"/>
<TimeSensor DEF="IT" loop="true"/><PositionInterpolator DEF="IP" key="0 1" keyValue="0 0 0 1 1 1"/>
<Script DEF="IS" directOutput="true"><field name="f" type="SFTime" accessType="inputOnly"/>
<field name="m" type="SFNode" accessType="inputOutput"><Transform USE="IA"/></field><![CDATA[ecmascript:
var S = Browser.currentScene;
function f(v) { m.translation = new SFVec3f(1, v, 1); }
function shutdown() { S.rootNodes = new MFNode(); m.children = new MFNode(); }
]]></Script>
<Inline url="missing.x3d"/><EXPORT localDEF="IA"/>
<ROUTE fromNode="IT" fromField="time" toNode="IS" toField="f"/>
<ROUTE fromNode="IT" fromField="fraction_changed" toNode="IP" toField="set_fraction"/>
<ROUTE fromNode="IP" fromField="value_changed" toNode="IA" toField="set_translation"/>
</Scene></X3D>)";

const char kExternProto[] = R"(<X3D profile="Full" version="4.0"><Scene><ProtoDeclare name="E"><ProtoInterface>
<field name="kid" type="MFNode" accessType="inputOutput"/></ProtoInterface><ProtoBody><Group><IS>
<connect nodeField="children" protoField="kid"/></IS></Group></ProtoBody></ProtoDeclare></Scene></X3D>)";

const char kScenePrefix[] = R"(<X3D profile="Full" version="4.1"><Scene>
<ProtoDeclare name="P"><ProtoInterface>
<field name="kid" type="MFNode" accessType="inputOutput"/>
<field name="tr" type="SFVec3f" accessType="inputOutput" value="0 0 0"/>
</ProtoInterface><ProtoBody>
<Transform DEF="PB"><IS><connect nodeField="children" protoField="kid"/><connect nodeField="translation" protoField="tr"/></IS></Transform>
<Script DEF="PS" directOutput="true"><field name="m" type="SFNode" accessType="inputOutput"><Transform USE="PB"/></field>
<field name="t" type="SFTime" accessType="inputOnly"/><![CDATA[ecmascript:
function t() { m.translation = new SFVec3f(1, 2, 3); }
function shutdown() { m.children = new MFNode(); Browser.currentScene.addRootNode(m); }
]]></Script><TimeSensor DEF="PT" loop="true"/>
<ROUTE fromNode="PT" fromField="time" toNode="PS" toField="t"/>
</ProtoBody></ProtoDeclare>
<ExternProtoDeclare name="E" url='"e.x3d#E"'><field name="kid" type="MFNode" accessType="inputOutput"/></ExternProtoDeclare>
<Group DEF="G"><Transform DEF="A"><Shape><Box/></Shape><Transform DEF="B"/></Transform><Inline DEF="I" url='"late.x3d" "a.x3d"'/>
<Shape DEF="SH"><InlineGeometry DEF="IG" url='"a.x3d"'/></Shape></Group>
<IMPORT inlineDEF="I" importedDEF="IA" AS="IA"/>
<ProtoInstance name="P" DEF="PI"/><ProtoInstance name="E" DEF="EI"/>
<TimeSensor DEF="C" loop="true" cycleInterval="0.2"/>
<Script DEF="S2" directOutput="true"><field name="t" type="SFNode" accessType="inputOutput"><Transform USE="B"/></field><![CDATA[ecmascript:
function set_t(v) { v.children = new MFNode(); }
function shutdown() { if (t) Browser.currentScene.removeRootNode(t); t = null; }
]]></Script>
<Script DEF="S" directOutput="true" mustEvaluate="true">
<field name="g" type="SFNode" accessType="initializeOnly"><Group USE="G"/></field>
<field name="a" type="SFNode" accessType="initializeOnly"><Transform USE="A"/></field>
<field name="b" type="SFNode" accessType="initializeOnly"><Transform USE="B"/></field>
<field name="c" type="SFNode" accessType="initializeOnly"><TimeSensor USE="C"/></field>
<field name="i" type="SFNode" accessType="initializeOnly"><Inline USE="I"/></field>
<field name="sh" type="SFNode" accessType="initializeOnly"><Shape USE="SH"/></field>
<field name="ig" type="SFNode" accessType="initializeOnly"><InlineGeometry USE="IG"/></field>
<field name="s2" type="SFNode" accessType="initializeOnly"><Script USE="S2"/></field>
<field name="pi" type="SFNode" accessType="initializeOnly"><ProtoInstance USE="PI"/></field>
<field name="self" type="SFNode" accessType="initializeOnly"><Script USE="S"/></field>
<field name="target" type="SFNode" accessType="inputOutput"/>
<field name="held" type="MFNode" accessType="inputOutput"/>
<field name="set_fraction" type="SFFloat" accessType="inputOnly"/>
<field name="out" type="SFNode" accessType="outputOnly"/>
<![CDATA[ecmascript:
var S = Browser.currentScene, pool = [], reentry = 0;
function pick() {
  if (!pool.length) pool.push(g, a, b, c, s2, i, pi, sh);
  seed = (seed * 1103515245 + 12345) % 2147483648;
  return pool[seed % pool.length];
}
)";

const char kSceneSuffix[] = R"(]]></Script>
<ROUTE fromNode="C" fromField="fraction_changed" toNode="S" toField="set_fraction"/>
<ROUTE fromNode="S" fromField="out" toNode="S2" toField="t"/>
</Scene></X3D>
)";

std::string statements(Choices &in, unsigned most) {
  std::string out;
  for (unsigned n = in.below(most + 1); n > 0; --n) {
    const auto k = std::to_string(in.below(8));
    out += "  try { k = " + k + "; " + kStatements[in.below(std::size(kStatements))] + " } catch (e) {}\n";
  }
  return out;
}

std::string buildScene(Choices &in) {
  std::string scene = kScenePrefix;
  scene += "var seed = " + std::to_string(in.below(256)) + ";\n";
  if (in.below(4) == 1) { // code that runs while the program loads, before its fields are bound
    scene += "{ var k = 0, self = S.getNamedNode('S'), g = S.getNamedNode('G'), a = g, b = g, c = g,"
             " i = S.getNamedNode('I'), s2 = S.getNamedNode('S2'), pi = g, sh = g, ig = i;\n" +
             statements(in, 4) + (in.below(2) ? "throw 7;\n" : "") + "}\n";
  }
  constexpr std::pair<const char *, unsigned> kFunctions[] = {
      {"initialize()", 5}, {"set_fraction(v)", 5}, {"eventsProcessed()", 3}, {"prepareEvents()", 2}, {"shutdown()", 5}};
  for (const auto &[head, most] : kFunctions)
    scene += "function " + std::string(head) + " {\n  var k = 0;\n" + statements(in, most) + "}\n";
  return scene + kSceneSuffix;
}

rt::extract::AssetResult bytes(const std::string &text) {
  return rt::extract::AssetResult::makeReady({text.begin(), text.end()});
}

// One edit by the host between two ticks. `out` holds what it removed.
void hostEdit(Choices &in, sdk::RuntimeSession &session, std::vector<Node> &out) {
  const auto roots = session.childNodes(nullptr, "");
  switch (in.below(6)) {
  case 0:
    if (!roots.empty()) out.push_back(session.removeNode(nullptr, "", in.below(unsigned(roots.size()))));
    break;
  case 1:
    if (!out.empty()) session.insertNode(nullptr, "", 0, out[in.below(unsigned(out.size()))]);
    break;
  case 2: {
    const auto made = session.createNodes(
        "<Transform><Inline url='\"late.x3d\"'/><Shape><InlineGeometry url='\"a.x3d\"'/></Shape><Script directOutput='true'>"
        "ecmascript:function initialize() { Browser.currentScene.rootNodes = new MFNode(); }</Script></Transform>");
    session.insertNode(nullptr, "", 0, made.at(0));
    out.push_back(made.at(0));
    break;
  }
  case 3:
    if (!roots.empty()) {
      const auto parent = roots[in.below(unsigned(roots.size()))];
      const auto children = session.childNodes(parent.get(), "children");
      if (!children.empty())
        out.push_back(session.removeNode(parent.get(), "children", in.below(unsigned(children.size()))));
    }
    break;
  case 4:
    if (const auto script = session.scene().resolve(in.below(2) ? "S" : "S2"))
      session.context().writeField(script.get(), "url",
                                   std::any(x3d::core::MFString{"ecmascript:function shutdown() {"
                                                               " Browser.currentScene.rootNodes = new MFNode(); }"}));
    break;
  default:
    out.clear();
  }
}

// Read every field of a node that outlived its session and write it back.
void rewriteFields(sdk::X3DNode &node) {
  for (const auto &field : node.fields()) {
    if (!field.get || !field.set) continue;
    try {
      const auto value = field.get(node);
      if (value.has_value()) field.set(node, value);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &) {
      // Not every value a field reports is one its setter takes.
    }
  }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  Choices in(data, size);
  std::vector<Node> kept;
  std::atomic<bool> cancel{false};
  const unsigned cancelAt = in.below(4) == 1 ? 1 + in.below(12) : ~0u;
  unsigned fetches = 0, pending = in.below(8);
  const std::string text = buildScene(in);
  try {
    sdk::SessionOptions options;
    auto engine = std::make_shared<rt::QuickJsBackend>();
    engine->setCallBudget(std::chrono::milliseconds(200)); // keep runs short under ASan
    options.scripts.engines.push_back(engine);
    options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
    options.scripts.browserHandler = [](rt::BrowserRequest) {};
    options.budget.cancel = &cancel;
    options.assetResolver = [&](const std::string &url, rt::extract::AssetKind) {
      if (++fetches >= cancelAt) cancel = true;
      const auto names = [&](const char *file) { return url.find(file) != std::string::npos; };
      if (names("missing.x3d")) return rt::extract::AssetResult::makeFailed();
      if ((names("late.x3d") || names("e.x3d")) && pending) {
        --pending;
        return rt::extract::AssetResult::makePending();
      }
      return bytes(names("late.x3d") || names("a.x3d") ? kInlined : kExternProto);
    };
    const auto resolvers = x3d::codec::assetResolversFrom(options.assetResolver, sdk::Encoding::Unknown, {},
                                                          x3d::codec::InlineExternProtos::Defer);
    options.inlineResolver = resolvers.inlineScene;
    options.protoResolver = resolvers.proto;
    auto session = sdk::RuntimeSession::create(sdk::parseDocument(text, sdk::Encoding::XML), std::move(options));
    std::vector<Node> out;
    for (unsigned tick = 0, ticks = 1 + in.below(8); tick < ticks; ++tick) {
      try {
        if (in.below(2)) hostEdit(in, *session, out);
      } catch (const std::invalid_argument &) {
        // An edit the scene refuses.
      }
      session->tick(tick * 0.05);
      if (in.below(2)) (void)session->delta();
    }
    if (in.below(2)) {
      kept = std::move(out);
      for (const auto *node : session->context().sceneNodes())
        if (auto owner = session->context().sceneNodeRef(node)) kept.push_back(std::move(owner));
    }
    // The Scripts' shutdown() runs here, before `out` lets go of what it holds.
    session.reset();
  } catch (const std::bad_alloc &) {
    throw; // allocation failure is a finding, not an expected script error
  } catch (const std::exception &) {
    // Parse, script and runtime errors are reported as exceptions by contract.
  }
  for (const auto &node : kept)
    if (node) rewriteFields(*node);
  return 0;
}
