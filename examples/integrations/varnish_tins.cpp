// Keep the ordered varnish tin selected when a smaller size is discontinued.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
int main() {
  auto line = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Switch DEF="Sizes" whichChoice="1" bboxDisplay="true" bboxCenter="0 .01 0" bboxSize=".1 .22 .1">
      <MetadataString name="order" reference="urn:finishes:catalog" value='"Satin"' containerField="metadata"/>
      <Shape DEF="Sample"><Cylinder radius=".05" height=".1"/></Shape>
      <Shape DEF="Satin"><Cylinder radius=".05" height=".15"/></Shape>
      <Shape DEF="Trade"><Cylinder radius=".05" height=".2"/></Shape>
    </Switch>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &feed = line->extractor();
  auto ml = [&] {
    if (line->fullSnapshot().added.size() != 1)
      return -1.;
    const auto can = feed.sceneWorldBounds().size();
    return 1e6 * std::numbers::pi * can.x * can.z * can.y / 4;
  };
  const double initial = ml();
  const auto envelope = feed.boundingBoxDisplays().at(0);
  auto order =
      sdk::readField<x3d::core::SFNode>(*envelope.node, "metadata").value();
  const auto sku =
      sdk::readField<x3d::core::MFString>(*order, "value").value().at(0);
  auto sizes = line->scene().defs.at("Sizes");
  line->removeNode(sizes.get(), "children", 0);
  line->tick(1);
  const double shifted = ml();
  if (feed.sceneWorldBounds().min.y <
      envelope.center.y - envelope.size.y / 2 - 1e-6)
    return 1;
  // Resolve the product name again in the revised list of alternatives.
  const auto stock = line->childNodes(sizes.get(), "children");
  const auto pos =
      std::find(stock.begin(), stock.end(), line->scene().defs.at(sku));
  if (pos == stock.end() ||
      line->context().writeField(sizes.get(), "whichChoice",
                                 int(pos - stock.begin())) !=
          sdk::FieldWriteResult::Ok)
    return 2;
  line->tick(2);
  const double restored = ml();
  std::cout << sku << " capacity " << initial << " mL, after deletion "
            << shifted << " mL, reselected " << restored << " mL\n";
  return !(std::abs(initial - 1178.097) < .01 &&
           std::abs(shifted - 1570.796) < .01 &&
           std::abs(restored - initial) < .01);
}
