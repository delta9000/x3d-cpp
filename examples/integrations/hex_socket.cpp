// Check a hexagonal puzzle peg against a socket rotated 15 degrees.
// The sensor tests location. The host tests rotational symmetry.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
#include <string>
namespace sdk = x3d::sdk;
using x3d::core::SFRotation;
int main() {
  auto puzzle =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <Transform DEF="Peg"/>
 <Transform rotation="0 0 1 .261799388">
  <TransformSensor DEF="Hole" enabled="true" description="Hex socket" size=".1 .1 .02">
   <MetadataInteger name="sides" reference="urn:puzzle:polygon" containerField="metadata" value="6"/>
   <Transform containerField="targetObject" USE="Peg"/>
  </TransformSensor>
 </Transform>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  const auto &defs = puzzle->scene().defs;
  auto hole = defs.at("Hole");
  auto label = sdk::readField<x3d::core::SFNode>(*hole, "metadata").value();
  auto sides =
      sdk::readField<x3d::core::MFInt32>(*label, "value").value().at(0);
  const auto name = sdk::readField<std::string>(*hole, "description").value();
  constexpr auto rad = std::numbers::pi / 180;
  int fits = 0, t = 0;
  for (int degrees : {45, 74, 135}) {
    SFRotation pose{0, 0, 1, float(degrees * rad)};
    if (puzzle->context().postEvent(defs.at("Peg").get(), "set_rotation",
                                    pose) != sdk::FieldWriteResult::Ok)
      return 1;
    puzzle->tick(++t);
    if (!sdk::readField<bool>(*hole, "isActive").value())
      return 2;
    auto relative =
        sdk::readField<SFRotation>(*hole, "orientation_changed").value();
    auto edge = sdk::Mat4::rotation(relative).transformDirection({1, 0, 0});
    double angle = std::atan2(edge.y, edge.x) / rad;
    double error = std::abs(std::remainder(angle, 360. / sides));
    std::cout << name << " at " << degrees << " deg, error " << error
              << " deg\n";
    if (!(std::abs(error - (degrees == 45   ? 30
                            : degrees == 74 ? 1
                                            : 0)) < .001))
      return 3;
    fits += error <= 1.5;
  }
  if (puzzle->context().writeField(hole.get(), "enabled", false) !=
      sdk::FieldWriteResult::Ok)
    return 4;
  puzzle->tick(++t);
  return fits != 2 || sdk::readField<bool>(*hole, "isActive").value();
}
