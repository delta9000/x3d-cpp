// A pastry roller stretches circular sugar dots on a strip of fondant.
// Predict the coated area before trimming and flag dots crossing a side.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  constexpr auto strip = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape><PointSet>
    <Coordinate point="2 0 0  10 0 0  18 0 0  28 0 0"/>
    <Matrix3VertexAttribute name="roll" value="
      1 0 0   0 1 0  0 0 1
      1.5 0 0 0 1 0  0 0 1
      2 0 0   0 .5 0 0 0 1
      1 .75 0 0 1 0  0 0 1">
     <MetadataDouble DEF="Recipe" containerField="metadata" name="radiusWidth"
       reference="urn:fondant:mm" value="2 30"/>
    </Matrix3VertexAttribute>
  </PointSet></Shape></Scene></X3D>)";
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(strip, sdk::Encoding::XML));
  auto size = sdk::readField<x3d::core::MFDouble>(*s->scene().defs.at("Recipe"),
                                                  "value")
                  .value();
  auto radius = size.at(0), width = size.at(1);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  const auto &roll = m.vertexAttributes.at(0);
  if (roll.name != "roll" || roll.components != 9)
    return 1;
  double area = 0, trim = 0;
  int clipped = 0, touch = 0;
  for (auto i : m.indices) {
    auto k = 9 * i;
    auto a = roll.values.at(k), b = roll.values.at(k + 1),
         c = roll.values.at(k + 3), d = roll.values.at(k + 4);
    area += std::numbers::pi * radius * radius * std::abs(a * d - b * c);
    // A sheared circle can cross a cut even when its area is unchanged.
    auto half = radius * std::hypot(a, b);
    double x = m.positions.at(i).x;
    auto over = half - std::min(x, width - x);
    clipped += over > 0;
    touch += over == 0;
    trim = std::max(trim, over);
  }
  std::cout << area << " mm^2 of sugar, " << clipped << " dot over by " << trim
            << " mm\n";
  return !(std::abs(area - 56.548667765) < 1e-6 && clipped == 1 && touch == 1 &&
           trim == .5);
}
