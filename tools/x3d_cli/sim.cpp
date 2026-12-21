#include "detail.hpp"

#include "sim_runtime.hpp"
#include "sim_tracer.hpp"
#include "x3d/nodes/Script.hpp"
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
using detail::parseInput;
using detail::printable;
using detail::surfaceWarnings;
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
    out.from = {std::stof(fromToks[0]), std::stof(fromToks[1]), std::stof(fromToks[2])};
    out.to = {std::stof(toToks[0]), std::stof(toToks[1]), std::stof(toToks[2])};
    // strip a trailing 's' on the duration (e.g. "2s" or "2").
    std::string d = durToks[0];
    if (!d.empty() && (d.back() == 's' || d.back() == 'S')) d.pop_back();
    out.durationSec = std::stod(d);
  } catch (const std::exception &) {
    err = "non-numeric coordinate or duration";
    return false;
  }
  const float coords[] = {out.from.x, out.from.y, out.from.z, out.to.x, out.to.y, out.to.z};
  for (const float c : coords) {
    if (!std::isfinite(c)) {
      err = "coordinates must be finite";
      return false;
    }
  }
  if (!std::isfinite(out.durationSec) || out.durationSec < 0) {
    err = "duration must be a finite number >= 0";
    return false;
  }
  out.active = true;
  return true;
}

std::string jstr(const std::string &s) { return detail::escapeString(s); }

}  // namespace sim_cmd

