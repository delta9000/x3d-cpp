// sound_dynamics_compressor_test.cpp — the §16.4.11 DynamicsCompressor.
// in two tiers following sound_system_test.cpp:
// (a) recording tier: a §16 Oscillator -> DynamicsCompressor -> AudioDestination
//       scene -> SoundSystem.attach(RecordingBackend) -> assert the compressor
//       subtree is built (3 nodes, 2 child->parent connections), not skipped.
//   (b) DSP tier: a constant PCM input gives an exact settled gain based on
//       gain_dB = (1/ratio - 1) * (level_dB - threshold) at a hard knee.
//
//   (c) SoundSystem end-to-end: a sine (the §16 mapping's only waveform) through
//       the same compressor is compressed to roughly the peak-level ratio law.

#include "doctest/doctest.h"
#include "AudioBackend.hpp"
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "SoundTimeSystem.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "tests/dsp_metrics.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DScene.hpp"

#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/DynamicsCompressor.hpp"
#include "x3d/nodes/OscillatorSource.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::rms;

constexpr float kSR = 48000.0f;
constexpr int kFrames = 4096;

// Build §16 AudioDestination <- DynamicsCompressor <- OscillatorSource.
// children = inputs. Returns the nodes so a tier can mutate/rerender.
struct CompChain {
  std::shared_ptr<OscillatorSource> osc;
  std::shared_ptr<DynamicsCompressor> comp;
  std::shared_ptr<AudioDestination> dest;
};

static CompChain buildCompChain(float oscAmp, float threshold, float knee,
                                float ratio) {
  CompChain c;
  c.osc = std::make_shared<OscillatorSource>();
  c.osc->setFrequency(440.0f);
  c.osc->setGain(oscAmp);

  c.comp = std::make_shared<DynamicsCompressor>();
  c.comp->setThreshold(threshold);
  c.comp->setKnee(knee);
  c.comp->setRatio(ratio);
  c.comp->setChildren(MFNode{std::static_pointer_cast<X3DNode>(c.osc)});

  c.dest = std::make_shared<AudioDestination>();
  c.dest->setChildren(MFNode{std::static_pointer_cast<X3DNode>(c.comp)});
  return c;
}

// Render constant PCM -> Compressor -> Destination directly on the backend.
static std::vector<float> renderDirect(float oscAmp, float threshold,
                                       bool enabled) {
  BuiltinDspBackend dsp;
  NodeParams op;
  op.samples = {oscAmp};
  op.sampleRate = kSR;
  const NodeHandle source = dsp.createNode(NodeKind::Buffer, op);
  dsp.setParam(source, Param::PlaybackState, 1.0f);
  NodeParams cp;
  cp.threshold = threshold;
  cp.knee = 0.0f;
  cp.ratio = 12.0f;
  cp.enabled = enabled;
  const NodeHandle hCmp = dsp.createNode(NodeKind::Compressor, cp);
  const NodeHandle hDst = dsp.createNode(NodeKind::Destination, NodeParams{});
  dsp.connect(hCmp, source);
  dsp.connect(hDst, hCmp);

  std::vector<float> buf;
  dsp.render(hDst, kFrames, kSR, buf);
  return buf;
}

TEST_CASE("DynamicsCompressor enforces the documented threshold and ratio domains") {
  DynamicsCompressor node;
  CHECK(node.getThreshold() == -24.0f);
  CHECK(node.getRatio() == 12.0f);
  CHECK_NOTHROW(node.setThreshold(-100.0f));
  CHECK_NOTHROW(node.setRatio(1.0f));
  CHECK_NOTHROW(node.setThreshold(0.0f));
  CHECK_NOTHROW(node.setRatio(20.0f));
  CHECK_THROWS_AS(node.setThreshold(-101.0f), std::out_of_range);
  CHECK_THROWS_AS(node.setThreshold(1.0f), std::out_of_range);
  CHECK_THROWS_AS(node.setRatio(0.0f), std::out_of_range);
  CHECK_THROWS_AS(node.setRatio(21.0f), std::out_of_range);
  CHECK(node.getThreshold() == 0.0f);
  CHECK(node.getRatio() == 20.0f);

  const auto doc = x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>"
      "<DynamicsCompressor threshold='-100' ratio='1'/>"
      "<DynamicsCompressor threshold='0' ratio='20'/>"
      "<DynamicsCompressor DEF='Below' threshold='-101' ratio='0'/>"
      "<DynamicsCompressor DEF='Above' threshold='1' ratio='21'/>"
      "</Scene></X3D>");
  REQUIRE(doc.rangeWarnings.size() == 4);
  for (const auto &warning : doc.rangeWarnings) {
    CHECK(warning.nodeType == "DynamicsCompressor");
  }
  for (const auto *name : {"Below", "Above"}) {
    for (const auto *field : {"threshold", "ratio"}) {
      CHECK(std::count_if(doc.rangeWarnings.begin(), doc.rangeWarnings.end(),
                          [&](const auto &d) { return d.defName == name && d.fieldName == field; }) == 1);
    }
  }
}

