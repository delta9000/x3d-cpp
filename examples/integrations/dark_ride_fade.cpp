// Program a four-second fade under a virtual dark ride's waterfall.
// An unscheduled one-second halt freezes both controls under the falls.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"

#include <array>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <TimeSensor DEF="Car" cycleInterval="4" pauseTime="1.5"/>
   <ScalarInterpolator DEF="Water" key="0 .25 .75 1" keyValue="0 1 1 0"/>
   <ScalarInterpolator DEF="Guide" key="0 .25 .75 1" keyValue="1 0 0 1"/>
   <AudioDestination>
     <Gain DEF="Spray" gain="0"><OscillatorSource frequency="900"/></Gain>
     <Gain DEF="Voice"><OscillatorSource frequency="300"/></Gain>
   </AudioDestination>
   <ROUTE fromNode="Car" fromField="fraction_changed" toNode="Water" toField="set_fraction"/>
   <ROUTE fromNode="Car" fromField="fraction_changed" toNode="Guide" toField="set_fraction"/>
   <ROUTE fromNode="Water" fromField="value_changed" toNode="Spray" toField="set_gain"/>
   <ROUTE fromNode="Guide" fromField="value_changed" toNode="Voice" toField="set_gain"/>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  if (ctx.buildFrom(doc.scene).routesAdded != 4)
    return 1;
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto log = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(log);
  sound->attach(doc.scene.rootNodes.at(3).get(), ctx);
  audio::NodeHandle spray = 0, voice = 0;
  for (const auto &node : log->creates)
    if (node.kind == audio::NodeKind::Gain)
      (node.params.gain == 0 ? spray : voice) = node.handle;
  if (!spray || !voice)
    return 1;
  constexpr std::array water{0., .5, 1., 1., 1., 1., 1., 1., 1., .5, 0.};
  double exposure = 0, previous = 0;
  for (std::size_t i = 0; i < water.size(); ++i) {
    if (i == 5 && ctx.writeField(doc.scene.defs.at("Car").get(), "resumeTime",
                                 2.5) != sdk::FieldWriteResult::Ok)
      return 1;
    log->setParams.clear();
    ctx.tick(.5 * i);
    // Sample the two gains after this tick has delivered both ROUTEs.
    sound->update(ctx.now(), ctx);
    float wet = -1, dry = -1;
    for (const auto &op : log->setParams) {
      if (op.param != audio::Param::Gain)
        continue;
      if (op.node == spray)
        wet = op.value;
      if (op.node == voice)
        dry = op.value;
    }
    std::cout << .5 * i << " s, waterfall " << wet << ", narration " << dry
              << '\n';
    if (wet != water[i] || wet + dry != 1)
      return 1;
    exposure += .25 * (wet + previous);
    previous = wet;
  }
  std::cout << "Equivalent full-gain waterfall time " << exposure << " s\n";
  return exposure == 4 ? 0 : 1;
}
