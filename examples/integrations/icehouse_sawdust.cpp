// Pack the space between ice blocks with sawdust. The same block mesh is
// used twice with a gap in between, so count placements and preserve gaps.
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  sdk::SessionOptions opts;
  opts.meshOptions.emitCollisionProxies = true;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <CollisionCollection DEF="Cell" visible="false" bboxDisplay="true" bboxCenter="0 .25 0" bboxSize="1.25 .5 .5">
   <MetadataInteger containerField="metadata" name="bulkDensity" reference="urn:icehouse:kg-per-m3" value="160"/>
   <CollidableShape containerField="collidables" translation="-.3125 .25 0">
    <Shape containerField="shape" DEF="Block"><Box size=".5 .5 .5"/></Shape>
   </CollidableShape>
   <CollidableShape containerField="collidables" translation=".3125 .25 0">
    <Shape containerField="shape" USE="Block"/>
   </CollidableShape>
 </CollisionCollection></Scene></X3D>)",
                         sdk::Encoding::XML),
      opts);
  const auto cell = s->scene().defs.at("Cell");
  const auto &node = dynamic_cast<const xn::CollisionCollection &>(*cell);
  const auto rho =
      dynamic_cast<const xn::MetadataInteger &>(*node.getMetadata())
          .getValue()
          .at(0);
  if (!s->fullSnapshot().added.empty())
    return 1;
  const auto &view = s->extractor();
  const auto box = view.boundingBoxDisplays().at(0);
  const auto bin =
      sdk::Aabb::fromCenterSize(box.center, box.size).transformed(box.world);
  if (s->context().writeField(cell.get(), "visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  const auto blocks = s->delta().added;
  auto volume = [](const sdk::Aabb &b) {
    const auto d = b.size();
    return d.x * d.y * d.z;
  };
  float voids = volume(bin);
  for (auto id : blocks) {
    const auto &item = view.item(id);
    if (item.role != sdk::RenderItem::Role::CollisionProxy)
      return 1;
    const auto ice = view.localBounds(id).transformed(item.worldTransform);
    if (ice.min.y < bin.min.y || ice.max.y > bin.max.y)
      return 1;
    voids -= volume(ice);
  }
  const auto outer = volume(bin) - volume(view.sceneWorldBounds());
  std::cout << 1000 * voids << " L gaps, " << rho * voids << " kg sawdust, "
            << rho * (voids - outer) << " kg between blocks\n";
  return !(box.authored && blocks.size() == 2 && voids * rho == 10 &&
           outer * rho == 5);
}
