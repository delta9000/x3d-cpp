// Script lifecycle and event ordering under ISO/IEC 19775-1 §29.2.
#include <algorithm>
#include "doctest/doctest.h"
#include "ScriptSystem.hpp"

#include "AssetResolver.hpp"
#include "DynamicField.hpp"
#include "SaiContext.hpp"
#include "ScriptEngine.hpp"
#include "tests/MockScriptEngine.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/Transform.hpp"

#include <any>
#include <chrono>
#include <functional>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::runtime::test::MockScriptEngine;

namespace {
bool veq(const SFVec3f &a, float x, float y, float z) {
  return a.x == x && a.y == y && a.z == z;
}

// Index of the first call of `kind` in the mock's log (-1 if absent).
int indexOf(const MockScriptEngine &e, const std::string &kind) {
  for (std::size_t i = 0; i < e.calls.size(); ++i)
    if (e.calls[i].kind == kind) return static_cast<int>(i);
  return -1;
}

// A Script with an inline ecmascript: url so the system has something to load.
Script makeScript(bool directOutput = false, bool mustEvaluate = true) {
  Script s;
  s.setUrl(MFString{"ecmascript:/* body */"});
  s.setLoad(true);
  if (directOutput) s.setDirectOutputUnchecked(true);
  s.setMustEvaluateUnchecked(mustEvaluate);
  return s;
}

// load -> initialize happens once, before any event
TEST_CASE("initialize before first event") {
  X3DExecutionContext ctx;
  Script script = makeScript();

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "x3d-cpp-gen", "4.0");
  sys->attach(&script, ctx);

  CHECK_MESSAGE((engine->count("load") == 1), "attach with load=TRUE loads the script");
  CHECK_MESSAGE((engine->count("initialize") == 1), "attach initializes the script");
  CHECK_MESSAGE((indexOf(*engine, "load") < indexOf(*engine, "initialize")),
                "load precedes initialize");
  // No event yet -> no invoke before initialize.
  CHECK_MESSAGE((engine->count("invoke") == 0), "no invoke before the first event");

  // Deliver an inputOnly event; initialize must already have happened.
  sys->deliverInputEvent(&script, "set_x", std::any(SFFloat(1.0f)),
                         X3DFieldType::SFFloat, 1.0);
  CHECK_MESSAGE((indexOf(*engine, "initialize") < indexOf(*engine, "invoke")),
                "initialize precedes the first invoke");
}

// load=FALSE must not load/initialize at attach time
TEST_CASE("load false defers load") {
  X3DExecutionContext ctx;
  Script script = makeScript();
  script.setLoad(false);

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  sys->attach(&script, ctx);

  CHECK_MESSAGE((engine->count("load") == 0), "load=FALSE: not loaded at attach");
  CHECK_MESSAGE((engine->count("initialize") == 0), "load=FALSE: not initialized");
}

// prepareEvents once per timestamp, before routes
TEST_CASE("prepare events phasing") {
  X3DExecutionContext ctx;
  Script script = makeScript();
  Transform source;

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  ctx.addScriptSystem(sys);   // makes tick() drive prepare/eventsProcessed
  ctx.authorFields().addAuthorField(script,
      AuthorFieldDecl{"changed", X3DFieldType::SFVec3f, AccessType::InputOnly, {}});
  sys->attach(&script, ctx);
  ctx.addRoute({&source, "translation"}, {&script, "changed"});

  ctx.tick(1.0, std::vector<X3DExecutionContext::RetainedInput>{
      {{&source, "translation"}, SFVec3f{1, 2, 3}}});
  ctx.tick(2.0);
  CHECK_MESSAGE((engine->count("prepareEvents") == 2), "prepareEvents called once per tick");
  // prepareEvents carries the tick timestamp.
  int pi = indexOf(*engine, "prepareEvents");
  CHECK_MESSAGE((pi >= 0 && engine->calls[pi].timestamp == 1.0),
                "prepareEvents carries the timestamp");
  const int input = indexOf(*engine, "invoke");
  REQUIRE(pi >= 0);
  REQUIRE(input > pi);
  CHECK(engine->calls[input].eventName == "changed");
  CHECK(engine->calls[input].timestamp == 1.0);
}

// inputOnly -> invoke; outputOnly write -> cascade at trigger timestamp
TEST_CASE("input invoke and output timestamp") {
  X3DExecutionContext ctx;
  Script script = makeScript(/*directOutput=*/true);
  Transform target;
  target.setTranslation(SFVec3f{0, 0, 0});

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);

  // On set_target, the "script" writes the value out to the Transform via SAI.
  engine->on("set_target", [&target](SaiContext &s, const std::any &v, double) {
    s.setField(&target, "translation", v);
  });

  // Advance the clock to 5.0, but deliver the event with timestamp 1.0; the
  // outputOnly write must carry 1.0, the triggering timestamp.
  ctx.tick(5.0);
  sys->deliverInputEvent(&script, "set_target", std::any(SFVec3f{3, 3, 3}),
                         X3DFieldType::SFVec3f, 1.0);

  CHECK_MESSAGE((engine->count("invoke") == 1), "inputOnly delivered to engine.invoke");
  int ii = indexOf(*engine, "invoke");
  CHECK_MESSAGE((ii >= 0 && engine->calls[ii].eventName == "set_target" &&
            engine->calls[ii].timestamp == 1.0), ("invoke recorded the event name + triggering timestamp"));

  // The SAI write posted into the cascade; drain it.
  ctx.process();
  CHECK_MESSAGE((veq(target.getTranslation(), 3, 3, 3)),
                "outputOnly write reached the target via the cascade");
}

