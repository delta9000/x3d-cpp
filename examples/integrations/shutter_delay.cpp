// Preflight a delayed camera shutter effect for a stop-motion preview.
// Count click markers that would fit in the processor's output window.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <AudioDestination>
     <Delay DEF="Sync" delayTime=".0005" maxDelayTime=".001" tailTime=".000375">
       <BufferAudioSource sampleRate="8000" numberOfChannels="1" buffer="1 0 0 0 0 0 0 .5"/>
     </Delay>
   </AudioDestination>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  audio::SoundSystem sound(graph);
  sound.attach(doc.scene.rootNodes.at(0).get(), ctx);
  audio::NodeHandle delay = 0;
  audio::NodeParams shutter;
  for (const auto &op : graph->creates) {
    if (op.kind == audio::NodeKind::Delay)
      delay = op.handle;
    if (op.kind == audio::NodeKind::Buffer)
      shutter = op.params;
  }
  if (!delay || !shutter.stopAtEnd || shutter.samples.empty())
    return 1;
  // At the preview rate each delay and tail in this preset spans an
  // integer number of frames. The end frame is exclusive.
  const auto audit = [&](double t) {
    graph->setParams.clear();
    ctx.tick(t);
    sound.update(t, ctx);
    float lag = -1, tail = -1, maxLag = -1;
    for (const auto &op : graph->setParams) {
      if (op.node != delay)
        continue;
      if (op.param == audio::Param::DelayTime)
        lag = op.value;
      if (op.param == audio::Param::MaxDelayTime)
        maxLag = op.value;
      if (op.param == audio::Param::TailTime)
        tail = op.value;
    }
    if (lag < 0 || tail < 0 || maxLag < 0)
      return -1;
    const long offset = std::lround(std::min(lag, maxLag) * shutter.sampleRate);
    const long end = static_cast<long>(shutter.samples.size()) +
                     std::lround(tail * shutter.sampleRate);
    int preserved = 0;
    long arrival = offset;
    for (float sample : shutter.samples) {
      if (sample != 0 && arrival < end)
        ++preserved;
      ++arrival;
    }
    std::cout << "Preview delay " << offset << " frames, output budget " << end
              << " frames, " << preserved << " clicks retained\n";
    return preserved;
  };
  if (audit(0) != 1)
    return 1;
  auto *sync = doc.scene.defs.at("Sync").get();
  if (ctx.writeField(sync, "tailTime", .0005) != sdk::FieldWriteResult::Ok)
    return 1;
  return audit(.000125) == 2 ? 0 : 1;
}
