// A cookware inspector estimates a dent from simulated red and blue stripe
// coordinates. Parallel optical axes make disparity independent of lateral
// offset.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <optional>
namespace sdk = x3d::sdk;
int main() {
  auto bench = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <TextureProjector DEF="Left" location="-.05 0 .25" direction="0 0 -1"
     color="1 0 0" fieldOfView="1.570796327" farDistance=".3">
     <MetadataDouble containerField="metadata" name="limit" reference="urn:pan:mm" value="3"/>
     <PixelTexture containerField="texture" image="2 2 1 0 255 0 255"/>
   </TextureProjector>
   <TextureProjector location=".05 0 .25" direction="0 0 -1"
     color="0 0 1" fieldOfView="1.570796327" farDistance=".3">
     <PixelTexture containerField="texture" image="2 2 1 0 255 0 255"/>
   </TextureProjector>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  bench->fullSnapshot();
  auto lenses = bench->extractor().projectors();
  if (lenses.size() != 2)
    return 1;
  if (lenses[0].color.b > lenses[0].color.r)
    std::swap(lenses[0], lenses[1]);
  const auto &left = lenses[0], &right = lenses[1];
  const auto baseline = right.worldLocation.x - left.worldLocation.x;
  const auto tag = sdk::readField<x3d::core::SFNode>(
                       *bench->scene().defs.at("Left"), "metadata")
                       .value();
  const double limit =
      sdk::readField<x3d::core::MFDouble>(*tag, "value").value().at(0);
  auto range = [&](x3d::core::SFVec3f target) -> std::optional<double> {
    float red, blue, t;
    if (!left.project(target, red, t) || !right.project(target, blue, t) ||
        red <= blue)
      return {};
    return baseline / (2 * std::tan(left.fieldOfView * .5) * (red - blue));
  };
  const auto rim = range({.1f, 0, 0}).value();
  const auto depth = 1000 * (range({.02f, 0, -.005f}).value() - rim);
  std::cout << "Pan recess " << depth << " mm against " << limit
            << " mm limit\n";
  return !(std::abs(depth - 5) < .001 && depth > limit &&
           !range({0, 0, -.06f}));
}
