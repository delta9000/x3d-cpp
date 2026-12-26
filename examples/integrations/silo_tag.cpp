// Track the clearance between a floating inventory label and a cylindrical
// silo.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto yard = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Viewpoint DEF="View" position="0 0 5"/>
    <Billboard DEF="Tag" axisOfRotation="0 1 0" visible="false"
               bboxDisplay="true" bboxCenter="1.2 0 0" bboxSize=".6 .2 0">
      <MetadataFloat name="silo_radius_m" reference="urn:storage:silo" value=".85" containerField="metadata"/>
      <Transform translation="1.2 0 0"><Shape><Rectangle2D size=".6 .2"/></Shape></Transform>
    </Billboard>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &feed = yard->extractor();
  auto &ctx = yard->context();
  const auto &nodes = yard->scene().defs;
  if (!yard->fullSnapshot().added.empty() ||
      ctx.postEvent(nodes.at("Tag").get(), "visible", true) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  yard->tick(1);
  const auto id = yard->delta().added.at(0);
  auto front = feed.sceneWorldBounds().center();
  if (ctx.postEvent(nodes.at("View").get(), "position",
                    x3d::core::SFVec3f{5, 2, 0}) != sdk::FieldWriteResult::Ok)
    return 2;
  yard->tick(2);
  const auto change = yard->delta();
  if (change.updatedTransform.size() != 1 ||
      change.updatedTransform.front() != id || !change.updatedGeometry.empty())
    return 3;
  const auto outline = feed.boundingBoxDisplays().at(0);
  auto edge = outline.center;
  edge.x -= outline.size.x / 2;
  const auto near = outline.world.transformPoint(edge);
  const auto info =
      sdk::readField<x3d::core::SFNode>(*outline.node, "metadata").value();
  const double radius =
      sdk::readField<x3d::core::MFFloat>(*info, "value").value().at(0);
  const double clearance = 1000 * (std::hypot(near.x, near.z) - radius);
  std::cout << "Tag centre starts at x = " << front.x
            << " m, near edge turns to z = " << near.z << " m, clearance "
            << clearance << " mm\n";
  return !(std::abs(front.x - 1.2) < 1e-5 && std::abs(near.z + .9) < 1e-5 &&
           std::abs(feed.sceneWorldBounds().max.z - near.z) < 1e-5 &&
           std::abs(clearance - 50) < .001);
}
