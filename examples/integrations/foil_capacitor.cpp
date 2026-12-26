// Estimate parallel-plate capacitance from two offset foil layers, ignoring
// fringing.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto board = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1">
  <head><unit category="length" name="millimetre" conversionFactor=".001"/></head>
  <Scene><CADAssembly name="Laminate">
    <CADLayer name="Bottom" visible="true" bboxDisplay="true" bboxCenter="10 5 0" bboxSize="20 10 .04">
      <CADPart translation="10 5 0"><CADFace><Shape DEF="Foil" containerField="shape">
        <Box size="20 10 .04"/></Shape></CADFace></CADPart>
    </CADLayer>
    <CADLayer name="Top" visible="false" bboxDisplay="true" bboxCenter="12 6 .24" bboxSize="20 10 .04">
      <MetadataDouble DEF="Film" name="relative_permittivity" reference="urn:film:grade" value="3" containerField="metadata"/>
      <CADPart translation="12 6 .24"><CADFace><Shape USE="Foil" containerField="shape"/></CADFace></CADPart>
    </CADLayer>
  </CADAssembly></Scene></X3D>)",
                         sdk::Encoding::XML));
  if (board->fullSnapshot().added.size() != 1)
    return 1;
  auto layers = board->extractor().boundingBoxDisplays();
  if (layers.size() != 2)
    return 2;
  if (layers[0].center.z > layers[1].center.z)
    std::swap(layers[0], layers[1]);
  const auto &a = layers[0], &b = layers[1];
  const double er = sdk::readField<x3d::core::MFDouble>(
                        *board->scene().defs.at("Film"), "value")
                        .value()
                        .at(0);
  const double gap = b.center.z - a.center.z - (a.size.z + b.size.z) / 2;
  if (!(gap > 0 && a.size == b.size))
    return 3;
  auto pf = [&](double shift) {
    const auto overlap =
        std::max(0., a.size.x - std::abs(b.center.x + shift - a.center.x)) *
        std::max(0.f, a.size.y - std::abs(b.center.y - a.center.y));
    return 8.8541878128 * er * overlap / gap;
  };
  std::cout << gap * 1e6 << " um film, " << pf(0) << " pF assembled, "
            << pf(.02) << " pF separated laterally\n";
  return !(std::abs(gap - .0002) < 1e-9 && std::abs(pf(0) - 21.5157) < .001 &&
           pf(.02) == 0);
}
