// CAVE-shaped SDK benchmark: load cost, then a host frame loop with tracker
// pose pushes faster than the frame rate, a wand pointer ray, and one
// tick + delta per frame. Prints one JSON object. See
// docs/wiki/reference/benchmarks.md.
#include "cli_args.hpp"
#include "cli_report.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace sdk = x3d::sdk;
namespace rt = x3d::runtime;
using Clock = std::chrono::steady_clock;

namespace {

double msSince(Clock::time_point t) {
  return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

long peakRssKb() {
#if defined(__unix__) || defined(__APPLE__)
  rusage u{};
  getrusage(RUSAGE_SELF, &u);
#if defined(__APPLE__)
  return u.ru_maxrss / 1024;
#else
  return u.ru_maxrss;
#endif
#else
  return 0;
#endif
}

struct Stats {
  std::vector<double> v;
  void add(double x) { v.push_back(x); }
  double pct(double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const std::size_t i = std::min(v.size() - 1, std::size_t(p * double(v.size() - 1) + 0.5));
    return v[i];
  }
  double mean() const {
    double s = 0;
    for (double x : v) s += x;
    return v.empty() ? 0 : s / double(v.size());
  }
  std::string json() {
    char buf[160];
    std::snprintf(buf, sizeof buf, "{\"mean\":%.4f,\"p50\":%.4f,\"p95\":%.4f,\"p99\":%.4f,\"max\":%.4f}",
                  mean(), pct(0.5), pct(0.95), pct(0.99), pct(1.0));
    return buf;
  }
};

struct Options {
  std::string file;
  int frames = 600;
  double frameHz = 90;
  double trackerHz = 1000;
  float walk = 0.0f;    // metres the head walks along -Z over the run
  bool wand = true;     // pointer ray present, sweeping
  bool pressEvery = true; // press the wand trigger for 1 s of every 3 s
  bool pick = true;     // also time the host's own pick + pointingSensors per frame
  bool cave = false;
  int warmup = 30;
};

const char *const kUsage =
    "usage: x3d_cave_bench <scene> [options]\n"
    "\n"
    "  Time a scene the way an immersive host runs it: tracker poses faster than\n"
    "  frames, a wand ray, and one tick and one delta per frame. Prints one JSON\n"
    "  object; docs/wiki/reference/benchmarks.md describes its fields.\n"
    "\n"
    "  Options:\n"
    "    --cave            six walls and two eyes: 12 views and one pixel pick per\n"
    "                      frame at 90 Hz, without the wand (overrides --hz,\n"
    "                      --tracker-hz and the wand and pick options)\n"
    "    --frames N        measured frames, after 30 warm-up frames (default 600)\n"
    "    --hz F            frames per second of scene time (default 90)\n"
    "    --tracker-hz T    head poses per second (default 1000)\n"
    "    --walk METRES     how far the head walks over the run (default 0)\n"
    "    --no-wand         no pointer ray\n"
    "    --no-press        never press the wand's trigger\n"
    "    --no-pick         do not time the host's own pick\n"
    "\n"
    "  Exit codes: 0 ok, 1 usage error, 2 parse or run failure.\n";

double positive(std::string_view option, const std::string &text) {
  const double v = x3d::cli::parseNumber(option, text);
  if (v <= 0) throw x3d::cli::UsageError(std::string(option) + " must be greater than 0");
  return v;
}

// Match examples/wgpu_host/src/cave.rs. Stand between grid cells and
// point a cube diagonal along the grid normal so even flat fields span
// all six walls. deep6x5 lies in XY, the other grids in XZ.
rt::Mat4 benchRoom(const std::filesystem::path &file, const rt::Mat4 &authored) {
  const auto name = file.stem();
  rt::SFVec3f center;
  if (name == "city100") center = {99, 1.5f, -99};
  else if (name == "cad300") center = {119, 0, -79};
  else if (name == "animated50" || name == "b10") center = {49, 1, -49};
  else if (name == "lodfield60") center = {88.5f, 0.5f, -88.5f};
  else if (name == "deep6x5") center = {1.5f, 1.5f, 0};
  else if (name == "inline80") center = {67.5f, 1.5f, -52.5f};
  else return authored;

  auto room = rt::Mat4::translation(center);
  if (name == "deep6x5") room = room * rt::Mat4::rotation({1, 0, 0, 1.57079633f});
  return room * rt::Mat4::rotation({0, 0, 1, 0.61547971f}) *
         rt::Mat4::rotation({1, 0, 0, 0.78539816f});
}

rt::Mat4 g_room = rt::Mat4::identity();

rt::Mat4 headPose(double t, float walkPerSec) {
  // Standing sway: a few cm of position noise and a slow look-around, plus the
  // configured walk along the room's -Z (drives LOD and proximity changes).
  const float x = 0.03f * float(std::sin(t * 1.7)) + 0.002f * float(std::sin(t * 97.0));
  const float y = 0.02f * float(std::sin(t * 1.1));
  const float z = -walkPerSec * float(t) + 0.002f * float(std::cos(t * 83.0));
  const float yaw = 0.4f * float(std::sin(t * 0.5));
  rt::Mat4 m = rt::Mat4::rotation(rt::SFRotation{0, 1, 0, yaw});
  m = rt::Mat4::translation({x, y, z}) * m;
  return g_room * m;
}

struct Cave {
  // Lower left, lower right and upper left as seen from inside the cube.
  struct Wall { rt::SFVec3f ll, lr, ul; };
  static constexpr Wall walls[] = {
      {{-1,-1,-1}, { 1,-1,-1}, {-1, 1,-1}}, // front
      {{ 1,-1, 1}, {-1,-1, 1}, { 1, 1, 1}}, // back
      {{-1,-1, 1}, {-1,-1,-1}, {-1, 1, 1}}, // left
      {{ 1,-1,-1}, { 1,-1, 1}, { 1, 1,-1}}, // right
      {{-1, 1,-1}, { 1, 1,-1}, {-1, 1, 1}}, // ceiling
      {{-1,-1, 1}, { 1,-1, 1}, {-1,-1,-1}}, // floor
  };
  static constexpr int side = 1024;
  static constexpr std::size_t count = 2 * std::size(walls);
  std::array<rt::ViewVolume, count> views;
  std::vector<std::uint16_t> masks;

  void submit(sdk::RuntimeSession &session, const rt::Mat4 &head, float distance) {
    // Locomotion moves the room. Tracked sway and yaw move only the eyes.
    const auto room = g_room * rt::Mat4::translation({0, 0, -distance});
    std::size_t i = 0;
    for (const auto &wall : walls) {
      const auto ll = room.transformPoint(wall.ll);
      const auto lr = room.transformPoint(wall.lr);
      const auto ul = room.transformPoint(wall.ul);
      for (float offset : {-0.032f, 0.032f}) {
        const auto eye = head.transformPoint({offset, 0, 0});
        const auto view = sdk::offAxisView(eye, ll, lr, ul);
        views[i++] = {.worldToClip = sdk::offAxisProjection(eye, ll, lr, ul, 0.05, 1000, true) * view,
                      .depth = rt::ClipDepth::ZeroToOne,
                      .eye = rt::ViewEye{eye, {view.m[1], view.m[5], view.m[9]}},
                      .pixels = {side, side}};
      }
    }
    if (!session.setViews(views))
      throw std::runtime_error("CAVE view submission failed");
  }
};

int bench(const std::vector<std::string> &args) {
  if (args.empty()) {
    std::cerr << kUsage;
    return 1;
  }
  x3d::cli::Args a(args);
  if (a.wantsHelp()) {
    std::cout << kUsage;
    return 0;
  }
  Options o;
  for (std::string v; a.next();) {
    if (a.flag("--cave")) o.cave = true;
    else if (a.value("--frames", v))
      o.frames = x3d::cli::parseInteger("--frames", v, 1, std::numeric_limits<int>::max() - o.warmup);
    else if (a.value("--hz", v)) o.frameHz = positive("--hz", v);
    else if (a.value("--tracker-hz", v)) o.trackerHz = positive("--tracker-hz", v);
    else if (a.value("--walk", v)) o.walk = float(x3d::cli::parseNumber("--walk", v));
    else if (a.flag("--no-wand")) o.wand = false;
    else if (a.flag("--no-press")) o.pressEvery = false;
    else if (a.flag("--no-pick")) o.pick = false;
    else a.input(o.file);
  }
  if (o.file.empty()) throw x3d::cli::UsageError("missing scene file");

  if (o.cave) {
    o.frameHz = o.trackerHz = 90;
    o.wand = false;
  }

  x3d::cli::requireFile(o.file);
  auto t = Clock::now();
  auto document = sdk::parseFile(o.file);
  const double parseMs = msSince(t);
  const long rssParse = peakRssKb();

  sdk::SessionOptions opts;
  opts.interaction.pointingSensors = true;
  opts.interaction.anchors = true;
  t = Clock::now();
  auto session = sdk::RuntimeSession::create(std::move(document), std::move(opts));
  const double createMs = msSince(t);

  auto &ctx = session->context();
  g_room = ctx.boundViewpointWorldPose();
  if (o.cave) g_room = benchRoom(o.file, g_room);
  const float walkPerSec = o.walk > 0 ? float(o.walk / (o.frames / o.frameHz)) : 0.0f;
  ctx.setViewerWorldPose(headPose(0, walkPerSec));
  t = Clock::now();
  auto snapshot = session->fullSnapshot();
  const double snapshotMs = msSince(t);
  const long rssLoaded = peakRssKb();
  std::size_t items = snapshot.added.size();

  // First tick after load is usually the most expensive (sensors, bindings).
  t = Clock::now();
  session->tick(0.0);
  (void)session->delta();
  const double firstTickMs = msSince(t);

  Cave cave;
  Stats volumes, visibility, caveFrame;
  Stats poseUs, tick, deltaMs, frame, pickMs, phaseCascade, phaseXform, phaseBounds, phasePost;
  std::size_t added = 0, removed = 0, xformUpd = 0, geomUpd = 0, matUpd = 0, picks = 0, hits = 0;
  std::array<std::size_t, rt::extract::kReplacementReasonCount> replacements{};
  const int pushesPerFrame = std::max(1, int(std::lround(o.trackerHz / o.frameHz)));
  const int total = o.frames + o.warmup;
  for (int f = 1; f <= total; ++f) {
    const double now = f / o.frameHz;
    const bool measured = f > o.warmup;
    // Tracker pushes between frames: the host writes the newest pose each time.
    rt::Mat4 head;
    auto tp = Clock::now();
    for (int k = pushesPerFrame - 1; k >= 0; --k) {
      const double ts = now - k / o.trackerHz;
      head = headPose(ts, walkPerSec);
      ctx.setViewerWorldPose(head);
      if (o.wand) {
        const float a = float(std::sin(ts * 0.9)) * 0.6f, b = float(std::cos(ts * 0.7)) * 0.4f;
        const rt::SFVec3f origin = head.transformPoint({0.2f, -0.4f, -0.3f});
        ctx.setPointer(rt::Ray{origin, rt::SFVec3f{a, b, -1.0f}});
      }
    }
    if (o.wand) {
      ctx.setPointerPresent(true);
      ctx.setPointerButton(o.pressEvery && std::fmod(now, 3.0) < 1.0);
    }
    const double pushMs = msSince(tp);

    double volumeMs = 0;
    if (o.cave) {
      const auto start = Clock::now();
      cave.submit(*session, head, walkPerSec * float(now));
      volumeMs = msSince(start);
    }

    sdk::X3DExecutionContext::TickTimings phases;
    auto tt = Clock::now();
    session->tick(now, &phases);
    const double tickMs = msSince(tt);
    tt = Clock::now();
    auto d = session->delta();
    const double dMs = msSince(tt);
    double pMs = 0, visibleMs = 0;
    if (o.cave) {
      tt = Clock::now();
      auto &extractor = session->extractor();
      cave.masks.resize(extractor.itemCount());
      extractor.visiblePlacements(cave.views, cave.masks);
      visibleMs = msSince(tt);
      if (f == 1) {
        std::cerr << "visible_items: [";
        for (std::size_t i = 0; i < Cave::count; ++i) {
          const auto count = std::count_if(cave.masks.begin(), cave.masks.end(),
                                           [i](auto mask) { return mask & (1u << i); });
          std::cerr << (i ? ", " : "") << count;
        }
        std::cerr << "]\n";
      }
      tt = Clock::now();
      const float x = Cave::side * (0.5f + 0.25f * float(std::sin(now * 2.3)));
      const float y = Cave::side * (0.5f + 0.2f * float(std::cos(now * 1.7)));
      const auto hit = session->pickPixel(0, x, y);
      pMs = msSince(tt);
      if (measured && hit.total) ++hits;
    } else if (o.pick && o.wand) {
      // The host's own query, as a wand-event handler issues it.
      tt = Clock::now();
      const float a = float(std::sin(now * 0.9)) * 0.6f, b = float(std::cos(now * 0.7)) * 0.4f;
      auto hit = ctx.pick(rt::Ray{head.transformPoint({0.2f, -0.4f, -0.3f}), rt::SFVec3f{a, b, -1.0f}});
      if (hit.hit) { ++hits; (void)session->pointingSensors(hit); }
      pMs = msSince(tt);
    }
    items = items + d.added.size() - d.removed.size();
    if (!measured) continue;
    poseUs.add(pushMs * 1000.0 / pushesPerFrame);
    tick.add(tickMs);
    deltaMs.add(dMs);
    frame.add(pushMs + volumeMs + tickMs + dMs);
    if (o.cave) {
      volumes.add(volumeMs);
      visibility.add(visibleMs);
      caveFrame.add(pushMs + volumeMs + tickMs + dMs + visibleMs + pMs);
    }
    if (o.cave || (o.pick && o.wand)) { pickMs.add(pMs); ++picks; }
    phaseCascade.add(phases.systemsAndCascadeMs);
    phasePost.add(phases.postCascadeMs);
    phaseXform.add(phases.transformsMs);
    phaseBounds.add(phases.boundsMs);
    added += d.added.size(); removed += d.removed.size();
    xformUpd += d.updatedTransform.size(); geomUpd += d.updatedGeometry.size();
    matUpd += d.updatedMaterial.size();
    if (d.replacement) ++replacements[static_cast<std::size_t>(*d.replacement)];
  }
  const double budget = 1000.0 / o.frameHz;
  std::printf("{\"file\":\"%s\",\"frames\":%d,\"hz\":%.1f,\"tracker_hz\":%.1f,\"walk_m\":%.2f,\n"
              " \"load\":{\"parse_ms\":%.2f,\"create_ms\":%.2f,\"snapshot_ms\":%.2f,\"first_tick_ms\":%.2f,"
              "\"items\":%zu,\"rss_parse_mb\":%.1f,\"rss_loaded_mb\":%.1f},\n",
              o.file.c_str(), o.frames, o.frameHz, o.trackerHz, o.walk, parseMs, createMs,
              snapshotMs, firstTickMs, snapshot.added.size(), rssParse / 1024.0, rssLoaded / 1024.0);
  std::printf(" \"frame_budget_ms\":%.3f,\n \"pose_push_us\":%s,\n \"tick_ms\":%s,\n \"delta_ms\":%s,\n"
              " \"tracker_to_feed_ms\":%s,\n \"host_pick_ms\":%s,\n",
              budget, poseUs.json().c_str(), tick.json().c_str(), deltaMs.json().c_str(),
              frame.json().c_str(), pickMs.json().c_str());
  if (o.cave)
    std::printf(" \"views\":%zu,\"view_volumes_ms\":%s,\"visible_placements_ms\":%s,\"cave_frame_ms\":%s,\n",
                Cave::count, volumes.json().c_str(), visibility.json().c_str(), caveFrame.json().c_str());
  std::printf(" \"phases_ms\":{\"systems_cascade\":%s,\"post_cascade\":%s,\"transforms\":%s,\"bounds\":%s},\n",
              phaseCascade.json().c_str(), phasePost.json().c_str(), phaseXform.json().c_str(),
              phaseBounds.json().c_str());
  std::string replacementCounts;
  for (std::size_t i = 0; i < replacements.size(); ++i) {
    if (!replacements[i]) continue;
    const auto reason = static_cast<rt::extract::ReplacementReason>(i);
    replacementCounts += (replacementCounts.empty() ? "\"" : ",\"") +
        std::string(rt::extract::replacementReasonName(reason)) + "\":" + std::to_string(replacements[i]);
  }
  std::printf(" \"delta_totals\":{\"added\":%zu,\"removed\":%zu,\"transform\":%zu,\"geometry\":%zu,"
              "\"material\":%zu},\n \"replacements\":{%s},\"pick_hits\":%zu,\"picks\":%zu,\"rss_end_mb\":%.1f}\n",
              added, removed, xformUpd, geomUpd, matUpd, replacementCounts.c_str(), hits, picks, peakRssKb() / 1024.0);
  return 0;
}

} // namespace

int main(int argc, char **argv) {
  return x3d::cli::runCommand("x3d_cave_bench",
                              [&] { return bench({argv + 1, argv + argc}); });
}
