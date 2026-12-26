// Count drive-in parking spaces that received each screen's soundtrack.
#include "x3d/nodes/ReceiverPdu.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>
#include <map>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto lot = R"(<X3D profile="Full" version="4.1"><Scene>
    <ReceiverPdu description="Row A" receiverState="2" transmitterSiteID="2"
        transmitterApplicationID="5" transmitterEntityID="7" transmitterRadioID="1">
      <MetadataInteger containerField="metadata" name="spaces" reference="urn:lot:rows" value="18"/>
    </ReceiverPdu>
    <ReceiverPdu description="Row B" receiverState="2" transmitterSiteID="2"
        transmitterApplicationID="6" transmitterEntityID="7" transmitterRadioID="1">
      <MetadataInteger containerField="metadata" name="spaces" reference="urn:lot:rows" value="14"/>
    </ReceiverPdu>
    <ReceiverPdu description="Row C" receiverState="2" transmitterSiteID="2"
        transmitterApplicationID="5" transmitterEntityID="7" transmitterRadioID="1"
        enabled="false" visible="false" bboxDisplay="true" bboxSize="30 2 5">
      <MetadataInteger containerField="metadata" name="spaces" reference="urn:lot:rows" value="12"/>
    </ReceiverPdu>
  </Scene></X3D>)";
  auto site =
      sdk::RuntimeSession::create(sdk::parseDocument(lot, sdk::Encoding::XML));
  site->fullSnapshot();
  using Screen = std::array<int, 4>;
  const auto spaces = [](const sdk::X3DNode &row) {
    auto meta = sdk::readField<x3d::core::SFNode>(row, "metadata").value();
    if (!meta)
      throw std::runtime_error("Missing row capacity");
    return sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  };
  std::map<Screen, int> counts;
  for (const auto &pin : site->extractor().disPduVisuals()) {
    const auto &row = dynamic_cast<const x3d::nodes::ReceiverPdu &>(*pin.node);
    if (!row.getEnabled() || row.getReceiverState() != 2)
      continue;
    const Screen id{row.getTransmitterSiteID(),
                    row.getTransmitterApplicationID(),
                    row.getTransmitterEntityID(), row.getTransmitterRadioID()};
    counts[id] += spaces(row);
  }
  // Keep a footprint for the closed row on the operator's plan.
  const auto plan = site->extractor().boundingBoxDisplays();
  if (plan.size() != 1 || !plan[0].authored ||
      sdk::readField<bool>(*plan[0].node, "enabled") != false)
    return 2;
  const float closed = plan[0].size.x * plan[0].size.z;
  const int a = counts.at({2, 5, 7, 1}), b = counts.at({2, 6, 7, 1});
  std::cout << a << " and " << b << " spaces covered, " << closed
            << " m^2 closed\n";
  return counts.size() != 2 || a != 18 || b != 14 || closed != 150 ||
         spaces(*plan[0].node) != 12 ||
         site->extractor().disPduVisuals().size() != 2;
}
