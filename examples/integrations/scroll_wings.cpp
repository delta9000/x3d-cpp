// Set a projection mask for an expanding paper wing on a rolling scenery flat.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  constexpr auto artwork = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Wing" translation="4 1 0" center="0 .5 0"
       rotation="0 0 1 1.570796327" scale="3 1 1" scaleOrientation="0 0 1 1.570796327"
       visible="false" bboxDisplay="true" bboxCenter="0 1 0" bboxSize=".5 1 .02">
      <MetadataInteger DEF="Raster" containerField="metadata" name="pixels_per_m" reference="urn:scenery:projection" value="80"/>
      <Transform translation="0 1 0"><Shape><Box size=".5 1 .02"/></Shape></Transform>
    </EspduTransform>
  </Scene></X3D>)";
  auto show = sdk::RuntimeSession::create(
      sdk::parseDocument(artwork, sdk::Encoding::XML));
  const auto &view = show->extractor();
  if (!show->fullSnapshot().added.empty())
    return 1;
  const auto guide = view.boundingBoxDisplays().at(0);
  if (!guide.authored)
    return 2;
  const auto mask = sdk::Aabb::fromCenterSize(guide.center, guide.size)
                        .transformed(guide.world);
  const auto &defs = show->scene().defs;
  const int ppm =
      sdk::readField<x3d::core::MFInt32>(*defs.at("Raster"), "value")
          .value()
          .at(0);
  const auto width = std::lround(mask.size().x * ppm),
             height = std::lround(mask.size().y * ppm);
  // The hinge stays fixed while the paper stretches along local Y.
  const auto hinge = guide.world.transformPoint({0, .5, 0});
  if (show->context().writeField(defs.at("Wing").get(), "visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 3;
  show->tick(1);
  show->delta();
  const auto lit = view.sceneWorldBounds();
  std::cout << "Wing mask " << width << " by " << height
            << " px at x = " << mask.min.x << " m, hinge x = " << hinge.x
            << " m\n";
  return !(width == 240 && height == 40 && std::abs(hinge.x - 4) < 1e-5 &&
           std::abs(mask.min.x - 1) < 1e-5 && !lit.empty &&
           std::abs(lit.min.x - mask.min.x) < 1e-5 &&
           std::abs(lit.max.y - mask.max.y) < 1e-5);
}
