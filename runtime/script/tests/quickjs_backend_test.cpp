// QuickJS-specific ECMAScript backend checks.
#include "QuickJsBackend.hpp"
#include "ScriptBackendTestCases.hpp"

#include <chrono>
#include <cstddef>

using namespace script_backend_tests;
using x3d::runtime::QuickJsBackend;

TEST_CASE("quickjs backend: shared script-engine cases") {
  QuickJsBackend backend;
  runSharedCases(backend, "T18: ");
  runInProcessCases(backend);
}

// syntaxError() compiles without running: it reports the error and accepts a
// program whose top level would throw.
TEST_CASE("quickjs backend: syntaxError compiles without running") {
  QuickJsBackend backend;
  CHECK(backend.syntaxError("ecmascript:\nfunction broken( { bad syntax").find("SyntaxError") !=
        std::string::npos);
  CHECK(backend.syntaxError("ecmascript:\nfunction f(v) { return v; }").empty());
  CHECK(backend.syntaxError("throw new Error('ran');").empty());
}

// call budget. A handler (or the script's top level) that never
//       returns is interrupted after callBudget() instead of hanging the
//       host -- even if it tries to catch the interruption and keep going --
//       and the script keeps working afterwards.
TEST_CASE("quickjs backend: the call budget stops a script that never returns") {
  QuickJsBackend backend;
  using Clock = std::chrono::steady_clock;
  const auto budget = std::chrono::milliseconds(200);
  const auto limit = std::chrono::seconds(5); // generous: sanitizer builds
  backend.setCallBudget(budget);

  struct LoopCase {
    const char *what;
    const char *handler;
  };
  const LoopCase cases[] = {
      {"infinite loop", "function go(v, t) { for (;;) {} }"},
      {"catch-and-continue loop",
       "function go(v, t) {"
       "  for (;;) { try { for (;;) {} } catch (e) {} } }"},
      // Bounded by the engine's own recursion limit, not the budget.
      {"unbounded recursion",
       "function go(v, t) { (function r() { r(); })(); }"},
  };
  for (const LoopCase &c : cases) {
    X3DExecutionContext ctx;
    Script script;
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"ok", X3DFieldType::SFFloat,
                                AccessType::OutputOnly, {}});
    ScriptHandle h = backend.load(
        script, std::string(c.handler) + "function fine(v, t) { ok = 7; }",
        sai);
    CHECK_MESSAGE((h != kInvalidScriptHandle), (std::string("T15g: load script (") + c.what + ")"));
    backend.initialize(h);
    const auto start = Clock::now();
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    CHECK_MESSAGE((Clock::now() - start < limit), (std::string("T15g: ") + c.what + " is interrupted"));
    backend.invoke(h, "fine", std::any(1.0), X3DFieldType::SFTime, 2.0);
    ctx.process();
    std::any ok = ctx.authorFields().getValue(script, "ok");
    CHECK_MESSAGE((ok.has_value() && std::any_cast<float>(ok) == 7.0f), (std::string("T15g: script still works after ") + c.what));
    backend.shutdown(h);
    ctx.authorFields().erase(script);
  }

  {
    X3DExecutionContext ctx;
    Script script;
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    const auto start = Clock::now();
    ScriptHandle h = backend.load(script, "for (;;) {}", sai);
    CHECK_MESSAGE((h == kInvalidScriptHandle && Clock::now() - start < limit), "T15g: a top-level infinite loop fails the load instead of hanging");
  }
  backend.setCallBudget(ScriptEngine::kDefaultCallBudget);
}

// memory limit. A handler that allocates without bound is stopped by
//       memoryLimit() -- well inside a generous call budget, so the memory
//       cap, not the clock, ends it -- and the script keeps working. The
//       check is causal, not a speed bound: the call must end well before
//       the budget could have ended it. Sanitizer builds spend seconds in
//       garbage collection near the cap, so a fixed wall-clock bound flakes.
TEST_CASE("quickjs backend: the memory limit stops unbounded allocation") {
  QuickJsBackend backend;
  using Clock = std::chrono::steady_clock;
  const auto budget = std::chrono::seconds(60);
  backend.setCallBudget(budget);
  backend.setMemoryLimit(std::size_t{16} << 20);

  X3DExecutionContext ctx;
  Script script;
  SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"ok", X3DFieldType::SFFloat,
                              AccessType::OutputOnly, {}});
  // Each string is ~1 MB and unique (engines may intern equal strings).
  ScriptHandle h = backend.load(script,
      "var hog = [], i = 0;"
      "function go(v, t) {"
      "  for (;;) hog.push(new Array(100000).join('xxxxxxxxxx') + (i++)); }"
      "function fine(v, t) { hog = null; ok = 7; }", sai);
  CHECK_MESSAGE((h != kInvalidScriptHandle), "T15h: load allocating script");
  backend.initialize(h);
  const auto start = Clock::now();
  backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  CHECK_MESSAGE((Clock::now() - start < budget / 2), "T15h: unbounded allocation is stopped by the memory limit");
  backend.invoke(h, "fine", std::any(1.0), X3DFieldType::SFTime, 2.0);
  ctx.process();
  std::any ok = ctx.authorFields().getValue(script, "ok");
  CHECK_MESSAGE((ok.has_value() && std::any_cast<float>(ok) == 7.0f), "T15h: script still works after hitting the memory limit");
  backend.shutdown(h);
  ctx.authorFields().erase(script);
  backend.setCallBudget(ScriptEngine::kDefaultCallBudget);
  backend.setMemoryLimit(ScriptEngine::kDefaultMemoryLimit);
}

