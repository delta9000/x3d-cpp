// Shared ScriptEngine behavior cases for both ECMAScript backends.
#pragma once

#include "DynamicField.hpp"
#include "ScriptEngine.hpp"
#include "ScriptSystem.hpp"
#include "SaiContext.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/Transform.hpp"

#include "doctest/doctest.h"

#include <any>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace script_backend_tests {

using x3d::Budget;
using x3d::runtime::AuthorFieldDecl;
using x3d::runtime::FieldAddress;
using x3d::runtime::SaiContext;
using x3d::runtime::ScriptEngine;
using x3d::runtime::ScriptHandle;
using x3d::runtime::ScriptSystem;
using x3d::runtime::X3DExecutionContext;
using x3d::runtime::kInvalidScriptHandle;
using x3d::nodes::ScalarInterpolator;
using x3d::nodes::Script;
using x3d::nodes::Transform;
using x3d::core::AccessType;
using x3d::core::MFColor;
using x3d::core::MFFloat;
using x3d::core::MFImage;
using x3d::core::MFInt32;
using x3d::core::MFMatrix3d;
using x3d::core::MFMatrix3f;
using x3d::core::MFMatrix4d;
using x3d::core::MFMatrix4f;
using x3d::core::MFNode;
using x3d::core::MFString;
using x3d::core::MFVec3f;
using x3d::core::SFBool;
using x3d::core::SFColor;
using x3d::core::SFColorRGBA;
using x3d::core::SFDouble;
using x3d::core::SFFloat;
using x3d::core::SFImage;
using x3d::core::SFInt32;
using x3d::core::SFMatrix3d;
using x3d::core::SFMatrix3f;
using x3d::core::SFMatrix4d;
using x3d::core::SFMatrix4f;
using x3d::core::SFNode;
using x3d::core::SFRotation;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::SFVec2f;
using x3d::core::SFVec3d;
using x3d::core::SFVec3f;
using x3d::core::SFVec4f;
using x3d::core::X3DFieldType;
using x3d::core::X3DNode;

// Minimal wiring: a Script node + execution context + SAI surface per script.
struct Fixture {
  Script script;
  X3DExecutionContext ctx;
  SaiContext sai{ctx, script, "x3d-cpp-gen", "dev"};
  /// What ScriptSystem does when a script function returns: send its
  /// directOutput writes, then drain them.
  void functionReturned() {
    sai.commitDirectWrites();
    ctx.process();
  }
};

ScriptHandle loadSource(ScriptEngine &backend, Fixture &fix,
                       const std::string &rawSource) {
  return backend.load(fix.script, rawSource, fix.sai);
}

bool nearly(double a, double b) { return std::fabs(a - b) < 1e-5; }

// Round-trip a boxed value through the public seam (pushValue on invoke's arg +
// toValue on the author-field readback), proving the marshalling is observable
// and reversible exactly as a real script would see it. Mechanism: declare an
// outputOnly author field `echo` of `type`, load a handler that copies its
// (value) argument into the `echo` global, invoke it, then read `echo` back out
// of the dynamic-field store. Returns the recovered std::any.
std::any roundTrip(ScriptEngine &backend, const std::any &v,
                  X3DFieldType type) {
  Fixture fix;
  // An outputOnly author field: every assignment emits (§29.2.4), so the
  // store receives the echo even when it equals the type default.
  fix.ctx.authorFields().addAuthorField(
      fix.script, AuthorFieldDecl{"echo", type, AccessType::OutputOnly, {}});
  ScriptHandle h = backend.load(fix.script,
      "function set_echo(value, ts) { echo = value; }", fix.sai);
  if (h == kInvalidScriptHandle) return {};
  backend.initialize(h);
  backend.invoke(h, "set_echo", v, type, 0.0);
  fix.ctx.process();
  std::any out = fix.ctx.authorFields().getValue(fix.script, "echo");
  backend.shutdown(h);
  fix.ctx.authorFields().erase(fix.script);
  return out;
}

// Cases for the engines that run in this process. An external host reads the
// outputs after every call it gets, since its program can also run code between
// calls (a promise).
void runInProcessCases(ScriptEngine &backend) {
  SUBCASE("outputs are collected only after script code ran") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script, AuthorFieldDecl{"level", X3DFieldType::SFFloat,
                                                     AccessType::InputOutput, std::any(1.0f)});
    store.addAuthorField(fix.script, AuthorFieldDecl{"count", X3DFieldType::SFInt32,
                                                     AccessType::OutputOnly, {}});
    store.addAuthorField(fix.script, AuthorFieldDecl{"out", X3DFieldType::SFVec3f,
                                                     AccessType::OutputOnly, {}});
    ScriptHandle h = loadSource(backend, fix,
        "var reads = 0, tried = false;"
        "function initialize() {"
        "  var stored = level;"
        "  Object.defineProperty(this, 'level', {"
        "    get: function() { ++reads; return stored; },"
        "    set: function(v) { stored = v; out = new SFVec3f(v, 0, 0); }});"
        "}"
        "function go(val, ts) { count = reads; }"
        "function once(val, ts) {"
        "  out = {get x() { if (!tried) { tried = true; throw new Error('not yet'); } return 4; },"
        "         y: 5, z: 6};"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);  // reads `level` once
    for (int tick = 1; tick <= 3; ++tick) {
      backend.prepareEvents(h, tick);
      backend.invoke(h, "absent", std::any(1.0), X3DFieldType::SFTime, tick);
      backend.eventsProcessed(h, tick);
    }
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 4.0);
    fix.ctx.process();
    CHECK(std::any_cast<SFInt32>(store.getValue(fix.script, "count")) == 1);

    // An update can run a setter of the script's; what it assigned goes out.
    store.setValue(fix.script, "level", std::any(3.0f));
    backend.updateField(h, "level", std::any(3.0f), X3DFieldType::SFFloat);
    backend.invoke(h, "set_level", std::any(3.0f), X3DFieldType::SFFloat, 5.0);
    fix.ctx.process();
    CHECK(std::any_cast<SFVec3f>(store.getValue(fix.script, "out")) == SFVec3f{3, 0, 0});

    // A value that could not be read is tried again at the next collection.
    backend.invoke(h, "once", std::any(1.0), X3DFieldType::SFTime, 6.0);
    fix.ctx.process();
    CHECK(std::any_cast<SFVec3f>(store.getValue(fix.script, "out")) == SFVec3f{3, 0, 0});
    backend.eventsProcessed(h, 6.0);
    fix.ctx.process();
    CHECK(std::any_cast<SFVec3f>(store.getValue(fix.script, "out")) == SFVec3f{4, 5, 6});
    backend.shutdown(h);
    store.erase(fix.script);
  }
}

// One built-in call can loop as long as its argument claims to be, and a
// compare of two long strings costs more than thousands of statements.
// For engines that interrupt a call in place; an external host is killed instead.
inline void runBuiltinBudgetCases(ScriptEngine &backend) {
  using Clock = std::chrono::steady_clock;
  for (const char *body : {
           "[].join.call({length: 4e9}, '');",
           "[].reverse.call({length: 4e9});",
           "[].shift.call({length: 4e9});",
           "[].some.call({length: 4e9}, isNaN);",
           "[].concat.call(big, big);",
           "a.indexOf(b);",
           "a.lastIndexOf(b);",
           "a.split(b);",
           "for (;;) +a;",
           "for (;;) a.indexOf('c');",
           "for (;;) a < a2;",
           "var o = {}; for (var i = 0; i < 1e5; i++) o['k' + i] = i;"
           " for (;;) for (var k in o) break;",
           "JSON.stringify(big);",
           "/^(a+)+$/.test('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab');",
       }) {
    INFO(std::string(body));
    Fixture fix;
    fix.ctx.authorFields().addAuthorField(
        fix.script, AuthorFieldDecl{"ok", X3DFieldType::SFBool, AccessType::OutputOnly, {}});
    const ScriptHandle h = loadSource(backend, fix,
        "var half = 'a'; for (var k = 0; k < 19; k++) half += half; var a = half + half + 'c', a2 = half + half + 'd';"
        "var b = half + 'b', big = []; big.length = 4e9;"
        "function go(v, t) {" + std::string(body) + " ok = true; }"
        "function fine(v, t) { ok = false; }");
    INFO(fix.sai.log());
    REQUIRE(h != kInvalidScriptHandle);
    backend.setCallBudget(std::chrono::milliseconds(50));
    const auto begin = Clock::now();
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    // A generous bound: sanitizer builds are slow. Without the budget these
    // take from minutes to centuries.
    CHECK(Clock::now() - begin < std::chrono::seconds(10));
    fix.ctx.process();
    CHECK_FALSE(fix.ctx.authorFields().getValue(fix.script, "ok").has_value());
    const std::string log = fix.sai.log();
    INFO(log);
    CHECK((log.find("interrupted") != std::string::npos || log.find("timeout") != std::string::npos));
    backend.setCallBudget(ScriptEngine::kDefaultCallBudget);
    backend.invoke(h, "fine", std::any(1.0), X3DFieldType::SFTime, 2.0);
    fix.ctx.process();
    CHECK(fix.ctx.authorFields().getValue(fix.script, "ok").has_value());
    backend.shutdown(h);
    fix.ctx.authorFields().erase(fix.script);
  }
}

// An MFString of one long string repeated is refused before it fills the host.
// An external host's message limit refuses a much smaller one.
inline void runLongMFStringCase(ScriptEngine &backend) {
  Fixture fix;
  fix.ctx.authorFields().addAuthorField(
      fix.script, AuthorFieldDecl{"out", X3DFieldType::MFString, AccessType::OutputOnly, {}});
  const ScriptHandle h = loadSource(backend, fix,
      "var s = 'aaaaaaaaaa'; for (var k = 0; k < 17; k++) s += s;"
      "function go(n, t) { var list = []; while (list.length < n) list.push(s); out = list; }");
  REQUIRE(h != kInvalidScriptHandle);
  backend.invoke(h, "go", std::any(2.0f), X3DFieldType::SFFloat, 1.0);
  fix.ctx.process();
  CHECK(fix.ctx.authorFields().getValue(fix.script, "out").has_value());
  CHECK(fix.sai.log().empty());
  backend.invoke(h, "go", std::any(100000.0f), X3DFieldType::SFFloat, 2.0);
  CHECK(fix.sai.log().find("bytes of text") != std::string::npos);
  fix.ctx.process();
  const auto value = fix.ctx.authorFields().getValue(fix.script, "out");
  CHECK(std::any_cast<const MFString &>(value).size() == 2);
  backend.shutdown(h);
  fix.ctx.authorFields().erase(fix.script);
}

