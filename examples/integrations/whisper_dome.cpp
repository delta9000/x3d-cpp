// Budget a binaural whisper exhibit's path delay from recorded panner
// geometry. The host uses straight paths and ears aligned along world X.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <memory>

namespace audio = x3d::runtime;
namespace sdk = x3d::sdk;
using P = audio::Param;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <ListenerPointSource DEF="Seat" description="Seat B" position="1 0 0" interauralDistance=".17">
   <MetadataDouble containerField="metadata" name="speed" reference="urn:dome:m-per-s" value="340"/>
  </ListenerPointSource>
  <SpatialSound location="3 0 0" enableHRTF="true" spatialize="true">
    <BufferAudioSource sampleRate="8000" numberOfChannels="1" buffer=".125 0"/>
  </SpatialSound>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &seat = dynamic_cast<x3d::nodes::ListenerPointSource &>(
      *doc.scene.defs.at("Seat"));
  double speed =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*seat.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  for (auto &n : doc.scene.rootNodes)
    sound->attach(n.get(), ctx);
  ctx.addSystem(sound);
  auto lag = [&](int t) {
    graph->setParams.clear();
    ctx.tick(t);
    std::map<P, float> params;
    for (auto &op : graph->setParams)
      params[op.param] = op.value;
    if (params.at(P::Hrtf) != 1)
      return 1e6;
    double dx = params.at(P::PositionX) - params.at(P::ListenerPositionX);
    double radius = params.at(P::InterauralDistance) / 2;
    double us = 1e6 * (std::abs(dx + radius) - std::abs(dx - radius)) / speed;
    std::cout << seat.X3DTimeDependentNode::getDescription()
              << " left minus right " << us << " us\n";
    return us;
  };
  if (!(std::abs(lag(0) - 500) < .01))
    return 1;
  seat.setPosition({3, 0, 0});
  if (lag(1) != 0)
    return 1;
  seat.setPosition({4, 0, 0});
  return std::abs(lag(2) + 500) < .01 ? 0 : 1;
}
