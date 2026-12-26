// Predict the unlock range of a treasure trail beacon before fetching
// its clip. The SDK voice level omits the recording's own gain.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Sound DEF="Cache" location="12 0 0" intensity=".5" maxFront="7" maxBack="7"
  enabled="false" description="Oak hollow">
 <MetadataFloat containerField="metadata" name="unlock" reference="urn:clue:normalized-level" value=".0625"/>
 <AudioClip containerField="source" url='"memory:ping"' load="false" gain=".5" loop="true"/>
</Sound></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &cache = dynamic_cast<x3d::nodes::Sound &>(*doc.scene.defs.at("Cache"));
  const auto &clip =
      dynamic_cast<const x3d::nodes::AudioClip &>(*cache.getSource());
  const float gate =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*cache.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  sound->attach(&cache, ctx);
  ctx.addSystem(sound);
  ctx.tick(0);
  if (clip.getLoad() || sound->voices().at(0).playing || !clip.getIsActive())
    return 1;
  cache.setEnabled(true);
  for (int x = 1; x <= 12; ++x) {
    if (!ctx.setViewerWorldPose(sdk::Mat4::translation({float(x), 0, 0})))
      return 1;
    ctx.tick(x);
    const auto &voice = sound->voices().at(0);
    if (voice.playing && voice.level * clip.getGain() >= gate) {
      double range = cache.getLocation().x - x;
      std::cout << cache.getDescription() << " unlocks at " << range
                << " m, relative level " << voice.level * clip.getGain()
                << "\n";
      return x == 8 && range == 4 ? 0 : 1;
    }
  }
  return 1;
}
