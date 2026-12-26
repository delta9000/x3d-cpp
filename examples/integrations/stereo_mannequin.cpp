// Align a pair of virtual cameras on a 2 m calibration target. The rig
// looks along world -X and turns the eyes in by atan(16 mm per metre).
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;

int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid DEF="Rig" name="observer" rotation="0 1 0 1.570796327"
        center="0 1.6 0" translation="3 0 0">
      <HAnimJoint DEF="Pivot" name="humanoid_root" containerField="skeleton">
        <HAnimSegment DEF="Head" name="sacrum">
          <HAnimSite DEF="L" name="l_infraorbitale_view" translation="-.032 1.6 0"
              description="Left optical centre" rotation="0 1 0 -.015998635">
            <Viewpoint DEF="LeftCamera" position="0 0 0"/>
          </HAnimSite>
          <HAnimSite DEF="R" name="r_infraorbitale_view" translation=".032 1.6 0"
              description="Right optical centre" rotation="0 1 0 .015998635">
            <Viewpoint position="0 0 0"/>
          </HAnimSite>
        </HAnimSegment>
      </HAnimJoint>
      <HAnimJoint USE="Pivot" containerField="joints"/>
      <HAnimSegment USE="Head" containerField="segments"/>
      <HAnimSite USE="L" containerField="sites"/><HAnimSite USE="R" containerField="sites"/>
      <HAnimSite USE="L" containerField="viewpoints"/><HAnimSite USE="R" containerField="viewpoints"/>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &ctx = s->context();
  const auto &defs = s->scene().defs;
  auto &rig = dynamic_cast<x3d::nodes::HAnimHumanoid &>(*defs.at("Rig"));
  // This list takes the mounts, even though its name suggests cameras.
  if (ctx.writeField(&rig, "viewpoints",
                     x3d::core::MFNode{defs.at("LeftCamera")}) !=
          sdk::FieldWriteResult::Filtered ||
      rig.getViewpoints().size() != 2)
    return 1;
  s->tick(0);
  auto eye = [&](int i) {
    return ctx.worldTransformAny(rig.getViewpoints().at(i).get());
  };
  const auto left = eye(0), right = eye(1);
  const auto a = left.transformPoint({}), b = right.transformPoint({});
  const auto u = left.transformDirection({0, 0, -1}),
             v = right.transformDirection({0, 0, -1});
  // Both centres lie in the same YZ plane. Solve for equal Z at depth d.
  const double baseline = a.z - b.z;
  const double d = baseline / (u.z / u.x - v.z / v.x);
  std::cout << "Camera separation " << 1000 * baseline
            << " mm, convergence depth " << d << " m\n";
  return std::abs(baseline - .064) < 1e-6 && std::abs(d - 2) < 1e-4 &&
                 std::abs(a.x - d - 1) < 1e-4
             ? 0
             : 1;
}
