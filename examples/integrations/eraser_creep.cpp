// A magnetic eraser creeps down a whiteboard under a constant load.
// Estimate displacement only while the required grip is available.
#include "ContactReporter.hpp"
#include "ContactSolver.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <optional>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <CollisionSensor DEF="Patch" description="Whiteboard">
   <CollisionCollection containerField="collider" appliedParameters='"FRICTION_COEFFICIENT-2" "SLIP-1"'
     frictionCoefficients=".3 .4" slipFactors=".0002 .0005">
     <MetadataFloat containerField="metadata" name="pullN" reference="urn:eraser:magnet" value="5"/>
     <CollidableShape DEF="Pad" containerField="collidables"><Shape containerField="shape"><Box size=".1 .05 .02"/></Shape></CollidableShape>
     <CollidableShape DEF="Board" containerField="collidables"><Shape containerField="shape"><Box size="1.6 1 .01"/></Shape></CollidableShape>
   </CollisionCollection>
 </CollisionSensor></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &sensor =
      dynamic_cast<xn::CollisionSensor &>(*doc.scene.defs.at("Patch"));
  const auto &surface =
      dynamic_cast<const xn::CollisionCollection &>(*sensor.getCollider());
  const float pull =
      dynamic_cast<const xn::MetadataFloat &>(*surface.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  x3d::runtime::ContactReporter reports;
  reports.addSensor(&sensor);
  x3d::runtime::ResolvedContact sample;
  sample.geometry1 = doc.scene.defs.at("Board");
  sample.geometry2 = doc.scene.defs.at("Pad");
  sample.normal = {0, 0, 1};
  reports.report({sample}, ctx);
  ctx.process();
  const auto &hit =
      dynamic_cast<const xn::Contact &>(*sensor.getContacts().at(0));
  const auto c =
      x3d::runtime::contactConstraint(hit, xn::RigidBodyCollection{});
  // For pure downward sliding the first tangent follows gravity.
  auto mmPerMinute = [&](float weight) -> std::optional<double> {
    if (weight > pull * c.friction.x)
      return {};
    return 60000. * weight * c.slip.x;
  };
  const auto speed = mmPerMinute(1.25f).value();
  std::cout << "Creep " << speed << " mm/min at 1.25 N, grip limit "
            << pull * c.friction.x << " N\n";
  return !(std::abs(speed - 15) < .001 && mmPerMinute(1.5f) &&
           !mmPerMinute(1.51f) && hit.getSlipCoefficients().y == .0005f &&
           c.slip.y == 0);
}
