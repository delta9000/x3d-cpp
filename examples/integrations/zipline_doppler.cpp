// Predict a test beacon's pitch from panner motion during a virtual zipline
// pass. The beacon moves on the X axis and the observer stays at the origin.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
   <ListenerPointSource trackCurrentView="false" dopplerEnabled="true"/>
   <Transform DEF="Rider">
     <SpatialSound DEF="Beacon"><OscillatorSource frequency="672"/></SpatialSound>
   </Transform>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto audioSystem = std::make_shared<audio::SoundSystem>(graph);
  audioSystem->attach(doc.scene.rootNodes.at(0).get(), ctx);
  audioSystem->attach(doc.scene.defs.at("Beacon").get(), ctx);
  ctx.addSystem(audioSystem);
  struct Observation {
    double time;
    float x;
    double hz;
  };
  const Observation path[] = {{0, -10, 672},
                              {1, -3, 686},
                              {2, 4, 658.56},
                              {3, 347, 672}, // Scene jump of exactly 343 m/s.
                              {4, 340, 686}};
  for (const auto &o : path) {
    if (ctx.writeField(doc.scene.defs.at("Rider").get(), "translation",
                       x3d::core::SFVec3f{o.x, 0, 0}) !=
        sdk::FieldWriteResult::Ok)
      return 1;
    graph->setParams.clear();
    ctx.tick(o.time);
    float speed = 0, carrier = 0, x = 0;
    bool shifted = false, hasSpeed = false;
    for (const auto &op : graph->setParams) {
      if (op.param == audio::Param::SourceVelocityX) {
        speed = op.value;
        hasSpeed = true;
      }
      if (op.param == audio::Param::PositionX)
        x = op.value;
      if (op.param == audio::Param::DopplerEnabled)
        shifted = op.value == 1;
      if (op.param == audio::Param::Frequency)
        carrier = op.value;
    }
    const double radial = x < 0 ? -speed : speed;
    const double predicted = carrier * 343.0 / (343.0 + radial);
    std::cout << o.time << " s, radial speed " << radial << " m/s, predicted "
              << predicted << " Hz\n";
    if (!hasSpeed || !shifted || x != o.x ||
        !(std::abs(predicted - o.hz) < .001))
      return 1;
  }
  return 0;
}
