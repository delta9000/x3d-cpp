// Only the live dart board should receive the projected bonus grid.
// The practice board behind it shares the very same Shape.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  auto club = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <Group>
    <TextureProjectorParallel DEF="Bonus" description="doubles round" global="false" on="false"
      fieldOfView="-.2 -.2 .2 .2" direction="0 0 -1" location="0 0 1">
     <MetadataInteger containerField="metadata" name="multiplier" reference="urn:darts:league" value="2"/>
     <PixelTexture containerField="texture" image="2 2 1 5 10 15 20"/>
    </TextureProjectorParallel>
    <Shape DEF="Board"><Rectangle2D size=".5 .5"/></Shape>
   </Group>
   <Transform translation="0 0 -.2"><Shape USE="Board"/></Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto boards = club->fullSnapshot();
  auto &feed = club->extractor();
  auto *bonus = club->scene().defs.at("Bonus").get();
  if (!feed.projectors().empty() ||
      club->context().postEvent(bonus, "set_on", true) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  club->tick(1);
  club->delta();
  const auto grid = feed.projectors().at(0);
  auto meta = sdk::readField<x3d::core::SFNode>(*bonus, "metadata").value();
  const int multiplier =
      sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  int points = 0, matches = 0;
  for (auto id : boards.added) {
    const auto &board = feed.item(id);
    for (float x : {-.1f, .1f, .21f}) {
      float s, t;
      if (!grid.project(board.worldTransform.transformPoint({x, .1f, 0}), s, t))
        continue;
      ++matches;
      if (sdk::projectorApplies(grid, board))
        points += multiplier * grid.texture.inlinePixels.data.at(
                                   2 * int(t * 2) + int(s * 2));
    }
  }
  std::cout << sdk::readField<std::string>(*bonus, "description").value()
            << " earned " << points << " points from " << matches
            << " geometric hits\n";
  return matches != 4 || points != 70;
}
