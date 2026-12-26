// Calibrate an optical reader over a glove. Four labels address the source
// mesh, including one deliberately unassigned spare channel.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <vector>

namespace sdk = x3d::sdk;

int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <HAnimHumanoid DEF="Glove" name="glove" translation="0 0.1 0" loa="0">
      <HAnimJoint DEF="Flex" containerField="skeleton" name="humanoid_root"
           translation="0 0.012 0" skinCoordIndex="1 2" skinCoordWeight="0.5 1">
        <HAnimSegment DEF="Strip" name="sacrum">
          <HAnimSite DEF="A" name="l_carpal_distal_phalanx_1_tip" purpose="contact" meshVertexIndex="0"/>
          <HAnimSite DEF="B" name="l_carpal_distal_phalanx_2_tip" purpose="contact" meshVertexIndex="1"/>
          <HAnimSite DEF="C" name="l_carpal_distal_phalanx_3_tip" purpose="contact" meshVertexIndex="2"/>
          <HAnimSite DEF="Spare" name="l_carpal_distal_phalanx_4_tip" purpose="contact" meshVertexIndex="-1"/>
        </HAnimSegment>
      </HAnimJoint>
      <HAnimJoint USE="Flex" containerField="joints"/>
      <HAnimSegment USE="Strip" containerField="segments"/>
      <HAnimSite USE="A" containerField="sites"/><HAnimSite USE="B" containerField="sites"/>
      <HAnimSite USE="C" containerField="sites"/><HAnimSite USE="Spare" containerField="sites"/>
      <Coordinate DEF="Pads" containerField="skinCoord" point="0 0 0 .02 0 .01 .04 0 0"/>
      <IndexedFaceSet containerField="skin" coordIndex="2 0 1 -1"><Coordinate USE="Pads"/></IndexedFaceSet>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto &rig = dynamic_cast<const x3d::nodes::HAnimHumanoid &>(
      *s->scene().defs.at("Glove"));
  const auto id = s->fullSnapshot().added.at(0);
  auto &reader = s->extractor();
  const auto stream = reader.skinStream(id);
  const auto frame = reader.skinFrame(id);
  if (!stream.binding || !stream.binding->hasRest ||
      stream.cornerSource.at(0) != 2)
    return 1;
  // The reader plane is 115 mm above the table. A bare Site transform
  // would follow the full joint travel at all three pickups.
  std::vector<long> gaps;
  for (const auto &node : rig.getSites()) {
    const auto &pad = dynamic_cast<const x3d::nodes::HAnimSite &>(*node);
    const int source = pad.getMeshVertexIndex();
    if (pad.getPurpose() != "contact" || source < 0)
      continue;
    const auto p = reader.item(id).worldTransform.transformPoint(
        frame.posedPositions.at(source));
    gaps.push_back(std::lround(115 - 1000 * p.y));
    std::cout << "Pad " << source << " gap " << gaps.back() << " mm\n";
  }
  return gaps == std::vector<long>{15, 9, 3} ? 0 : 1;
}
