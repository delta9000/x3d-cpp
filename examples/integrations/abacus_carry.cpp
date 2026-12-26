// Predict whether a virtual bead will still trip the carry sensor when
// it is polled. Use a single discrete stop correction at the sample time.
#include "Vec3.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;
namespace xn = x3d::nodes;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection gravity="0 0 0">
  <RigidBody DEF="Bead" containerField="bodies" linearVelocity="1 0 0"/>
  <SliderJoint DEF="Rod" containerField="joints" axis="1 0 0" minSeparation="0"
    maxSeparation=".05" stopBounce=".25" stopErrorCorrection=".75">
   <MetadataDouble containerField="metadata" name="carryThreshold" reference="urn:abacus:metres" value=".045"/>
   <RigidBody USE="Bead" containerField="body2"/>
  </SliderJoint>
 </RigidBodyCollection></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &rod = dynamic_cast<xn::SliderJoint &>(*doc.scene.defs.at("Rod"));
  const auto &bead = dynamic_cast<const xn::RigidBody &>(*rod.getBody2());
  const double threshold =
      dynamic_cast<const xn::MetadataDouble &>(*rod.getMetadata())
          .getValue()
          .at(0);
  const double speed = vec::dot(bead.getLinearVelocity(), rod.getAxis());
  auto poll = [&](double travelTime, double lag) {
    const double free = speed * travelTime;
    const double stop = std::clamp(free, double(rod.getMinSeparation()),
                                   double(rod.getMaxSeparation()));
    const double corrected =
        std::lerp(free, stop, rod.getStopErrorCorrection());
    const double rate = free > stop ? -speed * rod.getStopBounce() : speed;
    return corrected + lag * rate;
  };
  const double early = poll(.04, 0), impact = poll(.054, 0),
               delayed = poll(.054, .03);
  rod.setStopBounce(0);
  const double padded = poll(.054, .03);
  std::cout << "Carry probe at impact " << 1000 * impact << " mm, 30 ms later "
            << 1000 * delayed << " mm, padded " << 1000 * padded << " mm\n";
  return !(early < threshold && std::abs(impact - .051) < 1e-7 &&
           std::abs(delayed - .0435) < 1e-7 && delayed < threshold &&
           padded == impact && padded >= threshold);
}