// Upper bound on simulated ticks (a day at the default 30 fps would be 2.6M);
// keeps tick numbers inside int and the trace allocation bounded.
constexpr long kMaxSimTicks = 1'000'000;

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
        "      b over D seconds (drives ProximitySensor/VisibilitySensor/LOD/Billboard).\n"
        "\n"
        "  Options:\n"
        "    --fps F        ticks per second (default 30)\n"
        "    --ticks N      number of ticks (default 60, at most 1000000)\n"
        "    --duration D   seconds to simulate => N = round(D * F) (overrides --ticks)\n"
        "    --watch S      restrict the trace to field spec 'Node.field' (repeatable;\n"
        "                   a spec that names no traced field is a usage error)\n"
        "    --json         emit a machine trace: [{tick,t,changes:[{node,field,value}]}]\n"
        "    --java         run Java Scripts (url \"X.class\" or \"java:pkg.X\") in a JVM\n"
        "                   (needs a build with X3DRC and a JDK; java from JAVA_HOME or PATH)\n"
        "    --java-classpath CP  classes and jars for java: url entries (implies --java)\n"
        "\n"
        "  Node names: DEF name if present, else a stable '<Type>#<index>' id.\n"
        "  Each Script's log (load errors and Browser.print output) goes to stderr\n"
        "  as 'script <name> (load|tick N): <line>'. For pointer, key and event\n"
        "  input, use 'x3d run'.\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 parse/IO failure.\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::string inPath;
    double fps = 30.0;
    long ticks = 60;
    bool ticksFromDuration = false;
    double duration = 0.0;
    bool jsonMode = false;
    std::string moveSpec;
    std::vector<std::string> watch;
    bool java = false;
    std::string javaClasspath;

    for (int i = 0; i < static_cast<int>(args.size()); ++i) {
        const std::string &a = args[static_cast<size_t>(i)];
        auto needArg = [&](const char *flag) -> bool {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: " << flag << " requires an argument\n" << kUsage;
                return false;
            }
            return true;
        };
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return 0;
        } else if (a == "--fps") {
            if (!needArg("--fps")) return 1;
            try { fps = std::stod(args[static_cast<size_t>(++i)]); }
            catch (const std::exception &) { std::cerr << "error: --fps must be numeric\n"; return 1; }
            if (!std::isfinite(fps) || fps <= 0) { std::cerr << "error: --fps must be a finite number > 0\n"; return 1; }
        } else if (a == "--ticks") {
            if (!needArg("--ticks")) return 1;
            try { ticks = std::stol(args[static_cast<size_t>(++i)]); }
            catch (const std::exception &) { std::cerr << "error: --ticks must be an integer\n"; return 1; }
            if (ticks < 0 || ticks > kMaxSimTicks) {
                std::cerr << "error: --ticks must be from 0 to " << kMaxSimTicks << "\n";
                return 1;
            }
        } else if (a == "--duration") {
            if (!needArg("--duration")) return 1;
            try { duration = std::stod(args[static_cast<size_t>(++i)]); }
            catch (const std::exception &) { std::cerr << "error: --duration must be numeric\n"; return 1; }
            if (!std::isfinite(duration) || duration < 0) { std::cerr << "error: --duration must be a finite number >= 0\n"; return 1; }
            ticksFromDuration = true;
        } else if (a == "--move") {
            if (!needArg("--move")) return 1;
            moveSpec = args[static_cast<size_t>(++i)];
        } else if (a == "--watch") {
            if (!needArg("--watch")) return 1;
            watch.push_back(args[static_cast<size_t>(++i)]);
        } else if (a == "--json") {
            jsonMode = true;
        } else if (a == "--java") {
            java = true;
        } else if (a == "--java-classpath") {
            if (!needArg("--java-classpath")) return 1;
            javaClasspath = args[static_cast<size_t>(++i)];
            java = true;
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "error: unknown option: " << a << "\n" << kUsage;
            return 1;
        } else if (inPath.empty()) {
            inPath = a;
        } else {
            std::cerr << "error: unexpected argument: " << a << "\n" << kUsage;
            return 1;
        }
    }

    if (inPath.empty()) {
        std::cerr << "error: missing input file\n" << kUsage;
        return 1;
    }
    if (ticksFromDuration) {
        const double n = std::round(duration * fps);
        if (!(n <= static_cast<double>(kMaxSimTicks))) {
            std::cerr << "error: --duration * --fps exceeds " << kMaxSimTicks << " ticks\n";
            return 1;
        }
        ticks = static_cast<long>(n);
    }
    // Every tick time k/fps must be finite: a tiny --fps overflows them to inf,
    // which neither the runtime nor the JSON trace can carry.
    const double dt = 1.0 / fps;
    if (!std::isfinite(dt) ||
        !std::isfinite(static_cast<double>(ticks > 0 ? ticks - 1 : 0) * dt)) {
        std::cerr << "error: --fps is too small: tick times overflow\n";
        return 1;
    }

    // Parse the --move driver spec, if any.
    sim_cmd::MovePath move;
    if (!moveSpec.empty()) {
        std::string err;
        if (!sim_cmd::parseMove(moveSpec, move, err)) {
            std::cerr << "error: bad --move spec: " << err << "\n" << kUsage;
            return 1;
        }
    }

    // Parse the scene
    sdk::X3DDocument doc;
    try {
        doc = parseInput(inPath);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to parse '" << inPath << "': " << e.what() << "\n";
        return 2;
    }
    surfaceWarnings(doc);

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
        host.command = x3d::x3drc::javaHostCommand(
            x3d::tools::javaHostJar(X3DRC_JAVA_HOST_JAR) + (javaClasspath.empty() ? "" : ":" + javaClasspath));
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
        std::cerr << "error: failed to build runtime: " << e.what() << "\n";
        return 2;
    }
    if (!wiring.scriptEngineLinked)
        std::cerr << "note: no script engine linked in this build — Script nodes "
                     "are inert (not a failure)\n";
    else if (wiring.scriptsEnrolled > 0)
        std::cerr << "note: enrolled " << wiring.scriptsEnrolled
                  << " Script node(s)\n";

    // Build the tracer
    // A failure in buildNodeIndex must yield exit 2 + clean stderr, not an
    // unhandled exception. Returned (not std::exit) so destructors run.
    std::optional<x3d::sim::FieldTracer> tracer;
    try {
        tracer.emplace(doc.scene, watch);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to build field tracer: " << e.what() << "\n";
        return 2;
    }

    // Each Script's log (load errors and Browser.print output) goes to stderr
    // as it grows, one line per message.
    struct ScriptLog {
        x3d::nodes::Script *script;
        std::string name;
        std::size_t printed = 0;
    };
    std::vector<ScriptLog> scriptLogs;
    if (wiring.scripts) {
        x3d::runtime::detail::forEachNode(doc.scene, [&](x3d::nodes::X3DNode *n) {
            if (auto *s = dynamic_cast<x3d::nodes::Script *>(n)) {
                std::string name = tracer->nameOf(n);
                scriptLogs.push_back({s, name.empty() ? std::string("Script") : name});
            }
        });
    }
    auto drainScriptLogs = [&](const char *when) {
        for (auto &sl : scriptLogs) {
            const auto *sai = wiring.scripts->saiFor(sl.script);
            if (!sai || sai->log().size() <= sl.printed) continue;
            std::string_view text(sai->log());
            text.remove_prefix(sl.printed);
            sl.printed = sai->log().size();
            while (!text.empty()) {
                const auto nl = text.find('\n');
                const std::string_view line = text.substr(0, nl);
                std::cerr << "script " << printable(sl.name) << " (" << when
                          << "): " << printable(std::string(line)) << "\n";
                if (nl == std::string_view::npos) break;
                text.remove_prefix(nl + 1);
            }
        }
    };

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
        drainScriptLogs("load");
        // A --watch spec that names no traced field would print an empty trace.
        if (!watch.empty()) {
            std::set<std::string> traced;
            for (const auto &v : tracer->values()) traced.insert(v.node + "." + v.field);
            for (const auto &w : watch) {
                if (!traced.count(w)) {
                    std::cerr << "error: --watch '" << printable(w)
                              << "' names no traced field; expected 'Node.field' with a DEF "
                                 "name or '<Type>#<index>' id\n";
                    return 1;
                }
            }
        }
        for (long k = 0; k < ticks; ++k) {
            const double t = static_cast<double>(k) * dt;
            applyMove(t);
            ctx.tick(t);
            traces.push_back(tracer->diff(static_cast<int>(k), t));
            drainScriptLogs(("tick " + std::to_string(k)).c_str());
        }
    } catch (const std::exception &e) {
        std::cerr << "error: simulation failed: " << e.what() << "\n";
        return 2;
    }

    // Emit the trace
    if (jsonMode) {
        std::string s;
        s += "[\n";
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
        s += "]\n";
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
