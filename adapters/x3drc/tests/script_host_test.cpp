// Smoke tests for external Script hosts over the X3DRC wire (prototype):
// a real JVM runs each Script program; the runtime blocks in the cascade on it.
// Needs X3DRC_JAVA (the java launcher) and X3DRC_SCRIPT_CLASSPATH at build time.
#include "doctest/doctest.h"

#include "x3drc/script_host.hpp"

#include <x3d/sdk.hpp>

#include <FieldRead.hpp>
#include <ScriptSystem.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::core;
using x3d::x3drc::ProxyScriptEngine;
using x3d::x3drc::ScriptHostOptions;

namespace {

/// One scene, one ScriptSystem backed by one external JVM.
struct World {
  std::unique_ptr<sdk::RuntimeSession> rt;
  std::shared_ptr<ProxyScriptEngine> engine;
  std::shared_ptr<runtime::ScriptSystem> scripts;
  std::vector<std::string> log;

  explicit World(const std::string &body, std::chrono::milliseconds budget = std::chrono::milliseconds(2000)) {
    const std::string doc = "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
    rt = sdk::RuntimeSession::create(sdk::parseDocument(doc, sdk::Encoding::XML));
    ScriptHostOptions o;
    o.command = {X3DRC_JAVA, "-cp", X3DRC_SCRIPT_CLASSPATH,
                 "x3drc.script.ScriptHost"};
    o.scene = &rt->scene();
    o.log = [this](const std::string &line) { log.push_back(line); };
    engine = std::make_shared<ProxyScriptEngine>(o);
    engine->setCallBudget(budget);
    // The resolver hands a java: url over as the "source": the host loads the class.
    auto resolver = [](const std::string &url, runtime::extract::AssetKind kind) {
      (void)kind;
      if (url.rfind("java:", 0) != 0) return runtime::extract::AssetResult::makeFailed();
      return runtime::extract::AssetResult::makeReady(std::vector<std::uint8_t>(url.begin(), url.end()));
    };
    scripts = std::make_shared<runtime::ScriptSystem>(engine, "x3d-cpp", "4.0", resolver);
    sdk::forEachNode(rt->scene(), [&](nodes::X3DNode *n) {
      if (dynamic_cast<nodes::Script *>(n)) scripts->attach(n, rt->context());
    });
    rt->context().addScriptSystem(scripts);
  }

  nodes::X3DNode *node(const std::string &def) { return rt->scene().defs.at(def).get(); }

  SFVec3f translation(const std::string &def) {
    return std::any_cast<SFVec3f>(runtime::findField(*node(def), "translation")->get(*node(def)));
  }

  /// Script fields the tests read back are inputOutput: an outputOnly author
  /// field keeps no value to read.
  std::any scriptField(const std::string &def, const std::string &field) {
    auto *s = dynamic_cast<nodes::Script *>(node(def));
    return scripts->saiFor(s)->getField(s, field);
  }

  void set(const std::string &def, SFVec3f v) {
    rt->context().postEvent(node(def), "set_translation", std::any(v));
  }
};

bool near(const SFVec3f &v, float x, float y, float z) {
  return std::abs(v.x - x) < 1e-6f && std::abs(v.y - y) < 1e-6f && std::abs(v.z - z) < 1e-6f;
}

std::string javaScript(const char *def, const char *cls, const char *fields, bool directOutput = false) {
  return std::string("<Script DEF='") + def + "' url='\"java:" + cls + "\"'" +
         (directOutput ? " directOutput='true'" : "") + ">" + fields + "</Script>";
}

const char *kVecIO = "<field name='set_in' type='SFVec3f' accessType='inputOnly'/>"
                     "<field name='out' type='SFVec3f' accessType='outputOnly'/>"
                     "<field name='stamp' type='SFTime' accessType='inputOutput' value='0'/>";

double percentile(std::vector<double> v, double p) {
  std::sort(v.begin(), v.end());
  return v[static_cast<std::size_t>(p * static_cast<double>(v.size() - 1))];
}

} // namespace

