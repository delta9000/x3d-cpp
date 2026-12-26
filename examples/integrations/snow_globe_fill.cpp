// Budget liquid for a square snow globe with a fully submerged model moon.
// Compare the collision proxy with the solid that displaces the liquid.
#include "BodyShape.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
namespace rt = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <CollisionCollection DEF="Diorama">
  <CollisionSpace DEF="Water" containerField="collidables" useGeometry="false"
     bboxSize=".2 .2 .2" bboxCenter="0 .1 0" visible="false" bboxDisplay="true">
   <MetadataFloat containerField="metadata" name="fillHeight" reference="urn:globe:metres" value=".16"/>
   <CollidableShape containerField="collidables" translation="0 .1 0">
    <Shape containerField="shape"><Sphere radius=".05"/></Shape>
   </CollidableShape>
  </CollisionSpace>
 </CollisionCollection></Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &tank = dynamic_cast<xn::CollisionSpace &>(*doc.scene.defs.at("Water"));
  const auto &group = dynamic_cast<const xn::CollisionCollection &>(
      *doc.scene.defs.at("Diorama"));
  const auto level =
      dynamic_cast<const xn::MetadataFloat &>(*tank.getMetadata())
          .getValue()
          .at(0);
  const auto size = tank.getBboxSize();
  const double bottom = tank.getBboxCenter().y - size.y / 2;
  if (tank.getVisible() || !tank.getBboxDisplay() || level > bottom + size.y)
    return 1;
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  rt::BodyShape model;
  auto build = [&]() {
    const auto filter = rt::colliderFilter(&group);
    return rt::buildBodyShape(rt::listedCollidables(group), ctx.geoProjection(),
                              {}, model, &filter);
  };
  if (!build())
    return 1;
  const auto &proxy = model.shape.parts.at(0);
  if (proxy.shape.kind != rt::ShapeDesc::Kind::Box)
    return 1;
  const auto h = proxy.shape.boxHalfExtents;
  const auto capacity = 1000 * size.x * size.z * (level - bottom);
  const auto coarse = capacity - 8000 * h.x * h.y * h.z;
  tank.setUseGeometry(true);
  if (!build())
    return 1;
  const auto &moon = model.shape.parts.at(0);
  const auto r = moon.shape.sphereRadius;
  if (moon.shape.kind != rt::ShapeDesc::Kind::Sphere ||
      moon.translation.y + r > level || moon.translation.y - r < bottom)
    return 1;
  const auto fill = capacity - 4000 * std::numbers::pi * r * r * r / 3;
  std::cout << "Proxy fill " << coarse << " L, actual " << fill
            << " L, difference " << 1000 * (fill - coarse) << " mL\n";
  return !(std::abs(coarse - 5.4) < 1e-5 && std::abs(fill - 5.8764012) < 1e-5);
}
