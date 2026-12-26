// Two projectors share a video feed on a cylindrical theatre backdrop.
// Measure the usable blend arc after each lens loses its soft inner edge.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  auto theatre =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <LayerSet DEF="Stage" order="1 2" activeLayer="1">
  <MetadataDouble name="radius_m" value="6" reference="urn:stage:cyclorama" containerField="metadata"/>
  <Layer>
   <MetadataDouble name="soft_edge_m" value=".15" reference="urn:lens:left" containerField="metadata"/>
   <Viewport containerField="viewport" clipBoundary="0 .5 0 1"/>
   <Viewpoint position="0 0 0" orientation="0 1 0 .872664626" fieldOfView="1.570796327"/>
  </Layer>
  <Layer>
   <MetadataDouble name="soft_edge_m" value=".25" reference="urn:lens:right" containerField="metadata"/>
   <Viewport containerField="viewport" clipBoundary=".5 1 0 1"/>
   <Viewpoint position="0 0 0" orientation="0 1 0 -.872664626" fieldOfView="1.570796327"/>
  </Layer>
 </LayerSet>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto metres = [](const sdk::X3DNode &n) {
    const auto tag = sdk::readField<SFNode>(n, "metadata").value();
    return sdk::readField<MFDouble>(*tag, "value").value().at(0);
  };
  const double radius = metres(*theatre->scene().defs.at("Stage"));
  for (const int height : {300, 600}) {
    theatre->context().setSurface({1200, height});
    theatre->tick(height / 300);
    const auto layers = theatre->extractor().layers();
    if (layers.size() != 2)
      return 1;
    double overlap = 0;
    for (const auto &layer : layers) {
      const auto pane = sdk::viewportRegion(layer.viewport, 1200, height);
      const auto ray = sdk::cameraRay(layer.camera, pane, 600, height / 2);
      const double inward =
          layer.ordinal == 1 ? ray.direction.x : -ray.direction.x;
      overlap +=
          radius * std::atan2(inward, -ray.direction.z) - metres(*layer.node);
    }
    // Each lens covers 126.87 degrees in widescreen but only 90 in square
    // format.
    std::cout << height << " feed rows, signed blend arc " << overlap << " m\n";
    if (!(std::abs(overlap - (height == 300 ? 2.4138 : -1.4472)) < .001))
      return 2;
  }
}
