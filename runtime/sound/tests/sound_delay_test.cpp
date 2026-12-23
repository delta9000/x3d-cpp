// §16.4.6 Delay: impulse timing, clamping, and disabled passthrough.
#include "doctest/doctest.h"
#include "AudioBackend.hpp"
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "dsp/BuiltinDspBackend.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/Delay.hpp"
#include "x3d/nodes/OscillatorSource.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

// Build Destination <- Delay <- Buffer(impulse) directly on the backend and
// render it. The impulse is a 1.0 at samples[0] of a long buffer (no wrap over
// the render window).
static void renderImpulse(const std::shared_ptr<BuiltinDspBackend> &dsp,
                          float delayTime, float maxDelayTime, bool enabled,
                          int frames, float sr, std::vector<float> &out) {
  NodeParams bp;
  bp.samples.assign(1024, 0.0f);
  bp.samples[0] = 1.0f;
  bp.sampleRate = sr;
  bp.gain = 1.0f;
  NodeHandle hBuf = dsp->createNode(NodeKind::Buffer, bp);
  dsp->setParam(hBuf, Param::PlaybackState, 1.0f);  // start playing

  NodeParams dp;
  dp.delayTime = delayTime;
  dp.maxDelayTime = maxDelayTime;
  dp.enabled = enabled;
  NodeHandle hDelay = dsp->createNode(NodeKind::Delay, dp);

  NodeParams destP;
  NodeHandle hDest = dsp->createNode(NodeKind::Destination, destP);

  dsp->connect(hDelay, hBuf);   // buffer feeds into delay
  dsp->connect(hDest, hDelay);  // delay feeds into destination
  dsp->render(hDest, frames, sr, out);
}

// Index of the largest |sample| in `buf`.
static std::size_t peakIndex(const std::vector<float> &buf) {
  std::size_t best = 0;
  for (std::size_t i = 1; i < buf.size(); ++i)
    if (std::fabs(buf[i]) > std::fabs(buf[best])) best = i;
  return best;
}

constexpr float kSR = 48000.0f;

TEST_CASE("SoundSystem builds and wires a Delay node") {
  // (a) recording tier: SoundSystem builds + wires a Delay node.
  auto osc = std::make_shared<OscillatorSource>();
  auto delay = std::make_shared<Delay>();
  delay->setDelayTime(0.25);
  delay->setMaxDelayTime(0.5);
  delay->setChildren(MFNode{std::static_pointer_cast<X3DNode>(osc)});
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(MFNode{std::static_pointer_cast<X3DNode>(delay)});

  auto rec = std::make_shared<RecordingBackend>();
  SoundSystem sys(rec);
  X3DExecutionContext ctx;
  sys.attach(dest.get(), ctx);

  CHECK_MESSAGE((rec->creates.size() == 3), "3 nodes created (dest/delay/osc)");
  CHECK_MESSAGE((rec->connects.size() == 2), "2 connections (osc->delay, delay->dest)");
  CHECK_MESSAGE((sys.nodeCount() == 3), "SoundSystem mapped 3 nodes");

  NodeHandle hDelay = 0;
  NodeParams delayP;
  bool foundDelay = false;
  for (auto &cr : rec->creates) {
    if (cr.kind == NodeKind::Delay) {
      foundDelay = true;
      hDelay = cr.handle;
      delayP = cr.params;
    }
  }
  CHECK_MESSAGE((foundDelay), "a NodeKind::Delay node was created");
  CHECK_MESSAGE((std::fabs(delayP.delayTime - 0.25f) < 1e-6f), "delayTime read = 0.25");
  CHECK_MESSAGE((std::fabs(delayP.maxDelayTime - 0.5f) < 1e-6f), "maxDelayTime read = 0.5");
  CHECK_MESSAGE((delayP.enabled), "enabled read = true");

  // update() re-reads the (possibly route-animated) fields -> setParam.
  delay->setDelayTime(0.125);
  sys.update(0.0, ctx);
  bool pushedDelay = false;
  for (auto &sp : rec->setParams)
    if (sp.node == hDelay && sp.param == Param::DelayTime) {
      pushedDelay = std::fabs(sp.value - 0.125f) < 1e-6f;
    }
  CHECK_MESSAGE((pushedDelay), "update() pushes Param::DelayTime = 0.125");

  std::fprintf(stderr, "[recording] Delay built + wired, 3 nodes, 2 edges\n");
}