// eventsProcessed runs once after a batch, only for receivers
TEST_CASE("events processed after batch") {
  X3DExecutionContext ctx;
  Script script = makeScript();

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);

  // Tick with no events: eventsProcessed must not fire.
  ctx.tick(1.0);
  CHECK_MESSAGE((engine->count("eventsProcessed") == 0),
                "eventsProcessed skipped on a tick with no received events");

  // A tick during which two events are delivered -> exactly one eventsProcessed,
  // after both invokes.
  // Wire delivery to happen during the cascade: deliver inside tick by using a
  // pre-armed System is overkill; deliver directly then run eventsProcessed.
  sys->deliverInputEvent(&script, "set_a", std::any(SFFloat(1.0f)),
                         X3DFieldType::SFFloat, 2.0);
  sys->deliverInputEvent(&script, "set_b", std::any(SFFloat(2.0f)),
                         X3DFieldType::SFFloat, 2.0);
  sys->runEventsProcessed(ctx);
  CHECK_MESSAGE((engine->count("eventsProcessed") == 1),
                "eventsProcessed fires once after a batch of events");
  // Both invokes precede the eventsProcessed.
  int ep = indexOf(*engine, "eventsProcessed");
  int lastInvoke = -1;
  for (std::size_t i = 0; i < engine->calls.size(); ++i)
    if (engine->calls[i].kind == "invoke") lastInvoke = static_cast<int>(i);
  CHECK_MESSAGE((lastInvoke >= 0 && lastInvoke < ep), "all invokes precede eventsProcessed");

  // A second runEventsProcessed without new events must not re-fire.
  sys->runEventsProcessed(ctx);
  CHECK_MESSAGE((engine->count("eventsProcessed") == 1),
                "eventsProcessed not re-fired without new events");
}

// set_url: shutdown old, then load + initialize new
TEST_CASE("set url reload") {
  X3DExecutionContext ctx;
  Script script = makeScript();

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  sys->attach(&script, ctx);
  CHECK_MESSAGE((engine->count("load") == 1 && engine->count("initialize") == 1),
                ("initial load + initialize"));

  sys->setUrl(&script, MFString{"ecmascript:/* new body */"}, ctx);

  CHECK_MESSAGE((engine->count("shutdown") == 1), "set_url shuts the old script down");
  CHECK_MESSAGE((engine->count("load") == 2), "set_url loads the new script");
  CHECK_MESSAGE((engine->count("initialize") == 2), "set_url initializes the new script");
  // Ordering: the shutdown precedes the second load and second initialize.
  int sd = indexOf(*engine, "shutdown");
  // Find the 2nd load / 2nd initialize.
  int load2 = -1, init2 = -1, lc = 0, ic = 0;
  for (std::size_t i = 0; i < engine->calls.size(); ++i) {
    if (engine->calls[i].kind == "load" && ++lc == 2) load2 = static_cast<int>(i);
    if (engine->calls[i].kind == "initialize" && ++ic == 2)
      init2 = static_cast<int>(i);
  }
  CHECK_MESSAGE((sd >= 0 && sd < load2 && load2 < init2),
                "set_url order: shutdown < new load < new initialize");
}

// directOutput gate honored end-to-end through the system
TEST_CASE("direct output gate") {
  X3DExecutionContext ctx;
  Script script = makeScript(/*directOutput=*/false);  // FALSE
  Transform other;
  other.setTranslation(SFVec3f{0, 0, 0});

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  sys->attach(&script, ctx);

  bool threw = false;
  engine->on("set_x", [&other, &threw](SaiContext &s, const std::any &v, double) {
    try {
      s.setField(&other, "translation", v);
    } catch (const std::logic_error &) {
      threw = true;
    }
  });
  sys->deliverInputEvent(&script, "set_x", std::any(SFVec3f{9, 9, 9}),
                         X3DFieldType::SFVec3f, 1.0);
  ctx.process();
  CHECK_MESSAGE((threw), "directOutput=FALSE: cross-node write rejected (gate honored)");
  CHECK_MESSAGE((veq(other.getTranslation(), 0, 0, 0)),
                "directOutput=FALSE: the other node is unchanged");
}

// mustEvaluate: TRUE eager, FALSE deferred to the batch flush
TEST_CASE("must evaluate eager vs lazy") {
  // mustEvaluate = TRUE: invoke happens immediately on delivery.
  {
    X3DExecutionContext ctx;
    Script script = makeScript(/*directOutput=*/false, /*mustEvaluate=*/true);
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    sys->attach(&script, ctx);

    sys->deliverInputEvent(&script, "set_x", std::any(SFFloat(1.0f)),
                           X3DFieldType::SFFloat, 1.0);
    CHECK_MESSAGE((engine->count("invoke") == 1),
                  "mustEvaluate=TRUE: input delivered eagerly (invoke immediate)");
  }

  // mustEvaluate = FALSE: delivery may be deferred; the invoke shows up only
  // after the batch flush (runEventsProcessed), still before eventsProcessed.
  {
    X3DExecutionContext ctx;
    Script script = makeScript(/*directOutput=*/false, /*mustEvaluate=*/false);
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    sys->attach(&script, ctx);

    sys->deliverInputEvent(&script, "set_x", std::any(SFFloat(1.0f)),
                           X3DFieldType::SFFloat, 1.0);
    CHECK_MESSAGE((engine->count("invoke") == 0),
                  "mustEvaluate=FALSE: input deferred (no immediate invoke)");

    sys->runEventsProcessed(ctx);
    CHECK_MESSAGE((engine->count("invoke") == 1),
                  "mustEvaluate=FALSE: deferred input invoked at batch flush");
    int ii = indexOf(*engine, "invoke");
    int ep = indexOf(*engine, "eventsProcessed");
    CHECK_MESSAGE((ii >= 0 && ep >= 0 && ii < ep),
                  "deferred invoke still precedes eventsProcessed");
  }
}

