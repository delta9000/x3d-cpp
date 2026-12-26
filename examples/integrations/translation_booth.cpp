// Check an interpreter's channel assignment before opening any live inputs.
// A vacant floor feed must leave the interpreter on the same headset dial.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/extract.hpp"
#include "x3d/nodes/ChannelMerger.hpp"

#include <cstddef>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() try {
  constexpr auto booth = R"(<X3D profile="Full" version="4.0"><Scene>
    <AudioDestination mediaDeviceID="headset">
      <ChannelSelector DEF="Dial" channelSelection="1">
        <ChannelSplitter channelInterpretation="DISCRETE">
          <ChannelMerger DEF="Bus">
            <StreamAudioSource DEF="Floor" streamIdentifier='"hall"'/>
            <StreamAudioSource DEF="French" streamIdentifier='"fr"'/>
          </ChannelMerger>
        </ChannelSplitter>
      </ChannelSelector>
    </AudioDestination>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(booth, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  sound->attach(doc.scene.rootNodes.at(0).get(), ctx);
  ctx.addSystem(sound);

  const auto handle = [&](audio::NodeKind kind) {
    for (const auto &op : graph->creates)
      if (op.kind == kind)
        return op.handle;
    throw std::runtime_error("missing channel node");
  };
  using Handles = std::vector<audio::NodeHandle>;
  const auto inputs = [&](audio::NodeHandle target) {
    Handles result;
    for (const auto &edge : graph->connects)
      if (edge.dst == target)
        result.push_back(edge.src);
    return result;
  };
  const auto dial = handle(audio::NodeKind::ChannelSelector);
  const auto split = handle(audio::NodeKind::ChannelSplitter);
  const auto bus = handle(audio::NodeKind::ChannelMerger);
  if (inputs(handle(audio::NodeKind::Destination)) != Handles{dial} ||
      inputs(dial) != Handles{split} || inputs(split) != Handles{bus})
    throw std::runtime_error("broken headset path");

  auto &merger =
      dynamic_cast<x3d::nodes::ChannelMerger &>(*doc.scene.defs.at("Bus"));
  const auto slots = inputs(bus);
  const auto french = inputs(slots.at(1));
  if (slots.size() != 2 || inputs(slots[0]).size() != 1 || french.size() != 1 ||
      inputs(slots[0]) == french)
    throw std::runtime_error("expected two independent feeds");

  const auto check = [&](double time, int channel,
                         const std::string &expected) {
    graph->setParams.clear();
    ctx.tick(time);
    int selected = -1;
    for (const auto &op : graph->setParams)
      if (op.node == dial && op.param == audio::Param::ChannelSelection)
        selected = static_cast<int>(op.value);
    const auto ports = inputs(bus);
    if (selected != channel || ports.size() != 2 || inputs(ports[1]) != french)
      throw std::runtime_error("interpreter slot moved");
    const auto i = static_cast<std::size_t>(selected);
    const auto &feed = merger.getChildren().at(i);
    const std::string name = feed ? feed->getDEF() : "vacant";
    if (name != expected || inputs(ports[i]).size() != (feed ? 1u : 0u))
      throw std::runtime_error("unexpected source assignment");
    std::cout << sound->mediaDeviceID() << " channel " << i << " -> " << name
              << '\n';
  };
  check(0, 1, "French");
  auto feeds = merger.getChildren();
  feeds.at(0).reset();
  if (ctx.writeField(&merger, "children", feeds) != sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not disconnect floor");
  check(1, 1, "French");
  if (ctx.writeField(doc.scene.defs.at("Dial").get(), "channelSelection",
                     x3d::core::SFInt32{0}) != sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not switch headset");
  check(2, 0, "vacant");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Headset check failed: " << e.what() << '\n';
  return 1;
}
