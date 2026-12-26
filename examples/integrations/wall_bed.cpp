// Will the extended bed clear the lintel when stowed upright?
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto bed = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <CADPart DEF="Deck" name="Folding bed" center="-.8 0 0" translation=".8 .4 0"
           scaleOrientation="0 1 0 1.57079633" scale="1 1 1.25"
           rotation="0 0 1 1.57079633" visible="false"
           bboxDisplay="true" bboxCenter=".02 0 0" bboxSize="1.64 .08 .8">
    <MetadataDouble name="lintel_m" reference="urn:survey:loft" value="2.425" containerField="metadata"/>
    <CADFace name="Slab"><Shape containerField="shape"><Box size="1.6 .08 .8"/></Shape></CADFace>
  </CADPart></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &feed = bed->extractor();
  if (!bed->fullSnapshot().added.empty())
    return 1;
  const auto outlines = feed.boundingBoxDisplays();
  if (outlines.size() != 1 || !outlines.front().authored)
    return 2;
  const auto &deck = outlines.front();
  const auto record =
      sdk::readField<x3d::core::SFNode>(*deck.node, "metadata").value();
  const double lintel =
      sdk::readField<x3d::core::MFDouble>(*record, "value").value().at(0);
  // The scale frame turns the Z stretch along the length of the deck.
  auto tip = deck.center;
  tip.x += deck.size.x / 2;
  const double allowance = 1000 * (lintel - deck.world.transformPoint(tip).y);
  if (bed->context().writeField(bed->scene().defs.at("Deck").get(), "visible",
                                true) != sdk::FieldWriteResult::Ok)
    return 3;
  bed->tick(1);
  if (bed->delta().added.size() != 1)
    return 4;
  const auto slab = feed.sceneWorldBounds();
  const double gap = 1000 * (lintel - slab.max.y);
  std::cout << "Lintel clearance " << std::lround(gap) << " mm at slab, "
            << std::lround(allowance) << " mm with assembly allowance\n";
  return !(std::abs(slab.min.y - .4) < 1e-5 && std::abs(gap - 25) < .01 &&
           std::abs(allowance + 25) < .01);
}
