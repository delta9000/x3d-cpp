// Integrate a mock nozzle's flow pulse. Substitute a synthetic trace for
// the inline factory profile, then let the timed calibration window expire.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
#include <numeric>
#include <string>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<AudioDestination><BufferAudioSource DEF="Flow" url='"memory:dose"' autoRefresh="2" autoRefreshTimeLimit="2"
 load="true" gain=".5" enabled="false" sampleRate="8000" numberOfChannels="1" buffer="0 1 0">
 <MetadataInteger containerField="metadata" name="flow" reference="urn:inkjet:pl-per-s" value="16000"/>
</BufferAudioSource></AudioDestination></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &flow =
      dynamic_cast<x3d::nodes::BufferAudioSource &>(*doc.scene.defs.at("Flow"));
  int scale =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*flow.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  int loads = 0;
  sound->setAssetResolver([&](const std::string &url, sdk::AssetKind kind) {
    if (url != "memory:dose" || kind != sdk::AssetKind::Audio)
      return sdk::AssetResult::makeFailed();
    return sdk::AssetResult::makeReady({static_cast<unsigned char>(++loads)});
  });
  sound->setAudioDecoder([](const auto &bytes) {
    return audio::DecodedAudio{true, {0, .5f * bytes.at(0), 1, 0}, 8000};
  });
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);
  auto dose = [&](double t) {
    ctx.tick(t);
    const auto &p = graph->creates.back().params;
    return scale * p.gain *
           std::accumulate(p.samples.begin(), p.samples.end(), 0.) /
           p.sampleRate;
  };
  if (dose(0) != 1 || loads)
    return 1;
  flow.setBuffer({});
  if (dose(1) != 1.5 || dose(2) != 2 || dose(4) != 2 || loads != 2 ||
      flow.getIsActive())
    return 1;
  std::cout << loads << " calibrations, dose " << dose(5) << " pL\n";
  flow.setLoad(false);
  return dose(6) == 0 && flow.getBufferLength() == 0 ? 0 : 1;
}
