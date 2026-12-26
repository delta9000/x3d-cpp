// Lay out a simulated harbor horn. Survey boats report the SDK's relative
// level, with the pier as the origin and the main fairway along +Z.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <SpatialSound direction="0 0 1" distanceModel="EXPONENTIAL"
      referenceDistance="10" maxDistance="40" rolloffFactor="2"
      coneInnerAngle="1.04719755" coneOuterAngle="2.09439510" coneOuterGain="0.2">
      <OscillatorSource frequency="200"/>
    </SpatialSound>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto sound = std::make_shared<audio::SoundSystem>(
      std::make_shared<audio::RecordingBackend>());
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);

  // At 45 degrees the linear cone multiplier is halfway between 1 and 0.2.
  // Range attenuation is inverse square, capped at the 40 m level.
  struct Boat {
    float x, z;
    double level;
  };
  const Boat boats[] = {{0, 5, 1},    {0, 20, .25},    {10, 10, .30},
                        {20, 0, .05}, {0, -40, .0125}, {0, -80, .0125}};
  int covered = 0;
  double now = 0;
  for (const Boat &boat : boats) {
    if (!ctx.setViewerWorldPose(sdk::Mat4::translation({boat.x, 0, boat.z})))
      return 1;
    ctx.tick(now++);
    const auto &voice = sound->voices().at(0);
    std::cout << "Boat (" << boat.x << ", " << boat.z << ") m, relative level "
              << voice.level << '\n';
    if (!voice.playing || !(std::abs(voice.level - boat.level) < 1e-6))
      return 1;
    covered += voice.level >= .1;
  }
  std::cout << covered << " boats above the -20 dB coverage threshold\n";
  return covered == 3 ? 0 : 1;
}
