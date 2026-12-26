// Bound optical chopper distortion before using the synthetic reference
// in a lock-in photometer. The custom profile has two stray harmonics.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/PeriodicWave.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<AudioDestination><OscillatorSource frequency="90">
 <PeriodicWave DEF="Aperture" type="CUSTOM" enabled="false" description="Chopper disk"
    optionsReal="0 0 .03 0" optionsImag="0 1 0 .04">
 <MetadataDouble containerField="metadata" name="limit" reference="urn:photometer:thd-percent" value="4"/>
 </PeriodicWave>
</OscillatorSource></AudioDestination></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &disk =
      dynamic_cast<x3d::nodes::PeriodicWave &>(*doc.scene.defs.at("Aperture"));
  auto limit =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*disk.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  auto log = std::make_shared<audio::RecordingBackend>();
  audio::SoundSystem system(log);
  system.attach(doc.scene.rootNodes.at(0).get(), ctx);
  const auto &ideal = log->creates.back();
  if (ideal.kind != audio::NodeKind::Oscillator ||
      ideal.params.waveform != audio::Waveform::Sine)
    return 1;
  disk.setEnabled(true);
  system.update(0, ctx);
  system.update(1, ctx);
  if (log->waveforms.size() != 1)
    return 1;
  const auto &p = log->waveforms.at(0).params;
  if (p.waveform != audio::Waveform::Custom)
    return 1;
  auto power = [&](size_t k) {
    const double x = p.optionsImag.at(k), y = p.optionsReal.at(k);
    return x * x + y * y;
  };
  double stray = 0;
  for (size_t k = 2; k < p.optionsReal.size(); ++k)
    stray += power(k);
  double thd = 100 * std::sqrt(stray / power(1));
  std::cout << disk.getDescription() << ", " << thd << "% distortion, limit "
            << limit << "%\n";
  return std::abs(thd - 5) < 1e-5 && thd > limit ? 0 : 1;
}
