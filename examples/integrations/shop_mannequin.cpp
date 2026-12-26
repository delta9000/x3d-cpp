// Check a shop display with a cantilevered parcel. The plinth spans
// x = -0.1 to +0.1 m. Test a balance weight left off the inventory.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid DEF="Stand" name="display" skeletalConfiguration="CUSTOM" jointBindingPositions="0 0 0"
        bboxCenter="0 1 0" bboxSize="1.6 2 1" bboxDisplay="false" visible="true">
      <HAnimJoint DEF="Axis" name="humanoid_root" containerField="skeleton">
        <HAnimSegment DEF="Frame" name="sacrum" description="Torso with base"
            mass="8" centerOfMass="0 .9 0" bboxCenter="0 .9 0" bboxSize=".2 1.8 .2"
            bboxDisplay="false" visible="true"/>
        <HAnimSegment DEF="Parcel" name="display_parcel" mass="2" centerOfMass=".6 1 0"/>
        <HAnimSegment DEF="Trim" name="display_trim" mass="0" centerOfMass=".8 1 0"/>
        <HAnimSegment DEF="Weight" name="display_weight" mass="2" centerOfMass="-.3 .1 0">
          <MetadataString containerField="metadata" name="stock" value='"cast iron"'/>
        </HAnimSegment>
      </HAnimJoint>
      <HAnimJoint USE="Axis" containerField="joints"/>
      <HAnimSegment USE="Frame" containerField="segments"/>
      <HAnimSegment USE="Parcel" containerField="segments"/>
      <HAnimSegment USE="Trim" containerField="segments"/>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto &defs = s->scene().defs;
  auto &stand = dynamic_cast<x3d::nodes::HAnimHumanoid &>(*defs.at("Stand"));
  auto check = [&](int count, double kg, double mm) {
    const auto load = sdk::humanoidMassProperties(s->context(), stand);
    const double margin = 100 - 1000 * std::abs(load.centerOfMass.x);
    std::cout << load.segments << " loads, " << load.mass << " kg, "
              << std::abs(margin)
              << (margin < 0 ? " mm outside plinth edge\n"
                             : " mm inside plinth edge\n");
    return load.segments == count && load.mass == kg &&
           std::abs(margin - mm) < .001;
  };
  s->tick(0);
  if (!check(2, 10, -20))
    return 1;
  // The weight is already a skeleton child. Include it in the mass list.
  auto stock = stand.getSegments();
  stock.push_back(defs.at("Weight"));
  if (s->context().postEvent(&stand, "set_segments", stock) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  // (2 * .6 - 2 * .3) / 12 = 50 mm from the centre line.
  return check(3, 12, 50) ? 0 : 1;
}
