// Offline receiver map. Find the strongest visible antenna listening
// to one tagged otter. The power readings are synthetic dBm samples.
#include "x3d/sdk.hpp"

#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto receivers = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform translation="20 0 0">
      <ReceiverPdu DEF="Cove" description="Cove" networkMode="standAlone"
        bboxCenter="0 3 0" bboxSize="1 1 1" whichGeometry="0" receiverState="2"
        receivedPower="-72" transmitterRadioID="14"/>
    </Transform>
    <Transform translation="80 0 0">
      <ReceiverPdu DEF="Reed" description="Reed" networkMode="standAlone"
        bboxCenter="0 4 0" bboxSize="1 2 1" whichGeometry="1" receiverState="2"
        receivedPower="-53" transmitterRadioID="14"/>
    </Transform>
    <ReceiverPdu description="Different tag" networkMode="standAlone" whichGeometry="1"
        receiverState="2" receivedPower="-40" transmitterRadioID="27"/>
    <ReceiverPdu description="Idle" networkMode="standAlone" whichGeometry="1"
        receiverState="1" receivedPower="-10" transmitterRadioID="14"/>
  </Scene></X3D>)";
  auto map = sdk::RuntimeSession::create(
      sdk::parseDocument(receivers, sdk::Encoding::XML));
  if (!map->fullSnapshot().added.empty())
    return 1;
  struct Fix {
    std::string name;
    float dbm;
    x3d::core::SFVec3f at;
  };
  const auto strongest = [&] {
    Fix best{"", -200, {}};
    for (const auto &radio : map->extractor().disPduVisuals()) {
      const auto &node = *radio.node;
      if (sdk::readField<int>(node, "receiverState") != 2 ||
          sdk::readField<int>(node, "transmitterRadioID") != 14)
        continue;
      const auto power = sdk::readField<float>(node, "receivedPower").value();
      if (power > best.dbm)
        best = {sdk::readField<std::string>(node, "description").value(), power,
                radio.world.transformPoint(radio.bboxCenter)};
    }
    return best;
  };
  const auto first = strongest();
  if (map->context().writeField(map->scene().defs.at("Reed").get(),
                                "whichGeometry",
                                -1) != sdk::FieldWriteResult::Ok)
    return 2;
  map->tick(1);
  const auto delta = map->delta();
  const auto next = strongest();
  std::cout << first.name << " " << first.dbm << " dBm to " << next.name << " "
            << next.dbm << " dBm, " << first.at.x - next.at.x
            << " m upstream\n";
  return first.name != "Reed" || first.dbm != -53 || first.at.y != 4 ||
         next.name != "Cove" || next.dbm != -72 || next.at.y != 3 ||
         first.at.x - next.at.x != 60 || !delta.removed.empty();
}
