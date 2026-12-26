// A round ends at a fixed wall time. Check how much of an updated
// pronunciation prompt would be lost to a judge's pause.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
#include <string>
#include <vector>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Sound><AudioClip DEF="Prompt" containerField="source" description="Round six"
 url='"master" "booth"' autoRefresh="1" autoRefreshTimeLimit="1" load="true" enabled="false"
 startTime="3" pauseTime="4" resumeTime="2" stopTime="5"/></Sound>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &prompt =
      dynamic_cast<x3d::nodes::AudioClip &>(*doc.scene.defs.at("Prompt"));
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto sound = std::make_shared<audio::SoundSystem>(
      std::make_shared<audio::RecordingBackend>());
  int master = 0, booth = 0;
  sound->setAssetResolver([&](const std::string &url, sdk::AssetKind) {
    if (url == "master") {
      ++master;
      return booth ? sdk::AssetResult::makeReady({2})
                   : sdk::AssetResult::makeFailed();
    }
    if (url != "booth")
      return sdk::AssetResult::makeFailed();
    return sdk::AssetResult::makeReady(
        {static_cast<unsigned char>(++booth == 1 ? 1 : 3)});
  });
  sound->setAudioDecoder([](const auto &data) {
    return audio::DecodedAudio{true, std::vector<float>(8000 * data.at(0)),
                               8000};
  });
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);
  ctx.tick(0);
  if (prompt.getDuration_changed() != 1)
    return 1;
  ctx.tick(1);
  ctx.tick(2);
  if (master != 1 || booth != 2 || prompt.getDuration_changed() != 3)
    return 1;
  prompt.setEnabled(true);
  ctx.tick(3);
  ctx.tick(4);
  if (!prompt.getIsPaused())
    return 1;
  prompt.setResumeTime(4.5);
  ctx.tick(4.5);
  ctx.tick(5);
  double lost = prompt.getDuration_changed() - prompt.getElapsedTime();
  std::cout << sdk::readField<std::string>(prompt, "description").value()
            << ", " << lost << " s cut from " << prompt.getDuration_changed()
            << " s\n";
  return !prompt.getIsActive() && lost == 1.5 && booth == 2 ? 0 : 1;
}