// §29.2.3 shutdown() runs when the world is unloaded. Destroying the
// ScriptSystem (its execution context going away) is that teardown, so every
// still-loaded script must be shut down.
TEST_CASE("shutdown on teardown") {
  X3DExecutionContext ctx;
  Script script;
  script.setSourceCode("function shutdown() {}"); // non-empty -> the mock loads it
  script.setLoad(true);
  auto engine = std::make_shared<MockScriptEngine>();
  {
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    sys->attach(&script, ctx);
    CHECK_MESSAGE((engine->count("load") == 1), "scr002: loaded at attach");
    CHECK_MESSAGE((engine->count("shutdown") == 0), "scr002: not shut down while alive");
  } // ScriptSystem destroyed here -> teardown shutdown
  CHECK_MESSAGE((engine->count("shutdown") == 1),
                "scr002: ScriptSystem teardown shuts down the loaded script");
}

// external url fetched through the AssetResolver seam
// A map-backed resolver: url -> status + bytes. Tracks call order.
struct MappingResolver {
  std::function<extract::AssetResult(const std::string &)> fn;
  std::vector<std::string> calls;
  extract::AssetResolver seam() {
    return [this](const std::string &url, extract::AssetKind) {
      calls.push_back(url);
      return fn(url);
    };
  }
};

static extract::AssetResult readyWith(const std::string &s) {
  return extract::AssetResult::makeReady(
      std::vector<std::uint8_t>(s.begin(), s.end()));
}

TEST_CASE("external url fetch") {
  // 1. A Ready external url is fetched and loaded.
  {
    X3DExecutionContext ctx;
    Script script;
    script.setUrl(MFString{"file:///scripts/body.js"});
    script.setLoad(true);
    MappingResolver r;
    r.fn = [](const std::string &) { return readyWith("/*fetched*/"); };
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v", r.seam());
    sys->attach(&script, ctx);
    CHECK_MESSAGE((engine->count("load") == 1),
                  "CONF-CRITIC-2: a Ready external url is fetched and loaded");
    int li = indexOf(*engine, "load");
    CHECK_MESSAGE((li >= 0 && engine->calls[li].source == "/*fetched*/"),
                  "CONF-CRITIC-2: the fetched bytes are the loaded source");
    CHECK_MESSAGE((!r.calls.empty() && r.calls[0] == "file:///scripts/body.js"),
                  "CONF-CRITIC-2: the resolver was called with the url");
  }

  // 2. Pending defers the load; a later tick retries the same url.
  {
    X3DExecutionContext ctx;
    Script script;
    script.setUrl(MFString{"http://x/body.js"});
    script.setLoad(true);
    int n = 0;
    MappingResolver r;
    r.fn = [&n](const std::string &) {
      return (++n == 1) ? extract::AssetResult::makePending()
                        : readyWith("ok");
    };
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v", r.seam());
    ctx.addScriptSystem(sys);
    sys->attach(&script, ctx);
    CHECK_MESSAGE((engine->count("load") == 0), "CONF-CRITIC-2: a Pending fetch does not load yet");
    ctx.tick(1.0); // retryPendingLoads
    CHECK_MESSAGE((engine->count("load") == 1),
                  "CONF-CRITIC-2: a Pending fetch is retried on a later tick");
  }

  // While a program is fetched, the last event of each field waits for it. They
  // run in arrival order after initialize() and before a later event.
  for (const bool arrives : {true, false}) {
    X3DExecutionContext ctx;
    Script script;
    script.setUrl(MFString{"http://x/body.js"});
    bool answered = false;
    MappingResolver r;
    r.fn = [&](const std::string &) {
      if (!answered) return extract::AssetResult::makePending();
      return arrives ? readyWith("ok") : extract::AssetResult::makeFailed();
    };
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v", r.seam());
    ctx.addScriptSystem(sys);
    sys->attach(&script, ctx);
    const auto send = [&](const char *name, double now) {
      sys->deliverInputEvent(&script, name, std::any(SFTime(now)), X3DFieldType::SFTime, now);
    };
    ctx.tick(1.0);
    send("moved", 1.0);
    send("turned", 1.0);
    ctx.tick(2.0);
    send("moved", 2.0);
    ctx.tick(3.0);
    CHECK(engine->calls.empty());
    answered = true;
    ctx.tick(4.0);
    std::vector<std::pair<std::string, double>> ran;
    for (const auto &call : engine->calls)
      if (call.kind == "invoke") ran.emplace_back(call.eventName, call.timestamp);
    if (arrives) {
      CHECK(ran == std::vector<std::pair<std::string, double>>{{"turned", 1.0}, {"moved", 2.0}});
      CHECK(indexOf(*engine, "initialize") < indexOf(*engine, "invoke"));
      CHECK(engine->count("eventsProcessed") == 1);
      send("moved", 4.0);
    } else {
      CHECK(ran.empty());
    }
    ctx.tick(5.0);
    CHECK(engine->count("invoke") == (arrives ? 3 : 0)); // it now gets every event
  }

  // Failed and throwing fetches advance to the next authored candidate.
  {
    X3DExecutionContext ctx;
    Script script;
    MFString urls;
    for (int i = 0; i < 10; ++i) urls.push_back("http://fixture/body-" + std::to_string(i) + ".js");
    script.setUrl(urls);
    script.setLoad(true);
    MappingResolver r;
    r.fn = [&](const std::string &url) {
      if (url == urls[1]) throw std::runtime_error("fixture fetch failed");
      if (url == urls.back()) return readyWith("B");
      return extract::AssetResult::makeFailed();
    };
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v", r.seam());
    sys->attach(&script, ctx);
    REQUIRE(engine->count("load") == 1);
    const auto index = indexOf(*engine, "load");
    REQUIRE(index >= 0);
    CHECK(engine->calls[index].source == "B");
    CHECK(r.calls == urls);
  }

  // 4. The default (no resolver) stays IO-free: an external url is inert.
  {
    X3DExecutionContext ctx;
    Script script;
    script.setUrl(MFString{"http://x/body.js"});
    script.setLoad(true);
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v"); // null stub
    sys->attach(&script, ctx);
    CHECK_MESSAGE((engine->count("load") == 0),
                  "CONF-CRITIC-2: the null default resolver leaves an external url inert");
  }
}

