// Stretch a short bat detector trace for backwards inspection. Verify the
// replay window and locate the stronger of two synthetic clicks in that window.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <AudioDestination><BufferAudioSource DEF="Bat" playbackRate="-0.5"
      detune="-1200" sampleRate="64000" numberOfChannels="1"
      buffer="0 0 0.5 0 0 0 0 0 0 0 0 1 0 0 0 0"/>
   </AudioDestination>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);
  auto &bat =
      dynamic_cast<x3d::nodes::BufferAudioSource &>(*doc.scene.defs.at("Bat"));
  ctx.tick(0);
  if (!bat.getIsActive() || bat.getBufferLength() != 16)
    return 1;
  // A jog request during playback cannot change an already running pass.
  if (ctx.writeField(&bat, "playbackRate", 1.0f) !=
      sdk::FieldWriteResult::Filtered)
    return 1;
  graph->setParams.clear();
  ctx.tick(.00025);
  float rate = 0;
  for (const auto &op : graph->setParams)
    if (op.param == audio::Param::PlaybackRate)
      rate = op.value;
  if (rate != -.25 || !bat.getIsActive())
    return 1;
  const auto &pcm = graph->creates.back().params;
  const auto &data = pcm.samples;
  if (data.empty())
    return 1;
  const auto peak =
      std::max_element(data.rbegin(), data.rend()) - data.rbegin();
  const double clickUs = 1e6 * peak / (-rate * pcm.sampleRate);
  const double endUs = 1e6 * bat.getBufferDuration() / -rate;
  std::cout << rate << "x playback, dominant click at " << clickUs
            << " us, window " << endUs << " us\n";
  ctx.tick(.000999);
  if (!bat.getIsActive())
    return 1;
  ctx.tick(.001);
  return std::abs(clickUs - 250) < 1e-5 && std::abs(endUs - 1000) < 1e-5 &&
                 !bat.getIsActive()
             ? 0
             : 1;
}
