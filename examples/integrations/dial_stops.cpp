// Bench-test a mock analogue meter. The bearing axis stamped X on the
// movement is Z on the dial. The rated arc is narrower than the stops.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <HAnimHumanoid name="meter">
      <HAnimJoint DEF="Needle" name="humanoid_root" containerField="skeleton"
           limitOrientation="0 1 0 -1.570796327" stiffness="0 1 1"
           llimit="-.523598776 0 0" ulimit=".785398163 0 0"
           minAngle="-.34906585" maxAngle=".34906585">
        <MetadataString containerField="metadata" name="scale" value='"2 mA per degree"'/>
      </HAnimJoint>
      <HAnimJoint USE="Needle" containerField="joints"/>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(xml, sdk::Encoding::XML);
  const auto &needle = dynamic_cast<const x3d::nodes::HAnimJoint &>(
      *doc.scene.defs.at("Needle"));
  constexpr double rad = std::numbers::pi / 180;
  constexpr x3d::core::SFVec3f tip{.05f, 0, 0};
  struct Test {
    double drive, indicated;
    bool rated;
  };
  for (auto test :
       {Test{-120, -60, false}, Test{30, 30, true}, Test{180, 90, false}}) {
    const auto requested =
        sdk::Mat4::rotation({0, 0, 1, float(rad * test.drive / 2)})
            .transformPoint(tip);
    const auto proposal = sdk::solveJointChainIK(
        {&needle}, tip, sdk::Mat4::identity(), requested);
    const auto p =
        sdk::Mat4::rotation(proposal.at(0).rotation).transformPoint(tip);
    const double theta = std::atan2(p.y, p.x);
    const bool rated =
        theta >= needle.getMinAngle() && theta <= needle.getMaxAngle();
    const double indicated = 2 * theta / rad;
    std::cout << test.drive << " mA input, dial " << indicated << " mA, "
              << (rated ? "within rating" : "outside rating") << '\n';
    if (rated != test.rated || !(std::abs(indicated - test.indicated) < .01))
      return 1;
  }
  // Solving the trial loads should leave the physical zero unchanged.
  return needle.getRotation().angle == 0 ? 0 : 1;
}