TEST_CASE("DynamicsCompressor uses boundary values in live PCM processing") {
  CompChain c = buildCompChain(1.0f, -100.0f, 0.0f, 20.0f);
  c.osc->setFrequency(kSR / 4.0f);
  c.comp->setAttack(0.0);
  c.comp->setRelease(0.0);

  auto sound = std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());
  auto clock = std::make_shared<SoundTimeSystem>();
  Scene scene;
  scene.rootNodes.push_back(c.dest);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  sound->attach(c.dest.get(), ctx);
  clock->attach(c.osc.get(), ctx);
  clock->attach(c.comp.get(), ctx);
  ctx.addSystem(clock);
  ctx.addSystem(sound);
  ctx.tick(0.0);

  auto peakDb = [&] {
    std::vector<float> out;
    sound->render(4, kSR, out);
    REQUIRE(out.size() == 4);
    return 20.0 * std::log10(std::abs(out[1]));
  };
  CHECK(peakDb() == doctest::Approx(-95.0));

  REQUIRE(ctx.postEvent(c.comp.get(), "set_ratio", SFFloat{1}) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  CHECK(peakDb() == doctest::Approx(0.0));

  REQUIRE(ctx.postEvent(c.comp.get(), "set_ratio", SFFloat{20}) == FieldWriteResult::Ok);
  REQUIRE(ctx.postEvent(c.comp.get(), "set_threshold", SFFloat{0}) == FieldWriteResult::Ok);
  ctx.tick(2.0);
  CHECK(peakDb() == doctest::Approx(0.0));
}

TEST_CASE("the compressor subtree is recorded") {
  // (a) recording tier: the compressor and its subtree are built.
  CompChain c = buildCompChain(0.5f, -12.0f, 0.0f, 12.0f);
  auto rec = std::make_shared<RecordingBackend>();
  SoundSystem sys(rec);
  X3DExecutionContext ctx;
  sys.attach(c.dest.get(), ctx);

  CHECK_MESSAGE((rec->creates.size() == 3), "3 nodes created (osc/compressor/dest)");
  CHECK_MESSAGE((rec->connects.size() == 2), "2 connections (the chain edges)");
  CHECK_MESSAGE((sys.nodeCount() == 3), "SoundSystem mapped the compressor subtree");
  std::fprintf(stderr, "[recording] %zu nodes, %zu edges\n",
               rec->creates.size(), rec->connects.size());
}

TEST_CASE("a below-threshold signal passes unchanged") {
  // (b) DSP: a below-threshold signal passes ~unchanged.
  // A constant sample of 0.1 sits at -20 dB, below the -12 dB threshold:
  // the gain computer stays at unity, so the RMS is untouched.
  const std::vector<float> buf = renderDirect(0.1f, -12.0f, true);
  CHECK_MESSAGE((buf.size() == static_cast<std::size_t>(kFrames)), "rendered kFrames");
  const double r = rms(buf);
  std::fprintf(stderr, "[dsp below] RMS=%.4f (expect ~0.1)\n", r);
  CHECK_MESSAGE((std::fabs(r - 0.1) < 0.002), "below-threshold signal passes unchanged");
}

TEST_CASE("a steady above-threshold signal settles at the ratio law") {
  // (b2) DSP: a steady above-threshold signal settles at the ratio law.
  // Constant |x| = 0.5 (-6.02 dB) against the -12 dB threshold: after the
  // attack settles, the applied gain is (1/12 - 1) * 5.98 dB = -5.48 dB
  // (0.532 linear), i.e. the level rides at threshold + (level-thr)/ratio.
  const double expected =
      0.5 * std::pow(10.0, (1.0 / 12.0 - 1.0) *
                                (20.0 * std::log10(0.5) + 12.0) / 20.0);
  const std::vector<float> buf = renderDirect(0.5f, -12.0f, true);
  // Skip the first 1024 samples (the attack ramp) before measuring.
  const std::vector<float> tail(buf.begin() + 1024, buf.end());
  const double r = rms(tail);
  std::fprintf(stderr, "[dsp above] tail RMS=%.4f (expect ~%.4f)\n", r,
               expected);
  CHECK_MESSAGE((r < 0.4 && r > 0.15), "above-threshold signal is compressed");
  CHECK_MESSAGE((std::fabs(r - expected) < 0.03),
                ("settled level matches threshold + (level - threshold)/ratio"));
}

