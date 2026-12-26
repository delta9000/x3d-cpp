// Select a 45-minute parking quote where a garage map overlaps a street map.
#include "x3d/sdk.hpp"
#include <iostream>
#include <utility>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  auto maps = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <LayerSet order="1 2" activeLayer="1">
      <Layer DEF="District" visible="true"><OrthoViewpoint/>
        <Shape DEF="Curb"><Box size="4 4 .1"/></Shape>
      </Layer>
      <LayoutLayer DEF="Inset" pickable="true" visible="true">
        <Viewport containerField="viewport" clipBoundary=".5 1 .5 1"/>
        <Layout scaleMode='"PIXEL"' sizeUnits='"PIXEL"' size="400 300"/>
        <Shape DEF="Garage"><Box size="400 300 .1"/></Shape>
      </LayoutLayer>
    </LayerSet>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &ctx = maps->context();
  ctx.setSurface({800, 600});
  maps->tick(0);
  const auto &defs = maps->scene().defs;
  auto quote = [&](int x, int y) {
    std::vector<sdk::PointerState::LayerRay> rays;
    for (const auto &layer : maps->extractor().layers()) {
      const auto r = sdk::viewportRegion(layer.viewport, 800, 600);
      if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height)
        rays.push_back(
            {layer.node, sdk::cameraRay(layer.camera, r, x + 0.5f, y + 0.5f)});
    }
    if (rays.empty())
      return -1;
    ctx.setPointerLayerRays(std::move(rays));
    const auto hit = ctx.pickPointer();
    if (!hit.hit)
      return -1;
    const int perQuarterHour = hit.node == defs.at("Garage").get() ? 125 : 75;
    std::cout << "Pixel " << x << ", " << y << " selects " << hit.node->getDEF()
              << ", " << 3 * perQuarterHour << " cents\n";
    return 3 * perQuarterHour;
  };
  if (quote(399, 450) != 225 || quote(400, 450) != 375 || quote(800, 450) != -1)
    return 1;
  const auto inset = defs.at("Inset");
  if (ctx.postEvent(inset.get(), "set_pickable", false) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  maps->tick(1);
  if (maps->extractor().layers().size() != 2 || quote(600, 450) != 225)
    return 3;
  if (ctx.postEvent(inset.get(), "set_visible", false) !=
      sdk::FieldWriteResult::Ok)
    return 4;
  maps->tick(2);
  return maps->extractor().layers().size() != 1 || quote(600, 450) != 225;
}
