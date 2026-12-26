// QuickJS-specific ECMAScript backend checks.
#include "PatientEngine.hpp"
#include "QuickJsBackend.hpp"
#include "ScriptBackendTestCases.hpp"

#include "quickjs.h"

#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <string>

using namespace script_backend_tests;
using x3d::runtime::QuickJsBackend;

TEST_CASE("quickjs backend: shared script-engine cases") {
  QuickJsBackend backend;
  backend.setCallBudget(x3d::test::kPatientCallBudget);
  runSharedCases(backend, "T18: ");
  runInProcessCases(backend);
}

TEST_CASE("quickjs backend: the call budget stops built-in functions") {
  QuickJsBackend backend;
  runBuiltinBudgetCases(backend);
}

TEST_CASE("quickjs backend: an MFString of one long string repeated is refused") {
  QuickJsBackend backend;
  runLongMFStringCase(backend);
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
  backend.setCallBudget(x3d::test::kPatientCallBudget);
  using Clock = std::chrono::steady_clock;
  const auto budget = std::chrono::milliseconds(200);
  const auto limit = x3d::test::kPatientCallBudget / 2; // a machine may stall for seconds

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
      // Work inside one built-in call or operator (ES2015 and later; the
      // shared backend cases have the ES5 ones).
      {"indexOf over a huge length", "function go(v, t) { [].indexOf.call({length: 2 ** 53 - 1}, 1); }"},
      {"typed-array sort", "function go(v, t) { var a = new Uint32Array(3e7);"
                           " for (var i = 0; i < a.length; i += 7) a[i] = i * 7919; for (;;) a.sort(); }"},
      {"flat over shared arrays", "function go(v, t) { var a = []; for (var i = 0; i < 12; i++)"
                                  " a = new Array(100).fill(a); a.flat(Infinity); }"},
      {"sort of long equal strings", "function go(v, t) { var s = 'a'.repeat(1 << 24);"
                                     " new Array(1e6).fill(s).sort(); }"},
      {"BigInt products", "function go(v, t) { var a = (1n << 500000n) - 1n; for (;;) a * a; }"},
      {"BigInt to text", "function go(v, t) { var a = (1n << 1000000n) - 1n; for (;;) String(a); }"},
      {"spread of a large array", "function go(v, t) { var a = new Array(1e6).fill(1); for (;;) [...a]; }"},
      {"a long prototype chain", "function go(v, t) { var o = {};"
                                 " for (var i = 0; i < 3e5; i++) o = Object.create(o); for (;;) o.none; }"},
      {"parsing deeply nested arrays", "function go(v, t) {"
                                       " eval('['.repeat(400) + '1,'.repeat(1e6) + ']'.repeat(400)); }"},
      {"normalizing a long run of marks", "function go(v, t) {"
                                          " ('a' + '\\u0301\\u0327'.repeat(300000)).normalize('NFD'); }"},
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
    backend.setCallBudget(budget);
    backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
    backend.setCallBudget(x3d::test::kPatientCallBudget);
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
    backend.setCallBudget(budget);
    const auto start = Clock::now();
    ScriptHandle h = backend.load(script, "for (;;) {}", sai);
    CHECK_MESSAGE((h == kInvalidScriptHandle && Clock::now() - start < limit), "T15g: a top-level infinite loop fails the load instead of hanging");
  }
}

TEST_CASE("quickjs backend: a long run of combining marks normalizes as a short one does") {
  QuickJsBackend backend;
  X3DExecutionContext ctx;
  Script script;
  SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"ok", X3DFieldType::SFBool, AccessType::OutputOnly, {}});
  // Marks of classes 230, 202 and 220: sorted by class, in order within one.
  const ScriptHandle h = backend.load(script,
      "function check(n) { var u = '\\u0301\\u0327\\u0300\\u0323';"
      " return ('q' + u.repeat(n)).normalize('NFD') =="
      "   'q' + '\\u0327'.repeat(n) + '\\u0323'.repeat(n) + '\\u0301\\u0300'.repeat(n); }"
      "function go(v, t) { ok = check(3) && check(16) && check(17) && check(500); }", sai);
  REQUIRE(h != kInvalidScriptHandle);
  backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  ctx.process();
  const auto ok = ctx.authorFields().getValue(script, "ok");
  CHECK((ok.has_value() && std::any_cast<bool>(ok)));
  backend.shutdown(h);
}

