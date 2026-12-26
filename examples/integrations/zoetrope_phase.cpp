// Find which slit of a spinning zoetrope crosses the viewing line.
// Integrate a constant axial speed analytically for this strobe preview.
#include "Vec3.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection gravity="0 0 0">
  <RigidBody DEF="Drum" containerField="bodies" orientation="0 1 0 1.57079633"
    useFiniteRotation="true" finiteRotationAxis="0 1 0" angularVelocity="0 6.28318531 0">
   <MetadataInteger containerField="metadata" name="slits" reference="urn:zoetrope:per-turn" value="12"/>
  </RigidBody>
 </RigidBodyCollection></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &drum =
      dynamic_cast<x3d::nodes::RigidBody &>(*doc.scene.defs.at("Drum"));
  int slots =
      dynamic_cast<const x3d::nodes::MetadataInteger &>(*drum.getMetadata())
          .getValue()
          .at(0);
  auto slit = [&](float time) {
    const auto a = drum.getFiniteRotationAxis(), w = drum.getAngularVelocity();
    if (!drum.getUseFiniteRotation() || a.y != 1 ||
        vec::length(vec::cross(a, w)) > 1e-6f)
      return -1;
    auto mark = sdk::Mat4::rotation(drum.getOrientation())
                    .transformDirection({0, 0, 1});
    auto step = sdk::Mat4::rotation({a.x, a.y, a.z, time * vec::dot(a, w)});
    mark = step.transformDirection(mark);
    const double angle = std::atan2(mark.x, mark.z);
    const double index = -angle * slots / (2 * std::numbers::pi);
    const int nearest = static_cast<int>(std::round(index));
    // Each slit spans just one tenth of the pitch.
    return std::abs(index - nearest) <= .05 ? (nearest + slots) % slots : -1;
  };
  std::cout << slots << " slits, indices " << slit(0) << ", " << slit(.75f)
            << " and " << slit(1) << " over 1 s\n";
  if (slit(0) != 9 || slit(.75f) != 0 || slit(1) != 9 || slit(1.f / 24) != -1)
    return 1;
  drum.setAngularVelocity({.1f, 6.28318531f, 0});
  return slit(1) != -1;
}
