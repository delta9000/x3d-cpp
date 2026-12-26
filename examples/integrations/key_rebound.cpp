// Screen a mechanical keyboard animation for oscillation using the
// linear spring and damper equivalent of its bottom-stop constraint.
#include "ContactSolver.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <RigidBodyCollection DEF="Frame"/>
  <Script><field name="bottom" type="SFNode" accessType="initializeOnly">
    <Contact DEF="Stop" appliedParameters='"CONSTANT_FORCE" "ERROR_REDUCTION"'
      softnessConstantForceMix=".5" softnessErrorCorrection=".5">
      <MetadataDouble containerField="metadata" name="movingGrams" reference="urn:keyboard:return" value="2.5"/>
    </Contact>
  </field></Script>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  const auto &stop =
      dynamic_cast<const xn::Contact &>(*doc.scene.defs.at("Stop"));
  const auto &frame = dynamic_cast<const xn::RigidBodyCollection &>(
      *doc.scene.defs.at("Frame"));
  const auto constraint = x3d::runtime::contactConstraint(stop, frame);
  const auto mass =
      .001 * dynamic_cast<const xn::MetadataDouble &>(*stop.getMetadata())
                 .getValue()
                 .at(0);
  const double erp = constraint.errorCorrection;
  const double cfm = constraint.constantForceMix;
  if (!(cfm > 0 && erp > 0 && mass > 0))
    return 1;
  auto overshoot = [&](double hz) {
    const auto stiffness = erp * hz / cfm;
    const auto damping = (1 - erp) / cfm;
    const auto ratio = damping / (2 * std::sqrt(stiffness * mass));
    const double peak = ratio >= 1
                            ? 0
                            : 100 * std::exp(-std::acos(-1.) * ratio /
                                             std::sqrt(1 - ratio * ratio));
    std::cout << hz << " Hz, " << stiffness << " N/m, step overshoot " << peak
              << " %\n";
    return peak;
  };
  return !(overshoot(100) == 0 && std::abs(overshoot(200) - 4.32139) < .00001);
}
