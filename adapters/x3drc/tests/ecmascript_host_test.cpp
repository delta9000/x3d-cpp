// The ECMAScript binding on V8: ProxyScriptEngine with language "ecmascript"
// drives adapters/x3drc/ecmascript/node_host.js, and the shared engine cases
// that Duktape and QuickJS pass run against it. The browser build runs the
// same ecmascript_host.js in Workers (examples/web); this test is its parity
// check without a browser. Built when CMake finds Node.js.
#include "x3drc/script_host.hpp"

#include "ScriptBackendTestCases.hpp"
#include "version_link.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace script_backend_tests;
using x3d::x3drc::ProxyScriptEngine;
using x3d::x3drc::ScriptHostOptions;

namespace {

ScriptHostOptions nodeHost(bool perScript = false) {
  ScriptHostOptions o;
  o.language = "ecmascript";
  o.command = {X3DRC_NODE, X3DRC_NODE_HOST};
  o.hostPerScript = perScript;
  if (std::getenv("X3DRC_HOST_LOG")) o.log = [](const std::string &line) { std::fprintf(stderr, "host: %s\n", line.c_str()); };
  return o;
}

/// For the calls that must finish: the default 2 s of wall-clock time can pass
/// on a machine that stalls.
constexpr std::chrono::milliseconds kPatientBudget{60000};

} // namespace

TEST_CASE("node ecmascript host: shared script-engine cases") {
  ProxyScriptEngine engine(nodeHost());
  engine.setCallBudget(kPatientBudget);
  runSharedCases(engine, "V8: ");
}

TEST_CASE("node ecmascript host: one host per Script") {
  ProxyScriptEngine engine(nodeHost(true));
  engine.setCallBudget(kPatientBudget);
  Fixture a, b;
  a.ctx.authorFields().addAuthorField(a.script, AuthorFieldDecl{"out", X3DFieldType::SFString, AccessType::OutputOnly, {}});
  b.ctx.authorFields().addAuthorField(b.script, AuthorFieldDecl{"out", X3DFieldType::SFString, AccessType::OutputOnly, {}});
  // Globals a sloppy program leaks stay in its own host.
  ScriptHandle ha = engine.load(a.script, "function go() { shared = 'a'; out = String(typeof other); }", a.sai);
  ScriptHandle hb = engine.load(b.script, "function go() { other = 'b'; out = String(typeof shared); }", b.sai);
  REQUIRE(ha != kInvalidScriptHandle);
  REQUIRE(hb != kInvalidScriptHandle);
  engine.initialize(ha);
  engine.initialize(hb);
  engine.invoke(ha, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  engine.invoke(hb, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  a.functionReturned();
  b.functionReturned();
  CHECK(std::any_cast<std::string>(a.ctx.authorFields().getValue(a.script, "out")) == "undefined");
  CHECK(std::any_cast<std::string>(b.ctx.authorFields().getValue(b.script, "out")) == "undefined");
  engine.shutdown(ha);
  engine.shutdown(hb);
}

// A runtime that answers with a version the host did not offer: the host ends
// instead of serving it.
TEST_CASE("node ecmascript host: another version in the hello reply ends the host") {
  for (const char *answer : {"0.1", "0.2"}) {
    CAPTURE(answer);
    ScriptHostOptions o = nodeHost();
    std::vector<std::string> log;
    o.log = [&log](const std::string &line) { log.push_back(line); };
    o.link = [answer] { return std::make_unique<x3d::x3drc::test::AnswersVersion>(
                            x3d::x3drc::makeProcessLink({X3DRC_NODE, X3DRC_NODE_HOST}), answer); };
    ProxyScriptEngine engine(std::move(o));
    Fixture fix;
    const ScriptHandle h = engine.load(fix.script, "function go() {}", fix.sai);
    const bool same = std::string(answer) == "0.1";
    CHECK((h != kInvalidScriptHandle) == same);
    CHECK(engine.hostAlive() == same);
    CHECK(std::count(log.begin(), log.end(), "script host exited with status 1") == (same ? 0 : 1));
    if (h != kInvalidScriptHandle) engine.shutdown(h);
  }
}

// A handler that never returns: with hangLimit 0 its host is killed at the
// call budget, the cascade goes on, and at the next timestamp the Script is
// loaded and initialized again in a new host (its state is lost). Another
// Script's host is untouched.
TEST_CASE("node ecmascript host: a runaway handler is killed at the budget") {
  ScriptHostOptions o = nodeHost(true);
  o.hangLimit = std::chrono::milliseconds(0);
  ProxyScriptEngine engine(std::move(o));
  engine.setCallBudget(kPatientBudget);
  Fixture fix, other;
  for (Fixture *f : {&fix, &other})
    f->ctx.authorFields().addAuthorField(f->script, AuthorFieldDecl{"n", X3DFieldType::SFInt32, AccessType::OutputOnly, {}});
  const char *program =
      "var count = 0;"
      "function initialize() { count = 100; }"
      "function spin(v, t) { for (;;) {} }"
      "function bump(v, t) { n = ++count; }";
  ScriptHandle h = engine.load(fix.script, program, fix.sai);
  ScriptHandle k = engine.load(other.script, program, other.sai);
  REQUIRE(h != kInvalidScriptHandle);
  REQUIRE(k != kInvalidScriptHandle);
  engine.initialize(h);
  engine.initialize(k);
  engine.invoke(k, "bump", std::any(1.0), X3DFieldType::SFTime, 1.0);
  other.functionReturned();
  CHECK(std::any_cast<int>(other.ctx.authorFields().getValue(other.script, "n")) == 101);

  fix.ctx.tick(1.0);
  engine.setCallBudget(std::chrono::milliseconds(300));
  engine.invoke(h, "spin", std::any(1.0), X3DFieldType::SFTime, 1.0);
  engine.setCallBudget(kPatientBudget);
  CHECK(engine.lastError().find("no reply within 300 ms; host killed") != std::string::npos);
  // The Script's own log says so: a page shows it to the author.
  CHECK(fix.sai.log() == "handler 'spin' error: interrupted after 300 ms; the Script restarts and its state is lost\n");
  // Same timestamp: the host is down and the event is dropped.
  engine.invoke(h, "bump", std::any(1.0), X3DFieldType::SFTime, 1.0);
  fix.functionReturned();
  CHECK_FALSE(fix.ctx.authorFields().getValue(fix.script, "n").has_value());
  // Next timestamp: a new host, the program loaded and initialized again.
  fix.ctx.tick(2.0);
  engine.invoke(h, "bump", std::any(2.0), X3DFieldType::SFTime, 2.0);
  fix.functionReturned();
  CHECK(std::any_cast<int>(fix.ctx.authorFields().getValue(fix.script, "n")) == 101);
  CHECK(engine.stats().restarts == 1);
  // The other Script kept its host and its state.
  engine.invoke(k, "bump", std::any(2.0), X3DFieldType::SFTime, 2.0);
  other.functionReturned();
  CHECK(std::any_cast<int>(other.ctx.authorFields().getValue(other.script, "n")) == 102);
  engine.shutdown(h);
  engine.shutdown(k);
}
