// A cutaway viewer can probe a hidden service layer behind a wall panel.
// Limit selection to the depth the operator is inspecting.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <LayerSet order="1 2" activeLayer="1">
      <Layer DEF="Room" objectType='"finish"'>
        <Transform translation="0 0 -.025">
          <Shape DEF="Panel"><Box size="3 2 .05"/></Shape>
        </Transform>
      </Layer>
      <Layer DEF="Services" visible="false" pickable="true" objectType='"air"'>
        <Transform translation="0 0 -.25">
          <Shape DEF="Duct"><Cylinder radius=".125" height="2"/></Shape>
        </Transform>
      </Layer>
    </LayerSet>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &ctx = session->context();
  session->tick(0);
  auto &defs = session->scene().defs;
  const auto room = defs.at("Room").get(), services = defs.at("Services").get();
  const sdk::Ray ray{{0, 0, 1}, {0, 0, -1}};
  const auto wall = ctx.pick(ray);
  if (!wall.hit || wall.layer != room || wall.node != defs.at("Panel").get())
    return 1;
  auto probe = [&](float range) {
    ctx.setPointerLayerRays({{room, ray, 2.f}, {services, ray, range}});
    return ctx.pickPointer();
  };
  // Range starts at the camera. The first metre is open room.
  auto shallow = probe(1.124f), edge = probe(1.125f), off = probe(0);
  if (!shallow.hit || !edge.hit || !off.hit || shallow.node != wall.node ||
      edge.node != defs.at("Duct").get() || off.node != wall.node)
    return 1;
  double recess = 1000 * (edge.distance - wall.distance);
  std::cout << "Duct depth " << recess << " mm, at 124 mm selected "
            << shallow.node->getDEF() << ", at 125 mm selected "
            << edge.node->getDEF() << '\n';
  return !(std::abs(recess - 125) < .001 &&
           std::abs(wall.distance - 1) < .0001);
}
