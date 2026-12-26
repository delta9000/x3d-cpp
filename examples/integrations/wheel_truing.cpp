// A truing stand magnifies one rim section in the middle of a side monitor.
// The rim is drawn in metres, the technician's tolerance is in millimetres.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;

int main() {
  auto rig =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
<LayerSet order="1" activeLayer="1"><Layer>
  <Viewport containerField="viewport" clipBoundary=".5 1 0 1"/>
  <OrthoViewpoint position="0 0 1" fieldOfView="-.002 -.002 .002 .002"/>
  <Viewport DEF="Rim" containerField="children" clipBoundary=".25 .75 0 1"
    visible="false" bboxDisplay="true" bboxCenter=".0008 0 0" bboxSize=".0004 .006 0">
    <MetadataFloat containerField="metadata" name="tolerance_mm" reference="urn:stand:rim" value=".5"/>
    <Transform translation=".0008 0 0"><Shape><Rectangle2D size=".0004 .006"/></Shape></Transform>
  </Viewport>
</Layer></LayerSet></Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &ctx = rig->context();
  auto &feed = rig->extractor();
  ctx.setSurface({800, 400});
  rig->tick(0);
  if (!rig->fullSnapshot().added.empty())
    return 1;
  const auto rim = feed.boundingBoxDisplays().at(0);
  const auto label = sdk::readField<SFNode>(*rim.node, "metadata").value();
  const auto limit = sdk::readField<MFFloat>(*label, "value").value().at(0);
  if (ctx.postEvent(rig->scene().defs.at("Rim").get(), "set_visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  rig->tick(1);
  const auto id = rig->fullSnapshot().added.at(0);
  const auto &item = feed.item(id);
  const auto region = sdk::viewportRegion(item.viewport, 800, 400);
  const auto camera = feed.layers().at(0).camera;
  const auto x = [&](float px) {
    return sdk::cameraRay(camera, region, px, 200).origin.x;
  };
  const auto section = feed.localBounds(id).transformed(item.worldTransform);
  const float mm = 1000 * (section.center().x - x(600));
  const float pixels = mm / (1000 * (x(601) - x(600)));
  std::cout << "Rim offset " << mm << " mm (" << pixels << " px), excess "
            << mm - limit << " mm\n";
  return !(rim.authored && region.x == 500 && region.width == 200 &&
           std::abs(rim.center.x - section.center().x) < 1e-7 &&
           std::abs(rim.size.x - section.size().x) < 1e-7 &&
           std::abs(mm - limit - .3) < 1e-4 && std::abs(pixels - 40) < .001);
}
