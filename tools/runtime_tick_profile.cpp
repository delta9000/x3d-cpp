// CPU-only RuntimeSession probe: fixed authored viewer, ticks at 30 Hz from t=0.
#include "cli_args.hpp"
#include "cli_report.hpp"
#include "x3d/session.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
using Clock = std::chrono::steady_clock;
static double ms(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

static const char *const kUsage =
    "usage: x3d_runtime_tick_profile <scene> <ticks>\n"
    "\n"
    "  Time a scene without a renderer: load it, tick it at 30 Hz from t=0 with a\n"
    "  fixed viewer, and print parse, session and snapshot times, one CSV row per\n"
    "  tick, and the totals. Times are in milliseconds.\n"
    "\n"
    "  Exit codes: 0 ok, 1 usage error, 2 parse or run failure.\n";

static int profile(const std::vector<std::string> &args) {
  if (args.empty()) {
    std::cerr << kUsage;
    return 1;
  }
  x3d::cli::Args a(args);
  if (a.wantsHelp()) {
    std::cout << kUsage;
    return 0;
  }
  std::string scene, count;
  while (a.next()) a.input(scene.empty() ? scene : count);
  if (scene.empty()) throw x3d::cli::UsageError("missing scene file");
  if (count.empty()) throw x3d::cli::UsageError("missing number of ticks");
  const int ticks =
      x3d::cli::parseInteger("<ticks>", count, 1, std::numeric_limits<int>::max());
  x3d::cli::requireFile(scene);
  std::cout << std::fixed << std::setprecision(3);
  auto start = Clock::now();
  auto document = sdk::parseFile(scene);
  std::cout << "parse_ms=" << ms(start) << '\n';
  start = Clock::now();
  auto session = sdk::RuntimeSession::create(std::move(document));
  std::cout << "session_ms=" << ms(start) << '\n';
  start = Clock::now();
  auto baseline = session->fullSnapshot();
  std::cout << "snapshot_ms=" << ms(start) << " placements=" << baseline.added.size() << '\n';
  if (session->extractor().budgetExceeded())
    throw std::runtime_error("baseline walk budget exceeded; scene is partial");
  double tickTotal = 0, deltaTotal = 0;
  std::cout << "tick,time_s,systems_cascade_ms,post_cascade_ms,transforms_ms,bounds_ms,"
               "tick_ms,delta_ms,added,removed,geometry,material,transform,lights_changed\n";
  for (int i = 0; i < ticks; ++i) {
    sdk::X3DExecutionContext::TickTimings phases;
    start = Clock::now();
    session->tick(i / 30.0, &phases);
    const double tickMs = ms(start);
    start = Clock::now();
    auto delta = session->delta();
    const double deltaMs = ms(start);
    tickTotal += tickMs; deltaTotal += deltaMs;
    std::cout << i << ',' << i / 30.0 << ',' << phases.systemsAndCascadeMs << ','
              << phases.postCascadeMs << ',' << phases.transformsMs << ',' << phases.boundsMs
              << ',' << tickMs << ',' << deltaMs << ',' << delta.added.size() << ','
              << delta.removed.size() << ',' << delta.updatedGeometry.size() << ','
              << delta.updatedMaterial.size() << ',' << delta.updatedTransform.size() << ','
              << delta.lightsChanged << '\n';
    if (session->extractor().budgetExceeded())
      throw std::runtime_error("extraction walk budget exceeded; timings describe a partial scene");
  }
  std::cout << "total_tick_ms=" << tickTotal << " total_delta_ms=" << deltaTotal
            << " mean_tick_ms=" << tickTotal / ticks << '\n';
  return 0;
}

int main(int argc, char **argv) {
  return x3d::cli::runCommand("x3d_runtime_tick_profile",
                              [&] { return profile({argv + 1, argv + argc}); });
}
