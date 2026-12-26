// A Sudoku editor reserves a square stamp of three pencil marks per row.
// Preflight the hidden overlay before allowing it to cover adjacent rows.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;

int main() {
  auto board =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <LayerSet order="1"><LayoutLayer>
  <LayoutGroup DEF="Pencil" visible="false" bboxDisplay="true" bboxCenter=".05 0 0" bboxSize=".9 .9 0">
   <Layout DEF="Cell" sizeUnits='"PIXEL"' size="90 60" scaleMode='"STRETCH"'>
    <MetadataInteger name="columns" reference="urn:sudoku:candidates" value="3" containerField="metadata"/>
   </Layout>
   <Transform translation=".05 0 0"><Shape><Rectangle2D size=".9 .9"/></Shape></Transform>
  </LayoutGroup>
 </LayoutLayer></LayerSet>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &ctx = board->context();
  ctx.setSurface({900, 600});
  board->tick(0);
  auto &feed = board->extractor();
  if (!board->fullSnapshot().added.empty())
    return 1;
  const auto cell = board->scene().defs.at("Cell");
  const auto tag = sdk::readField<SFNode>(*cell, "metadata").value();
  const int columns = sdk::readField<MFInt32>(*tag, "value").value().at(0);
  const auto stamp = feed.boundingBoxDisplays().at(0);
  // The default layer spans two metres vertically.
  const float top =
      300 * stamp.world
                .transformPoint(
                    {stamp.center.x, stamp.center.y + stamp.size.y / 2, 0})
                .y;
  const float excess =
      top - sdk::readField<MFFloat>(*cell, "size").value().at(1) / 2;
  if (ctx.postEvent(cell.get(), "set_size", MFFloat{60, 60}) !=
          sdk::FieldWriteResult::Ok ||
      ctx.postEvent(board->scene().defs.at("Pencil").get(), "set_visible",
                    true) != sdk::FieldWriteResult::Ok)
    return 2;
  board->tick(1);
  const auto id = board->fullSnapshot().added.at(0);
  const auto bounds =
      feed.localBounds(id).transformed(feed.item(id).worldTransform);
  const float slot = bounds.size().x * 300 / columns;
  std::cout << "Initial row spill " << excess << " px, corrected pencil slot "
            << slot << " px\n";
  return !(std::abs(excess - 10.5) < .001 && std::abs(slot - 18) < .001 &&
           bounds.max.y * 300 < 30);
}
