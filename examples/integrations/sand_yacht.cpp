// Evaluate a land yacht's leeway after sharing its run as in-memory JSON.
// The local bow is +X and positive drift points toward local +Z.
#include "Vec3.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <optional>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection>
  <RigidBody DEF="Yacht" containerField="bodies" orientation="0 1 0 .643501109"
   linearVelocity="9 0 -4.25">
   <MetadataDouble containerField="metadata" name="gateDistance" reference="urn:regatta:metres" value="96"/>
  </RigidBody>
 </RigidBodyCollection></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto replay = sdk::parseDocument(sdk::JsonWriter{}.writeDocument(doc),
                                   sdk::Encoding::JSON);
  auto &yacht =
      dynamic_cast<x3d::nodes::RigidBody &>(*replay.scene.defs.at("Yacht"));
  const double distance =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*yacht.getMetadata())
          .getValue()
          .at(0);
  auto crossing = [&]() -> std::optional<double> {
    const auto pose = sdk::Mat4::rotation(yacht.getOrientation());
    const auto bow = pose.transformDirection({1, 0, 0}),
               beam = pose.transformDirection({0, 0, 1});
    const auto velocity = yacht.getLinearVelocity();
    const double advance = vec::dot(velocity, bow);
    if (advance <= 1e-5)
      return {};
    return distance * vec::dot(velocity, beam) / advance;
  };
  const auto outbound = crossing();
  yacht.setLinearVelocity({6, 0, -8});
  const auto inward = crossing();
  yacht.setLinearVelocity({6, 0, 8});
  std::cout << "Gate offsets " << outbound.value() << " and " << inward.value()
            << " m over " << distance << " m\n";
  return !(std::abs(outbound.value() - 19.6923077) < .001 &&
           std::abs(inward.value() + 28) < .001 && !crossing());
}
