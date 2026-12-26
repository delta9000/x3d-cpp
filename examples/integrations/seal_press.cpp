// A flexible pad presses a seal into a wax sample. Compare a depth
// gauge in the picking system with the displaced working surface.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <HAnimSite name="seal_tip" center="0 0 0" scale="1.5 1 1"
        scaleOrientation="0 1 0 1.570796327" bboxCenter="0 0 .002"
        bboxSize=".02 .02 .004" visible="true" bboxDisplay="false">
      <MetadataString containerField="metadata" name="pad" value='"silicone"'/>
      <Coordinate DEF="Face" containerField="coord"
          point="-.01 -.01 .004  .01 -.01 .004  0 .01 .004"/>
      <HAnimDisplacer DEF="Yield" containerField="displacers" weight="0"
          coordIndex="0 1 2" displacements="0 0 -.004  0 0 -.004  0 0 -.004"/>
      <Shape><IndexedFaceSet coordIndex="0 1 2 -1">
        <Coordinate USE="Face"/>
      </IndexedFaceSet></Shape>
    </HAnimSite>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &ctx = s->context();
  const auto id = s->fullSnapshot().added.at(0);
  auto *pad = s->scene().defs.at("Yield").get();
  // Rotating the scale axes gives 6 mm of world travel from 4 mm locally.
  double time = 0;
  for (float travel : {.5f, 1.f, 0.f}) {
    if (ctx.postEvent(pad, "set_weight", travel) != sdk::FieldWriteResult::Ok)
      return 1;
    s->tick(++time);
    const auto change = s->delta();
    const auto &item = s->extractor().item(id);
    if (change.updatedGeometry.size() != 1 || !item.mesh ||
        item.mesh->positions.size() != 3)
      return 1;
    double surface = 0;
    for (auto point : item.mesh->positions)
      surface += 1000 * item.worldTransform.transformPoint(point).z / 3;
    const auto gauge = ctx.pick({{0, 0, .02f}, {0, 0, -1}});
    if (!gauge.hit)
      return 1;
    const double depth = 1000 * gauge.point.z - surface;
    std::cout << "Pad height " << std::lround(surface) << " mm, gauge overread "
              << std::lround(depth) << " mm\n";
    if (!(std::abs(surface - 6 * (1 - travel)) < .001 &&
          std::abs(depth - 6 * travel) < .001))
      return 1;
  }
}
