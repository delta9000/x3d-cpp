// A pop-up bookshop's cash chart has a switchable mask below zero balance.
// Integrate hours with a cash buffer, splitting spans where the chart crosses
// zero.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto shop = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene><Group>
   <ClipPlane DEF="Mask" enabled="false" plane="0 1 0 0">
     <MetadataInteger DEF="Clock" containerField="metadata" name="hoursPerDivision" reference="urn:bookshop:chart" value="6"/>
   </ClipPlane>
   <Shape><LineSet vertexCount="6">
     <Coordinate point="0 -2 0  2 2 0  4 0 0  6 -1 0  8 1 0  10 1 0"/>
   </LineSet></Shape>
 </Group></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto hours = sdk::readField<x3d::core::MFInt32>(
                   *shop->scene().defs.at("Clock"), "value")
                   .value()
                   .at(0);
  auto duration = [&](const sdk::RenderDelta &frame, bool enabled) {
    const auto &item = shop->extractor().item(frame.added.at(0));
    const auto &m = *item.mesh;
    if (item.clipPlanes.size != unsigned(enabled) || m.indices.size() != 10)
      return -1.;
    double sum = 0;
    for (size_t i = 0; i < m.indices.size(); i += 2) {
      auto a = m.positions.at(m.indices.at(i)),
           b = m.positions.at(m.indices.at(i + 1));
      double span = (b.x - a.x) * hours;
      for (const auto &clip : item.clipPlanes) {
        auto p = clip.planeWorld;
        double u = p.y * a.y + p.w, v = p.y * b.y + p.w;
        if (u < 0 && v < 0)
          span = 0;
        else if (u < 0 || v < 0)
          span *= std::max(u, v) / std::abs(u - v);
      }
      sum += span;
    }
    return sum;
  };
  auto full = duration(shop->fullSnapshot(), false);
  if (shop->context().writeField(shop->scene().defs.at("Mask").get(), "enabled",
                                 true) != sdk::FieldWriteResult::Ok)
    return 1;
  shop->tick(1);
  auto change = shop->delta();
  auto covered = duration(change, true);
  std::cout << covered << " of " << full << " hours covered, " << full - covered
            << " hours below zero\n";
  return !(full == 60 && covered == 36 && change.removed.size() == 1);
}
