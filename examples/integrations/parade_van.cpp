// Compare the survey pin on a parade van to its mast and an overhead arch.
#include "DisMath.hpp"
#include "x3d/sdk.hpp"
#include <iostream>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
int main() {
  auto route =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
    <X3D profile="Full" version="4.1"><Scene>
      <Transform DEF="Van" translation="12 0 -8">
        <TransmitterPdu whichGeometry="2" bboxDisplay="true"
            bboxCenter="1 2 -0.5" bboxSize="0.2 4 0.2"
            relativeAntennaLocation="1 0.5 4" antennaLocation="13 8.5 4">
          <MetadataFloat DEF="Arch" containerField="metadata" name="clearance_m"
              reference="urn:parade:arches" value="4.25 4"/>
        </TransmitterPdu>
      </Transform>
      <TransmitterPdu description="Old route" visible="false" whichGeometry="2"/>
    </Scene></X3D>)",
                                                     sdk::Encoding::XML));
  route->fullSnapshot();
  auto &feed = route->extractor();
  const auto pins = feed.disPduVisuals();
  const auto boxes = feed.boundingBoxDisplays();
  if (pins.size() != 1 || pins[0].whichGeometry != 2 || boxes.size() != 1 ||
      !boxes[0].authored || boxes[0].node != pins[0].node)
    return 1;
  const auto &box = boxes[0];
  auto tip = box.center;
  tip.y += box.size.y / 2;
  const auto roof = box.world.transformPoint(tip);
  const auto survey = [&](const char *field) {
    const auto p = sdk::readField<x3d::core::SFVec3f>(*box.node, field).value();
    return dis::fromDis({p.x, p.y, p.z});
  };
  if (survey("antennaLocation") != dis::Vec3d{roof.x, roof.y, roof.z} ||
      survey("relativeAntennaLocation") != dis::Vec3d{tip.x, tip.y, tip.z})
    return 2;
  const auto arches = sdk::readField<x3d::core::MFFloat>(
                          *route->scene().defs.at("Arch"), "value")
                          .value();
  int fits = 0;
  for (float height : arches) {
    const float gap = height - roof.y;
    if (gap > 0)
      ++fits;
    std::cout << "Mast clearance " << gap << " m\n";
  }
  return fits != 1 || roof.y != 4 || arches.at(0) - roof.y != 0.25f ||
         arches.at(1) != roof.y;
}
