// Forecast the effect of a podcast presence control at 48 kHz. Read the
// parameters the SDK sends to the host. No spoken material or audio device.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/extract.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

namespace {
// Evaluate the Audio EQ Cookbook peaking filter at a single frequency.
// Dividing numerator and denominator by exp(-i*w) gives the same real
// term in both. Their imaginary terms differ by the gain factor squared.
double responseDb(const audio::NodeParams &eq, double hz) {
  if (!eq.enabled)
    return 0;
  constexpr double radiansPerHz = 2 * std::numbers::pi / 48000;
  const double center = eq.frequency * std::exp2(eq.detune / 1200.0);
  if (eq.filterType != audio::FilterType::Peaking || !(eq.q > 0) ||
      !(center > 0 && center < 24000))
    throw std::runtime_error("invalid speech EQ");
  const double w = radiansPerHz * hz;
  const double w0 = radiansPerHz * center;
  const double real = std::cos(w) - std::cos(w0);
  const double imag = std::sin(w) * std::sin(w0) / (2 * eq.q);
  const double a = std::pow(10.0, eq.gain / 40.0);
  return 20 *
         std::log10(std::hypot(real, imag * a) / std::hypot(real, imag / a));
}
} // namespace

int main() try {
  constexpr auto preset = R"(<X3D profile="Full" version="4.0"><Scene>
    <AudioDestination>
      <BiquadFilter DEF="Presence" type="PEAKING" frequency="1500"
                    detune="1200" qualityFactor="2"/>
    </AudioDestination>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(preset, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);
  auto *band = doc.scene.defs.at("Presence").get();
  audio::NodeHandle handle = audio::kInvalidNodeHandle;
  audio::NodeParams eq;
  for (const auto &op : graph->creates) {
    if (op.kind == audio::NodeKind::Biquad) {
      handle = op.handle;
      eq = op.params;
    }
  }
  if (handle == audio::kInvalidNodeHandle)
    throw std::runtime_error("no presence control in graph");

  const auto check = [&](const char *mode, double expectedPeak,
                         double expectedSide) {
    const double peak = responseDb(eq, 3000);
    const double side = responseDb(eq, 1500);
    std::cout << mode << ", 3 kHz " << peak << " dB, 1.5 kHz " << side
              << " dB\n";
    if (!(std::abs(peak - expectedPeak) < 1e-5 &&
          std::abs(side - expectedSide) < 1e-5))
      throw std::runtime_error("unexpected gain in speech band");
  };
  // Gain defaults to 1. For this mode that means a 1 dB boost.
  check("Default", 1, 0.097284);
  const auto adjust = [&](double time, float db, bool enabled) {
    if (ctx.writeField(band, "gain", db) != sdk::FieldWriteResult::Ok ||
        ctx.writeField(band, "enabled", enabled) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("EQ update failed");
    graph->setParams.clear();
    ctx.tick(time);
    for (const auto &op : graph->setParams) {
      if (op.node != handle)
        continue;
      if (op.param == audio::Param::Gain)
        eq.gain = op.value;
      if (op.param == audio::Param::Enabled)
        eq.enabled = op.value != 0;
    }
  };
  adjust(0, 0, true);
  check("Flat", 0, 0);
  adjust(1, 6, true);
  check("Presence", 6, 0.616429);
  adjust(2, 6, false);
  check("Bypass", 0, 0);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Podcast filter failed: " << e.what() << '\n';
  return 1;
}