TEST_CASE("an impulse comes out delayTime later") {
  // (b) DSP tier: impulse in -> impulse out delayTime later.
  const int frames = 256;
  const int delaySamples = 100;
  auto dsp = std::make_shared<BuiltinDspBackend>();
  std::vector<float> out;
  renderImpulse(dsp, static_cast<float>(delaySamples) / kSR, 0.01f, true,
                frames, kSR, out);

  CHECK_MESSAGE((out.size() == static_cast<std::size_t>(frames)), "rendered `frames`");
  CHECK_MESSAGE((std::fabs(out[0]) < 1e-6f), "no output before the delay elapses");
  CHECK_MESSAGE((std::fabs(out[delaySamples]) > 0.99f), "impulse appears at the delay");
  CHECK_MESSAGE((peakIndex(out) == static_cast<std::size_t>(delaySamples)),
                "the delayed impulse is at sample delaySamples");
  // Exactly one non-zero sample (a pure delay adds no smearing). Tolerance
  // 1e-4 absorbs the float rounding of delayTime -> sample count.
  int nonzero = 0;
  for (float v : out) if (std::fabs(v) > 1e-4f) ++nonzero;
  CHECK_MESSAGE((nonzero == 1), "impulse out is a single sample");
  std::fprintf(stderr, "[dsp] delay %d samples -> peak at %zu\n",
               delaySamples, peakIndex(out));
}

TEST_CASE("Changing Delay time reads existing history at either sample rate") {
  for (const int sampleRate : {32000, 48000}) {
    CAPTURE(sampleRate);
    BuiltinDspBackend dsp;
    NodeParams input;
    input.sampleRate = static_cast<float>(sampleRate);
    input.samples.assign(1024, 0.0f);
    input.samples.front() = 1.0f;
    const auto source = dsp.createNode(NodeKind::Buffer, input);
    dsp.setParam(source, Param::PlaybackState, 1.0f);

    NodeParams delayParams;
    delayParams.delayTime = 1.0f / 32.0f;
    delayParams.maxDelayTime = 1.0f / 16.0f;
    const auto delay = dsp.createNode(NodeKind::Delay, delayParams);
    dsp.connect(delay, source);
    const int warmup = 128;
    std::vector<float> out;
    dsp.render(delay, warmup, input.sampleRate, out);
    CHECK(out == std::vector<float>(warmup, 0.0f));

    dsp.setParam(delay, Param::DelayTime, 1.0f / 64.0f);
    const int peak = sampleRate / 64 - warmup;
    dsp.render(delay, peak + 2, input.sampleRate, out);
    auto expected = std::vector<float>(peak + 2, 0.0f);
    expected[peak] = 1.0f;
    CHECK(out == expected);
  }
}

TEST_CASE("delayTime clamps to maxDelayTime") {
  // (c) clamp: delayTime > maxDelayTime clamps to maxDelayTime.
  const int frames = 128;
  const int maxSamples = 48;  // maxDelayTime = 0.001 s * 48000
  auto dsp = std::make_shared<BuiltinDspBackend>();
  std::vector<float> out;
  renderImpulse(dsp, /*delayTime=*/0.5f, /*maxDelayTime=*/0.001f, true,
                frames, kSR, out);
  CHECK_MESSAGE((peakIndex(out) == static_cast<std::size_t>(maxSamples)),
                "delayTime > maxDelayTime clamps to maxDelayTime");
  CHECK_MESSAGE((std::fabs(out[maxSamples]) > 0.99f), "clamped impulse at maxDelayTime");
  std::fprintf(stderr, "[dsp] clamp 0.5s -> peak at %zu (max=%d)\n",
               peakIndex(out), maxSamples);
}

