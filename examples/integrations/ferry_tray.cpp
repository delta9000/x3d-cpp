// Estimate spill clearance on a ferry's gimballed serving tray. A host
// model treats roll and pitch as independent slopes and ignores sloshing.
#include "Vec3.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;
namespace xn = x3d::nodes;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection>
  <RigidBody DEF="Tray" containerField="bodies" angularVelocity=".4 0 .2" bboxSize=".4 .04 .2"/>
  <UniversalJoint DEF="Mount" containerField="joints" axis1="1 0 0" axis2="0 0 1"
   stop1Bounce=".25" stop2Bounce=".5" stop1ErrorCorrection=".75" stop2ErrorCorrection=".5">
   <MetadataDouble containerField="metadata" name="freeboard" reference="urn:tray:millimetres" value="10"/>
   <RigidBody USE="Tray" containerField="body1"/>
  </UniversalJoint>
 </RigidBodyCollection></Scene></X3D>)",
                                sdk::Encoding::XML);
  const auto &joint =
      dynamic_cast<const xn::UniversalJoint &>(*doc.scene.defs.at("Mount"));
  const auto &tray = dynamic_cast<const xn::RigidBody &>(*joint.getBody1());
  const double freeboard =
      dynamic_cast<const xn::MetadataDouble &>(*joint.getMetadata())
          .getValue()
          .at(0);
  const auto w = tray.getAngularVelocity(), size = tray.getBboxSize();
  // Measured excess tilt is 0.1 rad on each stop. Apply one correction,
  // then extrapolate each rebounding axis to the inspection time.
  auto clearance = [&](double seconds) {
    double pitch =
        .1 * (1 - joint.getStop1ErrorCorrection()) -
        seconds * joint.getStop1Bounce() * vec::dot(w, joint.getAxis1());
    double roll =
        .1 * (1 - joint.getStop2ErrorCorrection()) -
        seconds * joint.getStop2Bounce() * vec::dot(w, joint.getAxis2());
    return freeboard - 500 * (size.z * std::abs(std::tan(pitch)) +
                              size.x * std::abs(std::tan(roll)));
  };
  const auto initial = clearance(0), recovered = clearance(.1);
  std::cout << "Low corner clearance " << initial << " mm, after 100 ms "
            << recovered << " mm\n";
  return !(std::abs(initial + 2.50886) < .0001 &&
           std::abs(recovered - .495618) < .0001 && initial < 0 &&
           recovered > 0);
}
