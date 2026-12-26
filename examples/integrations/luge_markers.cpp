// A simulated luge sled emits regular timing clicks. Predict the
// interval error in a trackside recording when both Doppler switches vary.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
using P = audio::Param;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <ListenerPointSource DEF="Judge" dopplerEnabled="true"/>
  <SpatialSound DEF="Sled" description="Bend three" enabled="false" location="40 0 0"
    spatialize="false" dopplerEnabled="true">
   <MetadataDouble containerField="metadata" name="interval" reference="urn:sled:ms" value="49"/>
   <StreamAudioSource streamIdentifier='"timing"'/>
  </SpatialSound>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &sled =
      dynamic_cast<x3d::nodes::SpatialSound &>(*doc.scene.defs.at("Sled"));
  auto &judge = dynamic_cast<x3d::nodes::ListenerPointSource &>(
      *doc.scene.defs.at("Judge"));
  double period =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*sled.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  for (auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);
  ctx.tick(0);
  if (sound->voices().at(0).playing || sled.getSpatialize())
    return 1;
  sled.setEnabled(true);
  for (int t = 1; t <= 3; ++t) {
    if (t == 2)
      sled.setDopplerEnabled(false);
    if (t == 3)
      judge.setDopplerEnabled(false);
    sled.setLocation({40.f - 7 * t, 0, 0});
    graph->setParams.clear();
    ctx.tick(t);
    std::map<P, float> p;
    for (auto &op : graph->setParams)
      p[op.param] = op.value;
    // The sled stays to the right, approaching at 7 m/s.
    double drift =
        p.at(P::DopplerEnabled) * period * p.at(P::SourceVelocityX) / 343;
    std::cout << sled.getDescription() << ", " << period + drift
              << " ms between clicks\n";
    if (!sound->voices().at(0).playing ||
        std::abs(drift - (t < 3 ? -1. : 0.)) > 1e-6)
      return 1;
  }
  return 0;
}