TEST_CASE("enabled=false passes the input through") {
//   (d) enabled=false passes the input through unchanged.
  const int frames = 64;
  auto dsp = std::make_shared<BuiltinDspBackend>();
  std::vector<float> out;
  renderImpulse(dsp, /*delayTime=*/100.0f / kSR, /*maxDelayTime=*/0.01f,
                /*enabled=*/false, frames, kSR, out);
  CHECK_MESSAGE((std::fabs(out[0] - 1.0f) < 1e-6f),
                "disabled Delay passes the impulse straight through");
  CHECK_MESSAGE((peakIndex(out) == 0), "no delay applied while disabled");
  std::fprintf(stderr, "[dsp] enabled=false passthrough peak at %zu\n",
               peakIndex(out));
}

TEST_CASE("Delay applies gain and caps maxDelayTime like Web Audio") {
  auto dsp = std::make_shared<BuiltinDspBackend>();
  NodeParams bp;
  bp.samples.assign(1024, 0.0f);
  bp.samples[0] = 1.0f;
  bp.sampleRate = kSR;
  NodeHandle hBuf = dsp->createNode(NodeKind::Buffer, bp);
  dsp->setParam(hBuf, Param::PlaybackState, 1.0f);
  NodeParams dp;
  dp.delayTime = 0.001f;   // 48 samples
  dp.maxDelayTime = 1e9f;  // would be a 4.8e13-sample ring without the cap
  dp.gain = 0.5f;
  NodeHandle hDelay = dsp->createNode(NodeKind::Delay, dp);
  dsp->connect(hDelay, hBuf);
  std::vector<float> out;
  dsp->render(hDelay, 256, kSR, out);
  REQUIRE(out.size() == 256);
  CHECK(peakIndex(out) == 48);
  CHECK(out[48] == doctest::Approx(0.5f));
}

TEST_CASE("Delay keeps the signal exact across blocks of every size") {
  // Noise that differs in every sample, in two channels.
  constexpr std::size_t frames = 4000;
  constexpr float rate = 32768.0f; // whole delays in samples are exact in seconds
  NodeParams bp;
  bp.sampleChannels = 2;
  bp.sampleRate = rate;
  bp.samples.resize(2 * frames); // one plane per channel
  std::vector<float> sent;       // interleaved
  std::uint32_t state = 1;
  for (std::size_t i = 0; i < 2 * frames; ++i) {
    state = state * 1664525u + 1013904223u;
    sent.push_back(static_cast<float>(state >> 8) / 16777216.0f);
    bp.samples[(i % 2) * frames + i / 2] = sent.back();
  }
  for (const std::size_t delay : {std::size_t{0}, std::size_t{1}, std::size_t{700}, std::size_t{1000}}) {
    for (const std::size_t capacity : {std::size_t{1000}, std::size_t{100000}}) {
      CAPTURE(delay);
      CAPTURE(capacity);
      BuiltinDspBackend dsp;
      const auto source = dsp.createNode(NodeKind::Buffer, bp);
      dsp.setParam(source, Param::PlaybackState, 1.0f);
      NodeParams dp;
      dp.delayTime = static_cast<float>(delay) / rate;
      dp.maxDelayTime = static_cast<float>(capacity) / rate;
      const auto node = dsp.createNode(NodeKind::Delay, dp);
      dsp.connect(node, source);
      std::vector<float> heard, block;
      for (const int size : {1, 2, 3, 128, 1, 900, 64, 1500, 1, 700, 700}) {
        dsp.renderStereo(node, size, rate, block);
        heard.insert(heard.end(), block.begin(), block.end());
      }
      REQUIRE(heard.size() == 2 * frames);
      double worst = 0.0;
      for (std::size_t i = 0; i < heard.size(); ++i)
        worst = std::max(worst, std::abs(double(heard[i]) - (i < 2 * delay ? 0.0 : sent[i - 2 * delay])));
      CHECK(worst < 1e-6);
    }
  }
}