// A mock engine for one "language": it takes url entries with `prefix` (as
// written) and files ending in `ext` (fetched), and fails every load when
// `broken`.
struct LanguageEngine : MockScriptEngine {
  std::string prefix, ext;
  bool broken = false;
  std::vector<std::string> entries; // urlEntry of each load attempt
  LanguageEngine(std::string p, std::string e) : prefix(std::move(p)), ext(std::move(e)) {}
  UrlUse urlUse(std::string_view entry) const override {
    if (entry.substr(0, prefix.size()) == prefix) return UrlUse::Direct;
    if (entry.size() >= ext.size() && entry.substr(entry.size() - ext.size()) == ext) return UrlUse::Fetch;
    return UrlUse::Skip;
  }
  bool acceptsSource(std::string_view source) const override {
    return source.substr(0, prefix.size()) == prefix || source.substr(0, ext.size()) == ext;
  }
  ScriptHandle loadFromUrl(X3DNode &node, const std::string &source, SaiContext &sai,
                           const std::string &urlEntry) override {
    entries.push_back(urlEntry);
    return broken ? kInvalidScriptHandle : load(node, source, sai);
  }
};

TEST_CASE("each url entry goes to the engine that takes it") {
  // Two engines: "a:" entries and *.a files (whose bytes start ".a"), and the
  // same for b.
  auto setup = [](const MFString &url, bool aBroken, auto &&check) {
    X3DExecutionContext ctx;
    Script script;
    script.setUrl(url);
    script.setLoad(true);
    MappingResolver r;
    r.fn = [](const std::string &u) {
      if (u == "missing.a") return extract::AssetResult::makeFailed();
      return readyWith(u.substr(u.rfind('.')) + " bytes");
    };
    auto a = std::make_shared<LanguageEngine>("a:", ".a");
    auto b = std::make_shared<LanguageEngine>("b:", ".b");
    a->broken = aBroken;
    auto sys = std::make_shared<ScriptSystem>(a, "b", "v", r.seam());
    sys->addEngine(b);
    sys->attach(&script, ctx);
    check(*sys, script, *a, *b, r);
  };
  setup(MFString{"a:one", "b:two"}, false, [](ScriptSystem &sys, Script &s, LanguageEngine &a, LanguageEngine &, auto &) {
    CHECK(sys.engineFor(&s) == &a);
    CHECK(a.calls[0].source == "a:one");
    CHECK(a.count("initialize") == 1);
  });
  setup(MFString{"b:two", "a:one"}, false, [](ScriptSystem &sys, Script &s, LanguageEngine &, LanguageEngine &b, auto &) {
    CHECK(sys.engineFor(&s) == &b);
  });
  // A program that fails to load gives way to the next entry, on another engine.
  setup(MFString{"a:one", "b:two"}, true, [](ScriptSystem &sys, Script &s, LanguageEngine &a, LanguageEngine &b, auto &) {
    CHECK(sys.engineFor(&s) == &b);
    CHECK(a.entries == std::vector<std::string>{"a:one"});
    CHECK(b.entries == std::vector<std::string>{"b:two"});
  });
  // A failed fetch, then an entry neither engine takes, then a fetched file.
  setup(MFString{"missing.a", "x:three", "lib/four.b"}, false,
        [](ScriptSystem &sys, Script &s, LanguageEngine &a, LanguageEngine &b, auto &r) {
          CHECK(sys.engineFor(&s) == &b);
          CHECK(a.entries.empty());
          CHECK(b.entries == std::vector<std::string>{"lib/four.b"});
          CHECK(b.calls[0].source == ".b bytes");
          CHECK(r.calls == std::vector<std::string>{"missing.a", "lib/four.b"});
        });
  // Nothing loads: the Script stays inert.
  setup(MFString{"a:one", "x:three"}, true, [](ScriptSystem &sys, Script &s, LanguageEngine &, LanguageEngine &, auto &) {
    CHECK(sys.engineFor(&s) == nullptr);
    CHECK(sys.handleFor(&s) == kInvalidScriptHandle);
  });
}

