// Select a frame spacer for a shallow relief. The curator hides the
// construction set, while the independently placed artwork stays visible.
#include "x3d/nodes/NurbsSet.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto scene = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><NurbsPatchSurface DEF="Wave" uDimension="3" vDimension="2" uOrder="3" vOrder="2"
        uTessellation="4" vTessellation="1">
      <Coordinate containerField="controlPoint" point="0 0 0 .3 0 .12 .6 0 0  0 .8 0 .3 .8 .12 .6 .8 0"/>
    </NurbsPatchSurface></Shape>
    <NurbsSet DEF="Guide" visible="false" bboxDisplay="false" tessellationScale="2"
        bboxCenter=".3 .4 .06" bboxSize=".6 .8 .12">
      <MetadataDouble containerField="metadata" name="airGap" reference="urn:framing:m" value=".005"/>
      <NurbsPatchSurface USE="Wave" containerField="geometry"/>
    </NurbsSet></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &guide = dynamic_cast<const x3d::nodes::NurbsSet &>(
      *scene->scene().defs.at("Guide"));
  const auto c = guide.getBboxCenter(), size = guide.getBboxSize();
  const double gap =
      sdk::readField<x3d::core::MFDouble>(*guide.getMetadata(), "value")
          .value()
          .at(0);
  const auto frame = scene->fullSnapshot();
  if (guide.getVisible() || guide.getBboxDisplay() || frame.added.size() != 1)
    return 1;
  const auto mesh = scene->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->indices.empty())
    return 1;
  double peak = 0;
  for (auto p : mesh->positions) {
    if (std::abs(p.x - c.x) > size.x / 2 || std::abs(p.y - c.y) > size.y / 2 ||
        std::abs(p.z - c.z) > size.z / 2)
      return 1;
    peak = std::max(peak, double(p.z));
  }
  // The quadratic arch attains half its middle control height at u=1/2.
  const double needed = 1000 * (peak + gap);
  const double reserve = 1000 * (c.z + size.z / 2 + gap);
  std::cout << "Glass depth " << needed << " mm by surface, " << reserve
            << " mm by box\n";
  return !(std::abs(needed - 65) < .001 && std::abs(reserve - 125) < .001 &&
           needed > 60 && needed < 70 && reserve > 70);
}