TEST_CASE("DynamicsCompressor soft knee starts at threshold and joins the ratio slope") {
  constexpr float threshold = -24.0f;
  struct Probe { int over; double reduction; };
  for (const Probe probe : {Probe{-3, 0.0}, {0, 0.0}, {6, -0.75}, {12, -3.0}, {18, -6.0}}) {
    CAPTURE(probe.over);
    BuiltinDspBackend dsp;
    const float input = std::pow(10.0f, (threshold + probe.over) / 20.0f);
    NodeParams bp;
    bp.samples = {input};
    bp.sampleRate = kSR;
    const auto buffer = dsp.createNode(NodeKind::Buffer, bp);
    dsp.setParam(buffer, Param::PlaybackState, 1.0f);
    NodeParams cp;
    cp.threshold = threshold;
    cp.knee = 12.0f;
    cp.ratio = 2.0f;
    cp.attack = 0.0f;
    const auto compressor = dsp.createNode(NodeKind::Compressor, cp);
    dsp.connect(compressor, buffer);

    std::vector<float> out;
    dsp.render(compressor, 1, kSR, out);
    REQUIRE(out.size() == 1);
    CHECK(20.0 * std::log10(out[0] / input) == doctest::Approx(probe.reduction).epsilon(1e-5));
  }
}

TEST_CASE("DynamicsCompressor attack and release move ten decibels in their stated times") {
  for (const float sampleRate : {32000.0f, 48000.0f}) {
    CAPTURE(sampleRate);
    BuiltinDspBackend dsp;
    NodeParams bp;
    bp.samples = {1.0f};
    bp.sampleRate = sampleRate;
    const auto buffer = dsp.createNode(NodeKind::Buffer, bp);
    dsp.setParam(buffer, Param::PlaybackState, 1.0f);
    NodeParams cp;
    cp.threshold = -40.0f;
    cp.knee = 0.0f;
    cp.ratio = 2.0f;
    cp.attack = 0.01f;
    cp.release = 0.02f;
    const auto compressor = dsp.createNode(NodeKind::Compressor, cp);
    dsp.connect(compressor, buffer);

    const int attackFrames = static_cast<int>(std::lround(cp.attack * sampleRate));
    const int releaseFrames = static_cast<int>(std::lround(cp.release * sampleRate));
    std::vector<float> out;
    dsp.render(compressor, attackFrames, sampleRate, out);
    REQUIRE(out.size() == static_cast<std::size_t>(attackFrames));
    CHECK(20.0 * std::log10(out.back()) == doctest::Approx(-10.0));
    dsp.render(compressor, attackFrames, sampleRate, out);
    CHECK(20.0 * std::log10(out.back()) == doctest::Approx(-20.0));

    dsp.setParam(buffer, Param::Gain, 0.001f);
    dsp.render(compressor, releaseFrames, sampleRate, out);
    CHECK(20.0 * std::log10(out.back() / 0.001f) == doctest::Approx(-10.0));
    dsp.setParam(buffer, Param::Gain, 0.0f);
    dsp.render(compressor, 1, sampleRate, out);
    CHECK(out == std::vector<float>{0.0f});
    const auto meter = dsp.measurements(compressor).reduction;
    REQUIRE(meter);
    CHECK(*meter == 0.0f);
  }
}

TEST_CASE("enabled=false passes the input through") {
  // (b3) DSP: enabled=false passes the input through unchanged.
  const std::vector<float> buf = renderDirect(0.5f, -12.0f, false);
  const double r = rms(buf);
  std::fprintf(stderr, "[dsp disabled] RMS=%.4f (expect ~0.5)\n", r);
  CHECK_MESSAGE((std::fabs(r - 0.5) < 0.005), "disabled compressor passes through");
}

TEST_CASE("a sine runs end to end through SoundSystem") {
  // (c) SoundSystem end-to-end: a sine through the full §16 path.
  CompChain c = buildCompChain(0.5f, -12.0f, 0.0f, 12.0f);
  auto dsp = std::make_shared<BuiltinDspBackend>();
  auto sys = std::make_shared<SoundSystem>(dsp);
  auto clock = std::make_shared<SoundTimeSystem>();

  Scene scene;
  scene.rootNodes.push_back(std::static_pointer_cast<X3DNode>(c.dest));
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  sys->attach(c.dest.get(), ctx);
  clock->attach(c.osc.get(), ctx);
  clock->attach(c.comp.get(), ctx);
  ctx.addSystem(clock);
  ctx.addSystem(sys);

  // The tick path: SoundTimeSystem activates the compressor (§8.2.4), the
  // cascade delivers isActive, and SoundSystem::update pushes the fields +
  // PlaybackState. The compressor must stay audible through the lifecycle,
  // not be gated to silence.
  ctx.tick(0.0);
  ctx.tick(0.5);

  std::vector<float> buf;
  sys->render(kFrames, kSR, buf);
  // Peak-level ratio law for a 0.5 sine: -6.02 dB is 5.98 dB over the -12 dB
  // threshold -> gain 0.532 -> RMS 0.3536 * 0.532 = 0.188. The gain
  // envelope responds to the changing level of the sine, so allow a band
  // around the steady peak-level estimate.
  const std::vector<float> tail(buf.begin() + 1024, buf.end());
  const double r = rms(tail);
  std::fprintf(stderr, "[dsp sys sine] tail RMS=%.4f (peak-law ~0.188)\n", r);
  CHECK_MESSAGE((r > 0.12 && r < 0.25), "SoundSystem-built compressor compresses");
}