TEST_CASE("the built-in classifiers tell Java entries from ECMAScript") {
  CHECK(isInlineScriptUrl("ecmascript:x"));
  CHECK(isInlineScriptUrl("vrmlscript:x"));
  CHECK_FALSE(isInlineScriptUrl("java:Foo"));
  CHECK(isJavaScriptUrl("java:pkg.Foo"));
  CHECK(isJavaScriptUrl("dir/Foo.class"));
  CHECK(isJavaScriptUrl("http://h/Foo.class?v=2#x"));
  CHECK(isJavaScriptUrl("lib.jar"));
  CHECK_FALSE(isJavaScriptUrl("Foo.js"));
  CHECK_FALSE(isJavaScriptUrl("ecmascript:var a = 'x.class';"));
  CHECK_FALSE(isJavaScriptUrl("ecmascript:// x.class"));
  CHECK(isJavaClassFile(std::string("\xCA\xFE\xBA\xBE\0\0", 6)));
  CHECK_FALSE(isJavaClassFile("function f() {}"));
}

// autoRefresh / autoRefreshTimeLimit
TEST_CASE("auto refresh") {
  // 1. autoRefresh=0 (default) never reloads.
  {
    X3DExecutionContext ctx;
    Script script = makeScript(); // inline url, autoRefresh default 0
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    ctx.addScriptSystem(sys);
    sys->attach(&script, ctx);
    ctx.tick(5.0);
    CHECK_MESSAGE((engine->count("load") == 1 && engine->count("shutdown") == 0),
                  "SCR-005: autoRefresh=0 leaves the script loaded once (no refresh)");
  }

  // 2. autoRefresh=1.0 reloads + re-initializes every second (no limit).
  {
    X3DExecutionContext ctx;
    Script script = makeScript();
    script.setAutoRefresh(1.0);
    script.setAutoRefreshTimeLimitUnchecked(0.0); // 0 = no limit
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    ctx.addScriptSystem(sys);
    sys->attach(&script, ctx);
    CHECK_MESSAGE((engine->count("load") == 1), "SCR-005: loaded at attach");

    ctx.tick(0.0);
    ctx.tick(0.5);
    CHECK_MESSAGE((engine->count("load") == 1), "SCR-005: no refresh before the interval");
    ctx.tick(1.0);
    CHECK_MESSAGE((engine->count("shutdown") == 1 && engine->count("load") == 2 &&
              engine->count("initialize") == 2), ("SCR-005: at the interval the script reloads + re-initializes"));
    ctx.tick(2.0);
    CHECK_MESSAGE((engine->count("load") == 3), "SCR-005: subsequent intervals keep refreshing");
  }

  // 3. autoRefreshTimeLimit stops refreshing once the window elapses.
  {
    X3DExecutionContext ctx;
    Script script = makeScript();
    script.setAutoRefresh(1.0);
    script.setAutoRefreshTimeLimitUnchecked(1.5);
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    ctx.addScriptSystem(sys);
    sys->attach(&script, ctx);
    ctx.tick(0.0);
    ctx.tick(1.0); // within the window: refresh (load #2)
    CHECK_MESSAGE((engine->count("load") == 2), "SCR-005: refresh within the time limit");
    ctx.tick(2.0); // window (1.5s from t=0) elapsed: stop
    ctx.tick(3.0);
    CHECK_MESSAGE((engine->count("load") == 2),
                  "SCR-005: refreshing stops after autoRefreshTimeLimit elapses");
  }

  // 4. The host's clock may start anywhere: the window opens at the first tick.
  {
    X3DExecutionContext ctx;
    Script script = makeScript();
    script.setAutoRefresh(1.0);
    script.setAutoRefreshTimeLimitUnchecked(1.5);
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    ctx.addScriptSystem(sys);
    sys->attach(&script, ctx);
    ctx.tick(4096.0);
    CHECK(engine->count("load") == 1);
    ctx.tick(4097.0);
    CHECK(engine->count("load") == 2);
    ctx.tick(4098.0);
    CHECK(engine->count("load") == 2);
  }
}

TEST_CASE("load TRUE reads a deferred Script and load FALSE stops its refreshes") {
  X3DExecutionContext ctx;
  Script script = makeScript();
  script.setLoad(false);
  script.setAutoRefresh(1.0);
  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);
  ctx.tick(1.0);
  CHECK(engine->count("load") == 0);
  ctx.postEvent(&script, "load", std::any(SFBool{true}));
  ctx.tick(2.0);
  CHECK(engine->count("load") == 1);
  CHECK(engine->count("initialize") == 1);
  ctx.tick(3.0);
  CHECK(engine->count("load") == 2);
  ctx.postEvent(&script, "load", std::any(SFBool{false}));
  for (double now : {3.5, 5.0, 6.0}) ctx.tick(now);
  CHECK(engine->count("load") == 2);
  CHECK(engine->count("shutdown") == 1); // the program keeps running
  ctx.postEvent(&script, "load", std::any(SFBool{true}));
  ctx.tick(7.0);
  CHECK(engine->count("load") == 2);
  ctx.tick(8.0);
  CHECK(engine->count("load") == 3);
}

