// Test whether an observatory's dome slit stays centered during a pause.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
using x3d::core::SFRotation;
int main() {
  auto dome =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
<SquadOrientationInterpolator DEF="Slit" normalizeVelocity="true" key="0 .5 1"
 keyValue="0 1 0 0  0 1 0 1.570796327  0 1 0 1.570796327">
 <MetadataFloat containerField="metadata" name="radius" reference="urn:dome:m" value="2"/>
</SquadOrientationInterpolator>
<SquadOrientationInterpolator DEF="Reference" normalizeVelocity="false" key="0 .5 1"
 keyValue="0 1 0 0  0 1 0 1.570796327  0 1 0 1.570796327"/>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  const auto &defs = dome->scene().defs;
  const auto slit = defs.at("Slit"), reference = defs.at("Reference");
  const auto label =
      sdk::readField<x3d::core::SFNode>(*slit, "metadata").value();
  double radius =
      sdk::readField<x3d::core::MFFloat>(*label, "value").value().at(0);
  for (int frame : {2, 3, 4}) {
    for (auto &bearing : {slit, reference})
      if (dome->context().postEvent(bearing.get(), "set_fraction",
                                    frame * .25f) != sdk::FieldWriteResult::Ok)
        return 1;
    dome->tick(frame);
    auto a = sdk::readField<SFRotation>(*slit, "value_changed").value();
    auto b = sdk::readField<SFRotation>(*reference, "value_changed").value();
    double arc = radius * (a.angle - std::numbers::pi / 2);
    std::cout << "At " << frame << " s dome slit error " << arc * 1000
              << " mm\n";
    // The second segment has a 112.5 degree outgoing control.
    // At its midpoint this pulls the bearing 5.625 degrees past the stop.
    double expected = frame == 3 ? std::numbers::pi / 16 : 0;
    if (!(std::abs(arc - expected) < 1e-5 &&
          std::abs(a.angle - b.angle) < 1e-6 && a.y > .999f))
      return 2;
  }
  return 0;
}
