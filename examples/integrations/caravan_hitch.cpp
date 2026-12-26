// Check a turn in a caravan replay. The two body origins move at different
// speeds, but a sound coupling has one instantaneous velocity at the ball.
#include "Vec3.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;
namespace xn = x3d::nodes;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection>
  <RigidBody DEF="Car" containerField="bodies" position="3 0 0" linearVelocity="4 0 -.5" angularVelocity="0 .25 0"/>
  <RigidBody DEF="Trailer" containerField="bodies" position="-2 0 0" linearVelocity="4 0 .375" angularVelocity="0 .125 0"/>
  <BallJoint DEF="Tow" containerField="joints" anchorPoint="1 0 0">
   <MetadataFloat containerField="metadata" name="slipTolerance" reference="urn:caravan:mm-per-s" value="10"/>
   <RigidBody USE="Car" containerField="body1"/>
   <RigidBody USE="Trailer" containerField="body2"/>
  </BallJoint>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto &tow = dynamic_cast<const xn::BallJoint &>(*defs.at("Tow"));
  const float tolerance =
      dynamic_cast<const xn::MetadataFloat &>(*tow.getMetadata())
          .getValue()
          .at(0);
  auto velocity = [&](const x3d::core::SFNode &n) {
    const auto &body = dynamic_cast<const xn::RigidBody &>(*n);
    const auto arm = vec::sub(tow.getAnchorPoint(), body.getPosition());
    return vec::add(body.getLinearVelocity(),
                    vec::cross(body.getAngularVelocity(), arm));
  };
  auto slip = [&] {
    return 1000 * vec::length(vec::sub(velocity(tow.getBody1()),
                                       velocity(tow.getBody2())));
  };
  const auto steady = slip();
  if (session->context().postEvent(
          defs.at("Trailer").get(), "set_linearVelocity",
          x3d::core::SFVec3f{4, 0, .4f}) != sdk::FieldWriteResult::Ok)
    return 1;
  session->tick(.1);
  const auto skew = slip();
  std::cout << "Hitch slip " << steady << " and " << skew << " mm/s, limit "
            << tolerance << " mm/s\n";
  return !(steady == 0 && steady <= tolerance && std::abs(skew - 25) < .001 &&
           skew > tolerance);
}