TEST_CASE("external Java Scripts chain inside one cascade at one timestamp") {
  // Source -> Adder (JVM) -> Doubler (JVM) -> Sink, then nothing else ticks.
  World w(std::string("<Transform DEF='Source'/><Transform DEF='Sink'/>") +
          javaScript("A", "Adder",
                     (std::string(kVecIO) + "<field name='count' type='SFInt32' accessType='inputOutput' value='0'/>").c_str()) +
          javaScript("D", "Doubler", kVecIO) +
          "<ROUTE fromNode='Source' fromField='translation_changed' toNode='A' toField='set_in'/>"
          "<ROUTE fromNode='A' fromField='out' toNode='D' toField='set_in'/>"
          "<ROUTE fromNode='D' fromField='out' toNode='Sink' toField='set_translation'/>");
  REQUIRE(w.engine->hostAlive());

  w.set("Source", SFVec3f{1, 2, 3});
  w.rt->tick(1.5);

  // One tick: (1+1, 2, 3) * 2 reached the Sink, and both Scripts saw t = 1.5.
  CHECK(near(w.translation("Sink"), 4, 4, 6));
  CHECK(std::any_cast<SFTime>(w.scriptField("A", "stamp")) == 1.5);
  CHECK(std::any_cast<SFTime>(w.scriptField("D", "stamp")) == 1.5);
  // eventsProcessed ran in the same tick and its output landed.
  CHECK(std::any_cast<SFInt32>(w.scriptField("A", "count")) == 1);

  w.set("Source", SFVec3f{0, 0, 0});
  w.rt->tick(1.6);
  CHECK(near(w.translation("Sink"), 2, 0, 0));
  CHECK(std::any_cast<SFTime>(w.scriptField("D", "stamp")) == doctest::Approx(1.6));
  CHECK(w.log.empty());
}

TEST_CASE("nested calls read the live cascade and keep the directOutput gate") {
  const std::string fields = "<field name='set_in' type='SFVec3f' accessType='inputOnly'/>"
                             "<field name='out' type='SFVec3f' accessType='outputOnly'/>"
                             "<field name='writeStatus' type='SFString' accessType='inputOutput' value=''/>"
                             "<field name='routeStatus' type='SFString' accessType='inputOutput' value=''/>"
                             "<field name='missingStatus' type='SFString' accessType='inputOutput' value=''/>";
  const std::string scene = "<Transform DEF='Probe'/><Transform DEF='Target'/><Transform DEF='Follower'/>"
                            "<Transform DEF='Seen'/>";
  const std::string routes = "<ROUTE fromNode='Probe' fromField='translation_changed' toNode='P' toField='set_in'/>"
                             "<ROUTE fromNode='P' fromField='out' toNode='Seen' toField='set_translation'/>";

  SUBCASE("directOutput FALSE: reads work, writes and routes are denied") {
    World w(scene + javaScript("P", "Prober", fields.c_str(), false) + routes);
    w.set("Probe", SFVec3f{5, 6, 7});
    w.rt->tick(1.0);
    // The nested read saw the value written earlier in this same cascade.
    CHECK(near(w.translation("Seen"), 5, 6, 7));
    CHECK(std::any_cast<SFString>(w.scriptField("P", "writeStatus")) == "denied");
    CHECK(std::any_cast<SFString>(w.scriptField("P", "routeStatus")) == "denied");
    CHECK(std::any_cast<SFString>(w.scriptField("P", "missingStatus")) == "not_found");
    CHECK(near(w.translation("Target"), 0, 0, 0));
    auto *p = dynamic_cast<nodes::Script *>(w.node("P"));
    CHECK(w.scripts->saiFor(p)->log().find("probed at 1") != std::string::npos);
  }

  SUBCASE("directOutput TRUE: the write lands and the new ROUTE carries later events") {
    World w(scene + javaScript("P", "Prober", fields.c_str(), true) + routes);
    w.set("Probe", SFVec3f{5, 6, 7});
    w.rt->tick(1.0);
    CHECK(std::any_cast<SFString>(w.scriptField("P", "writeStatus")) == "ok");
    CHECK(std::any_cast<SFString>(w.scriptField("P", "routeStatus")) == "ok");
    CHECK(near(w.translation("Target"), 7, 8, 9));
    w.set("Probe", SFVec3f{1, 1, 1});
    w.rt->tick(2.0);
    CHECK(near(w.translation("Follower"), 1, 1, 1));
  }
}

