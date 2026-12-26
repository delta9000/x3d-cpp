// Count one contribution per closure of a coin flap in a donation jar.
#include "ContactReporter.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <vector>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <CollisionSensor DEF="Gate" description="Library fund" enabled="false">
   <MetadataInteger containerField="metadata" name="cents" reference="urn:jar:slot" value="5"/>
   <CollisionCollection containerField="collider">
     <CollidableShape DEF="Coin" containerField="collidables"><Shape containerField="shape"><Cylinder radius=".01" height=".002"/></Shape></CollidableShape>
     <CollidableShape DEF="Flap" containerField="collidables"><Shape containerField="shape"><Box size=".05 .001 .05"/></Shape></CollidableShape>
   </CollisionCollection>
 </CollisionSensor></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &gate = dynamic_cast<xn::CollisionSensor &>(*doc.scene.defs.at("Gate"));
  const int cents =
      dynamic_cast<const xn::MetadataInteger &>(*gate.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  x3d::runtime::ContactReporter reporter;
  reporter.addSensor(&gate);
  x3d::runtime::ResolvedContact coin;
  coin.geometry1 = doc.scene.defs.at("Coin");
  coin.geometry2 = doc.scene.defs.at("Flap");
  int total = 0;
  using Sample = std::vector<x3d::runtime::ResolvedContact>;
  auto feed = [&](const Sample &hits) {
    bool last = gate.getIsActive();
    reporter.report(hits, ctx);
    ctx.process();
    if (gate.getIsActive() && !last)
      total += cents;
  };
  feed({coin});
  if (total != 0 || !gate.getContacts().empty())
    return 1;
  gate.setEnabled(true);
  feed({coin});
  feed({coin});
  if (total != 5)
    return 1;
  feed({});
  feed({coin});
  gate.setEnabled(false);
  feed({coin});
  std::cout << gate.getDescription() << ", " << total << " cents, "
            << gate.getContacts().size() << " retained contact\n";
  return !(total == 10 && gate.getDescription() == "Library fund" &&
           !gate.getIsActive() && gate.getContacts().size() == 1);
}