// The cases both engines must pass, one SUBCASE each; call from a TEST_CASE.
// Date cases keep their existing identifiers in each test binary.
void runSharedCases(ScriptEngine &backend, const char *dateCase) {
  // decodeInlineSource strips "ecmascript:" correctly.

  SUBCASE("T1: decodeInlineSource strips the scheme") {
    MFString url;
    url.push_back("ecmascript:function initialize() { }");
    std::string src = ScriptSystem::decodeInlineSource(url);
    CHECK_MESSAGE((!src.empty()), "T1a: decodeInlineSource ecmascript: non-empty");
    CHECK_MESSAGE((src == "function initialize() { }"), "T1a: decodeInlineSource strips prefix");

    MFString url2;
    url2.push_back("javascript:function foo() { }");
    std::string src2 = ScriptSystem::decodeInlineSource(url2);
    CHECK_MESSAGE((!src2.empty()), "T1b: decodeInlineSource javascript: non-empty");
    CHECK_MESSAGE((src2 == "function foo() { }"), "T1b: decodeInlineSource javascript: strips prefix");
  }

  SUBCASE("a refused write to a node throws the SAI exception object") {
    Fixture fix;
    fix.ctx.authorFields().addAuthorField(
        fix.script, AuthorFieldDecl{"target", X3DFieldType::SFNode, AccessType::InitializeOnly,
                                    std::any(SFNode(std::make_shared<Transform>()))});
    ScriptHandle h = loadSource(backend, fix,
        "function initialize() {"
        " try { target.missing = 1; } catch (e) {"
        "  Browser.print(e instanceof InvalidFieldException && e.code === X3DException.SAI_INVALID_FIELD); }"
        " try { target.bboxSize = new SFVec3f(1, 1, 1); } catch (e) {"
        "  Browser.print(e instanceof InvalidFieldException && e.code === X3DException.SAI_INVALID_ACCESS_TYPE); }"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    CHECK(fix.sai.log() == "truetrue");
  }

  SUBCASE("a field type a Script never named works like one it did") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix,
        "function SFVec2f(x) { this.mine = x; }"            // its own declaration
        "var SFColor = 7; SFVec4f = 'assigned';"            // its own values
        "Object.defineProperty = Object.create = function () { throw new Error('replaced'); };"
        "function p(v) { Browser.print(v + ';'); }"
        "function show(v, t) {"
        "  p(new SFVec2f(3).mine); p(SFColor); p(SFVec4f);"
        "  p(v.r + v.g + v.b); p(typeof v.getHSV);"         // a value of the hidden SFColor type
        "  p(typeof SFVec3d); p('MFVec3f' in this);"
        "  p(new SFVec3d(1, 2, 3).add(new SFVec3d(1, 1, 1))); p(SFVec3d === SFVec3d);"
        "  var m = new MFVec3f(new SFVec3f(1, 2, 3)); m.length = 2;"
        "  p(m instanceof Array); p(m[1]);"
        "  p(new SFMatrix3f().multVecMatrix(new SFVec2d(4, 5)));"
        "  p(new SFVec3f(1, 2, 3)[2]); }");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "show", std::any(SFColor{1, 1, 1}), X3DFieldType::SFColor, 0.0);
    CHECK(fix.sai.log() == "3;7;assigned;3;function;function;true;2 3 4;true;true;0 0 0;4 5;3;");
  }

  SUBCASE("field arrays use their original built-ins even on first use by a handler") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix,
        "var Proxy = 3, Array = 4;"
        "function show(v) {"
        "  v[1].x = 5;"
        "  Browser.print(v[0].add(v[1]) + ';' + new MFFloat(6, 7).join(',') + ';' + (Proxy + Array));"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "show", std::any(MFVec3f{{1, 2, 3}}), X3DFieldType::MFVec3f, 0.0);
    CHECK(fix.sai.log() == "6 2 3;6,7;7");
  }

  SUBCASE("freezing Object.prototype before first use preserves field methods") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix,
        "Object.freeze(Object.prototype);"
        "function initialize() { Browser.print(new SFVec3f(1, 2, 3).multiply(2).toString()); }");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    CHECK(fix.sai.log() == "2 4 6");
  }

  SUBCASE("a frozen global object still offers the field types") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix,
        "Object.freeze(this);"
        "function show(v, t) { Browser.print(new SFVec3f(1, 2, 3).add(v) + ' ' + (SFVec3f === SFVec3f)); }");
    if (h != kInvalidScriptHandle) { // an engine may refuse to freeze its global object
      backend.initialize(h);
      backend.invoke(h, "show", std::any(SFVec3f{1, 1, 1}), X3DFieldType::SFVec3f, 0.0);
      CHECK(fix.sai.log() == "2 3 4 true");
    }
  }

  SUBCASE("a field with a fixed set of values is a string to the Script") {
    Fixture fix;
    fix.script.setDirectOutputUnchecked(true);
    const auto style = std::make_shared<x3d::nodes::FontStyle>();
    const auto surface = std::make_shared<x3d::nodes::CollisionCollection>();
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script, AuthorFieldDecl{"style", X3DFieldType::SFNode,
                                                     AccessType::InitializeOnly, std::any(SFNode(style))});
    store.addAuthorField(fix.script, AuthorFieldDecl{"surface", X3DFieldType::SFNode,
                                                     AccessType::InitializeOnly, std::any(SFNode(surface))});
    const auto token = [](const X3DNode &node, const char *name) {
      for (const auto &info : node.fields())
        if (info.x3dName == name) return info.getEnumString(node);
      return std::string("no such field");
    };
    ScriptHandle h = loadSource(backend, fix,
        "function show() {"
        "  Browser.print(typeof style.style + ' ' + style.style + ' ' + style.justify.length + ' ' +"
        "                style.justify[0] + ';'); }"
        "function whole(v, t) {"
        "  show(); style.style = 'BOLD'; style.justify = new MFString('MIDDLE', 'END');"
        "  surface.appliedParameters = new MFString('BOUNCE', 'SLIP-2'); }"
        "function part(v, t) {"
        "  show(); Browser.print(surface.appliedParameters[1]);"
        "  style.justify[0] = 'END'; surface.appliedParameters[1] = 'SPEED_1'; }"
        "function wrong(v, t) { style.style = 'WIDE'; style.justify[0] = 'TOP'; }");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    const auto call = [&](const char *name) {
      backend.invoke(h, name, std::any(SFBool(true)), X3DFieldType::SFBool, 0.0);
      fix.functionReturned();
    };
    call("whole");
    CHECK(token(*style, "style") == "BOLD");
    CHECK(token(*style, "justify") == "MIDDLE END");
    CHECK(token(*surface, "appliedParameters") == "BOUNCE SLIP_2");
    call("part");
    CHECK(token(*style, "justify") == "END END");
    CHECK(token(*surface, "appliedParameters") == "BOUNCE SPEED_1");
    call("wrong");
    CHECK(token(*style, "style") == "BOLD");
    CHECK(token(*style, "justify") == "END END");
    CHECK(fix.sai.log() == "string PLAIN 1 BEGIN;string BOLD 2 MIDDLE;SLIP_2");
  }

  // load() succeeds for a trivial script; returns non-zero handle.

  SUBCASE("T2-T7: lifecycle of a trivial script") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix,
        "var _initCalled = false;"
        "function initialize() { _initCalled = true; }");
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T2: load trivial script succeeds");

    // initialize() calls the script's initialize() without crash.

    backend.initialize(h);
    CHECK_MESSAGE((true), "T3: initialize() runs without crash");

    // invoke() dispatches to a handler by name without crash.

    backend.invoke(h, "initialize", std::any{}, X3DFieldType::SFBool, 0.0);
    CHECK_MESSAGE((true), "T4: invoke('initialize') runs without crash");

    // eventsProcessed() calls the script's eventsProcessed if defined.

    backend.eventsProcessed(h, 0.0);  // not defined in this script — no-op, no crash
    CHECK_MESSAGE((true), "T5: eventsProcessed() with no handler is a no-op");

    // prepareEvents() dispatches with a numeric timestamp without crash.

    backend.prepareEvents(h, 1.0);
    CHECK_MESSAGE((true), "T6: prepareEvents() with no handler is a no-op");

    // shutdown() destroys the context without crash.

    backend.shutdown(h);
    CHECK_MESSAGE((true), "T7: shutdown() runs without crash");
  }

  // load() fails for a script with a syntax error -> kInvalidScriptHandle.

  SUBCASE("T8: a syntax error fails to load") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix, "function broken( { bad syntax");
    CHECK_MESSAGE((h == kInvalidScriptHandle), "T8: load with syntax error returns kInvalidScriptHandle");
  }

  // eventsProcessed() handler IS called when defined.

  SUBCASE("a short call budget covers the script's source, not the engine's setup") {
    const auto budget = backend.callBudget();
    // The setup alone takes longer than this in a debug build. A machine that
    // stalls can still end one small source, so one of 50 must load.
    backend.setCallBudget(std::chrono::milliseconds(1));
    bool loaded = false;
    for (int i = 0; i < 50 && !loaded; ++i) {
      Fixture fix;
      const ScriptHandle h = loadSource(backend, fix, "function go(v, t) {}");
      loaded = h != kInvalidScriptHandle;
      if (loaded) backend.shutdown(h);
    }
    CHECK(loaded);
    {
      Fixture fix;
      CHECK(loadSource(backend, fix, "for (;;) {}") == kInvalidScriptHandle);
    }
    backend.setCallBudget(budget);
  }
  SUBCASE("T9: eventsProcessed handler") {
    Fixture fix;
    // Script sets a global flag when eventsProcessed() is called.
    ScriptHandle h = loadSource(backend, fix,
        "var _epCalled = false;"
        "function eventsProcessed() { _epCalled = true; }");
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T9: load eventsProcessed script");
    backend.initialize(h);
    backend.eventsProcessed(h, 0.0);
    CHECK_MESSAGE((true), "T9: eventsProcessed() with handler runs without crash");
    backend.shutdown(h);
  }

  // load multiple scripts — each gets an independent context.

  SUBCASE("T10: two scripts have separate contexts") {
    Fixture fix1, fix2;
    ScriptHandle h1 = loadSource(backend, fix1,
        "var id = 'script_one';");
    ScriptHandle h2 = loadSource(backend, fix2,
        "var id = 'script_two';");
    CHECK_MESSAGE((h1 != kInvalidScriptHandle), "T10: first script loads");
    CHECK_MESSAGE((h2 != kInvalidScriptHandle), "T10: second script loads");
    CHECK_MESSAGE((h1 != h2), "T10: handles are distinct");
    backend.shutdown(h1);
    backend.shutdown(h2);
    CHECK_MESSAGE((true), "T10: both scripts shut down without crash");
  }

  // prepareEvents() IS called when defined; passes a numeric timestamp.

  SUBCASE("T11: prepareEvents handler") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix,
        "var _prepCalled = false;"
        "function prepareEvents(now) { _prepCalled = true; }");
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T11: load prepareEvents script");
    backend.prepareEvents(h, 42.0);
    CHECK_MESSAGE((true), "T11: prepareEvents() with handler runs without crash");
    backend.shutdown(h);
  }

  // field marshalling round-trips (std::any -> JS -> std::any) per type.

  SUBCASE("T12: field values round-trip through the seam") {
    // scalars
    CHECK_MESSAGE((std::any_cast<SFBool>(roundTrip(backend, SFBool(true), X3DFieldType::SFBool))), "T12: SFBool round-trips");
    CHECK_MESSAGE((std::any_cast<SFInt32>(roundTrip(backend, SFInt32(-42), X3DFieldType::SFInt32))
              == -42), "T12: SFInt32 round-trips");
    CHECK_MESSAGE((nearly(std::any_cast<SFFloat>(
              roundTrip(backend, SFFloat(3.5f), X3DFieldType::SFFloat)), 3.5)), "T12: SFFloat round-trips");
    CHECK_MESSAGE((nearly(std::any_cast<SFDouble>(
              roundTrip(backend, SFDouble(2.71828), X3DFieldType::SFDouble)), 2.71828)), "T12: SFDouble round-trips");
    CHECK_MESSAGE((nearly(std::any_cast<SFTime>(
              roundTrip(backend, SFTime(123456.5), X3DFieldType::SFTime)), 123456.5)), "T12: SFTime round-trips");
    CHECK_MESSAGE((std::any_cast<SFString>(
              roundTrip(backend, SFString("héllo"), X3DFieldType::SFString)) == "héllo"), "T12: SFString round-trips (UTF-8)");
    {
      SFString in = SFString("héllo") + '\0' + "tail";
      auto out = std::any_cast<SFString>(
          roundTrip(backend, in, X3DFieldType::SFString));
      CHECK_MESSAGE((out == in), "T12: SFString round-trips with an embedded NUL");
    }

    // structured SF
    {
      SFVec2f in{1.5f, -2.5f};
      auto out = std::any_cast<SFVec2f>(roundTrip(backend, in, X3DFieldType::SFVec2f));
      CHECK_MESSAGE((nearly(out.x, 1.5) && nearly(out.y, -2.5)), "T12: SFVec2f round-trips");
    }
    {
      SFVec3f in{1, 2, 3};
      auto out = std::any_cast<SFVec3f>(roundTrip(backend, in, X3DFieldType::SFVec3f));
      CHECK_MESSAGE((nearly(out.x, 1) && nearly(out.y, 2) && nearly(out.z, 3)), "T12: SFVec3f round-trips");
    }
    {
      SFVec3d in{1.25, 2.5, 3.75};
      auto out = std::any_cast<SFVec3d>(roundTrip(backend, in, X3DFieldType::SFVec3d));
      CHECK_MESSAGE((nearly(out.x, 1.25) && nearly(out.y, 2.5) && nearly(out.z, 3.75)), "T12: SFVec3d round-trips");
    }
    {
      SFVec4f in{1, 2, 3, 4};
      auto out = std::any_cast<SFVec4f>(roundTrip(backend, in, X3DFieldType::SFVec4f));
      CHECK_MESSAGE((nearly(out.x, 1) && nearly(out.w, 4)), "T12: SFVec4f round-trips");
    }
    {
      SFColor in{0.1f, 0.2f, 0.3f};
      auto out = std::any_cast<SFColor>(roundTrip(backend, in, X3DFieldType::SFColor));
      CHECK_MESSAGE((nearly(out.r, 0.1) && nearly(out.g, 0.2) && nearly(out.b, 0.3)), "T12: SFColor round-trips");
    }
    {
      SFColorRGBA in{0.1f, 0.2f, 0.3f, 0.4f};
      auto out =
          std::any_cast<SFColorRGBA>(roundTrip(backend, in, X3DFieldType::SFColorRGBA));
      CHECK_MESSAGE((nearly(out.r, 0.1) && nearly(out.a, 0.4)), "T12: SFColorRGBA round-trips");
    }
    {
      SFRotation in{0, 1, 0, 1.5708f};
      auto out =
          std::any_cast<SFRotation>(roundTrip(backend, in, X3DFieldType::SFRotation));
      CHECK_MESSAGE((nearly(out.y, 1) && nearly(out.angle, 1.5708)), "T12: SFRotation round-trips (axis-angle)");
    }

    // MF
    {
      MFInt32 in{1, 2, 3, 4, 5};
      auto out = std::any_cast<MFInt32>(roundTrip(backend, in, X3DFieldType::MFInt32));
      CHECK_MESSAGE((out.size() == 5 && out[0] == 1 && out[4] == 5), ("T12: MFInt32 round-trips (array-like + length)"));
    }
    {
      MFFloat in{0.5f, 1.5f, 2.5f};
      auto out = std::any_cast<MFFloat>(roundTrip(backend, in, X3DFieldType::MFFloat));
      CHECK_MESSAGE((out.size() == 3 && nearly(out[1], 1.5)), "T12: MFFloat round-trips");
    }
    {
      MFString in{"a", "bb", "ccc"};
      auto out = std::any_cast<MFString>(roundTrip(backend, in, X3DFieldType::MFString));
      CHECK_MESSAGE((out.size() == 3 && out[2] == "ccc"), "T12: MFString round-trips");
    }
    {
      MFString in{"", SFString("left") + '\0' + "right", "tail"};
      auto out = std::any_cast<MFString>(
          roundTrip(backend, in, X3DFieldType::MFString));
      CHECK_MESSAGE((out == in), "T12: MFString round-trips empty and embedded-NUL strings");
    }
    {
      MFVec3f in{{1, 0, 0}, {0, 1, 0}};
      auto out = std::any_cast<MFVec3f>(roundTrip(backend, in, X3DFieldType::MFVec3f));
      CHECK_MESSAGE((out.size() == 2 && nearly(out[1].y, 1)), "T12: MFVec3f round-trips");
    }
    {
      MFColor in{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
      auto out = std::any_cast<MFColor>(roundTrip(backend, in, X3DFieldType::MFColor));
      CHECK_MESSAGE((out.size() == 3 && nearly(out[2].b, 1)), "T12: MFColor round-trips");
    }
    // empty MF round-trips to empty.
    {
      MFFloat in{};
      auto out = std::any_cast<MFFloat>(roundTrip(backend, in, X3DFieldType::MFFloat));
      CHECK_MESSAGE((out.empty()), "T12: empty MFFloat round-trips to empty");
    }

    // SFImage (3-component 2x2) round-trips byte-for-byte.
    {
      SFImage in{2, 2, 3,
                 {0xFF, 0x00, 0x00,  // pixel 0 = red
                  0x00, 0xFF, 0x00,  // pixel 1 = green
                  0x00, 0x00, 0xFF,  // pixel 2 = blue
                  0xFF, 0xFF, 0x00}};// pixel 3 = yellow
      auto out = std::any_cast<SFImage>(roundTrip(backend, in, X3DFieldType::SFImage));
      CHECK_MESSAGE((out.width == 2 && out.height == 2 && out.numComponents == 3), "T12: SFImage header round-trips");
      CHECK_MESSAGE((out.data == in.data), "T12: SFImage pixel bytes round-trip");
    }
    // SFImage empty (0 0 0) round-trips.
    {
      SFImage in{0, 0, 0, {}};
      auto out = std::any_cast<SFImage>(roundTrip(backend, in, X3DFieldType::SFImage));
      CHECK_MESSAGE((out.width == 0 && out.height == 0 && out.numComponents == 0), "T12: SFImage empty header round-trips");
      CHECK_MESSAGE((out.data.empty()), "T12: SFImage empty data round-trips");
    }
    // MFImage round-trips (two images of differing component counts).
    {
      MFImage in{SFImage{1, 1, 1, {0x42}},
                 SFImage{2, 1, 3, {0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00}}};
      auto out = std::any_cast<MFImage>(roundTrip(backend, in, X3DFieldType::MFImage));
      CHECK_MESSAGE((out.size() == 2), "T12: MFImage round-trips element count");
      CHECK_MESSAGE((out[0].width == 1 && out[0].numComponents == 1 && out[0].data[0] == 0x42), "T12: MFImage[0] (1-comp) round-trips");
      CHECK_MESSAGE((out[1].width == 2 && out[1].numComponents == 3), "T12: MFImage[1] (3-comp) header round-trips");
      CHECK_MESSAGE((out[1].data == in[1].data), "T12: MFImage[1] pixel bytes round-trip");
    }
    // Scalar matrices use flat row-major arrays.
    {
      SFMatrix3f in{}; in.matrix[0][0] = 1.5f; in.matrix[2][2] = 9.5f;
      auto out = std::any_cast<SFMatrix3f>(
          roundTrip(backend, in, X3DFieldType::SFMatrix3f));
      CHECK_MESSAGE((nearly(out.matrix[0][0], 1.5) && nearly(out.matrix[2][2], 9.5)), "T12: SFMatrix3f cells preserved");
    }
    {
      SFMatrix4d in{}; in.matrix[0][0] = 3.25; in.matrix[3][3] = 19.75;
      auto out = std::any_cast<SFMatrix4d>(
          roundTrip(backend, in, X3DFieldType::SFMatrix4d));
      CHECK_MESSAGE((nearly(out.matrix[0][0], 3.25) && nearly(out.matrix[3][3], 19.75)), "T12: SFMatrix4d cells preserved");
    }
    // Multi-value matrices preserve their count and selected cells.
    {
      MFMatrix3f in{SFMatrix3f{}, SFMatrix3f{}};
      in[0].matrix[0][0] = 1.5f; in[0].matrix[2][2] = 9.5f;
      in[1].matrix[0][0] = -2.0f; in[1].matrix[2][2] = 7.0f;
      auto out = std::any_cast<MFMatrix3f>(roundTrip(backend, in, X3DFieldType::MFMatrix3f));
      CHECK_MESSAGE((out.size() == 2), "T12: MFMatrix3f round-trips count");
      CHECK_MESSAGE((nearly(out[0].matrix[0][0], 1.5) && nearly(out[0].matrix[2][2], 9.5)), "T12: MFMatrix3f[0] cells preserved");
      CHECK_MESSAGE((nearly(out[1].matrix[0][0], -2.0) && nearly(out[1].matrix[2][2], 7.0)), "T12: MFMatrix3f[1] cells preserved");
    }
    {
      MFMatrix4f in{SFMatrix4f{}, SFMatrix4f{}};
      in[0].matrix[0][0] = 1.0f; in[0].matrix[3][3] = 16.0f;
      in[1].matrix[0][0] = -1.0f; in[1].matrix[3][3] = 15.0f;
      auto out = std::any_cast<MFMatrix4f>(roundTrip(backend, in, X3DFieldType::MFMatrix4f));
      CHECK_MESSAGE((out.size() == 2), "T12: MFMatrix4f round-trips count");
      CHECK_MESSAGE((nearly(out[0].matrix[0][0], 1.0) && nearly(out[0].matrix[3][3], 16.0)), "T12: MFMatrix4f[0] cells preserved");
      CHECK_MESSAGE((nearly(out[1].matrix[3][3], 15.0)), "T12: MFMatrix4f[1] last cell preserved");
      CHECK_MESSAGE((out.size() == 2 && nearly(out[0].matrix[3][3], 16.0) &&
                nearly(out[1].matrix[3][3], 15.0)), "T12: MFMatrix4f cells preserved");
    }
    {
      MFMatrix3d in{SFMatrix3d{}, SFMatrix3d{}};
      in[0].matrix[0][0] = 0.5; in[0].matrix[2][2] = 9.25;
      auto out = std::any_cast<MFMatrix3d>(roundTrip(backend, in, X3DFieldType::MFMatrix3d));
      CHECK_MESSAGE((out.size() == 2), "T12: MFMatrix3d round-trips count");
      CHECK_MESSAGE((nearly(out[0].matrix[0][0], 0.5) && nearly(out[0].matrix[2][2], 9.25)), "T12: MFMatrix3d[0] cells preserved");
    }
    {
      MFMatrix4d in{SFMatrix4d{}, SFMatrix4d{}};
      in[0].matrix[0][0] = 3.25; in[0].matrix[3][3] = 19.75;
      auto out = std::any_cast<MFMatrix4d>(roundTrip(backend, in, X3DFieldType::MFMatrix4d));
      CHECK_MESSAGE((out.size() == 2), "T12: MFMatrix4d round-trips count");
      CHECK_MESSAGE((nearly(out[0].matrix[0][0], 3.25) && nearly(out[0].matrix[3][3], 19.75)), "T12: MFMatrix4d[0] cells preserved");
    }
  }

  // Handler dispatch exposes both the value and timestamp through Browser.print.

  SUBCASE("T13: input event handler gets value and timestamp") {
    Fixture fix;
    ScriptHandle h = loadSource(backend, fix,
        "var seenVal = 0; var seenTs = 0;"
        "function set_fraction(value, timestamp) {"
        "  seenVal = value; seenTs = timestamp;"
        "  Browser.print('f=' + value + ',t=' + timestamp);"
        "}");
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T13: load handler script");
    backend.initialize(h);
    backend.invoke(h, "set_fraction", std::any(SFFloat(0.75f)),
                   X3DFieldType::SFFloat, 9.0);
    CHECK_MESSAGE((fix.sai.log() == "f=0.75,t=9"), "T13: handler received value=0.75 and timestamp=9 (via print)");
    backend.shutdown(h);
  }

  // Browser object — getName/getVersion/currentTime/print.

  SUBCASE("T14: Browser name, version, currentTime and print") {
    Fixture fix;
    fix.ctx.tick(5.0);  // advance the clock so currentTime reads 5
    ScriptHandle h = loadSource(backend, fix,
        "function initialize() {"
        "  Browser.print(Browser.getName() + '|' + Browser.getVersion()"
        "                + '|' + Browser.currentTime);"
        "}");
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T14: load Browser script");
    backend.initialize(h);
    CHECK_MESSAGE((fix.sai.log() == "x3d-cpp-gen|dev|5"), "T14: Browser.getName/getVersion/currentTime backed by SaiContext");
    backend.shutdown(h);
  }

  // Browser object — getName/getVersion/currentTime/currentFrameRate/print.

  SUBCASE("T14: Browser currentFrameRate") {
    Fixture fix;
    fix.ctx.tick(5.0);                 // advance clock so currentTime reads 5
    fix.sai.setCurrentFrameRate(60.0); // so currentFrameRate reads 60
    ScriptHandle h = loadSource(backend, fix,
        "function initialize() {"
        "  Browser.print(Browser.getName() + '|' + Browser.getVersion()"
        "                + '|' + Browser.currentTime"
        "                + '|' + Browser.currentFrameRate);"
        "}");
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T14: load Browser script");
    backend.initialize(h);
    CHECK_MESSAGE((fix.sai.log() == "x3d-cpp-gen|dev|5|60"), "T14: Browser getName/getVersion/currentTime/currentFrameRate backed "
          "by SaiContext");
    backend.shutdown(h);
  }

  // end-to-end — a handler uses Browser.addRoute to wire two real nodes,
  //      and driving the source then fans out through the new route. directOutput
  //      must be TRUE for the script to add routes (§29.4.1).

  SUBCASE("T15: Browser.addRoute wires two nodes") {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);  // allow dynamic addRoute
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");

    auto a = std::make_shared<Transform>();
    auto b = std::make_shared<Transform>();
    a->setTranslation(SFVec3f{0, 0, 0});
    b->setTranslation(SFVec3f{0, 0, 0});

    // Two SFNode-valued handler invocations deliver 'from' then 'to' (each as an
    // SFNode value arg, exercising SFNode marshalling), and set_to wires the
    // route via Browser.addRoute.
    ScriptHandle h2 = backend.load(script,
        "var fromN = null;"
        "function set_from(node, t) { fromN = node; }"
        "function set_to(node, t) {"
        "  Browser.addRoute(fromN, 'translation', node, 'translation');"
        "  Browser.addRoute(fromN, 'translation_changed', node, 'set_translation');"
        "}", sai);
    CHECK_MESSAGE((h2 != kInvalidScriptHandle), "T15: load from/to wiring script");
    backend.initialize(h2);
    backend.invoke(h2, "set_from", std::any(SFNode(a)),
                   X3DFieldType::SFNode, 1.0);
    backend.invoke(h2, "set_to", std::any(SFNode(b)),
                   X3DFieldType::SFNode, 1.0);
    CHECK_MESSAGE((ctx.graph().routeCount() == 1), "T15: duplicate Browser.addRoute calls with aliases establish one edge");

    // Drive the source: a.translation -> (route) -> b.translation.
    ctx.postEvent(a.get(), "translation", std::any(SFVec3f{7, 8, 9}));
    ctx.process();
    SFVec3f bt = b->getTranslation();
    CHECK_MESSAGE((nearly(bt.x, 7) && nearly(bt.y, 8) && nearly(bt.z, 9)), "T15: end-to-end — script-added route carried the event a->b");
    backend.shutdown(h2);
  }

  // SFNode handles are unforgeable — a script that clones a node
  //       handle's own properties onto a plain object (or guesses the internal
  //       key) must not obtain a node reference. A forged handle would let
  //       hostile content aim the runtime at an arbitrary address.

  SUBCASE("T15b: node handles cannot be forged") {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    auto a = std::make_shared<Transform>();

    ScriptHandle h = backend.load(script,
        "function forge(node, t) {"
        "  var f = {};"
        "  Object.getOwnPropertyNames(node).forEach(function (k) {"
        "    f[k] = node[k]; });"
        "  f['\\u00ffx3dNodeId'] = 1; f['\\u00ffx3dNodeLo'] = 1;"
        "  try { Browser.addRoute(f, 'translation', f, 'translation'); }"
        "  catch (e) {}"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T15b: load forging script");
    backend.initialize(h);
    backend.invoke(h, "forge", std::any(SFNode(a)), X3DFieldType::SFNode, 1.0);
    CHECK_MESSAGE((ctx.graph().routeCount() == 0), "T15b: a cloned/forged node handle does not resolve to a node");
    backend.shutdown(h);
  }

  // a script's SFNode is a real node reference (ISO/IEC 19777-1): an
  // SFNode the script writes out shares ownership with the scene (like
  //       DEF/USE), and a handle whose node the scene has since dropped
  //       resolves to null — Browser.addRoute reports INVALID_NODE instead of
  //       touching freed memory.

  SUBCASE("T15c: node handles hold their nodes") {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"echo", X3DFieldType::SFNode,
                                AccessType::InputOutput, {}});
    auto a = std::make_shared<Transform>();

    ScriptHandle h = backend.load(script,
        "var held = null;"
        "function keep(n, t) { held = n; echo = n; }"
        "function wire(v, t) {"
        "  try { Browser.addRoute(held, 'translation', held, 'translation'); }"
        "  catch (e) { Browser.print('invalid'); }"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T15c: load node-holding script");
    backend.initialize(h);
    backend.invoke(h, "keep", std::any(SFNode(a)), X3DFieldType::SFNode, 1.0);

    std::any out = ctx.authorFields().getValue(script, "echo");
    const SFNode *outNode = std::any_cast<SFNode>(&out);
    CHECK_MESSAGE((outNode && outNode->get() == a.get() &&
              !outNode->owner_before(a) && !a.owner_before(*outNode)), "T15c: script SFNode output shares the node's real ownership");

    // Drain the cascade: the script's `echo` output is a pending event, and a
    // pending event legitimately owns its SFNode value until delivered.
    ctx.process();
    std::weak_ptr<Transform> weak = a;
    a.reset();
    out.reset();
    ctx.authorFields().erase(script);
    CHECK_MESSAGE((weak.expired()), "T15c: the script's handle does not keep a dropped node alive");
    backend.invoke(h, "wire", std::any(1.0), X3DFieldType::SFTime, 2.0);
    CHECK_MESSAGE((sai.log() == "invalid" && ctx.graph().routeCount() == 0), "T15c: a handle to a destroyed node is INVALID_NODE, not a "
          "dangling pointer");
    backend.shutdown(h);
  }

  // Browser.addRoute validates like a document ROUTE (ISO/IEC 19775-2
  //       INVALID_FIELD): unknown field, wrong direction and type mismatch are
  //       rejected; set_/_changed aliases of an inputOutput field are accepted.

  SUBCASE("T15d: addRoute validates like a document ROUTE") {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    auto a = std::make_shared<Transform>();

    ScriptHandle h = backend.load(script,
        "function t(n, ts) {"
        "  var errs = 0;"
        "  try { Browser.addRoute(n, 'nope', n, 'translation'); }"
        "  catch (e) { errs++; }"
        "  try { Browser.addRoute(n, 'translation', n, 'rotation'); }"
        "  catch (e) { errs++; }"
        "  try { Browser.addRoute(n, 'addChildren', n, 'children'); }"
        "  catch (e) { errs++; }"
        "  Browser.addRoute(n, 'translation_changed', n, 'set_translation');"
        "  Browser.print('errs=' + errs);"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T15d: load route-validation script");
    backend.initialize(h);
    backend.invoke(h, "t", std::any(SFNode(a)), X3DFieldType::SFNode, 1.0);
    CHECK_MESSAGE((sai.log() == "errs=3"), "T15d: unknown field / type mismatch / non-output source rejected");
    CHECK_MESSAGE((ctx.graph().routeCount() == 1), "T15d: a valid aliased route is added");
    backend.shutdown(h);
  }

  // hostile author-field values cannot crash the host. Reading a JS
  //       global back after a handler runs can execute script code (getters,
  //       toJSON, Proxy traps, a global accessor). A throw there must be
  //       contained: no process abort, no event emitted for that field, and the
  //       script keeps working afterwards.

  SUBCASE("T15f: hostile values during readback are contained") {
    struct HostileCase {
      const char *what;
      X3DFieldType type;
      const char *source;
      // toJSON only runs when there is a previous value to compare against, so
      // the first readback legitimately emits {1,2,3}; the throwing toJSON is
      // hit (and must be contained) on the next readback.
      bool firstReadbackEmits = false;
    };
    const HostileCase cases[] = {
        {"throwing getter", X3DFieldType::SFVec3f,
         "function go(v, t) {"
         "  out = { get x() { throw new Error('boom'); }, y: 0, z: 0 }; }"},
        {"throwing toJSON", X3DFieldType::SFVec3f,
         "function go(v, t) {"
         "  out = { x: 1, y: 2, z: 3, toJSON: function () { throw 1; } }; }",
         true},
        {"throwing global accessor", X3DFieldType::SFFloat,
         "Object.defineProperty(this, 'out', { configurable: true,"
         "  get: function () { throw new Error('boom'); } });"
         "function go(v, t) {}"},
        {"throwing handler accessor", X3DFieldType::SFFloat,
         "Object.defineProperty(this, 'go', { configurable: true,"
         "  get: function () { throw new Error('boom'); } });"},
        {"Proxy MF array", X3DFieldType::MFFloat,
         "function go(v, t) {"
         "  out = new Proxy([1, 2, 3], { get: function (o, k) {"
         "    if (k === 'length') return 3; throw new Error('boom'); } }); }"},
        // A forged length costs the script nothing but would size a native
        // vector of billions of elements: refused, not converted.
        {"array-like with a huge length", X3DFieldType::MFVec3f,
         "function go(v, t) { out = { length: 4000000000 }; }"},
        {"sparse array with a huge length", X3DFieldType::MFFloat,
         "function go(v, t) { var a = []; a.length = 4000000000; out = a; }"},
        {"SFImage with a huge pixel array", X3DFieldType::SFImage,
         "function go(v, t) {"
         "  out = { x: 65536, y: 65536, comp: 4, array: { length: 4000000000 } }; }"},
    };
    for (const HostileCase &c : cases) {
      X3DExecutionContext ctx;
      Script script;
      SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
      ctx.authorFields().addAuthorField(
          script, AuthorFieldDecl{"out", c.type, AccessType::OutputOnly, {}});
      ctx.authorFields().addAuthorField(
          script, AuthorFieldDecl{"ok", X3DFieldType::SFFloat,
                                  AccessType::OutputOnly, {}});
      std::string src = std::string(c.source) +
                        "function fine(v, t) { ok = 7; }";
      ScriptHandle h = backend.load(script, src, sai);
      CHECK_MESSAGE((h != kInvalidScriptHandle), (std::string("T15f: load hostile script (") + c.what + ")"));
      backend.initialize(h);
      backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
      ctx.process();
      CHECK_MESSAGE((ctx.authorFields().getValue(script, "out").has_value() ==
                c.firstReadbackEmits), (std::string("T15f: ") + c.what +
                " is contained (no crash; emits only a valid value)"));
      backend.setCallBudget(ScriptEngine::kDefaultCallBudget);
    backend.invoke(h, "fine", std::any(1.0), X3DFieldType::SFTime, 2.0);
      ctx.process();
      std::any ok = ctx.authorFields().getValue(script, "ok");
      CHECK_MESSAGE((ok.has_value() && std::any_cast<float>(ok) == 7.0f), (std::string("T15f: script still works after ") + c.what));
      backend.shutdown(h);
      ctx.authorFields().erase(script);
    }
  }

  // updateField. An inputOutput author field written from outside the
  //       script reaches its JS global, is not echoed back as an output, and a
  //       throwing setter on that global is contained.

  SUBCASE("T15i: updateField refreshes the script global") {
    X3DExecutionContext ctx;
    Script script;
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"level", X3DFieldType::SFFloat,
                                AccessType::InputOutput, std::any(0.0f)});
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"seen", X3DFieldType::SFFloat,
                                AccessType::OutputOnly, {}});
    ScriptHandle h = backend.load(script,
        "function poke(v, t) { seen = level; }", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T15i: load updateField script");
    backend.initialize(h);
    ctx.authorFields().setValue(script, "level", std::any(0.5f));
    backend.updateField(h, "level", std::any(0.5f), X3DFieldType::SFFloat);
    backend.invoke(h, "poke", std::any(1.0), X3DFieldType::SFTime, 1.0);
    ctx.process();
    std::any seen = ctx.authorFields().getValue(script, "seen");
    CHECK_MESSAGE((seen.has_value() && std::any_cast<float>(seen) == 0.5f), "T15i: the script sees the updated inputOutput value");
    std::any level = ctx.authorFields().getValue(script, "level");
    CHECK_MESSAGE((level.has_value() && std::any_cast<float>(level) == 0.5f), "T15i: the update is not reverted by readback");
    backend.shutdown(h);
    ctx.authorFields().erase(script);

    Script hostile;
    SaiContext sai2(ctx, hostile, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        hostile, AuthorFieldDecl{"ok", X3DFieldType::SFFloat,
                                 AccessType::OutputOnly, {}});
    ScriptHandle h2 = backend.load(hostile,
        "Object.defineProperty(this, 'level', {"
        "  set: function (v) { throw new Error('no'); },"
        "  get: function () { return 1; }, configurable: true });"
        "function fine(v, t) { ok = 7; }", sai2);
    CHECK_MESSAGE((h2 != kInvalidScriptHandle), "T15i: load throwing-setter script");
    backend.initialize(h2);
    backend.updateField(h2, "level", std::any(0.5f), X3DFieldType::SFFloat);
    backend.invoke(h2, "fine", std::any(1.0), X3DFieldType::SFTime, 2.0);
    ctx.process();
    std::any ok = ctx.authorFields().getValue(hostile, "ok");
    CHECK_MESSAGE((ok.has_value() && std::any_cast<float>(ok) == 7.0f), "T15i: a throwing setter on update is contained");
    backend.shutdown(h2);
    ctx.authorFields().erase(hostile);
  }

  // an explicit same-value assignment to an
  //      outputOnly field still generates an event (§29.2.4 / ISO 19777-1).
  //      The ROUTE target is reset out-of-band between ticks, so a second,
  //      identical assignment re-driving it proves an event was emitted (a
  //      suppressed re-emit would leave the reset value untouched).

  SUBCASE("T18: outputOnly assignments always re-emit") {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);
    script.setMustEvaluateUnchecked(true);
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"out", X3DFieldType::SFVec3f,
                                AccessType::OutputOnly, {}});
    Transform sink;
    sink.setTranslation(SFVec3f{0, 0, 0});
    ScriptHandle h = backend.load(
        script, "function emit_out(v, t) { out = { x: v, y: v, z: v }; }", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T18: load re-emit script");
    backend.initialize(h);
    ctx.addRoute(FieldAddress{&script, "out"},
                 FieldAddress{&sink, "translation"});

    backend.invoke(h, "emit_out", std::any(4.0), X3DFieldType::SFTime, 1.0);
    ctx.process();
    CHECK_MESSAGE((sink.getTranslation().x == 4.0f && sink.getTranslation().y == 4.0f), "T18-pre: the first explicit outputOnly assignment emits");

    // Reset the target out-of-band, then assign the same value again.
    sink.setTranslation(SFVec3f{0, 0, 0});
    backend.invoke(h, "emit_out", std::any(4.0), X3DFieldType::SFTime, 2.0);
    ctx.process();
    CHECK_MESSAGE((sink.getTranslation().x == 4.0f), "T18: a same-value outputOnly re-assignment still generates an event");

    backend.shutdown(h);
    ctx.authorFields().erase(script);
  }

  // an outputOnly value assigned on one call is not re-sent by later calls
  //      that leave it alone, but writing a component or an element in place
  //      is an event (§29.2.4 / ISO 19777-1). Each step resets the ROUTE
  //      targets out-of-band, so a target that moves again proves an event.

  SUBCASE("T18b: outputOnly emits on assignment and in-place writes only") {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);
    script.setMustEvaluateUnchecked(true);
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"out", X3DFieldType::SFVec3f,
                                AccessType::OutputOnly, {}});
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"keys", X3DFieldType::MFFloat,
                                AccessType::OutputOnly, {}});
    Transform sink;
    ScalarInterpolator keysSink;
    ScriptHandle h = backend.load(script,
        "function step(v, t) {"
        "  if (v == 1) { out = new SFVec3f(1, 2, 3); keys = new MFFloat(0, 1); }"
        "  else if (v == 2) { Browser.print('read ' + out.x + ' ' + keys[1]); }"
        "  else if (v == 3) { out.x = 9; keys[1] = 0.5; }"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T18b: load in-place script");
    backend.initialize(h);
    ctx.addRoute(FieldAddress{&script, "out"}, FieldAddress{&sink, "translation"});
    ctx.addRoute(FieldAddress{&script, "keys"}, FieldAddress{&keysSink, "key"});
    auto reset = [&] {
      sink.setTranslation(SFVec3f{0, 0, 0});
      keysSink.setKey(MFFloat{});
    };

    backend.invoke(h, "step", std::any(1.0), X3DFieldType::SFTime, 1.0);
    ctx.process();
    CHECK_MESSAGE((sink.getTranslation().z == 3.0f && keysSink.getKey().size() == 2), "T18b-pre: assignments emit");

    reset();
    backend.invoke(h, "step", std::any(2.0), X3DFieldType::SFTime, 2.0);
    ctx.process();
    CHECK_MESSAGE((sink.getTranslation().x == 0.0f && keysSink.getKey().empty()), "T18b: an untouched outputOnly value is not re-sent");
    CHECK_MESSAGE((sai.log() == "read 1 1"), "T18b: the script still reads back its last value");

    reset();
    backend.invoke(h, "step", std::any(3.0), X3DFieldType::SFTime, 3.0);
    ctx.process();
    CHECK_MESSAGE((sink.getTranslation().x == 9.0f && sink.getTranslation().y == 2.0f), "T18b: a component write emits the whole value");
    CHECK_MESSAGE((keysSink.getKey().size() == 2 && keysSink.getKey()[1] == 0.5f), "T18b: an element write emits the whole array");

    backend.shutdown(h);
    ctx.authorFields().erase(script);
  }

  SUBCASE("T18c: an untouched outputOnly value that is inexact in single precision is not re-sent") {
    X3DExecutionContext ctx;
    Script script;
    script.setMustEvaluateUnchecked(true);
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"out", X3DFieldType::SFVec3f,
                                AccessType::OutputOnly, {}});
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"gain", X3DFieldType::SFFloat,
                                AccessType::OutputOnly, {}});
    Transform sink;
    ScalarInterpolator gainSink;
    ScriptHandle h = backend.load(script,
        "function step(v, t) {"
        "  if (v == 1) { out = new SFVec3f(0.2, 0.1, 0); gain = 0.3; }"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T18c: load script");
    backend.initialize(h);
    ctx.addRoute(FieldAddress{&script, "out"}, FieldAddress{&sink, "translation"});
    ctx.addRoute(FieldAddress{&script, "gain"}, FieldAddress{&gainSink, "set_fraction"});

    backend.invoke(h, "step", std::any(1.0), X3DFieldType::SFTime, 1.0);
    ctx.process();
    CHECK_MESSAGE((sink.getTranslation().x == 0.2f), "T18c-pre: the assignment emits");

    sink.setTranslation(SFVec3f{0, 0, 0});
    backend.invoke(h, "step", std::any(2.0), X3DFieldType::SFTime, 2.0);
    backend.prepareEvents(h, 3.0);
    ctx.process();
    CHECK_MESSAGE((sink.getTranslation().x == 0.0f), "T18c: 0.2 read back as a double is not a change from the stored 0.2f");

    backend.shutdown(h);
    ctx.authorFields().erase(script);
  }

  // directOutput=FALSE — Browser.addRoute throws into JS (not a crash);
  // the route is not added.

  SUBCASE("T16: directOutput gates writes to other nodes") {
    X3DExecutionContext ctx;
    Script script;  // directOutput defaults FALSE
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    auto a = std::make_shared<Transform>();

    ScriptHandle h = backend.load(script,
        "var caught = false;"
        "function tryWire(fromNode, t) {"
        "  try { Browser.addRoute(fromNode, 'translation', fromNode,"
        "                         'translation'); }"
        "  catch (e) { caught = true; Browser.print('blocked'); }"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T16: load directOutput-gate script");
    backend.initialize(h);
    backend.invoke(h, "tryWire", std::any(SFNode(a)),
                   X3DFieldType::SFNode, 1.0);
    CHECK_MESSAGE((sai.log() == "blocked"), "T16: addRoute with directOutput=FALSE threw into JS (caught)");
    CHECK_MESSAGE((ctx.graph().routeCount() == 0), "T16: no route added when directOutput=FALSE");
    backend.shutdown(h);
  }

  // author-field cascade — a handler writing an outputOnly field drives the
  //      cascade through a ROUTE; directOutput is not required (a script always
  //      may write its own fields, §29.2.6).

  SUBCASE("T17: outputOnly events enter the cascade") {
    X3DExecutionContext ctx;
    Script script;  // directOutput FALSE — writing own field is still allowed
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        script,
        AuthorFieldDecl{"value_changed", X3DFieldType::SFVec3f,
                        AccessType::OutputOnly, {}});
    Transform target;
    target.setTranslation(SFVec3f{0, 0, 0});

    ScriptHandle h = backend.load(script,
        "function set_trigger(value, ts) {"
        "  value_changed = { x: 4, y: 5, z: 6 };"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "T17: load outputOnly-cascade script");
    backend.initialize(h);
    // Wire the script's outputOnly field to the target's translation.
    ctx.addRoute(FieldAddress{&script, "value_changed"},
                 FieldAddress{&target, "translation"});
    backend.invoke(h, "set_trigger", std::any(SFBool(true)),
                   X3DFieldType::SFBool, 2.0);
    ctx.process();
    SFVec3f tt = target.getTranslation();
    CHECK_MESSAGE((nearly(tt.x, 4) && nearly(tt.y, 5) && nearly(tt.z, 6)), "T17: handler write to outputOnly field drove the cascade via ROUTE");
    backend.shutdown(h);
    ctx.authorFields().erase(script);
  }

  // §29.2.4 gives no order; the runtime sends a callback's own outputs in the
  //      order of their first assignment, whatever the declaration order, then
  //      the fields changed only in place.

  SUBCASE("own outputs are sent in the order the script wrote them") {
    X3DExecutionContext ctx;
    Script script;
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    const auto declare = [&](const char *name, X3DFieldType type, AccessType access, std::any value = {}) {
      ctx.authorFields().addAuthorField(script, AuthorFieldDecl{name, type, access, std::move(value)});
    };
    declare("unused", X3DFieldType::SFInt32, AccessType::InitializeOnly, SFInt32(7));
    declare("a", X3DFieldType::SFInt32, AccessType::OutputOnly);
    declare("held", X3DFieldType::SFInt32, AccessType::InputOutput, SFInt32(0));
    declare("place", X3DFieldType::SFVec3f, AccessType::OutputOnly);
    declare("b", X3DFieldType::SFInt32, AccessType::OutputOnly);
    declare("c", X3DFieldType::SFInt32, AccessType::OutputOnly);

    std::string order;
    ctx.addNodeFieldWriteListener(&script, [&](const auto &event) { order.append(event.field).append(" "); });
    ScriptHandle h = backend.load(script,
        "function initialize() { c = 1; a = 1; }"
        "function step(v) {"
        "  if (v == 1) { place.x = 1; c = 2; held = 5; a = 2; b = 2; c = 3; }"
        "  if (v == 2) { b = 4; held = held + 1; }"
        "  if (v == 3) { a = 5; held = held; }"
        "}", sai);
    REQUIRE(h != kInvalidScriptHandle);
    const auto run = [&](const auto &call) {
      order.clear();
      call();
      ctx.process();
      return order;
    };
    const auto step = [&](int v) {
      return run([&] { backend.invoke(h, "step", std::any(SFInt32(v)), X3DFieldType::SFInt32, v); });
    };
    CHECK(run([&] { backend.initialize(h); }) == "c a ");
    CHECK(step(1) == "c held a b place ");
    CHECK(std::any_cast<SFInt32>(ctx.authorFields().getValue(script, "c")) == 3);
    CHECK(step(2) == "b held ");
    // The runtime's own refresh of an inputOutput global is not a script write.
    backend.updateField(h, "held", std::any(SFInt32(9)), X3DFieldType::SFInt32);
    ctx.authorFields().setValue(script, "held", std::any(SFInt32(9)));
    CHECK(step(3) == "a ");
    backend.shutdown(h);
    ctx.authorFields().erase(script);
  }

  // deterministic Date. Date.now() and a zero-argument `new Date()` /
  //      `Date()` read the injected execution clock (SaiContext::currentTime(),
  //      seconds -> ms); Date with explicit arguments, Date.parse/UTC and
  //      instanceof are preserved.

  SUBCASE("deterministic Date reads the context clock") {
    X3DExecutionContext ctx;
    Script script;
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.tick(12.5);  // injected clock: 12.5 s -> 12500 ms

    const char *outFields[] = {"now", "newGet", "year", "sameInstance",
                               "funcType", "parsed", "utc", "fixedDiffers",
                               "bypassCtorNow", "bypassCtorNewGet",
                               "bypassProtoNow", "dateLength", "protoCtorIsDate",
                               "funcMatches"};
    for (const char *f : outFields) {
      X3DFieldType t = X3DFieldType::SFTime;
      if (std::string(f) == "sameInstance") t = X3DFieldType::SFBool;
      if (std::string(f) == "funcType") t = X3DFieldType::SFString;
      if (std::string(f) == "fixedDiffers") t = X3DFieldType::SFBool;
      if (std::string(f) == "protoCtorIsDate") t = X3DFieldType::SFBool;
      if (std::string(f) == "funcMatches") t = X3DFieldType::SFBool;
      if (std::string(f) == "dateLength") t = X3DFieldType::SFInt32;
      ctx.authorFields().addAuthorField(
          script, AuthorFieldDecl{f, t, AccessType::OutputOnly, {}});
    }

    ScriptHandle h = backend.load(script,
        "function initialize() {"
        "  now = Date.now();"
        "  newGet = new Date().getTime();"
        "  year = new Date(2020, 0, 1).getFullYear();"
        "  fixedDiffers = (new Date(2020, 0, 1).getTime() !== Date.now());"
        "  sameInstance = (new Date()) instanceof Date;"
        "  funcType = typeof Date();"
        "  funcMatches = (Date() === new Date().toString() &&"
        "                 Date(0) === new Date().toString());"
        "  bypassCtorNow = (new Date()).constructor.now();"
        "  bypassCtorNewGet ="
        "      new (Date.prototype.constructor)().getTime();"
        "  bypassProtoNow ="
        "      Object.getPrototypeOf(new Date()).constructor.now();"
        "  dateLength = Date.length;"
        "  protoCtorIsDate = (Date.prototype.constructor === Date);"
        "  var iso = new Date(Date.UTC(2020, 0, 1)).toISOString();"
        "  parsed = Date.parse(iso);"
        "  utc = Date.UTC(2020, 0, 1);"
        "}", sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), (std::string(dateCase) + "load deterministic-Date script"));
    backend.initialize(h);

    ctx.process();
    std::any now = ctx.authorFields().getValue(script, "now");
    std::any newGet = ctx.authorFields().getValue(script, "newGet");
    CHECK_MESSAGE((now.has_value() && std::any_cast<double>(now) == 12500.0), (std::string(dateCase) + "Date.now() == injected clock in ms"));
    CHECK_MESSAGE((newGet.has_value() && std::any_cast<double>(newGet) == 12500.0), (std::string(dateCase) + "new Date().getTime() == injected clock in ms"));
    std::any year = ctx.authorFields().getValue(script, "year");
    CHECK_MESSAGE((year.has_value() && std::any_cast<double>(year) == 2020.0), (std::string(dateCase) + "new Date(2020,0,1) is unaffected (year 2020)"));
    std::any differs = ctx.authorFields().getValue(script, "fixedDiffers");
    CHECK_MESSAGE((differs.has_value() && std::any_cast<bool>(differs)), (std::string(dateCase) + "explicit-argument Date is not the injected clock"));
    std::any inst = ctx.authorFields().getValue(script, "sameInstance");
    CHECK_MESSAGE((inst.has_value() && std::any_cast<bool>(inst)), (std::string(dateCase) + "new Date() instanceof Date holds"));
    std::any ft = ctx.authorFields().getValue(script, "funcType");
    CHECK_MESSAGE((ft.has_value() && std::any_cast<std::string>(ft) == "string"), (std::string(dateCase) + "Date() as a function still returns a string"));
    std::any parsed = ctx.authorFields().getValue(script, "parsed");
    std::any utc = ctx.authorFields().getValue(script, "utc");
    CHECK_MESSAGE((parsed.has_value() && utc.has_value() &&
              std::any_cast<double>(parsed) == std::any_cast<double>(utc)), (std::string(dateCase) + "Date.parse / Date.UTC still work"));

    // Bypass paths (review (a)): all must reach the injected clock, not the
    // wall clock.
    std::any b1 = ctx.authorFields().getValue(script, "bypassCtorNow");
    std::any b2 = ctx.authorFields().getValue(script, "bypassCtorNewGet");
    std::any b3 = ctx.authorFields().getValue(script, "bypassProtoNow");
    CHECK_MESSAGE((b1.has_value() && std::any_cast<double>(b1) == 12500.0), (std::string(dateCase) + "(new Date()).constructor.now() == injected clock"));
    CHECK_MESSAGE((b2.has_value() && std::any_cast<double>(b2) == 12500.0), (std::string(dateCase) + "new (Date.prototype.constructor)() == injected clock"));
    CHECK_MESSAGE((b3.has_value() && std::any_cast<double>(b3) == 12500.0), (std::string(dateCase) + "Object.getPrototypeOf(new Date()).constructor.now() == clock"));
    // Semantics (review (b)).
    std::any len = ctx.authorFields().getValue(script, "dateLength");
    CHECK_MESSAGE((len.has_value() && std::any_cast<SFInt32>(len) == 7), (std::string(dateCase) + "Date.length === 7"));
    std::any pc = ctx.authorFields().getValue(script, "protoCtorIsDate");
    CHECK_MESSAGE((pc.has_value() && std::any_cast<bool>(pc)), (std::string(dateCase) + "Date.prototype.constructor === Date"));
    std::any fm = ctx.authorFields().getValue(script, "funcMatches");
    CHECK_MESSAGE((fm.has_value() && std::any_cast<bool>(fm)), (std::string(dateCase) + "Date() returns the injected time's string"));

    backend.shutdown(h);
    ctx.authorFields().erase(script);
  }

  // Field-type objects (ISO/IEC 19777-1 clause 7): constructors, methods and
  // index access, on values the script builds and on values it receives.
  SUBCASE("field-type objects: constructors, methods, index access") {
    Fixture fix;
    auto out = [&](const char *name, X3DFieldType t) {
      fix.ctx.authorFields().addAuthorField(
          fix.script, AuthorFieldDecl{name, t, AccessType::OutputOnly, {}});
    };
    out("sum", X3DFieldType::SFVec3f);
    out("crossed", X3DFieldType::SFVec3f);
    out("len", X3DFieldType::SFFloat);
    out("indexed", X3DFieldType::SFFloat);
    out("text", X3DFieldType::SFString);
    out("turned", X3DFieldType::SFVec3f);
    out("fromTo", X3DFieldType::SFRotation);
    out("composed", X3DFieldType::SFVec3f);
    out("half", X3DFieldType::SFRotation);
    out("hsv", X3DFieldType::SFColor);
    out("points", X3DFieldType::MFVec3f);
    out("names", X3DFieldType::MFString);
    out("v2", X3DFieldType::SFVec2f);
    out("rgba", X3DFieldType::SFColorRGBA);
    out("received", X3DFieldType::SFVec3f);
    out("receivedIsVec", X3DFieldType::SFBool);
    ScriptHandle h = backend.load(fix.script, R"JS(
      function initialize() {
        var a = new SFVec3f(1, 2, 3), b = new SFVec3f(4, 5, 6);
        sum = a.add(b).subtract(new SFVec3f(1, 1, 1)).multiply(2).divide(4);
        crossed = new SFVec3f(1, 0, 0).cross(new SFVec3f(0, 1, 0));
        len = new SFVec3f(3, 4, 0).length() + new SFVec3f(0, 0, 9).normalize().z;
        a[1] = 20;
        indexed = a[0] + a[1] + a[2] + a.dot(new SFVec3f(1, 0, 0));
        text = String(new SFVec3f(1, 2.5, -3)) + '|' +
               new SFRotation(0, 1, 0, 0.5).toString() + '|' + new SFColor(1, 0, 0);
        var quarter = new SFRotation(0, 0, 1, Math.PI / 2);
        turned = quarter.multVec(new SFVec3f(1, 0, 0));
        fromTo = new SFRotation(new SFVec3f(1, 0, 0), new SFVec3f(0, 0, -1));
        // a.multiply(b): a first, then b. X to Y (about Z), then Y to Z (about X).
        composed = quarter.multiply(new SFRotation(1, 0, 0, Math.PI / 2))
                       .multVec(new SFVec3f(1, 0, 0));
        half = new SFRotation(0, 1, 0, 0).slerp(new SFRotation(0, 1, 0, 1), 0.5)
                   .multiply(new SFRotation(new SFVec3f(0, 1, 0), 0.25).inverse());
        var c = new SFColor();
        c.setHSV(120, 1, 0.5);
        var back = c.getHSV();
        hsv = new SFColor(c.r + back[0] / 1200, c.g, c.b);
        points = new MFVec3f(new SFVec3f(1, 2, 3), new SFVec3f(4, 5, 6));
        points[2] = new SFVec3f(7, 8, 9);
        names = new MFString('a', 'b');
        v2 = new SFVec2f(1, 2).add(new SFVec2f(3, 4)).negate();
        rgba = new SFColorRGBA(0.1, 0.2, 0.3, 0.4);
      }
      function set_in(value, ts) {
        receivedIsVec = typeof value.add === 'function' && value[2] === value.z;
        received = value.add(new SFVec3f(1, 1, 1));
      }
    )JS", fix.sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "field types: script using constructors loads");
    if (h != kInvalidScriptHandle) {
      backend.initialize(h);
      fix.ctx.process();
      auto &store = fix.ctx.authorFields();
      auto vec = [&](const char *n) {
        std::any v = store.getValue(fix.script, n);
        return v.has_value() ? std::any_cast<SFVec3f>(v) : SFVec3f{-99, -99, -99};
      };
      auto rot = [&](const char *n) {
        std::any v = store.getValue(fix.script, n);
        return v.has_value() ? std::any_cast<SFRotation>(v) : SFRotation{0, 0, 0, -99};
      };
      auto flt = [&](const char *n) {
        std::any v = store.getValue(fix.script, n);
        return v.has_value() ? std::any_cast<SFFloat>(v) : -99.0f;
      };
      SFVec3f s3 = vec("sum");
      CHECK_MESSAGE((nearly(s3.x, 2) && nearly(s3.y, 3) && nearly(s3.z, 4)), "field types: SFVec3f add/subtract/multiply/divide");
      SFVec3f cr = vec("crossed");
      CHECK_MESSAGE((nearly(cr.x, 0) && nearly(cr.y, 0) && nearly(cr.z, 1)), "field types: SFVec3f cross");
      CHECK_MESSAGE((nearly(flt("len"), 6)), "field types: SFVec3f length/normalize");
      CHECK_MESSAGE((nearly(flt("indexed"), 25)), "field types: index read/write and dot");
      std::any txt = store.getValue(fix.script, "text");
      CHECK_MESSAGE((txt.has_value() &&
                std::any_cast<SFString>(txt) == "1 2.5 -3|0 1 0 0.5|1 0 0"), "field types: toString");
      SFVec3f tu = vec("turned");
      CHECK_MESSAGE((nearly(tu.x, 0) && nearly(tu.y, 1) && nearly(tu.z, 0)), "field types: SFRotation multVec");
      SFRotation ft = rot("fromTo");
      CHECK_MESSAGE((nearly(ft.x, 0) && nearly(ft.y, 1) && nearly(ft.z, 0) &&
                nearly(ft.angle, 1.5707963267948966)), "field types: SFRotation(from, to)");
      SFVec3f co = vec("composed");
      CHECK_MESSAGE((nearly(co.x, 0) && nearly(co.y, 0) && nearly(co.z, 1)), "field types: SFRotation multiply applies this first");
      SFRotation hf = rot("half");
      CHECK_MESSAGE((nearly(std::fabs(hf.y), 1) && nearly(hf.angle * hf.y, 0.25)), "field types: SFRotation slerp, axis constructor, inverse");
      std::any hv = store.getValue(fix.script, "hsv");
      CHECK_MESSAGE((hv.has_value() && nearly(std::any_cast<SFColor>(hv).r, 0.1) &&
                nearly(std::any_cast<SFColor>(hv).g, 0.5) &&
                nearly(std::any_cast<SFColor>(hv).b, 0)), "field types: SFColor setHSV/getHSV");
      std::any pts = store.getValue(fix.script, "points");
      CHECK_MESSAGE((pts.has_value() && std::any_cast<MFVec3f>(pts).size() == 3 &&
                nearly(std::any_cast<MFVec3f>(pts)[2].y, 8)), "field types: MFVec3f constructor and index growth");
      std::any nm = store.getValue(fix.script, "names");
      CHECK_MESSAGE((nm.has_value() && std::any_cast<MFString>(nm).size() == 2 &&
                std::any_cast<MFString>(nm)[1] == "b"), "field types: MFString constructor");
      std::any v2 = store.getValue(fix.script, "v2");
      CHECK_MESSAGE((v2.has_value() && nearly(std::any_cast<SFVec2f>(v2).x, -4) &&
                nearly(std::any_cast<SFVec2f>(v2).y, -6)), "field types: SFVec2f");
      std::any ca = store.getValue(fix.script, "rgba");
      CHECK_MESSAGE((ca.has_value() && nearly(std::any_cast<SFColorRGBA>(ca).a, 0.4)), "field types: SFColorRGBA");

      backend.invoke(h, "set_in", std::any(SFVec3f{1, 2, 3}),
                     X3DFieldType::SFVec3f, 0.0);
      fix.ctx.process();
      std::any isVec = store.getValue(fix.script, "receivedIsVec");
      CHECK_MESSAGE((isVec.has_value() && std::any_cast<bool>(isVec)), "field types: a received SFVec3f has methods and index access");
      SFVec3f rc = vec("received");
      CHECK_MESSAGE((nearly(rc.x, 2) && nearly(rc.y, 3) && nearly(rc.z, 4)), "field types: methods on a received value");
      backend.shutdown(h);
    }
    fix.ctx.authorFields().erase(fix.script);
  }

  // A script that replaces a field-type global cannot change the prototype
  // given to values the runtime pushes.
  SUBCASE("field-type globals can be overridden without changing pushed values") {
    Fixture fix;
    fix.ctx.authorFields().addAuthorField(
        fix.script, AuthorFieldDecl{"ok", X3DFieldType::SFBool,
                                    AccessType::OutputOnly, {}});
    ScriptHandle h = backend.load(fix.script,
        "SFVec3f = function () {};\n"
        "function set_in(value, ts) { ok = typeof value.cross === 'function'; }",
        fix.sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "field types: overriding a global loads");
    if (h != kInvalidScriptHandle) {
      backend.initialize(h);
      backend.invoke(h, "set_in", std::any(SFVec3f{1, 2, 3}),
                     X3DFieldType::SFVec3f, 0.0);
      fix.ctx.process();
      std::any ok = fix.ctx.authorFields().getValue(fix.script, "ok");
      CHECK_MESSAGE((ok.has_value() && std::any_cast<bool>(ok)), "field types: pushed values keep the built-in prototype");
      backend.shutdown(h);
    }
    fix.ctx.authorFields().erase(fix.script);
  }

  // SFNode field access: a node handle exposes the node's fields as
  // properties, under the directOutput gate.
  SUBCASE("SFNode field access through node handles") {
    auto run = [&](bool directOutput) {
      Fixture fix;
      fix.script.setDirectOutputUnchecked(directOutput);
      auto target = std::make_shared<Transform>();
      target->setTranslation(SFVec3f{1, 2, 3});
      auto &store = fix.ctx.authorFields();
      store.addAuthorField(fix.script, AuthorFieldDecl{
          "target", X3DFieldType::SFNode, AccessType::InitializeOnly,
          std::any(SFNode(target))});
      auto out = [&](const char *name, X3DFieldType t) {
        store.addAuthorField(
            fix.script, AuthorFieldDecl{name, t, AccessType::OutputOnly, {}});
      };
      out("readBack", X3DFieldType::SFVec3f);
      out("unknownIsUndefined", X3DFieldType::SFBool);
      out("writeError", X3DFieldType::SFString);
      out("badFieldThrew", X3DFieldType::SFBool);
      ScriptHandle h = backend.load(fix.script, R"JS(
        function initialize() {
          readBack = target.translation.add(new SFVec3f(1, 1, 1));
          unknownIsUndefined = target.noSuchField === undefined;
          writeError = '';
          try {
            target.translation = new SFVec3f(7, 8, 9);
            target.set_scale = new SFVec3f(2, 2, 2);
          } catch (e) { writeError = String(e); }
          badFieldThrew = false;
          try { target.noSuchField = 1; } catch (e) { badFieldThrew = true; }
        }
      )JS", fix.sai);
      const std::string tag =
          directOutput ? "node fields (directOutput): " : "node fields (gated): ";
      CHECK_MESSAGE((h != kInvalidScriptHandle), (tag + "script loads"));
      if (h == kInvalidScriptHandle) return;
      backend.initialize(h);
      fix.ctx.process();
      std::any rb = store.getValue(fix.script, "readBack");
      CHECK_MESSAGE((rb.has_value() && nearly(std::any_cast<SFVec3f>(rb).x, 2) &&
                nearly(std::any_cast<SFVec3f>(rb).z, 4)), (tag + "node.translation reads the field, with methods"));
      std::any un = store.getValue(fix.script, "unknownIsUndefined");
      CHECK_MESSAGE((un.has_value() && std::any_cast<bool>(un)), (tag + "an unknown property reads as undefined"));
      std::any bad = store.getValue(fix.script, "badFieldThrew");
      CHECK_MESSAGE((bad.has_value() && std::any_cast<bool>(bad)), (tag + "writing an unknown field throws"));
      std::any we = store.getValue(fix.script, "writeError");
      const std::string err = we.has_value() ? std::any_cast<SFString>(we) : "?";
      if (directOutput) {
        CHECK_MESSAGE((err.empty()), (tag + "writes succeed"));
        CHECK_MESSAGE((nearly(target->getTranslation().x, 1)),
                      (tag + "the write waits for the function to return"));
        fix.functionReturned();
        CHECK_MESSAGE((nearly(target->getTranslation().x, 7) &&
                  nearly(target->getTranslation().z, 9)), (tag + "node.translation = v writes the field"));
        CHECK_MESSAGE((nearly(target->getScale().x, 2)), (tag + "the set_ alias writes the inputOutput field"));
      } else {
        CHECK_MESSAGE((err.find("directOutput") != std::string::npos), (tag + "a cross-node write throws"));
        CHECK_MESSAGE((nearly(target->getTranslation().x, 1)), (tag + "the gated write changed nothing"));
      }
      backend.shutdown(h);
      store.erase(fix.script);
    };
    run(true);
    run(false);
  }

  // Browser.createX3DFromString / createVrmlFromString: the host's scene
  // factory builds the nodes; the script inserts them through a node field.
  SUBCASE("scene creation from strings") {
    Fixture fix;
    fix.script.setDirectOutputUnchecked(true);
    std::string seenText;
    std::vector<std::string> seenSources;
    fix.sai.setSceneFactory([&](const std::string &text, const Budget &) {
      seenText = text;
      seenSources.push_back(text);
      if (text == "bad") throw std::runtime_error("parse error");
      auto made = std::make_shared<Transform>();
      made->setTranslation(SFVec3f{4, 5, 6});
      return MFNode{made};
    });
    auto group = std::make_shared<Transform>();
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script, AuthorFieldDecl{
        "group", X3DFieldType::SFNode, AccessType::InitializeOnly,
        std::any(SFNode(group))});
    auto out = [&](const char *name, X3DFieldType t) {
      store.addAuthorField(
          fix.script, AuthorFieldDecl{name, t, AccessType::OutputOnly, {}});
    };
    out("count", X3DFieldType::SFInt32);
    out("sameViaRootNodes", X3DFieldType::SFBool);
    out("madeX", X3DFieldType::SFFloat);
    out("badThrew", X3DFieldType::SFBool);
    out("json", X3DFieldType::SFString);
    out("fromConstructor", X3DFieldType::SFFloat);
    ScriptHandle h = backend.load(fix.script, R"JS(
      function initialize() {
        var scene = Browser.createX3DFromString('<Transform/>');
        count = scene.length;
        sameViaRootNodes = scene.rootNodes.length === 1 &&
                           scene.rootNodes[0].translation.x === scene[0].translation.x;
        madeX = scene[0].translation.x;
        json = '' + scene[0] + JSON.stringify(scene);
        group.children = scene.rootNodes;
        Browser.createVrmlFromString('<Transform/>\u0000<Shape/>');
        fromConstructor = new SFNode('Transform { translation 4 5 6 }').translation.z;
        badThrew = false;
        try { Browser.createVrmlFromString('bad'); } catch (e) { badThrew = true; }
      }
    )JS",
                                  fix.sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "create: script loads");
    if (h != kInvalidScriptHandle) {
      backend.initialize(h);
      fix.ctx.process();
      std::any c = store.getValue(fix.script, "count");
      CHECK_MESSAGE((c.has_value() && std::any_cast<SFInt32>(c) == 1), "create: createX3DFromString returns the created nodes");
      std::any same = store.getValue(fix.script, "sameViaRootNodes");
      CHECK_MESSAGE((same.has_value() && std::any_cast<bool>(same)), "create: the result is also reachable as .rootNodes");
      std::any made = store.getValue(fix.script, "fromConstructor");
      CHECK_MESSAGE((made.has_value() && nearly(std::any_cast<SFFloat>(made), 6)), "create: new SFNode(text) gives the one node in the text");
      std::any mx = store.getValue(fix.script, "madeX");
      CHECK_MESSAGE((mx.has_value() && nearly(std::any_cast<SFFloat>(mx), 4)), "create: a created node's fields are readable");
      fix.functionReturned();
      CHECK_MESSAGE((group->getChildren().size() == 1 &&
                nearly(std::dynamic_pointer_cast<Transform>(group->getChildren()[0])
                           ? std::dynamic_pointer_cast<Transform>(
                                 group->getChildren()[0])->getTranslation().y
                           : 0, 5)), "create: the script inserted the created node into the scene");
      std::any js = store.getValue(fix.script, "json");
      CHECK_MESSAGE((js.has_value() &&
                std::any_cast<SFString>(js) == "[SFNode Transform][{}]"), "create: a node has a string form and the result stringifies");
      std::any bad = store.getValue(fix.script, "badThrew");
      CHECK_MESSAGE((bad.has_value() && std::any_cast<bool>(bad) && seenText == "bad"), "create: a factory error becomes a catchable script error");
      CHECK_MESSAGE((seenSources.size() == 4 &&
                seenSources[1] ==
                    std::string("<Transform/>") + '\0' + "<Shape/>"), "create: the factory receives the full string, including embedded "
            "NUL");
      backend.shutdown(h);
    }
    store.erase(fix.script);
  }

  // Native quotas survive repeated callbacks, independently of the JS heap.
  SUBCASE("native quotas survive repeated callbacks") {
    Fixture fix;
    fix.sai.setResourceLimits({8, 64, 100, 2});
    fix.ctx.authorFields().addAuthorField(fix.script,
        AuthorFieldDecl{"rejected", X3DFieldType::SFInt32, AccessType::OutputOnly, {}});
    unsigned calls = 0;
    fix.sai.setSceneFactory([&](const std::string &, const Budget &) {
      ++calls;
      return MFNode{std::make_shared<Transform>()};
    });
    auto h = backend.load(fix.script, R"JS(
      var errors = 0;
      function prepareEvents() {
        Browser.print('abcd');
        try { Browser.createX3DFromString('x'); }
        catch (e) { rejected = ++errors; Browser.print('!'); }
      }
    )JS", fix.sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "quota: script loads");
    if (h != kInvalidScriptHandle) {
      for (int i = 0; i < 8; ++i) {
        backend.prepareEvents(h, i);
        fix.ctx.process();
      }
      CHECK_MESSAGE((calls == 2), "quota: retained roots bounded across callbacks");
      auto rejected = fix.ctx.authorFields().getValue(fix.script, "rejected");
      CHECK_MESSAGE((rejected.has_value() && std::any_cast<SFInt32>(rejected) == 6), "quota: creation errors are catchable on every subsequent callback");
      CHECK_MESSAGE((fix.sai.log() == "abcdabcd" && fix.sai.logTruncated()), "quota: log bounded across callbacks and catchable creation errors");
      backend.shutdown(h);
    }
  }

  // With no scene factory the call throws instead of returning nothing.
  SUBCASE("scene creation without a factory throws") {
    Fixture fix;
    fix.ctx.authorFields().addAuthorField(
        fix.script, AuthorFieldDecl{"threw", X3DFieldType::SFBool,
                                    AccessType::OutputOnly, {}});
    ScriptHandle h = backend.load(fix.script,
        "function initialize() { threw = false;"
        " try { Browser.createX3DFromString('<Group/>'); } catch (e) { threw = true; } }",
        fix.sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "create: no-factory script loads");
    if (h != kInvalidScriptHandle) {
      backend.initialize(h);
      fix.ctx.process();
      std::any t = fix.ctx.authorFields().getValue(fix.script, "threw");
      CHECK_MESSAGE((t.has_value() && std::any_cast<bool>(t)), "create: without a scene factory the call throws");
      backend.shutdown(h);
    }
    fix.ctx.authorFields().erase(fix.script);
  }

  // Allocating the returned node handles must either finish or throw; a heap
  // limit must never turn a successful factory result into a partial array.
  SUBCASE("scene creation under a heap limit finishes or throws") {
    backend.setMemoryLimit(std::size_t{1} << 20);
    backend.setCallBudget(std::chrono::seconds(60));
    Fixture fix;
    fix.sai.setSceneFactory([](const std::string &, const Budget &) {
      MFNode nodes(32768); // distinct: a node has one handle
      for (auto &node : nodes) node = std::make_shared<Transform>();
      return nodes;
    });
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script, AuthorFieldDecl{"caught",
                                                     X3DFieldType::SFBool,
                                                     AccessType::OutputOnly,
                                                     {}});
    store.addAuthorField(fix.script, AuthorFieldDecl{"alive",
                                                     X3DFieldType::SFBool,
                                                     AccessType::OutputOnly,
                                                     {}});
    ScriptHandle h =
        backend.load(fix.script,
                     "function initialize() { caught = false;"
                     " try { Browser.createX3DFromString('<Transform/>'); }"
                     " catch (e) { caught = true; } }"
                     "function fine(v, t) { alive = true; }",
                     fix.sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), "create: limited-heap script loads");
    if (h != kInvalidScriptHandle) {
      backend.initialize(h);
      fix.ctx.process();
      std::any caught = store.getValue(fix.script, "caught");
      CHECK_MESSAGE((caught.has_value() && std::any_cast<bool>(caught)), "create: exhausting memory while returning nodes throws");
      backend.setCallBudget(ScriptEngine::kDefaultCallBudget);
    backend.invoke(h, "fine", std::any{}, X3DFieldType::SFBool, 0.0);
      fix.ctx.process();
      std::any alive = store.getValue(fix.script, "alive");
      CHECK_MESSAGE((alive.has_value() && std::any_cast<bool>(alive)), "create: the script recovers after node conversion runs out of "
            "memory");
      backend.shutdown(h);
    }
    store.erase(fix.script);
    backend.setMemoryLimit(ScriptEngine::kDefaultMemoryLimit);
    backend.setCallBudget(ScriptEngine::kDefaultCallBudget);
  }

  // T15k: engine-wide memory cap. Two scripts, each within its own cap,
  // together pass the engine's total: the second one's allocations fail, and
  // succeed once the first script is unloaded and its heap is returned.
  SUBCASE("T15k: engine-wide memory cap") {
    backend.setCallBudget(std::chrono::seconds(60)); // a slow build joins for seconds
    backend.setMemoryLimit(std::size_t{16} << 20);
    backend.setTotalMemoryLimit(std::size_t{22} << 20);
    const std::size_t before = backend.totalMemoryUsed();
    X3DExecutionContext ctx;
    Script hogScript, otherScript;
    SaiContext hogSai(ctx, hogScript, "x3d-cpp-gen", "dev");
    SaiContext otherSai(ctx, otherScript, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        otherScript, AuthorFieldDecl{"ok", X3DFieldType::SFFloat,
                                     AccessType::OutputOnly, {}});
    // Each string is ~1 MB and unique (engines may intern equal strings).
    ScriptHandle hog = backend.load(hogScript,
        "var hog = [], i = 0;"
        "function go(v, t) {"
        "  for (;;) hog.push(new Array(100000).join('xxxxxxxxxx') + (i++)); }",
        hogSai);
    ScriptHandle other = backend.load(otherScript,
        "function go(v, t) {"
        "  var keep = [];"
        "  for (var j = 0; j < 10; ++j)"
        "    keep.push(new Array(100000).join('yyyyyyyyyy') + j);"
        "  ok = keep.length; }",
        otherSai);
    CHECK_MESSAGE((hog != kInvalidScriptHandle && other != kInvalidScriptHandle), "T15k: load two scripts");
    backend.invoke(hog, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    const std::size_t full = backend.totalMemoryUsed();
    CHECK_MESSAGE((full - before > (std::size_t{12} << 20)), "T15k: the total counts the first script's heap");
    backend.invoke(other, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    CHECK_MESSAGE((!ctx.authorFields().getValue(otherScript, "ok").has_value()), "T15k: past the engine's total, another script's allocation fails");
    backend.shutdown(hog);
    CHECK_MESSAGE((backend.totalMemoryUsed() + (std::size_t{12} << 20) < full), "T15k: an unloaded script's heap leaves the total");
    backend.invoke(other, "go", std::any(1.0), X3DFieldType::SFTime, 2.0);
    ctx.process();
    std::any ok = ctx.authorFields().getValue(otherScript, "ok");
    CHECK_MESSAGE((ok.has_value() && std::any_cast<float>(ok) == 10.0f), "T15k: with the room back, the script allocates");
    backend.shutdown(other);
    CHECK_MESSAGE((backend.totalMemoryUsed() == before), "T15k: every byte returns to the total");
    ctx.authorFields().erase(otherScript);
    backend.setMemoryLimit(ScriptEngine::kDefaultMemoryLimit);
    backend.setTotalMemoryLimit(ScriptEngine::kDefaultTotalMemoryLimit);
    backend.setCallBudget(ScriptEngine::kDefaultCallBudget);
  }

  // A field declared without a value holds its type's default: the script
  // reads "", 0, [], 0 0 1 0 rather than undefined, an outputOnly field can be
  // changed in place before its first assignment, and a declared default is
  // not re-sent as an event.

  // Readback compares field values, not their JSON text.
  SUBCASE("readback sees node and non-finite changes JSON cannot tell apart") {
    Fixture fix;
    fix.script.setDirectOutputUnchecked(true);
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script,
                         AuthorFieldDecl{"target", X3DFieldType::SFNode, AccessType::InputOutput, {}});
    store.addAuthorField(fix.script,
                         AuthorFieldDecl{"f", X3DFieldType::SFFloat, AccessType::InputOutput, {}});
    auto a = std::make_shared<Transform>();
    auto b = std::make_shared<Transform>();
    ScriptHandle h = loadSource(backend, fix,
        "var other = null;"
        "function keep(n, t) { other = n; }"
        "function swap(v, t) { target = other; }"
        "function nan(v, t) { f = NaN; }"
        "function inf(v, t) { f = Infinity; }");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "keep", std::any(SFNode(a)), X3DFieldType::SFNode, 1.0);
    backend.invoke(h, "swap", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    std::any t1 = store.getValue(fix.script, "target");
    REQUIRE(t1.has_value());
    CHECK(std::any_cast<SFNode>(t1).get() == a.get());
    backend.invoke(h, "keep", std::any(SFNode(b)), X3DFieldType::SFNode, 2.0);
    backend.invoke(h, "swap", std::any(2.0), X3DFieldType::SFTime, 2.0);
    fix.ctx.process();
    std::any t2 = store.getValue(fix.script, "target");
    REQUIRE(t2.has_value());
    CHECK_MESSAGE(std::any_cast<SFNode>(t2).get() == b.get(),
                  "a different node is a change even though both stringify as {}");

    backend.invoke(h, "nan", std::any(3.0), X3DFieldType::SFTime, 3.0);
    fix.ctx.process();
    std::any f1 = store.getValue(fix.script, "f");
    REQUIRE(f1.has_value());
    CHECK(std::isnan(std::any_cast<float>(f1)));
    backend.invoke(h, "inf", std::any(4.0), X3DFieldType::SFTime, 4.0);
    fix.ctx.process();
    std::any f2 = store.getValue(fix.script, "f");
    REQUIRE(f2.has_value());
    CHECK_MESSAGE(std::isinf(std::any_cast<float>(f2)),
                  "NaN -> Infinity is a change even though both stringify as null");
    fix.ctx.process();
    backend.shutdown(h);
    store.erase(fix.script);
  }

  SUBCASE("an MFImage shares one pixel budget across its images") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script,
                         AuthorFieldDecl{"imgs", X3DFieldType::MFImage, AccessType::OutputOnly, {}});
    // Two images of 3 Mi pixels each: each is under the per-value limit
    // (4 Mi), together they are not.
    ScriptHandle h = loadSource(backend, fix,
        "function go(v, t) {"
        "  var big = { length: 3 * 1024 * 1024 };"
        "  var im = { x: 2048, y: 1536, comp: 1, array: big };"
        "  imgs = [im, im];"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    CHECK_MESSAGE(!store.getValue(fix.script, "imgs").has_value(),
                  "the over-budget MFImage is refused instead of converted");
    backend.shutdown(h);
    store.erase(fix.script);
  }

  SUBCASE("SFImage pixels wrap to 32 bits, as bitwise operators leave them") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script,
                         AuthorFieldDecl{"img", X3DFieldType::SFImage, AccessType::OutputOnly, {}});
    ScriptHandle h = loadSource(backend, fix,
        "function go(v, t) {"
        "  img = { x: 2, y: 2, comp: 4, array: [(0xFF << 24) | 0x11, -1, NaN, 0x80000001] };"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    const auto value = store.getValue(fix.script, "img");
    REQUIRE(value.has_value());
    CHECK(std::any_cast<SFImage>(value).data ==
          std::vector<unsigned char>{0xFF, 0, 0, 0x11, 0xFF, 0xFF, 0xFF, 0xFF,
                                     0, 0, 0, 0, 0x80, 0, 0, 1});
    backend.shutdown(h);
    store.erase(fix.script);
  }

  SUBCASE("Browser.addRoute with missing arguments throws") {
    Fixture fix;
    fix.script.setDirectOutputUnchecked(true);
    ScriptHandle h = loadSource(backend, fix,
        "function initialize() {"
        "  try { Browser.addRoute(); Browser.print('silent'); }"
        "  catch (e) { Browser.print('threw'); }"
        "  try { Browser.deleteRoute(null); Browser.print('silent'); }"
        "  catch (e) { Browser.print('threw'); }"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    CHECK(fix.sai.log() == "threwthrew");
    backend.shutdown(h);
  }

  SUBCASE("output collection reads outputOnly and inputOutput globals only") {
    // An initializeOnly global is seeded once. Collecting outputs after each
    // callback must not read it again: that would run the getter below and
    // convert the (possibly large) array every time.
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorField(fix.script, AuthorFieldDecl{"samples", X3DFieldType::MFFloat,
                                                     AccessType::InitializeOnly,
                                                     std::any(MFFloat{1.0f, 2.0f})});
    store.addAuthorField(fix.script, AuthorFieldDecl{"count", X3DFieldType::SFInt32,
                                                     AccessType::InputOutput, std::any(SFInt32{0})});
    store.addAuthorField(fix.script, AuthorFieldDecl{"first", X3DFieldType::SFFloat,
                                                     AccessType::OutputOnly, {}});
    ScriptHandle h = loadSource(backend, fix,
        "var reads = 0;"
        "function initialize() {"
        "  var stored = samples;"
        "  Object.defineProperty(this, 'samples', {get: function() { ++reads; return stored; }});"
        "}"
        "function go(val, ts) {"
        "  var data = samples;"
        "  data[0] += 1;"
        "  first = data[0];"
        "  count = reads;"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    for (int call = 1; call <= 3; ++call) {
      CAPTURE(call);
      backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, call);
      fix.ctx.process();
      // Only the handler's own reads: one per call.
      CHECK(std::any_cast<SFInt32>(store.getValue(fix.script, "count")) == call);
      CHECK(std::any_cast<SFFloat>(store.getValue(fix.script, "first")) == 1.0f + call);
    }
    // The in-place change stays in the script; the field keeps its initial value.
    CHECK(std::any_cast<MFFloat>(store.getValue(fix.script, "samples")) == MFFloat{1.0f, 2.0f});
    backend.shutdown(h);
    store.erase(fix.script);
  }

  SUBCASE("value-less author fields read as their type default") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    auto add = [&](const char *name, X3DFieldType t, AccessType a) {
      store.addAuthorField(fix.script, AuthorFieldDecl{name, t, a, {}});
    };
    add("s", X3DFieldType::SFString, AccessType::InitializeOnly);
    add("n", X3DFieldType::SFInt32, AccessType::InputOutput);
    add("r", X3DFieldType::SFRotation, AccessType::InitializeOnly);
    add("tm", X3DFieldType::SFTime, AccessType::InitializeOnly);
    add("nd", X3DFieldType::SFNode, AccessType::InitializeOnly);
    add("v", X3DFieldType::SFVec3f, AccessType::InputOutput);
    add("m", X3DFieldType::MFString, AccessType::OutputOnly);
    add("rot", X3DFieldType::SFRotation, AccessType::OutputOnly);
    add("idle", X3DFieldType::MFFloat, AccessType::OutputOnly);
    ScriptHandle h = loadSource(backend, fix,
        "function initialize() {"
        "  Browser.print(s.length + '|' + n + '|' + r.z + ',' + r.angle + '|' +"
        "                tm + '|' + (nd === null) + '|' + v.x + '|' +"
        "                m.length + '|' + idle.length);"
        "}"
        "function go(val, ts) {"
        "  m[0] = 'a';"
        "  rot.angle = 1.5;"
        "}");
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    CHECK(fix.sai.log() == "0|0|1,0|-1|true|0|0|0");
    fix.ctx.process();
    CHECK_MESSAGE(!store.getValue(fix.script, "m").has_value(),
                  "an untouched outputOnly default emits nothing");
    CHECK_MESSAGE(!store.getValue(fix.script, "n").has_value(),
                  "an inputOutput default is not echoed back");

    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    std::any m = store.getValue(fix.script, "m");
    REQUIRE(m.has_value());
    CHECK(std::any_cast<MFString>(m) == MFString{"a"});
    std::any rot = store.getValue(fix.script, "rot");
    REQUIRE(rot.has_value());
    CHECK(std::any_cast<SFRotation>(rot) == SFRotation{0, 0, 1, 1.5f});
    CHECK(!store.getValue(fix.script, "idle").has_value());
    backend.shutdown(h);
    store.erase(fix.script);
  }

  // `length` can grow an MF array past the elements the script assigned.
  SUBCASE("unassigned MF elements read as defaults") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorFields(
        fix.script,
        {AuthorFieldDecl{"pts", X3DFieldType::MFVec3f, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"rots", X3DFieldType::MFRotation, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"names", X3DFieldType::MFString, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"nums", X3DFieldType::MFFloat, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"nodes", X3DFieldType::MFNode, AccessType::OutputOnly, {}}});
    ScriptHandle h = backend.load(
        fix.script,
        "function go(val, ts) {"
        "  var p = new MFVec3f(); p.length = 3; p[1] = new SFVec3f(1, 2, 3); pts = p;"
        "  var r = new MFRotation(); r[1] = new SFRotation(1, 0, 0, 2); rots = r;"
        "  var s = new MFString(); s.length = 2; s[0] = 'a'; names = s;"
        "  var f = new MFFloat; f.length = 2; f[1] = 4; nums = f;"
        "  var n = new MFNode(); n.length = 1; nodes = n;"
        "}", fix.sai);
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    const auto value = [&](const char *name) { return store.getValue(fix.script, name); };
    REQUIRE(value("pts").has_value());
    CHECK(std::any_cast<MFVec3f>(value("pts")) == MFVec3f{{0, 0, 0}, {1, 2, 3}, {0, 0, 0}});
    REQUIRE(value("rots").has_value());
    CHECK(std::any_cast<x3d::core::MFRotation>(value("rots")) ==
          x3d::core::MFRotation{{0, 0, 1, 0}, {1, 0, 0, 2}});
    REQUIRE(value("names").has_value());
    CHECK(std::any_cast<MFString>(value("names")) == MFString{"a", ""});
    REQUIRE(value("nums").has_value());
    CHECK(std::any_cast<MFFloat>(value("nums")) == MFFloat{0, 4});
    REQUIRE(value("nodes").has_value());
    CHECK(std::any_cast<MFNode>(value("nodes")) == MFNode{nullptr});
    backend.shutdown(h);
    store.erase(fix.script);
  }

  // The Script itself reads the defaults too, in arrays it made and in field values.
  SUBCASE("a script reads unassigned MF elements as defaults") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorFields(
        fix.script,
        {AuthorFieldDecl{"failed", X3DFieldType::SFString, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"grown", X3DFieldType::MFVec3f, AccessType::InputOutput,
                         std::any(MFVec3f{{1, 2, 3}})},
         AuthorFieldDecl{"times", X3DFieldType::MFTime, AccessType::InputOutput,
                         std::any(x3d::core::MFTime{})}});
    ScriptHandle h = backend.load(fix.script, R"JS(
      function go(val, ts) {
        var bad = [];
        function check(name, ok) { if (!ok) bad.push(name); }
        function same(name, got, want) { check(name + '=' + got, String(got) === want); }
        function grow(type, want) {
          var a = new type();
          a.length = 2;
          same(want, a[1], want);
          var past = a[2] !== null && typeof a[2] === 'object' ? String(a[2]) === want : a[2] === undefined;
          check('past the end', past && a[-1] === undefined && a.length === 2);
          return a;
        }
        grow(MFVec2f, '0 0'); grow(MFVec2d, '0 0'); grow(MFVec3f, '0 0 0'); grow(MFVec3d, '0 0 0');
        grow(MFVec4f, '0 0 0 1'); grow(MFVec4d, '0 0 0 1'); grow(MFQuaternion, '0 0 0 0');
        grow(MFRotation, '0 0 1 0'); grow(MFColor, '0 0 0'); grow(MFColorRGBA, '0 0 0 0');
        grow(MFMatrix3f, '1 0 0 0 1 0 0 0 1'); grow(MFMatrix3d, '1 0 0 0 1 0 0 0 1');
        grow(MFMatrix4f, '1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1');
        grow(MFMatrix4d, '1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1');
        check('bool', grow(MFBool, 'false')[0] === false);
        check('string', grow(MFString, '')[0] === '');
        check('node', grow(MFNode, 'null')[0] === null);
        check('int', grow(MFInt32, '0')[0] === 0);
        grow(MFFloat, '0'); grow(MFDouble, '0'); grow(MFTime, '-1');
        check('image', grow(MFImage, '[object Object]')[0].width === 0);

        // Assigning past the end leaves the gap at the default, and changing a
        // component of an element nobody assigned sticks.
        var v = new MFVec3f(new SFVec3f(7, 7, 7));
        v[3] = new SFVec3f(1, 2, 3);
        v[2].y = 5;
        same('gap', v[1], '0 0 0');
        same('changed', v[2], '0 5 0');
        check('elements are separate', v[1] !== v[2] && v[0].x === 7 && v.length === 4);
        check('text', new MFFloat(1, 2).join() === '1,2');

        // Older worlds fill a new array component by component.
        var filled = new MFVec2f();
        for (var i = 0; i < 3; ++i) {
          filled[i][0] = i;
          filled[i][1] = -i;
        }
        same('filled', filled.join(), '0 0,1 -1,2 -2');
        filled[4].y = 6;
        check('filled past a gap', String(filled[3]) === '0 0' && String(filled[4]) === '0 6' && filled.length === 5);

        // It is a plain array in every other way.
        check('array', Array.isArray(v) && v.slice(3).length === 1 && v.push(v[0]) === 5);
        var seen = 0;
        grow(MFFloat, '0').concat([4]).forEach(function (x) { seen += 1 + x; });
        check('visited ' + seen, seen === 5 || seen === 7);

        grown.length = 3;
        same('field element', grown[2], '0 0 0');
        grown[2].z = 9;
        times[1] = 4;
        same('time element', times[0], '-1');
        failed = bad.join('; ');
      }
    )JS", fix.sai);
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    const auto value = [&](const char *name) { return store.getValue(fix.script, name); };
    REQUIRE(value("failed").has_value());
    CHECK(std::any_cast<SFString>(value("failed")) == "");
    CHECK(std::any_cast<MFVec3f>(value("grown")) == MFVec3f{{1, 2, 3}, {0, 0, 0}, {0, 0, 9}});
    CHECK(std::any_cast<x3d::core::MFTime>(value("times")) == x3d::core::MFTime{-1, 4});
    backend.shutdown(h);
    store.erase(fix.script);
  }

  // VrmlMatrix, X3DMatrix4 and X3DMatrix3, and the scalar constructors. Each
  // check adds its name to `failed` when it does not hold.
  SUBCASE("matrix objects and scalar constructors") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorFields(
        fix.script,
        {AuthorFieldDecl{"failed", X3DFieldType::SFString, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"placed", X3DFieldType::SFMatrix4f, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"names", X3DFieldType::MFString, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"size", X3DFieldType::SFFloat, AccessType::OutputOnly, {}}});
    ScriptHandle h = backend.load(fix.script, R"JS(
      function go(val, ts) {
        var bad = [];
        function near(name, got, want) {
          for (var i = 0; i < want.length; ++i)
            if (!(Math.abs(got[i] - want[i]) < 1e-6)) { bad.push(name + '=' + got); return; }
        }
        var identity = [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1];
        near('identity', new VrmlMatrix(), identity);

        var m = new VrmlMatrix(1,2,3,4, 5,6,7,8, 9,10,11,12, 13,14,15,16);
        near('elements', [m[1][2], m[3][0], m[4], m.transpose()[1][2]], [7, 13, 5, 10]);
        near('text', String(m).split(' '), [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16]);

        // Transform: a quarter turn about z, scale 2 3 4, centre 1 0 0.
        var quarter = new SFRotation(0, 0, 1, Math.PI / 2);
        m.setTransform(new SFVec3f(10, 20, 30), quarter, new SFVec3f(2, 3, 4),
                       null, new SFVec3f(1, 0, 0));
        var p = m.multVecMatrix(new SFVec3f(2, 1, 1));
        near('point', [p.x, p.y, p.z], [8, 22, 34]);
        p = m.transpose().multMatrixVec(new SFVec3f(2, 1, 1));
        near('column point', [p.x, p.y, p.z], [8, 22, 34]);
        near('inverse', m.multRight(m.inverse()), identity);
        near('singular', [isNaN(new VrmlMatrix(0).inverse()[5]) ? 1 : 0], [1]);

        // a.multRight(b) applies a first; a.multLeft(b) applies b first.
        var move = new VrmlMatrix(), grow = new VrmlMatrix();
        move.setTransform(new SFVec3f(1, 0, 0));
        grow.setTransform(null, null, new SFVec3f(2, 2, 2));
        near('right', [move.multRight(grow)[3][0]], [2]);
        near('left', [move.multLeft(grow)[3][0]], [1]);

        var t = new SFVec3f(), r = new SFRotation(), s = new SFVec3f();
        m.setTransform(new SFVec3f(1, 2, 3), new SFRotation(0, 1, 0, 0.5), new SFVec3f(2, 3, -4));
        m.getTransform(t, r, s);
        near('decomposed', [t.x, t.y, t.z, r.x, r.y, r.z, r.angle, s.x, s.y, s.z],
             [1, 2, 3, 0, 1, 0, 0.5, 2, 3, -4]);
        m.getTransform(null, null, s);

        // A scaleOrientation turns the scaled axes: x and y trade places.
        m.setTransform(null, null, new SFVec3f(2, 3, 4), quarter);
        near('scale orientation', [m[0][0], m[1][1], m[2][2]], [3, 2, 4]);

        var f = new X3DMatrix3(), t2 = new SFVec2f(), a = new SFVec3f(), s2 = new SFVec2f();
        near('identity 3', f, [1,0,0, 0,1,0, 0,0,1]);
        f.setTransform(new SFVec2f(5, 6), new SFVec3f(0, 0, 0.5), new SFVec2f(2, 3));
        f.getTransform(t2, a, s2);
        near('decomposed 3', [t2.x, t2.y, a.z, s2.x, s2.y], [5, 6, 0.5, 2, 3]);
        f.setTransform(new SFVec2f(5, 6), quarter.angle);
        p = f.multVecMatrix(new SFVec2f(1, 0));
        near('point 3', [p.x, p.y], [5, 7]);

        var out = new X3DMatrix4(1,2,3,4, 5,6,7,8, 9,10,11,12, 13,14,15,16);
        out[2][1] = 20;
        placed = out;
        names = new MFString(new SFString('a' + 1), new SFString());
        size = new SFFloat(1.5) + new SFInt32(2) + new SFDouble() + new SFTime(1);
        failed = bad.join('; ');
      }
    )JS", fix.sai);
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    const auto value = [&](const char *name) { return store.getValue(fix.script, name); };
    REQUIRE(value("failed").has_value());
    CHECK(std::any_cast<SFString>(value("failed")) == "");
    REQUIRE(value("placed").has_value());
    const auto matrix = std::any_cast<SFMatrix4f>(value("placed"));
    CHECK(matrix.matrix[0][3] == 4);
    CHECK(matrix.matrix[2][1] == 20);
    CHECK(matrix.matrix[3][0] == 13);
    CHECK(std::any_cast<MFString>(value("names")) == MFString{"a1", ""});
    CHECK(std::any_cast<SFFloat>(value("size")) == 4.5f);
    backend.shutdown(h);
    store.erase(fix.script);
  }

  // SFMatrix values, made by a script or received, are flat arrays with the
  // matrix functions.
  SUBCASE("SFMatrix constructors and functions") {
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorFields(
        fix.script,
        {AuthorFieldDecl{"failed", X3DFieldType::SFString, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"placed", X3DFieldType::SFMatrix4f, AccessType::OutputOnly, {}},
         AuthorFieldDecl{"list", X3DFieldType::MFMatrix3d, AccessType::OutputOnly, {}}});
    ScriptHandle h = backend.load(fix.script, R"JS(
      function go(val, ts) {
        var bad = [];
        function near(name, got, want) {
          for (var i = 0; i < want.length; ++i)
            if (!(Math.abs(got[i] - want[i]) < 1e-6)) { bad.push(name + '=' + got); return; }
        }
        function check(name, ok) { if (!ok) bad.push(name); }
        var identity = [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1];
        near('identity f', new SFMatrix4f(), identity);
        near('identity d', new SFMatrix4d(), identity);
        near('identity 3', new SFMatrix3f(), [1,0,0, 0,1,0, 0,0,1]);
        near('elements', new SFMatrix3d(1,2,3, 4,5,6, 7,8,9), [1,2,3, 4,5,6, 7,8,9]);
        check('array', Array.isArray(new SFMatrix4f()) && new SFMatrix4f().length === 16);

        // `val` moves by 1 2 3.
        check('received type', val instanceof SFMatrix4f && !(val instanceof SFMatrix4d));
        check('text', String(val) === '1 0 0 0 0 1 0 0 0 0 1 0 1 2 3 1');
        var copy = new SFMatrix4f(val);
        copy[12] = 9;
        near('copy', [copy[12], val[12]], [9, 1]);
        var p = val.multVecMatrix(new SFVec3f(1, 1, 1));
        near('point', [p.x, p.y, p.z], [2, 3, 4]);
        near('inverse', val.multRight(val.inverse()), identity);
        near('transpose', [val.transpose()[3], val.transpose()[12]], [1, 0]);

        // The two kinds of matrix work together.
        var grow = new X3DMatrix4();
        grow.setTransform(null, null, new SFVec3f(2, 2, 2));
        near('right', [val.multRight(grow)[12], val.multLeft(grow)[12]], [2, 1]);
        near('mixed', [grow.multLeft(val)[3][0]], [2]);
        near('from flat', [new X3DMatrix4(val)[3][2]], [3]);
        near('from rows', [new SFMatrix4f(grow)[10]], [2]);

        var m = new SFMatrix4d(), t = new SFVec3d(), r = new SFRotation(), s = new SFVec3d();
        m.setTransform(new SFVec3d(1, 2, 3), new SFRotation(0, 1, 0, 0.5), new SFVec3d(2, 3, 4));
        m.getTransform(t, r, s);
        near('decomposed', [t.x, t.y, t.z, r.y, r.angle, s.x, s.y, s.z], [1, 2, 3, 1, 0.5, 2, 3, 4]);
        check('double point', m.multVecMatrix(t) instanceof SFVec3d);

        // Elements of an MF value too, those never assigned included.
        var many = new MFMatrix3d(new SFMatrix3d(2));
        many.length = 2;
        near('unassigned', many[1].inverse(), [1,0,0, 0,1,0, 0,0,1]);
        many[1][5] = 7;
        list = many;
        placed = val.multRight(grow);
        failed = bad.join('; ');
      }
    )JS", fix.sai);
    REQUIRE(h != kInvalidScriptHandle);
    backend.initialize(h);
    SFMatrix4f moved{};
    for (int i = 0; i < 4; ++i) moved.matrix[i][i] = 1;
    for (int i = 0; i < 3; ++i) moved.matrix[3][i] = static_cast<float>(i + 1);
    backend.invoke(h, "go", std::any(moved), X3DFieldType::SFMatrix4f, 1.0);
    fix.ctx.process();
    const auto value = [&](const char *name) { return store.getValue(fix.script, name); };
    REQUIRE_MESSAGE(value("failed").has_value(), fix.sai.log());
    CHECK(std::any_cast<SFString>(value("failed")) == "");
    REQUIRE(value("placed").has_value());
    const auto placed = std::any_cast<SFMatrix4f>(value("placed"));
    CHECK(placed.matrix[0][0] == 2);
    CHECK(placed.matrix[3][2] == 6);
    REQUIRE(value("list").has_value());
    const auto list = std::any_cast<MFMatrix3d>(value("list"));
    REQUIRE(list.size() == 2);
    CHECK(list[0].matrix[0][0] == 2);
    CHECK(list[0].matrix[1][1] == 0);
    CHECK(list[1].matrix[1][1] == 1);
    CHECK(list[1].matrix[1][2] == 7);
    backend.shutdown(h);
    store.erase(fix.script);
  }

  // The constants of ISO/IEC 14772-1 C.6.2 and functions older scripts expect. A script, or a
  // field, can take their names.
  SUBCASE("print, println, trace, TRUE, FALSE and NULL") {
    {
      Fixture fix;
      ScriptHandle h = backend.load(fix.script, R"JS(
        function initialize() {
          Browser.print('a', 1); Browser.print(null); Browser.println('b'); Browser.println();
          print('c', TRUE, FALSE, NULL); println(undefined); trace(new SFVec3f(1, 2, 3));
        }
      )JS", fix.sai);
      REQUIRE(h != kInvalidScriptHandle);
      backend.initialize(h);
      CHECK(fix.sai.log() == "a 1nullb\n\nc true false null\nundefined\n1 2 3\n");
      backend.shutdown(h);
    }
    Fixture fix;
    auto &store = fix.ctx.authorFields();
    store.addAuthorFields(fix.script,
                          {AuthorFieldDecl{"trace", X3DFieldType::SFString, AccessType::OutputOnly, {}},
                           AuthorFieldDecl{"println", X3DFieldType::SFString, AccessType::InputOutput,
                                           std::any(SFString("kept"))}});
    ScriptHandle h = backend.load(fix.script, R"JS(
      var TRUE = 'mine';
      function print(text) { Browser.print('<' + text + '>'); }
      function initialize() { print(TRUE); print(println); print(typeof trace); print(FALSE); }
      function go() { trace = 'sent'; }
    )JS", fix.sai);
    REQUIRE_MESSAGE(h != kInvalidScriptHandle, fix.sai.log());
    backend.initialize(h);
    CHECK(fix.sai.log() == "<mine><kept><string><false>");
    CHECK_FALSE(store.getValue(fix.script, "trace").has_value());
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    fix.ctx.process();
    REQUIRE(store.getValue(fix.script, "trace").has_value());
    CHECK(std::any_cast<SFString>(store.getValue(fix.script, "trace")) == "sent");
    backend.shutdown(h);
    store.erase(fix.script);
  }
}

} // namespace script_backend_tests
