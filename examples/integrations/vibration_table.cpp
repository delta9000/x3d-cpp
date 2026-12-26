// Calibrate a shaker table at four crank angles. The recording backend
// exposes the drive specification without starting a motor or rendering audio.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/extract.hpp"
#include "x3d/nodes/PeriodicWave.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

namespace {
// This fixture uses positive cosine terms only. They align at zero degrees,
// so the sum of their weights is the normalizing peak. Skip the DC bin.
double strokeMm(const audio::NodeParams &drive, const audio::NodeParams &shaper,
                double degrees) {
  double demand = 0, peak = 0;
  for (std::size_t k = 1; k < drive.optionsReal.size(); ++k) {
    const double weight = drive.optionsReal[k];
    if (weight < 0 || drive.optionsImag.at(k) != 0)
      throw std::runtime_error("fixture requires nonnegative cosine terms");
    peak += weight;
    demand += weight * std::cos(k * degrees * std::numbers::pi / 180);
  }
  const auto &curve = shaper.curve;
  if (!(peak > 0) || curve.size() < 2)
    throw std::runtime_error("missing drive or calibration points");
  const double x = std::clamp(drive.gain * demand / peak, -1.0, 1.0);
  const double pos = (1 + x) * (curve.size() - 1) / 2;
  const auto i = std::min(static_cast<std::size_t>(pos), curve.size() - 2);
  constexpr double fullScaleMm = 4;
  return fullScaleMm * shaper.gain * std::lerp(curve[i], curve[i + 1], pos - i);
}
} // namespace

int main() try {
  constexpr auto fixture = R"(<X3D profile="Full" version="4.1"><Scene>
    <AudioDestination>
      <WaveShaper gain="0.8" curve="-1 -0.75 0 0.75 1">
        <OscillatorSource frequency="5" gain="0.75">
          <PeriodicWave DEF="Cam" type="CUSTOM"
            optionsReal="0 3 1" optionsImag="0 0"/>
        </OscillatorSource>
      </WaveShaper>
    </AudioDestination>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(fixture, sdk::Encoding::XML);
  // A second harmonic was added to only one column of the calibration sheet.
  std::string previous(fixture);
  previous.replace(previous.find("4.1"), 3, "4.0");
  const auto mismatches = [](const sdk::X3DDocument &scene) {
    const auto issues = sdk::validate(scene).diagnostics;
    return std::ranges::count_if(issues, [](const auto &d) {
      return d.category == sdk::DiagnosticCategory::Range &&
             d.message.starts_with("PeriodicWave CUSTOM");
    });
  };
  const auto earlier =
      mismatches(sdk::parseDocument(previous, sdk::Encoding::XML));
  std::cout << "Coefficient length errors in 4.1 " << mismatches(doc)
            << ", in 4.0 " << earlier << '\n';
  if (earlier != 1)
    throw std::runtime_error("missing length diagnostic in 4.0");
  // Check the pair directly even when the document passes validation.
  auto &cam =
      dynamic_cast<x3d::nodes::PeriodicWave &>(*doc.scene.defs.at("Cam"));
  auto sineTerms = cam.getOptionsImag();
  sineTerms.resize(cam.getOptionsReal().size(), 0);
  cam.setOptionsImag(sineTerms);
  if (!sdk::validate(doc).valid())
    throw std::runtime_error("repaired calibration failed validation");

  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  auto graph = std::make_shared<audio::RecordingBackend>();
  audio::SoundSystem sound(graph);
  sound.attach(doc.scene.rootNodes.at(0).get(), ctx);
  const auto parameters =
      [&](audio::NodeKind kind) -> const audio::NodeParams & {
    for (const auto &op : graph->creates)
      if (op.kind == kind)
        return op.params;
    throw std::runtime_error("incomplete drive graph");
  };
  const auto &drive = parameters(audio::NodeKind::Oscillator);
  const auto &shaper = parameters(audio::NodeKind::WaveShaper);
  if (drive.waveform != audio::Waveform::Custom || drive.frequency != 5 ||
      drive.optionsImag != sineTerms || shaper.oversample != 1)
    throw std::runtime_error("unexpected drive configuration");

  // Before shaping, the four demands are 3/4, -3/16, -3/8 and -3/16.
  constexpr double gaugeMm[] = {2.8, -0.9, -1.8, -0.9};
  for (int angle = 0; angle < 360; angle += 90) {
    const double stroke = strokeMm(drive, shaper, angle);
    std::cout << angle << " degrees, " << stroke << " mm\n";
    if (!(std::abs(stroke - gaugeMm[angle / 90]) < 1e-5))
      throw std::runtime_error("stroke disagrees with dial gauge");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Shaker calibration failed: " << e.what() << '\n';
  return 1;
}
