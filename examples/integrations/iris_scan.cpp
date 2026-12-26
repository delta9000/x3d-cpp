// Sample the clear aperture of a slide projector with its iris hidden in the
// drawing.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto bench = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <CADPart name="Optical stop" translation=".1 0 -.2">
      <CADFace name="Iris" visible="false" bboxDisplay="true" bboxCenter=".005 0 0" bboxSize=".04 .04 0">
        <MetadataFloat name="scan_pitch_m" reference="urn:optics:bench" value=".002" containerField="metadata"/>
        <Transform containerField="shape" translation=".005 0 0">
          <Shape DEF="Ring"><Disk2D innerRadius=".009" outerRadius=".02"/></Shape>
        </Transform>
      </CADFace>
    </CADPart>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  if (!bench->fullSnapshot().added.empty())
    return 1;
  const auto stop = bench->extractor().boundingBoxDisplays().at(0);
  const auto center = stop.world.transformPoint(stop.center);
  const auto record =
      sdk::readField<x3d::core::SFNode>(*stop.node, "metadata").value();
  const auto pitch =
      sdk::readField<x3d::core::MFFloat>(*record, "value").value().at(0);
  const int samples = std::lround(stop.size.x / pitch);
  int clear = 0;
  for (int i = 1; i < samples; ++i) {
    const float x = center.x - stop.size.x / 2 + i * pitch;
    const auto ray = bench->context().pick({{x, center.y, 0}, {0, 0, -1}});
    if (ray.budgetExceeded || (ray.hit && ray.node->getDEF() != "Ring"))
      return 2;
    if (!ray.hit)
      ++clear;
  }
  // Each sample represents one pitch. Avoid counting rays outside the rim as
  // open.
  std::cout << clear << " open samples, estimated aperture "
            << clear * pitch * 1000 << " mm at x = " << center.x * 1000
            << " mm\n";
  return !(samples == 20 && clear == 9 && std::abs(center.x - .105) < 1e-6);
}
