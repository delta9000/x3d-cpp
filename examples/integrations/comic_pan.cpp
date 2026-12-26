// Return to the reader's last comic panel after switching to a close-up.
// The zoom camera changes framing without moving to its authored bookmark.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto comic =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <NavigationInfo transitionType='"TELEPORT"'/>
 <OrthoViewpoint DEF="Read" description="Page" retainUserOffsets="true" fieldOfView="-1 -1 1 1">
  <MetadataFloat name="panel_spacing_m" value="2.5" reference="urn:strip:spacing" containerField="metadata"/>
 </OrthoViewpoint>
 <OrthoViewpoint DEF="Zoom" description="Closeup" position="12 0 10" jump="false" fieldOfView="-.5 -.5 .5 .5"/>
 <Shape DEF="First"><Rectangle2D size="2 2"/></Shape>
 <Transform translation="2.5 0 0"><Shape DEF="Last"><Rectangle2D size="2 2"/></Shape></Transform>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &ctx = comic->context();
  auto *page = comic->scene().defs.at("Read").get();
  auto *zoom = comic->scene().defs.at("Zoom").get();
  const auto meta =
      sdk::readField<x3d::core::SFNode>(*page, "metadata").value();
  const float pitch =
      sdk::readField<x3d::core::MFFloat>(*meta, "value").value().at(0);
  comic->tick(0);
  ctx.setViewpointOffset(page, {sdk::Mat4::translation({pitch, 0, 0})});
  comic->tick(1);
  const auto inspect = [&](sdk::X3DNode *view, int time, float expected) {
    if (ctx.postEvent(view, "set_bind", true) != sdk::FieldWriteResult::Ok)
      return false;
    comic->tick(time);
    const auto camera = ctx.cameraOf(nullptr);
    const auto ray = sdk::cameraRay(camera, {0, 0, 800, 800}, 400, 400);
    const auto panel = ctx.pick(ray);
    const float width = camera.orthoBounds()[2] - camera.orthoBounds()[0];
    std::cout << view->getDEF() << " centre " << ray.origin.x << " m, field "
              << width << " m\n";
    return panel.hit && panel.node->getDEF() == "Last" &&
           std::abs(ray.origin.x - 2.5) < .001 && width == expected;
  };
  return !(inspect(zoom, 2, 1) && inspect(page, 3, 2) &&
           sdk::readField<x3d::core::SFVec3f>(*zoom, "position")->x == 12);
}
