// Estimate the load at a rain chain's top hook. By convention body1 is
// above body2. Skip the entire branch below a disabled link.
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <set>
#include <vector>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection DEF="Eaves" gravity="0 -9.81 0">
  <MetadataDouble containerField="metadata" name="waterPerCup" reference="urn:rain-chain:kg" value=".15"/>
  <RigidBody DEF="Last" containerField="bodies" position="0 1 0" mass=".3"/>
  <RigidBody DEF="Top" containerField="bodies" position="0 2 0" mass=".2"/>
  <RigidBody DEF="Middle" containerField="bodies" position="0 1.5 0" mass=".25" enabled="false"/>
  <BallJoint containerField="joints" anchorPoint="0 1.25 0">
   <RigidBody USE="Middle" containerField="body1"/><RigidBody USE="Last" containerField="body2"/>
  </BallJoint>
  <BallJoint containerField="joints" anchorPoint="0 1.75 0">
   <RigidBody USE="Top" containerField="body1"/><RigidBody USE="Middle" containerField="body2"/>
  </BallJoint>
  <BallJoint containerField="joints" anchorPoint="0 2.25 0"><RigidBody USE="Top" containerField="body2"/></BallJoint>
 </RigidBodyCollection></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &defs = doc.scene.defs;
  const auto &eaves =
      dynamic_cast<const xn::RigidBodyCollection &>(*defs.at("Eaves"));
  const double water =
      dynamic_cast<const xn::MetadataDouble &>(*eaves.getMetadata())
          .getValue()
          .at(0);
  auto load = [&](double fill) {
    // The omitted upper endpoint is the roof. Follow joints in any file order.
    std::vector<x3d::core::SFNode> links{nullptr};
    std::set<const xn::RigidBody *> counted;
    double mass = 0;
    for (std::size_t i = 0; i < links.size(); ++i)
      for (const auto &node : eaves.getJoints()) {
        const auto &pin = dynamic_cast<const xn::BallJoint &>(*node);
        if (pin.getBody1() != links[i])
          continue;
        const auto &cup = dynamic_cast<const xn::RigidBody &>(*pin.getBody2());
        if (!cup.getEnabled() || !counted.insert(&cup).second)
          continue;
        mass += cup.getMass() + fill * water;
        links.push_back(pin.getBody2());
      }
    return -eaves.getGravity().y * mass;
  };
  const double separated = load(1);
  dynamic_cast<xn::RigidBody &>(*defs.at("Middle")).setEnabled(true);
  const double empty = load(0), full = load(1);
  std::cout << "Hook load " << separated << " N disconnected, " << empty
            << " N dry, " << full << " N wet\n";
  return !(std::abs(separated - 3.4335) < .0001 &&
           std::abs(empty - 7.3575) < .0001 && std::abs(full - 11.772) < .0001);
}
