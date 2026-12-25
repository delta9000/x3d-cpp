// Measure a lecture hall loudspeaker's X3D coverage with a 1 kHz test tone.
// Levels are relative to the unattenuated signal. No room reflections or SPL
// calibration are assumed, and no audio device is opened.
#include "SoundSystem.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "x3d/extract.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr char hall[] = R"(<X3D profile="Full" version="4.1">
  <Scene>
    <Sound direction="0 0 1" spatialize="false"
           minFront="3" maxFront="15" minBack="1" maxBack="5">
      <OscillatorSource frequency="1000"/>
    </Sound>
  </Scene>
</X3D>)";

struct Station {
  const char *name;
  x3d::core::SFVec3f metres;
  std::optional<double> expectedDb; // No level outside the outer ellipsoid.
};

// Along each ray the model loses 20 dB between the inner and outer
// ellipsoids. On the side axis their radii are 2FB/(F+B) = 1.5 and 7.5 m.
constexpr Station stations[] = {
    {"Front row", {0, 0, 3}, 0},       {"Centre row", {0, 0, 9}, -10},
    {"Back row", {0, 0, 15}, -20},     {"Side aisle", {4.5f, 0, 0}, -10},
    {"Behind stage", {0, 0, -3}, -10}, {"Green room", {0, 0, -6}, std::nullopt},
    {"Return to hall", {0, 0, 6}, -5},
};
} // namespace

int main() try {
  auto doc = sdk::parseDocument(hall, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto sound = std::make_shared<x3d::runtime::SoundSystem>(
      std::make_shared<x3d::runtime::BuiltinDspBackend>());
  for (const auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);

  constexpr int frames = 480; // Ten complete cycles at 48 kHz.
  constexpr float rate = 48000;
  std::vector<float> pcm;
  double now = 0;
  std::cout << std::fixed << std::setprecision(2);
  for (const auto &station : stations) {
    if (!ctx.setViewerWorldPose(sdk::Mat4::translation(station.metres))) {
      std::cerr << "Invalid listener pose at " << station.name << '\n';
      return 1;
    }
    ctx.tick(now);
    now += frames / double(rate);
    sound->renderStereo(frames, rate, pcm);
    if (pcm.size() != 2 * frames) {
      std::cerr << "Incomplete stereo block at " << station.name << '\n';
      return 1;
    }

    // With panning disabled, the two channels share the sine's mean
    // square of 0.5 equally. Compare their combined power with that value.
    double energy = 0;
    for (double sample : pcm)
      energy += sample * sample;
    const double power = energy / frames;
    std::cout << station.name << "  ";
    if (!station.expectedDb) {
      if (power != 0) {
        std::cerr << "Expected silence at " << station.name << '\n';
        return 1;
      }
      std::cout << "silent\n";
      continue;
    }
    const double db = 10 * std::log10(power / 0.5);
    // Suppress negative zero at display precision. Check the unrounded level.
    std::cout << (std::abs(db) < 0.005 ? 0.0 : db) << " dB\n";
    if (!std::isfinite(db) || std::abs(db - *station.expectedDb) > 0.01) {
      std::cerr << "Expected " << *station.expectedDb << " dB at "
                << station.name << ", measured " << db << " dB\n";
      return 1;
    }
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Acoustic measurement failed: " << e.what() << '\n';
  return 1;
}
