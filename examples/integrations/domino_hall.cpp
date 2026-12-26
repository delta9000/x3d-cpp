// Decide whether echoes of one domino strike can mask the next.
// A host backend logs which impulse responses actually get installed.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/Convolver.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
struct Hall : audio::RecordingBackend {
  std::vector<std::vector<float>> swaps;
  void setImpulseResponse(audio::NodeHandle,
                          const std::vector<float> &taps) override {
    swaps.push_back(taps);
  }
};
int main() {
  auto doc = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene><AudioDestination>
 <Convolver DEF="Wall" description="Domino exhibition" normalize="false" gain=".75" buffer="1 0 .25">
  <MetadataInteger containerField="metadata" name="pitch" reference="urn:domino:frames" value="4"/>
  <BufferAudioSource numberOfChannels="1" sampleRate="8000" buffer="1 0 0 0 1"/>
 </Convolver></AudioDestination></Scene></X3D>)",
      sdk::Encoding::XML);
  auto &wall =
      dynamic_cast<x3d::nodes::Convolver &>(*doc.scene.defs.at("Wall"));
  auto spacing =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*wall.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  auto log = std::make_shared<Hall>();
  audio::SoundSystem sound(log);
  sound.attach(doc.scene.rootNodes.at(0).get(), ctx);
  audio::NodeParams hall, train;
  for (auto &op : log->creates) {
    if (op.kind == audio::NodeKind::Convolver)
      hall = op.params;
    if (op.kind == audio::NodeKind::Buffer)
      train = op.params;
  }
  if (hall.normalize || hall.impulseResponse.size() > size_t(spacing) ||
      train.samples.at(spacing) != 1)
    return 1;
  // Two changes before one graph update. Only the final preset should reach the
  // host.
  wall.setBuffer({1, 0, 0, .5f});
  wall.setBuffer({1, 0, 0, 0, -.75f});
  sound.update(0, ctx);
  sound.update(1, ctx);
  if (log->swaps.size() != 1)
    return 1;
  const auto &taps = log->swaps.front();
  double next = 0;
  for (int i = 0; i <= spacing; ++i)
    next += taps.at(i) * train.samples.at(spacing - i) * hall.gain;
  std::cout << wall.X3DTimeDependentNode::getDescription() << ", "
            << log->swaps.size() << " swap, second strike at "
            << 1000. * spacing / train.sampleRate << " ms drops from "
            << hall.gain << " to " << next << " FS\n";
  return next == .1875 && hall.gain == .75 ? 0 : 1;
}