TEST_CASE("quickjs backend: a string built by concatenation equals the same text") {
  QuickJsBackend backend;
  X3DExecutionContext ctx;
  Script script;
  SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"ok", X3DFieldType::SFBool, AccessType::OutputOnly, {}});
  // Past 8192 characters QuickJS keeps a concatenation as a tree of its parts.
  const ScriptHandle h = backend.load(script,
      "function go(v, t) { var a = 'x'.repeat(6000), b = 'y'.repeat(9000);"
      " var flat = (a + b + 'z').slice(0, 15000);"
      " ok = a + b == flat && flat == a + b && !(a + b != flat) && a + b === flat && a + b != flat + 'z'; }", sai);
  REQUIRE(h != kInvalidScriptHandle);
  backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  ctx.process();
  const auto ok = ctx.authorFields().getValue(script, "ok");
  CHECK((ok.has_value() && std::any_cast<bool>(ok)));
  backend.shutdown(h);
}

TEST_CASE("quickjs backend: string searches find what they did before they polled") {
  QuickJsBackend backend;
  X3DExecutionContext ctx;
  Script script;
  SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"out", X3DFieldType::SFString, AccessType::OutputOnly, {}});
  const ScriptHandle h = backend.load(script,
      "function go(v, t) { var s = 'abcabczz', w = '\\u0101b\\u0101c'; out = ["
      " s.indexOf('zz'), s.indexOf('c', 3), s.indexOf('q'), s.indexOf(''), s.indexOf('', 99),"
      " s.indexOf('zz', 7), s.indexOf('abcabczzz'), w.indexOf('\\u0101c'), s.indexOf('\\u0161'),"
      " s.lastIndexOf('ab'), s.lastIndexOf('ab', 2), s.includes('cz'), s.includes('z', 7), s.includes('zz', 7),"
      " s.includes(''), s.startsWith('abc'), s.startsWith('bc', 1), s.startsWith('b'), s.endsWith('zz'),"
      " s.endsWith('z', 7), s.endsWith('c'), ''.includes('a'), s.split('ca').length, s.replaceAll('ab', '-')"
      "].join(); }", sai);
  REQUIRE(h != kInvalidScriptHandle);
  backend.invoke(h, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  ctx.process();
  const auto out = ctx.authorFields().getValue(script, "out");
  REQUIRE(out.has_value());
  CHECK(std::any_cast<std::string>(out) ==
        "6,5,-1,0,8,-1,-1,2,-1,3,0,true,true,false,true,true,true,false,true,true,false,false,2,-c-czz");
  backend.shutdown(h);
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
  const auto budget = x3d::test::kPatientCallBudget;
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
  backend.setMemoryLimit(ScriptEngine::kDefaultMemoryLimit);
}