TEST_CASE("load TRUE restarts a failed or cancelled Script url list at its first entry") {
  for (bool pending : {false, true}) {
    CAPTURE(pending);
    X3DExecutionContext ctx;
    Script script;
    script.setLoad(false);
    script.setUrl(MFString{"a.js", "b.js"});
    bool ready = false;
    MappingResolver r;
    r.fn = [&](const std::string &url) {
      if (ready) return readyWith(url);
      return pending && url == "b.js" ? extract::AssetResult::makePending() : extract::AssetResult::makeFailed();
    };
    auto engine = std::make_shared<MockScriptEngine>();
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v", r.seam());
    ctx.addScriptSystem(sys);
    sys->attach(&script, ctx);
    ctx.tick(0);
    ctx.postEvent(&script, "load", std::any(SFBool{true}));
    ctx.tick(1);
    REQUIRE(r.calls == MFString{"a.js", "b.js"});
    r.calls.clear();
    ctx.tick(2); // An ordinary tick retries only the pending candidate.
    CHECK(r.calls == (pending ? MFString{"b.js"} : MFString{}));
    ctx.postEvent(&script, "load", std::any(SFBool{false}));
    ctx.tick(3);
    r.calls.clear();
    ready = true;
    ctx.tick(4);
    CHECK(r.calls.empty());
    ctx.postEvent(&script, "load", std::any(SFBool{true}));
    ctx.tick(5);
    ctx.tick(6);
    CHECK(r.calls == MFString{"a.js"});
    CHECK(engine->count("initialize") == 1);
  }
}

TEST_CASE("load TRUE starts a new Script fetch after a pending auto refresh") {
  X3DExecutionContext ctx;
  Script script;
  script.setUrl(MFString{"a.js"});
  script.setAutoRefresh(1.0);
  std::vector<std::uint64_t> refreshes;
  MappingResolver r;
  r.fn = [&](const std::string &) {
    refreshes.push_back(extract::RefreshScope::current());
    return refreshes.back() ? extract::AssetResult::makePending() : readyWith("ok");
  };
  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v", r.seam());
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);
  ctx.tick(0);
  ctx.tick(1);
  REQUIRE(refreshes.size() == 2);
  REQUIRE(refreshes.back() != 0);
  ctx.postEvent(&script, "load", std::any(SFBool{false}));
  ctx.tick(2);
  ctx.postEvent(&script, "load", std::any(SFBool{true}));
  ctx.tick(3);
  CHECK(refreshes.back() == 0);
  CHECK(engine->count("initialize") == 2);
}

TEST_CASE("auto refresh restores Script author fields before initialize") {
  X3DExecutionContext ctx;
  Script script = makeScript();
  script.setAutoRefresh(1.0);
  auto &fields = ctx.authorFields();
  fields.addAuthorFields(script, {
      {"level", X3DFieldType::SFInt32, AccessType::InputOutput, SFInt32{4}},
      {"result", X3DFieldType::SFInt32, AccessType::OutputOnly, {}},
  });
  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);
  fields.setValue(script, "level", SFInt32{9});
  fields.setValue(script, "result", SFInt32{12});

  ctx.tick(0.0);
  ctx.tick(1.0);
  CHECK(engine->count("initialize") == 2);
  CHECK(std::any_cast<SFInt32>(fields.getValue(script, "level")) == 4);
  CHECK_FALSE(fields.getValue(script, "result").has_value());
}

} // namespace

// a ROUTE into a Script eventIn runs its handler
// ISO/IEC 19775-1 §29.2: an event arriving at a Script's inputOnly field invokes
// the function of that name, within the same cascade, at the current timestamp;
// eventsProcessed() follows once the batch drains. No embedder bridging.
TEST_CASE("routed event invokes handler") {
  X3DExecutionContext ctx;
  Script script = makeScript();
  Transform source;
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"set_pos", X3DFieldType::SFVec3f,
                              AccessType::InputOnly, {}});
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"level", X3DFieldType::SFFloat,
                              AccessType::InputOutput, std::any(SFFloat(0))});

  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "x3d-cpp-gen", "4.0");
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);
  ctx.addRoute(FieldAddress{&source, "translation"},
               FieldAddress{&script, "set_pos"});

  ctx.postEvent(&source, "translation", std::any(SFVec3f{1, 2, 3}));
  ctx.tick(5.0);
  CHECK_MESSAGE((engine->count("invoke") == 1),
                "SCRIPT-EVENTIN: a ROUTEd event into an inputOnly field invokes once");
  const int inv = indexOf(*engine, "invoke");
  CHECK_MESSAGE((inv >= 0 && engine->calls[inv].eventName == "set_pos" &&
            engine->calls[inv].timestamp == 5.0), "SCRIPT-EVENTIN: the handler of that name runs at the tick timestamp");
  CHECK_MESSAGE((indexOf(*engine, "eventsProcessed") > inv),
                "SCRIPT-EVENTIN: eventsProcessed follows the routed event");

  // A direct post to the eventIn is an event too.
  ctx.postEvent(&script, "set_pos", std::any(SFVec3f{4, 5, 6}));
  ctx.tick(6.0);
  CHECK_MESSAGE((engine->count("invoke") == 2),
                "SCRIPT-EVENTIN: a direct post to an inputOnly field invokes too");

  // An event to an inputOutput author field runs set_<field>
  // (ISO/IEC 19777-1 4.3.5.2.1).
  ctx.postEvent(&script, "level", std::any(SFFloat(0.5f)));
  ctx.tick(7.0);
  CHECK_MESSAGE((engine->count("invoke") == 3),
                "SCRIPT-INPUTOUTPUT-HANDLER: an event to an inputOutput field invokes once");
  CHECK_MESSAGE((std::any_of(engine->calls.begin(), engine->calls.end(),
                             [](const auto &c) { return c.eventName == "set_level"; })),
                "SCRIPT-INPUTOUTPUT-HANDLER: the function is set_<field>");
  ctx.authorFields().erase(script);
}

