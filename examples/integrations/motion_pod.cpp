// Budget energy removed by a simulator pod's three independent padded stops.
// In this host model each stop stores torsional spring energy. The three
// manual angles are offsets from the point of first contact.
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection>
  <RigidBody DEF="Cab" containerField="bodies" angularVelocity="1 2 3" inertia="4 0 0 0 6 0 0 0 8"/>
  <MotorJoint DEF="Base" containerField="joints" autoCalc="false" enabledAxes="3"
   motor1Axis="1 0 0" motor2Axis="0 1 0" motor3Axis="0 0 1"
   axis1Angle=".1" axis2Angle=".2" axis3Angle=".15"
   stop1Bounce=".5" stop2Bounce=".25" stop3Bounce=".75"
   stop1ErrorCorrection=".75" stop2ErrorCorrection=".5" stop3ErrorCorrection=".25">
   <MetadataDouble containerField="metadata" name="stiffness" reference="urn:pod:Nm-per-rad" value="100 50 200"/>
   <RigidBody USE="Cab" containerField="body1"/>
  </MotorJoint>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &base =
      dynamic_cast<xn::MotorJoint &>(*session->scene().defs.at("Base"));
  const auto &cab = dynamic_cast<const xn::RigidBody &>(*base.getBody1());
  const auto &k =
      dynamic_cast<const xn::MetadataDouble &>(*base.getMetadata()).getValue();
  const auto w = cab.getAngularVelocity();
  auto absorbed = [&] {
    const std::array rate{w.x, w.y, w.z};
    const std::array angle{base.getAxis1Angle(), base.getAxis2Angle(),
                           base.getAxis3Angle()};
    const std::array bounce{base.getStop1Bounce(), base.getStop2Bounce(),
                            base.getStop3Bounce()};
    const std::array fix{base.getStop1ErrorCorrection(),
                         base.getStop2ErrorCorrection(),
                         base.getStop3ErrorCorrection()};
    double energy = 0;
    for (int i = 0; i < base.getEnabledAxes(); ++i) {
      const double spin =
          .5 * cab.getInertia().matrix[i][i] * rate[i] * rate[i];
      const double spring = .5 * k.at(i) * angle[i] * angle[i];
      energy +=
          spin * (1 - bounce[i] * bounce[i]) + spring * fix[i] * (2 - fix[i]);
    }
    return energy;
  };
  const double all = absorbed();
  if (session->context().writeField(&base, "enabledAxes", 2) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  const double pair = absorbed();
  std::cout << "Three stops absorb " << all << " J, two absorb " << pair
            << " J\n";
  return !(std::abs(all - 30.703125) < 1e-5 &&
           std::abs(pair - 13.96875) < 1e-5);
}
