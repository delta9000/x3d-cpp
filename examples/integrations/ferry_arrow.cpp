// Restore a right arrow from the ferry terminal's packed dot-matrix log.
#include "x3d/nodes/SignalPdu.hpp"
#include "x3d/sdk.hpp"

#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto sign =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
    <X3D profile="Full" version="4.1"><Scene>
      <SignalPdu description="Pier B" encodingScheme="16384" tdlType="0"
          dataLength="25" data="32 190 34 127" whichGeometry="-1">
        <MetadataInteger containerField="metadata" name="columns" reference="urn:sign:layout"
            value="5"/>
      </SignalPdu>
      <SignalPdu description="Other format" encodingScheme="16384" tdlType="1"
          dataLength="8" data="255" whichGeometry="-1"/>
      <Shape><PointSet><Coordinate DEF="Lamps"/></PointSet></Shape>
    </Scene></X3D>)",
                                                     sdk::Encoding::XML));
  x3d::core::MFVec3f lit;
  int skipped = 0;
  for (const auto &root : sign->scene().rootNodes) {
    const auto *p = dynamic_cast<const x3d::nodes::SignalPdu *>(root.get());
    if (!p)
      continue;
    if (p->getEncodingScheme() != 16384 || p->getTdlType() != 0) {
      ++skipped;
      continue;
    }
    const auto meta = sdk::readField<x3d::core::SFNode>(*p, "metadata").value();
    if (!meta)
      return 1;
    const int w =
        sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
    if (w <= 0 || p->getDataLength() % w != 0)
      return 2;
    // Top row first, high bit first. Ignore padding after the final lamp.
    for (int i = 0; i < p->getDataLength(); ++i)
      if (p->getData().at(i / 8) & (128 >> (i % 8)))
        lit.push_back({float(i % w), -float(i / w), 0});
  }
  if (sign->context().writeField(sign->scene().defs.at("Lamps").get(), "point",
                                 lit) != sdk::FieldWriteResult::Ok)
    return 3;
  sign->tick(0);
  const auto frame = sign->fullSnapshot();
  if (frame.added.size() != 1 || !sign->extractor().disPduVisuals().empty())
    return 4;
  const auto &dots = sign->extractor().item(frame.added[0]).mesh->positions;
  std::cout << dots.size() << " lit lamps, " << skipped
            << " foreign frames skipped\n";
  return dots.size() != 9 || dots[6].x != 4 || dots[6].y != -2 ||
         dots.back().y != -4 || skipped != 1;
}