TEST_CASE("resource limits are applied before script enrollment") {
  X3DExecutionContext ctx;
  Script script = makeScript();
  auto engine = std::make_shared<MockScriptEngine>();
  ScriptSystem system(engine, "test", "1");
  system.setResourceLimits({8, 16, 2, 3});
  system.attach(&script, ctx);
  auto *sai = system.saiFor(&script);
  CHECK_MESSAGE((sai && sai->resourceLimits().logBytes == 8 &&
                 sai->resourceLimits().sceneCalls == 2),
                "native quotas propagated on enrollment");
  bool threw = false;
  try {
    system.setResourceLimits({});
  } catch (const std::logic_error &) {
    threw = true;
  }
  CHECK_MESSAGE((threw),
                "changing system quotas after enrollment rejected explicitly");
}

TEST_CASE("prepare events runs once for repeated ticks at the same timestamp") {
  X3DExecutionContext ctx;
  Script script = makeScript();
  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);
  ctx.tick(1.0);
  ctx.tick(1.0);
  CHECK(engine->count("prepareEvents") == 1);
  ctx.tick(2.0);
  CHECK(engine->count("prepareEvents") == 2);
}

// A handler may detach and enroll Scripts while the system walks its list.
TEST_CASE("handlers can detach and attach scripts during a flush") {
  X3DExecutionContext ctx;
  Script a = makeScript(false, /*mustEvaluate=*/false);
  Script b = makeScript(false, /*mustEvaluate=*/false);
  Script c = makeScript();
  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  sys->attach(&a, ctx);
  sys->attach(&b, ctx);
  engine->on("go", [&](SaiContext &, const std::any &, double) {
    sys->detach(&a, ctx);
    sys->attach(&c, ctx);
  });
  sys->deliverInputEvent(&a, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  sys->deliverInputEvent(&a, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  sys->deliverInputEvent(&b, "go", std::any(1.0), X3DFieldType::SFTime, 1.0);
  sys->runEventsProcessed(ctx);
  CHECK_MESSAGE(engine->count("invoke") == 2,
                "a's second deferred event is dropped once a is detached; b still runs");
  CHECK(sys->handleFor(&a) == kInvalidScriptHandle);
  CHECK(sys->handleFor(&c) != kInvalidScriptHandle);
  CHECK(sys->saiFor(&a) == nullptr);
}

TEST_CASE("a Script whose url entries all fail says so once") {
  X3DExecutionContext ctx;
  Script script;
  script.setUrl(MFString{"gone.js", "also-gone.js"});
  script.setLoad(true);
  MappingResolver r;
  r.fn = [](const std::string &) { return extract::AssetResult::makeFailed(); };
  auto engine = std::make_shared<MockScriptEngine>();
  auto sys = std::make_shared<ScriptSystem>(engine, "b", "v", r.seam());
  sys->attach(&script, ctx);
  for (int tick = 1; tick <= 3; ++tick) ctx.tick(tick);
  REQUIRE(sys->saiFor(&script));
  CHECK(sys->saiFor(&script)->log() ==
        "Script.url: no entry could be loaded: gone.js, also-gone.js\n");

  // A new url starts over. An entry every engine skips says so.
  struct NoJava : MockScriptEngine {
    UrlUse urlUse(std::string_view entry) const override {
      return isJavaScriptUrl(entry) ? UrlUse::Skip : ScriptEngine::urlUse(entry);
    }
  };
  auto strict = std::make_shared<ScriptSystem>(std::make_shared<NoJava>(), "b", "v", r.seam());
  Script java;
  java.setUrl(MFString{"Spin.class", "gone.js"});
  java.setLoad(true);
  strict->attach(&java, ctx);
  REQUIRE(strict->saiFor(&java));
  CHECK(strict->saiFor(&java)->log() ==
        "Script.url: no entry could be loaded: Spin.class (no engine in this host runs it), gone.js\n");
  sys->setUrl(&script, MFString{"third.js"}, ctx);
  CHECK(sys->saiFor(&script)->log().find("loaded: third.js\n") != std::string::npos);
}

// Scripts that take longer than the tick's budget
namespace {
struct Slow {
  X3DExecutionContext ctx;
  std::shared_ptr<MockScriptEngine> engine = std::make_shared<MockScriptEngine>();
  std::shared_ptr<ScriptSystem> sys = std::make_shared<ScriptSystem>(engine, "b", "v");
  std::vector<double> ran; // the values "work" was invoked with, in order
  Slow() {
    ctx.addScriptSystem(sys);
    sys->setTickBudget(std::chrono::milliseconds(20));
    engine->on("work", [this](SaiContext &, const std::any &value, double) {
      ran.push_back(std::any_cast<double>(value));
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    });
  }
  void send(Script &s, double value) { sys->deliverInputEvent(&s, "work", std::any(value), X3DFieldType::SFTime, 1.0); }
};
} // namespace

TEST_CASE("the tick budget moves the rest of the Scripts' work to later ticks, in order") {
  Slow s;
  Script a = makeScript(false, false), b = makeScript(false, false);
  s.sys->attach(&a, s.ctx);
  s.sys->attach(&b, s.ctx);
  s.ctx.tick(1);
  for (const double v : {1.0, 2.0}) s.send(a, v);
  for (const double v : {11.0, 12.0}) s.send(b, v);
  std::size_t before = 0;
  for (int tick = 2; tick < 8 && s.ran.size() < 4; ++tick) {
    s.ctx.tick(tick);
    CHECK(s.ran.size() == before + 1); // one handler uses the whole budget
    before = s.ran.size();
  }
  REQUIRE(s.ran.size() == 4);
  const auto order = [&](double v) { return std::find(s.ran.begin(), s.ran.end(), v) - s.ran.begin(); };
  CHECK(order(1) < order(2));
  CHECK(order(11) < order(12));

  // Each Script ends its batch, and a later event is a new one.
  s.ctx.tick(9);
  CHECK(s.engine->count("eventsProcessed") == 2);
  const std::string logs = s.sys->saiFor(&a)->log() + s.sys->saiFor(&b)->log();
  const std::string line = "Scripts used their 20 ms of this tick";
  CHECK(logs.find(line) != std::string::npos);
  CHECK(logs.find(line, logs.find(line) + 1) == std::string::npos); // said once
}

TEST_CASE("an unlimited tick runs every Script event at once") {
  Slow s;
  s.sys->setTickBudget(std::chrono::milliseconds(0));
  Script a = makeScript(false, false);
  s.sys->attach(&a, s.ctx);
  s.ctx.tick(1);
  for (const double v : {1.0, 2.0, 3.0}) s.send(a, v);
  s.ctx.tick(2);
  CHECK(s.ran == std::vector<double>{1, 2, 3});
}

TEST_CASE("a Script that never keeps up drops its oldest events and says so") {
  Slow s;
  Script a = makeScript(false, false);
  s.sys->attach(&a, s.ctx);
  s.ctx.tick(1);
  const int sent = static_cast<int>(ScriptSystem::kMaxCarried) + 10;
  for (int i = 0; i < sent; ++i) s.send(a, i);
  s.ctx.tick(2);
  s.ctx.tick(3);
  REQUIRE(s.ran.size() == 2);
  CHECK(s.ran[0] == 0);
  CHECK(s.ran[1] == 10); // 1 to 9 were dropped
  const std::string &log = s.sys->saiFor(&a)->log();
  CHECK(log.find("events dropped: more than 1024 wait for this Script\n") != std::string::npos);
}

TEST_CASE("events a Script keeps sending itself stop at one call budget per tick") {
  for (const bool mustEvaluate : {true, false}) {
    CAPTURE(mustEvaluate);
    X3DExecutionContext ctx;
    auto engine = std::make_shared<MockScriptEngine>();
    engine->setCallBudget(std::chrono::milliseconds(20));
    auto sys = std::make_shared<ScriptSystem>(engine, "b", "v");
    ctx.addScriptSystem(sys);
    Script a = makeScript(mustEvaluate, false);
    std::vector<double> ran;
    engine->on("work", [&](SaiContext &, const std::any &value, double) {
      const double n = std::any_cast<double>(value);
      ran.push_back(n);
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
      sys->deliverInputEvent(&a, "work", std::any(n + 1), X3DFieldType::SFTime, 1.0);
    });
    sys->attach(&a, ctx);
    ctx.tick(1);
    sys->deliverInputEvent(&a, "work", std::any(1.0), X3DFieldType::SFTime, 1.0);
    for (int tick = 2; tick < 6; ++tick) ctx.tick(tick);
    REQUIRE(ran.size() >= 4);
    CHECK(ran.size() <= 5); // one call uses up a tick
    for (std::size_t i = 0; i < ran.size(); ++i) CHECK(ran[i] == static_cast<double>(i + 1));
    const std::string &log = sys->saiFor(&a)->log();
    const std::string line = "event functions used 20 ms of one tick; the other events wait for the next\n";
    CHECK(log.find(line) != std::string::npos);
    CHECK(log.find(line) == log.rfind(line)); // said once
  }
}

TEST_CASE("detaching a Script discards what waited for it") {
  Slow s;
  Script a = makeScript(false, false);
  s.sys->attach(&a, s.ctx);
  s.ctx.tick(1);
  for (const double v : {1.0, 2.0}) s.send(a, v);
  s.ctx.tick(2);
  REQUIRE(s.ran.size() == 1);
  s.sys->detach(&a, s.ctx);
  s.ctx.tick(3);
  CHECK(s.ran.size() == 1);
}

TEST_CASE("a Script's refresh tells the resolver which tick it belongs to") {
  X3DExecutionContext ctx;
  Script script;
  script.setUrl(MFString{"code.js"});
  script.setLoad(true);
  script.setAutoRefresh(1.0);
  std::vector<std::uint64_t> refreshes;
  MappingResolver r;
  r.fn = [&](const std::string &) {
    refreshes.push_back(extract::RefreshScope::current());
    return extract::AssetResult::makeReady({'1', ';'});
  };
  auto sys = std::make_shared<ScriptSystem>(std::make_shared<MockScriptEngine>(), "b", "v", r.seam());
  ctx.addScriptSystem(sys);
  sys->attach(&script, ctx);
  for (const double t : {0.0, 1.0, 1.5, 2.0}) ctx.tick(t);
  REQUIRE(refreshes.size() == 3);
  CHECK(refreshes[0] == 0);
  CHECK(refreshes[1] > 0);
  CHECK(refreshes[2] > refreshes[1]);
  CHECK(extract::RefreshScope::current() == 0);
}
