// Size a transport cradle for a folding model ornithopter. Mirror its
// right wing around x=0. The source scan has a doubled, upright spar.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid DEF="Bird" name="model" skeletalConfiguration="CUSTOM" scale="1 2 1" scaleOrientation="0 0 1 1.570796327"
        jointBindingPositions=".1 0 0  0 0 0" jointBindingRotations="0 0 1 1.570796327  0 0 1 0"
        jointBindingScales="1 2 1  1 1 1">
      <MetadataString containerField="metadata" name="scan" value='"port side mirrored"'/>
      <HAnimJoint DEF="Body" name="humanoid_root" containerField="skeleton">
        <HAnimJoint DEF="Wing" name="vl5" translation=".1 0 0" rotation="0 0 1 1.570796327"
            scaleOrientation="0 0 1 1.570796327" skinCoordIndex="0 1 2" skinCoordWeight="1 1 1"/>
      </HAnimJoint>
      <HAnimJoint USE="Wing" containerField="joints"/>
      <HAnimJoint USE="Body" containerField="joints"/>
      <Coordinate DEF="Sail" containerField="skinCoord" point=".1 0 0 .1 .6 0 .1 0 .2"/>
      <Shape containerField="skin">
        <IndexedTriangleSet index="0 1 2"><Coordinate USE="Sail"/></IndexedTriangleSet>
      </Shape>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &ex = s->extractor();
  const auto id = s->fullSnapshot().added.at(0);
  const auto stream = ex.skinStream(id);
  auto *hinge = s->scene().defs.at("Wing").get();
  // The joint list names the tip first, opposite the hierarchy order.
  if (!stream.binding || !stream.binding->diagnostics.empty() ||
      stream.binding->joints.at(0) != hinge)
    return 1;
  auto fits = [&](double expected) {
    const auto frame = ex.skinFrame(id);
    double reach = 0;
    for (auto p : frame.posedPositions) {
      const auto world = ex.item(id).worldTransform.transformPoint(p);
      reach = std::max(reach, 1000. * world.x);
    }
    const double margin = 500 - 2 * reach;
    std::cout << "Span " << 2 * reach << " mm, remaining width " << margin
              << " mm\n";
    return std::abs(margin - expected) < .01;
  };
  // The outer scale doubles the 100 mm half-body and the restored 300 mm spar.
  if (!fits(100) || s->context().postEvent(hinge, "set_rotation",
                                           x3d::core::SFRotation{0, 0, 1, 0}) !=
                        sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  const auto moved = s->delta();
  return moved.updatedSkinPose.size() == 1 && fits(-1100) ? 0 : 1;
}
