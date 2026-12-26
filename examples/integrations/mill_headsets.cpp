// Audit two grain mill headsets before swapping the crusher and sifter
// monitor feeds. Follow the generated splitter taps through a live rewire.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"

#include <array>
#include <iostream>
#include <map>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
   <ChannelSplitter DEF="Patch" channelInterpretation="DISCRETE">
     <ChannelMerger><OscillatorSource frequency="80"/><OscillatorSource frequency="240"/></ChannelMerger>
     <Gain DEF="North" containerField="outputs" gain=".5"/>
     <Gain DEF="South" containerField="outputs" gain=".25"/>
   </ChannelSplitter>
   <AudioDestination mediaDeviceID="north"><Gain USE="North"/></AudioDestination>
   <AudioDestination mediaDeviceID="south"><Gain USE="South"/></AudioDestination>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  for (const auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);
  auto *patch = doc.scene.defs.at("Patch").get();
  const auto check = [&](int time, std::array<int, 2> expected) {
    graph->setParams.clear();
    ctx.tick(time);
    std::map<audio::NodeHandle, int> tap, headset;
    for (const auto &node : graph->creates) {
      if (node.kind == audio::NodeKind::ChannelSelector)
        tap[node.handle] = node.params.channelSelection;
      if (node.kind == audio::NodeKind::Gain && node.params.gain < 1)
        headset[node.handle] = node.params.gain == .5f ? 0 : 1;
    }
    // Retired ports remain in the recording log. Only current taps get
    // this tick's enable/bypass command. Bypass sends the complete bus.
    std::array<int, 2> lanes{-2, -2};
    int paths = 0;
    std::map<audio::NodeHandle, int> live;
    for (const auto &op : graph->setParams)
      if (op.param == audio::Param::Enabled && tap.contains(op.node))
        live[op.node] = op.value ? tap.at(op.node) : -1;
    for (const auto &edge : graph->connects)
      if (live.contains(edge.src) && headset.contains(edge.dst)) {
        lanes.at(headset.at(edge.dst)) = live.at(edge.src);
        ++paths;
      }
    std::cout << paths << " headset paths, north " << lanes[0] << ", south "
              << lanes[1] << " (-1 means both channels)\n";
    return paths == 2 && lanes == expected;
  };
  if (!check(0, {0, 1}))
    return 1;
  x3d::core::MFNode reversed{doc.scene.defs.at("South"),
                             doc.scene.defs.at("North")};
  if (ctx.writeField(patch, "outputs", reversed) != sdk::FieldWriteResult::Ok ||
      !check(1, {1, 0}))
    return 1;
  if (ctx.writeField(patch, "enabled", false) != sdk::FieldWriteResult::Ok)
    return 1;
  return check(2, {-1, -1}) ? 0 : 1;
}