TEST_CASE("a hung or crashed host costs one budget, not the world") {
  const char *in = "<field name='set_in' type='SFVec3f' accessType='inputOnly'/>";
  for (const std::string cls : {"Sleeper", "Crasher"}) {
    CAPTURE(cls);
    World w(std::string("<Transform DEF='Source'/><Transform DEF='Moved'/>") + javaScript("S", cls.c_str(), in) +
                "<ROUTE fromNode='Source' fromField='translation_changed' toNode='S' toField='set_in'/>"
                "<ROUTE fromNode='Source' fromField='translation_changed' toNode='Moved' toField='set_translation'/>",
            std::chrono::milliseconds(300));
    REQUIRE(w.engine->hostAlive());
    w.set("Source", SFVec3f{1, 0, 0});
    const auto t0 = std::chrono::steady_clock::now();
    w.rt->tick(1.0);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    MESSAGE(cls << ": tick took " << took * 1000 << " ms; " << w.engine->lastError());
    CHECK(took < 1.0);
    CHECK_FALSE(w.engine->hostAlive());
    // The rest of the cascade still ran, and later ticks run at full speed.
    CHECK(near(w.translation("Moved"), 1, 0, 0));
    w.set("Source", SFVec3f{2, 0, 0});
    const auto t1 = std::chrono::steady_clock::now();
    w.rt->tick(2.0);
    CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count() < 0.05);
    CHECK(near(w.translation("Moved"), 2, 0, 0));
    CHECK(w.engine->lastError().find(cls == "Sleeper" ? "no reply within 300 ms" : "exited with status 3") !=
          std::string::npos);
  }
}

TEST_CASE("round-trip latency per event") {
  {
    // Baseline: the same tick with the Script replaced by a plain ROUTE.
    World w("<Transform DEF='Probe'/><Transform DEF='Sink'/>"
            "<ROUTE fromNode='Probe' fromField='translation_changed' toNode='Sink' toField='set_translation'/>");
    double t = 0;
    const int n = 5000;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < n; ++i) {
      w.set("Probe", SFVec3f{float(i), 0, 0});
      w.rt->tick(t += 0.01);
    }
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    MESSAGE("baseline without a Script: whole tick " << wall / n * 1e6 << " us");
  }
  for (int reads : {0, 1}) {
    World w(std::string("<Transform DEF='Probe'/><Transform DEF='Sink'/>") +
            "<Script DEF='E' url='\"java:Echo\"'>"
            "<field name='set_in' type='SFVec3f' accessType='inputOnly'/>"
            "<field name='out' type='SFVec3f' accessType='outputOnly'/>"
            "<field name='reads' type='SFInt32' accessType='initializeOnly' value='" + std::to_string(reads) + "'/>"
            "</Script>"
            "<ROUTE fromNode='Probe' fromField='translation_changed' toNode='E' toField='set_in'/>"
            "<ROUTE fromNode='E' fromField='out' toNode='Sink' toField='set_translation'/>");
    const int warm = 2000, n = 5000;
    double t = 0;
    for (int i = 0; i < warm; ++i) {
      w.set("Probe", SFVec3f{float(i), 0, 0});
      w.rt->tick(t += 0.01);
    }
    std::vector<double> invokes;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < n; ++i) {
      w.set("Probe", SFVec3f{float(i), 0, 0});
      w.rt->tick(t += 0.01);
      // Echo implements no hooks, so invoke is the tick's only round trip.
      invokes.push_back(w.engine->stats().invokeSeconds.back());
    }
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(near(w.translation("Sink"), float(n - 1), 0, 0));
    CHECK(w.engine->stats().calls == w.engine->stats().invokeSeconds.size() + 1); // + script.load
    char line[256];
    std::snprintf(line, sizeof line,
                  "nested reads/event=%d: invoke round trip mean %.1f us, p50 %.1f us, p99 %.1f us, "
                  "max %.1f us; whole tick %.1f us",
                  reads, std::accumulate(invokes.begin(), invokes.end(), 0.0) / n * 1e6, percentile(invokes, 0.5) * 1e6, percentile(invokes, 0.99) * 1e6,
                  percentile(invokes, 1.0) * 1e6, wall / n * 1e6);
    MESSAGE(line);
  }
}