// per-script memory cap. One script that has filled its heap to the
//       cap (and keeps it full) does not stop another script from
//       allocating: each script has its own runtime and its own cap.
TEST_CASE("quickjs backend: one script at its memory cap leaves others their budget") {
  QuickJsBackend backend;
  backend.setMemoryLimit(std::size_t{16} << 20);
  X3DExecutionContext ctx;
  Script hogScript, otherScript;
  SaiContext hogSai(ctx, hogScript, "x3d-cpp-gen", "dev");
  SaiContext otherSai(ctx, otherScript, "x3d-cpp-gen", "dev");
  ctx.authorFields().addAuthorField(
      otherScript, AuthorFieldDecl{"ok", X3DFieldType::SFFloat,
                                   AccessType::OutputOnly, {}});
  ScriptHandle hog = backend.load(hogScript,
      "var hog = [], i = 0;"
      "function go(v, t) {"
      "  for (;;) hog.push(new Array(100000).join('xxxxxxxxxx') + (i++)); }",
      hogSai);
  ScriptHandle other = backend.load(otherScript,
      "function go(v, t) {"
      "  var keep = [];"
      "  for (var j = 0; j < 8; ++j)"
      "    keep.push(new Array(100000).join('yyyyyyyyyy') + j);"
      "  ok = keep.length; }",
      otherSai);
  CHECK_MESSAGE((hog != kInvalidScriptHandle && other != kInvalidScriptHandle), "T15j: load two scripts");
  backend.invoke(hog, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  backend.invoke(other, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  ctx.process();
  std::any ok = ctx.authorFields().getValue(otherScript, "ok");
  CHECK_MESSAGE((ok.has_value() && std::any_cast<float>(ok) == 8.0f), "T15j: a script at its memory cap leaves others their own budget");
  backend.shutdown(hog);
  backend.shutdown(other);
  ctx.authorFields().erase(otherScript);
  backend.setMemoryLimit(ScriptEngine::kDefaultMemoryLimit);
}

// QuickJS supports ES2015 Date subclassing; Duktape supports ES5.
TEST_CASE("quickjs backend: ES2015 Date subclassing") {
  QuickJsBackend backend;
  Fixture fix;
  fix.ctx.tick(12.5);
  fix.ctx.authorFields().addAuthorField(
      fix.script, AuthorFieldDecl{"subclassOk", X3DFieldType::SFBool,
                                  AccessType::OutputOnly, {}});
  ScriptHandle h = loadSource(backend, fix,
      "function initialize() {"
      "  class SubDate extends Date {}"
      "  var sd = new SubDate();"
      "  subclassOk = (sd instanceof SubDate) && (sd instanceof Date) &&"
      "               (sd.getTime() === Date.now());"
      "}");
  CHECK_MESSAGE((h != kInvalidScriptHandle), "T18: load Date subclass script");
  backend.initialize(h);
  fix.ctx.process();
  std::any sk = fix.ctx.authorFields().getValue(fix.script, "subclassOk");
  CHECK_MESSAGE((sk.has_value() && std::any_cast<bool>(sk)), "T18: class SubDate extends Date instanceof SubDate holds");
  backend.shutdown(h);
  fix.ctx.authorFields().erase(fix.script);
}

TEST_CASE("quickjs backend: tuple values have their own components and prototype") {
  using namespace x3d::core;
  Fixture fix;
  QuickJsBackend backend;
  fix.ctx.authorFields().addAuthorField(
      fix.script, AuthorFieldDecl{"seen", X3DFieldType::MFString, AccessType::OutputOnly, {}});
  const ScriptHandle h = loadSource(backend, fix, R"JS(
    function show(v, type) {
      var e = v[1];
      seen[seen.length] = [e instanceof type, Object.keys(e).map(k => k + e[k])].join();
    }
    function vec2(v) { show(v, SFVec2f); }
    function vec4(v) { show(v, SFVec4d); }
    function color(v) { show(v, SFColor); }
    function rgba(v) { show(v, SFColorRGBA); }
    function turn(v) { show(v, SFRotation); }
    function trap() {
      Object.defineProperty(Object.prototype, 'angle', {
        configurable: true,
        set: function (a) {
          Object.defineProperty(this, 'angle', {value: a + 10, enumerable: true});
        }
      });
    }
  )JS");
  REQUIRE(h != kInvalidScriptHandle);
  backend.initialize(h);
  const MFRotation turns{{0, 0, 1, 0}, {0, 1, 0, 2}};
  backend.invoke(h, "vec2", MFVec2f{{0, 0}, {1, 2}}, X3DFieldType::MFVec2f, 1.0);
  backend.invoke(h, "vec4", MFVec4d{{0, 0, 0, 1}, {1, 2, 3, 4}}, X3DFieldType::MFVec4d, 1.0);
  backend.invoke(h, "color", MFColor{{0, 0, 0}, {0, 1, 0.5f}}, X3DFieldType::MFColor, 1.0);
  backend.invoke(h, "rgba", MFColorRGBA{{0, 0, 0, 0}, {0, 1, 0.5f, 1}}, X3DFieldType::MFColorRGBA, 1.0);
  backend.invoke(h, "turn", turns, X3DFieldType::MFRotation, 1.0);
  backend.invoke(h, "trap", true, X3DFieldType::SFBool, 1.0);
  backend.invoke(h, "turn", turns, X3DFieldType::MFRotation, 1.0);
  fix.ctx.process();
  // One cascade keeps the first value of an output; the next one takes the whole list.
  backend.invoke(h, "turn", turns, X3DFieldType::MFRotation, 2.0);
  fix.ctx.process();
  const auto seen = std::any_cast<MFString>(fix.ctx.authorFields().getValue(fix.script, "seen"));
  const MFString expected{"true,x1,y2",          "true,x1,y2,z3,w4",      "true,r0,g1,b0.5",
                          "true,r0,g1,b0.5,a1",  "true,x0,y1,z0,angle2",  "true,x0,y1,z0,angle12",
                          "true,x0,y1,z0,angle12"};
  CHECK(seen == expected);
  backend.shutdown(h);
}

TEST_CASE("quickjs backend: MFVec3f preserves vector and array property semantics") {
  Fixture fix;
  QuickJsBackend backend;
  fix.ctx.authorFields().addAuthorField(
      fix.script, AuthorFieldDecl{"ok", X3DFieldType::SFBool,
                                  AccessType::OutputOnly, {}});
  const ScriptHandle h = loadSource(backend, fix, R"JS(
    function check(v) {
      var x = Object.getOwnPropertyDescriptor(v[0], 'x');
      ok = Array.isArray(v) && v.length === 2 &&
           v[0] instanceof SFVec3f && 1 / v[0][0] === -Infinity &&
           x.enumerable && x.configurable && x.writable &&
           Object.keys(v[0]).join(',') === 'x,y,z' &&
           v[1].dot(new SFVec3f(1, 0, 0)) === 4;
      v[1][0] = 91;
    }

    function install() {
      ok = false;
      Object.defineProperty(Array.prototype, '0', {
        configurable: true,
        set: function (first) {
          delete Array.prototype[0];
          Object.defineProperty(this, '0', {
            value: first, configurable: true, enumerable: true, writable: true
          });
          Object.defineProperty(Object.prototype, 'x', {
            configurable: true,
            set: function (x) {
              Object.defineProperty(this, 'x', {value: x + 10});
            }
          });
        }
      });
    }

    function inherited(v) {
      delete Object.prototype.x;
      ok = v.length === 2 && 1 / v[0].x === -Infinity && v[1].x === 14 &&
           v[1] instanceof SFVec3f && v[1].y === 5 && v[1].z === 6;
    }
  )JS");
  REQUIRE(h != kInvalidScriptHandle);
  backend.initialize(h);
  const std::any vectors = MFVec3f{{-0.0f, 2, 3}, {4, 5, 6}};
  backend.invoke(h, "check", vectors, X3DFieldType::MFVec3f, 1.0);
  fix.ctx.process();
  CHECK(std::any_cast<bool>(fix.ctx.authorFields().getValue(fix.script, "ok")));

  backend.invoke(h, "install", std::any(true), X3DFieldType::SFBool, 2.0);
  fix.ctx.process();
  backend.invoke(h, "inherited", vectors, X3DFieldType::MFVec3f, 3.0);
  fix.ctx.process();
  CHECK(std::any_cast<bool>(fix.ctx.authorFields().getValue(fix.script, "ok")));
  backend.shutdown(h);
}
