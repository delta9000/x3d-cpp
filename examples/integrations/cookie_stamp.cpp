// Estimate icing for a cookie stamp from an eight-sided tracing of its rim.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
namespace sdk = x3d::sdk;
using x3d::core::SFVec2f;

int main() {
  auto press =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
<SplinePositionInterpolator2D DEF="Rim" key="0 .25 .5 .75 1" closed="true"
 keyValue="0 0  4 0  4 4  0 4  0 0">
 <MetadataFloat containerField="metadata" name="icing" reference="urn:baker:grams-per-cm2" value=".25"/>
</SplinePositionInterpolator2D>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  const auto rim = press->scene().defs.at("Rim");
  const auto tag = sdk::readField<x3d::core::SFNode>(*rim, "metadata").value();
  const auto coat =
      sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
  SFVec2f first{}, previous{};
  float area = 0, margin = 0;
  for (int i = 0; i <= 8; ++i) {
    if (press->context().postEvent(rim.get(), "set_fraction", i / 8.f) !=
        sdk::FieldWriteResult::Ok)
      return 1;
    press->tick(i);
    auto p = sdk::readField<SFVec2f>(*rim, "value_changed").value();
    if (i == 0)
      first = p;
    else
      area += .5f * (previous.x * p.y - previous.y * p.x);
    margin = std::max({margin, -p.x, -p.y, p.x - 4, p.y - 4});
    previous = p;
  }
  // Four triangles of base 4 and height 0.5 add 4 to the 16 cm² square.
  std::cout << "Traced area " << area << " cm^2 needs " << coat * area
            << " g icing, margin " << margin << " cm\n";
  return !(first == previous && area == 20 && coat * area == 5 && margin == .5);
}
