#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"

#include "sim_runtime.hpp"
#include "sim_tracer.hpp"
#include "x3d/extract.hpp"
#ifdef X3D_SIM_HAVE_JAVA
#include "../install_layout.hpp"
#include "x3drc/script_host.hpp"
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

namespace x3d::cli {

using detail::flushStdout;
using detail::loadInput;
using x3d::core::SFRotation;
using x3d::core::SFVec3f;

namespace {

namespace sim_cmd {

// Parse a --move 'x y z -> x y z over Ds' driver spec. Returns true on success.
struct MovePath {
  bool active = false;
  SFVec3f from{0, 0, 0};
  SFVec3f to{0, 0, 0};
  double durationSec = 0.0;
};

bool parseMove(const std::string &spec, MovePath &out, std::string &err) {
  // Grammar: <fx> <fy> <fz> -> <tx> <ty> <tz> over <Ds>
  // Tolerant tokenizer: split on whitespace, find "->" and "over".
  std::vector<std::string> toks;
  {
    std::string cur;
    for (char c : spec) {
      if (std::isspace(static_cast<unsigned char>(c))) {
        if (!cur.empty()) { toks.push_back(cur); cur.clear(); }
      } else {
        cur += c;
      }
    }
    if (!cur.empty()) toks.push_back(cur);
  }
  // Expect: f0 f1 f2 -> t0 t1 t2 over Ds  (11 tokens).
  auto arrow = std::find(toks.begin(), toks.end(), "->");
  auto over = std::find(toks.begin(), toks.end(), "over");
  if (arrow == toks.end() || over == toks.end() || arrow >= over) {
    err = "expected 'x y z -> x y z over Ds'";
    return false;
  }
  std::vector<std::string> fromToks(toks.begin(), arrow);
  std::vector<std::string> toToks(arrow + 1, over);
  std::vector<std::string> durToks(over + 1, toks.end());
  if (fromToks.size() != 3 || toToks.size() != 3 || durToks.size() != 1) {
    err = "expected 3 from-coords, 3 to-coords, 1 duration";
    return false;
  }
  try {
    const auto coord = [](const std::string &tok) {
      return static_cast<float>(parseNumber("--move", tok));
    };
    out.from = {coord(fromToks[0]), coord(fromToks[1]), coord(fromToks[2])};
    out.to = {coord(toToks[0]), coord(toToks[1]), coord(toToks[2])};
    // strip a trailing 's' on the duration (e.g. "2s" or "2").
    std::string d = durToks[0];
    if (!d.empty() && (d.back() == 's' || d.back() == 'S')) d.pop_back();
    out.durationSec = parseNumber("--move", d);
  } catch (const UsageError &) {
    err = "coordinates and duration must be finite numbers";
    return false;
  }
  const float coords[] = {out.from.x, out.from.y, out.from.z, out.to.x, out.to.y, out.to.z};
  for (const float c : coords) {
    if (!std::isfinite(c)) {
      err = "coordinates must be finite";
      return false;
    }
  }
  if (out.durationSec < 0) {
    err = "duration must not be negative";
    return false;
  }
  out.active = true;
  return true;
}

std::string jstr(const std::string &s) { return detail::escapeString(s); }

// The `format` of the JSON trace. What raises it:
// docs/wiki/reference/subsystems/cli-suite.md, section JSON formats.
constexpr int kTraceFormat = 1;

}  // namespace sim_cmd

// Upper bound on simulated ticks (a day at the default 30 fps would be 2.6M);
// keeps tick numbers inside int and the trace allocation bounded.
constexpr int kMaxSimTicks = 1'000'000;

} // namespace

int cmdSim(const std::vector<std::string> &args) {
    // x3d sim <in> [--fps F] [--ticks N | --duration D] [--move '...']
    //         [--watch DEF.field ...] [--json]
    static const char *kUsage =
        "usage: x3d sim <input> [--fps F] [--ticks N | --duration D]\n"
        "               [--move 'x y z -> x y z over Ds'] [--watch DEF.field ...] [--json]\n"
        "               [--java] [--java-classpath CP]\n"
        "\n"
        "  Headless behavior simulation: drive the full event/behavior runtime\n"
        "  (TimeSensors, interpolators, event utilities, scripts, view-dependent\n"
        "  sensors) for N ticks and trace every field that changes per tick.\n"
        "\n"
        "  Drivers:\n"
        "    Time (always): tick at 1/fps from t=0; loop=true TimeSensors animate.\n"
        "    --move 'a -> b over Ds': sweep the viewer position linearly from a to\n"
        "      b over D seconds, relative to the bound Viewpoint (drives\n"
        "      ProximitySensor/VisibilitySensor/LOD/Billboard).\n"
        "\n"
        "  Options:\n"
        "    --fps F        ticks per second (default 30)\n"
        "    --ticks N      number of ticks (default 60, at most 1000000)\n"
        "    --duration D   seconds to simulate => N = round(D * F) (overrides --ticks)\n"
        "    --watch S      restrict the trace to field spec 'Node.field' (repeatable;\n"
        "                   a spec that names no traced field is a usage error)\n"
        "    --json         emit a machine trace:\n"
        "                   {format,ticks:[{tick,t,changes:[{node,field,value}]}]}\n"
        "    --java         run Java Scripts (url \"X.class\" or \"java:pkg.X\") in a JVM\n"
        "                   (needs a build with X3DRC and a JDK; java from JAVA_HOME or PATH)\n"
        "    --java-classpath CP  classes and jars for java: url entries (implies --java)\n"
        "\n"
        "  Node names: the DEF, else '<Type>#<index>'. A part of a PROTO instance is\n"
        "  '<instance>/<name>', where an instance without a DEF is '<PROTO>#<index>',\n"
        "  and Inline content is '<Inline>::<name>'.\n"
        "  Each Script's log (load errors and Browser.print output) goes to stderr\n"
        "  as 'script <name> (load|tick N): <line>'. For pointer, key and event\n"
        "  input, use 'x3d run'.\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 parse, IO or run failure.\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }
    Args a(args);
    if (a.wantsHelp()) {
        std::cout << kUsage;
        return 0;
    }

    std::string inPath, moveSpec, javaClasspath, v;
    std::vector<std::string> watch;
    double fps = 30.0;
    int ticks = 60;
    std::optional<double> duration;
    bool jsonMode = false;
    bool java = false;
    while (a.next()) {
        if (a.value("--move", moveSpec)) continue;
        if (a.value("--fps", v)) {
            fps = parseNumber("--fps", v);
            if (fps <= 0) throw UsageError("--fps must be greater than 0");
        } else if (a.value("--ticks", v)) {
            ticks = parseInteger("--ticks", v, 0, kMaxSimTicks);
        } else if (a.value("--duration", v)) {
            duration = parseNumber("--duration", v);
            if (*duration < 0) throw UsageError("--duration must not be negative");
        } else if (a.value("--watch", v)) {
            watch.push_back(v);
        } else if (a.flag("--json")) {
            jsonMode = true;
        } else if (a.flag("--java") || a.value("--java-classpath", javaClasspath)) {
            java = true;
        } else {
            a.input(inPath);
        }
    }
    if (inPath.empty()) throw UsageError("missing input file");
    if (duration) {
        const double n = std::round(*duration * fps);
        if (!(n <= static_cast<double>(kMaxSimTicks)))
            throw UsageError("--duration at this --fps exceeds " + std::to_string(kMaxSimTicks) +
                             " ticks");
        ticks = static_cast<int>(n);
    }
    // Every tick time k/fps must be finite: a tiny --fps overflows them to inf,
    // which neither the runtime nor the JSON trace can carry.
    const double dt = 1.0 / fps;
    if (!std::isfinite(dt) ||
        !std::isfinite(static_cast<double>(ticks > 0 ? ticks - 1 : 0) * dt))
        throw UsageError("--fps is too small: tick times overflow");

    // Parse the --move driver spec, if any.
    sim_cmd::MovePath move;
    if (!moveSpec.empty()) {
        std::string err;
        if (!sim_cmd::parseMove(moveSpec, move, err))
            throw UsageError("bad --move '" + moveSpec + "': " + err);
    }

    // Parse the scene
    sdk::X3DDocument doc = loadInput(inPath);
    printWarnings(doc, std::cerr);
    printRouteWarnings(doc.scene, std::cerr);

    // Wire the full behavior runtime
    sdk::X3DExecutionContext ctx;
    x3d::sim::RuntimeWiring wiring;
    x3d::sim::RuntimeOptions runtimeOptions;
    // Script and LoadSensor urls resolve against the input file's directory.
    runtimeOptions.resourceDir = std::filesystem::absolute(inPath).parent_path().string();
    runtimeOptions.document = &doc;
#ifdef X3D_SIM_HAVE_JAVA
    if (java) {
        x3d::x3drc::ScriptHostOptions host;
        host.command = x3d::x3drc::javaHostCommand({x3d::tools::javaHostJar(X3DRC_JAVA_HOST_JAR), javaClasspath});
        host.scene = &doc.scene;
        host.document = &doc;
        host.resolver = x3d::runtime::io::file::makeFileResolver(runtimeOptions.resourceDir);
        host.log = [](const std::string &line) { std::cerr << "note: java: " << line << "\n"; };
        runtimeOptions.extraScriptEngines.push_back(
            std::make_shared<x3d::x3drc::ProxyScriptEngine>(std::move(host)));
    }
#else
    if (java) {
        std::cerr << "error: this x3d was built without the Java Script host "
                     "(configure with X3D_CPP_BUILD_X3DRC=ON and a JDK 17+)\n";
        return 1;
    }
#endif
    try {
        ctx.buildSceneGraph(doc.scene);
        ctx.buildFrom(doc.scene);
        wiring = x3d::sim::attachFullRuntime(doc.scene, ctx, runtimeOptions);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to build runtime: " << printable(e.what()) << "\n";
        return 2;
    }
    // Name what this build leaves inert, so a still scene is not a puzzle.
    [[maybe_unused]] bool hasScript = false, hasPhysics = false;
    x3d::runtime::detail::forEachNode(doc.scene, [&](const x3d::nodes::X3DNode *n) {
        hasScript = hasScript || n->nodeTypeName() == "Script";
        hasPhysics = hasPhysics || n->nodeTypeName() == "RigidBodyCollection";
    });
    if (hasScript && !wiring.scriptEngineLinked)
        std::cerr << "note: no script engine linked in this build: Script nodes are inert\n";
    else if (wiring.scriptsEnrolled > 0)
        std::cerr << "note: enrolled " << wiring.scriptsEnrolled << " Script node(s)\n";
#ifndef X3D_HAVE_PHYSICS
    if (hasPhysics)
        std::cerr << "note: no physics engine linked in this build: rigid bodies do not move "
                     "(configure with X3D_CPP_BUILD_PHYSICS=ON)\n";
#endif

    // Build the tracer
    // A failure in buildNodeIndex must yield exit 2 + clean stderr, not an
    // unhandled exception. Returned (not std::exit) so destructors run.
    std::optional<x3d::sim::FieldTracer> tracer;
    try {
        tracer.emplace(doc.scene, watch);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to build field tracer: " << printable(e.what()) << "\n";
        return 2;
    }

    ScriptLogs scriptLogs(
        wiring.scripts.get(),
        [&](auto &&visit) { x3d::runtime::detail::forEachNode(doc.scene, visit); },
        [&](const x3d::nodes::X3DNode *n) { return tracer->nameOf(n); });

    // Tick loop
    std::vector<x3d::sim::TickTrace> traces;

    auto applyMove = [&](double t) {
        if (!move.active) return;
        double frac = (move.durationSec > 0.0)
                          ? std::min(1.0, std::max(0.0, t / move.durationSec))
                          : 1.0;
        SFVec3f p{
            move.from.x + (move.to.x - move.from.x) * static_cast<float>(frac),
            move.from.y + (move.to.y - move.from.y) * static_cast<float>(frac),
            move.from.z + (move.to.z - move.from.z) * static_cast<float>(frac)};
        // Drive the viewer via the head-pose seam; cameraWorldPosition() advances,
        // so ViewDependentSystem evaluates Proximity/Visibility/LOD against it.
        ctx.setHeadPose(p, SFRotation{0, 0, 1, 0});
    };

    try {
        // Baseline at t=0 BEFORE the first tick so tick 0's deltas reflect what
        // the first tick produced (initial sensor activations, fraction=0, ...).
        traces.reserve(static_cast<size_t>(ticks));
        applyMove(0.0);
        tracer->baseline();
        scriptLogs.print("load", std::cerr);
        // A --watch spec that names no traced field would print an empty trace.
        if (!watch.empty()) {
            std::set<std::string> traced;
            for (const auto &v : tracer->values()) traced.insert(v.node + "." + v.field);
            for (const auto &w : watch) {
                if (!traced.count(w)) {
                    throw UsageError("--watch '" + printable(w) +
                                     "' names no traced field; expected 'Node.field' with a "
                                     "node name as the trace shows it");
                }
            }
        }
        for (int k = 0; k < ticks; ++k) {
            const double t = static_cast<double>(k) * dt;
            applyMove(t);
            ctx.tick(t);
            traces.push_back(tracer->diff(k, t));
            scriptLogs.print("tick " + std::to_string(k), std::cerr);
        }
    } catch (const UsageError &) {
        throw;
    } catch (const std::exception &e) {
        std::cerr << "error: simulation failed: " << printable(e.what()) << "\n";
        return 2;
    }

    // Emit the trace
    if (jsonMode) {
        std::string s;
        s += "{\"format\": " + std::to_string(sim_cmd::kTraceFormat) + ", \"ticks\": [\n";
        for (size_t ti = 0; ti < traces.size(); ++ti) {
            const auto &tr = traces[ti];
            s += "  {\"tick\": " + std::to_string(tr.tick);
            // Fixed 6-decimal time so the JSON is byte-stable across platforms.
            char tbuf[32];
            std::snprintf(tbuf, sizeof(tbuf), "%.6f", tr.t);
            s += ", \"t\": " + std::string(tbuf) + ", \"changes\": [";
            for (size_t ci = 0; ci < tr.changes.size(); ++ci) {
                const auto &c = tr.changes[ci];
                s += "{\"node\": " + sim_cmd::jstr(c.node) +
                     ", \"field\": " + sim_cmd::jstr(c.field) +
                     ", \"value\": " + sim_cmd::jstr(c.value) + "}";
                if (ci + 1 < tr.changes.size()) s += ", ";
            }
            s += "]}";
            if (ti + 1 < traces.size()) s += ",";
            s += "\n";
        }
        s += "]}\n";
        std::cout << s;
    } else {
        // Scene-derived text goes through printable().
        if (std::all_of(traces.begin(), traces.end(),
                        [](const auto &tr) { return tr.changes.empty(); }))
            std::cerr << "note: no traced field changed in " << traces.size() << " tick(s)\n";
        for (const auto &tr : traces) {
            if (tr.changes.empty()) continue;
            char tbuf[32];
            std::snprintf(tbuf, sizeof(tbuf), "%.4f", tr.t);
            std::cout << "tick " << tr.tick << " (t=" << tbuf << "):\n";
            for (const auto &c : tr.changes)
                std::cout << "  " << printable(c.node) << "." << printable(c.field) << " = "
                          << printable(c.value) << "\n";
        }
    }

    return flushStdout() ? 0 : 2;
}

} // namespace x3d::cli