// per-script memory cap. One script that has filled its heap to the
//       cap (and keeps it full) does not stop another script from
//       allocating: each script has its own runtime and its own cap.
TEST_CASE("quickjs backend: one script at its memory cap leaves others their budget") {
  QuickJsBackend backend;
  backend.setCallBudget(x3d::test::kPatientCallBudget);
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

// The compiler can run out of memory at any of its allocations. It must then
// throw and leave no damage behind: fail each allocation in turn, alone and
// with all that follow it.
namespace {
struct FailingAllocator {
  long count = 0;
  long failAt = 0; // 0: never
  bool onlyOnce = false;
  bool fails() {
    ++count;
    return failAt != 0 && (onlyOnce ? count == failAt : count >= failAt);
  }
  static void *allocate(void *self, std::size_t size) {
    return static_cast<FailingAllocator *>(self)->fails() ? nullptr : std::malloc(size);
  }
  static void *allocateZeroed(void *self, std::size_t count, std::size_t size) {
    return static_cast<FailingAllocator *>(self)->fails() ? nullptr : std::calloc(count, size);
  }
  static void release(void *, void *ptr) { std::free(ptr); }
  static void *resize(void *self, void *ptr, std::size_t size) {
    return static_cast<FailingAllocator *>(self)->fails() ? nullptr : std::realloc(ptr, size);
  }
  static std::size_t usableSize(const void *) { return 0; }
};
} // namespace

TEST_CASE("quickjs backend: a compile that runs out of memory stops cleanly") {
  std::string source = "function many() {";
  for (int i = 0; i < 60; ++i) source += "let v" + std::to_string(i) + " = " + std::to_string(i) + ";";
  source += R"JS( return () => v0 + v30 + v59; }
    function loops(o) {
      for (const k in o) { if (k == 'z') continue; else break; }
      for (var [c, d = 2] of [[1, 2], [3]]) c += d;
      outer: for (let i = 0, j = 1; i < 3; i++, j += 2) {
        do { if (j > 9) break outer; j++; } while (j < 5);
        while (j-- > 3) { continue outer; }
      }
      switch (o.length) { case 0: let q = 1; return q; default: o.p = 1; case 2: break; }
      try { throw 1; } catch ({x = 1, y: [z = 2, ...w] = [1, 2]}) { return w; } finally { o.p = 2; }
      ({p: o.p, t: o.t = 5} = o);
      return `${o.p}-${o.t}` + o?.a?.b ?? 7;
    }
    class Base { #v = 1; #m() { return 1; } static s = 2; static { this.z = 3; }
      get v() { return this.#v + this.#m(); } *g() { yield* [1, 2]; } async h() { for await (const x of [1]) await x; } }
    class Derived extends Base { constructor(...a) { super(...a); } ['c' + 1]() { return super.v; } }
    function sloppy(a, b = a, {c = 1, ...r} = {}) { eval('var e = a'); with ({h: 1}) { h = 2; } return arguments; }
  )JS";
  const JSMallocFunctions functions{&FailingAllocator::allocateZeroed, &FailingAllocator::allocate,
                                    &FailingAllocator::release, &FailingAllocator::resize,
                                    &FailingAllocator::usableSize};
  for (const bool onlyOnce : {true, false}) {
    bool compiled = false;
    long failAt = 0;
    while (!compiled) {
      ++failAt;
      FailingAllocator allocator;
      JSRuntime *rt = JS_NewRuntime2(&functions, &allocator);
      REQUIRE(rt != nullptr);
      JSContext *ctx = JS_NewContext(rt);
      REQUIRE(ctx != nullptr);
      allocator = {0, failAt, onlyOnce};
      const JSValue result = JS_Eval(ctx, source.c_str(), source.size(), "<script>",
                                     JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
      compiled = allocator.count < failAt; // no allocation failed
      allocator.failAt = 0;
      const JSValue thrown = JS_GetException(ctx);
      if (const char *text = JS_ToCString(ctx, thrown)) {
        const std::string message = text;
        // A look-ahead ignores its own errors, so after a single failure the
        // compiler can take another path and report what it finds there.
        if (!onlyOnce) CHECK_MESSAGE(message.find("SyntaxError") == std::string::npos, "allocation ", failAt, ": ", message);
        JS_FreeCString(ctx, text);
      }
      if (compiled) CHECK(!JS_IsException(result));
      JS_FreeValue(ctx, thrown);
      JS_FreeValue(ctx, result);
      JS_FreeContext(ctx);
      JS_FreeRuntime(rt);
    }
    CHECK(failAt > 100);
  }
}

// QuickJS supports ES2015 Date subclassing; Duktape supports ES5.
TEST_CASE("quickjs backend: ES2015 Date subclassing") {
  QuickJsBackend backend;
  backend.setCallBudget(x3d::test::kPatientCallBudget);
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
  backend.setCallBudget(x3d::test::kPatientCallBudget);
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
