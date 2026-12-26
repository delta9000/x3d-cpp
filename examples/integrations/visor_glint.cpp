// Trace a collimated beam reflecting from a visor test facet. The rig's
// binding coordinates and normal replace the flat placeholder at import.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <HAnimHumanoid name="visor" skeletalConfiguration="CUSTOM"
        description="Visor coupon" info='"material=mirror"'>
      <HAnimJoint DEF="Stretch" containerField="skeleton" name="humanoid_root"
           skinCoordIndex="0 1 2" skinCoordWeight="1 1 1"/>
      <HAnimJoint USE="Stretch" containerField="joints"/>
      <Coordinate DEF="Flat" containerField="skinCoord" point="0 0 0 .01 0 0 0 .01 0"/>
      <CoordinateDouble containerField="skinBindingCoords" point="0 0 0 .01 0 -.01 0 .01 0"/>
      <Normal DEF="Axis" containerField="skinNormal" vector="0 0 1"/>
      <Normal containerField="skinBindingNormals" vector=".70710678 0 .70710678"/>
      <Shape containerField="skin">
        <IndexedFaceSet coordIndex="0 1 2 -1" normalIndex="0 0 0 -1" normalPerVertex="true">
          <Coordinate USE="Flat"/><Normal USE="Axis"/>
        </IndexedFaceSet>
      </Shape>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &extractor = session->extractor();
  const auto id = session->fullSnapshot().added.at(0);
  auto *joint = session->scene().defs.at("Stretch").get();
  for (float width : {1.f, 2.f}) {
    if (session->context().postEvent(joint, "set_scale",
                                     SFVec3f{width, 1, 1}) !=
        sdk::FieldWriteResult::Ok)
      return 1;
    session->tick(width);
    session->delta();
    const auto mesh = extractor.deformedMesh(id);
    const auto n = mesh.normals.at(0), tangent = mesh.positions.at(1);
    if (!(std::abs(tangent.z + .01) < 1e-6 &&
          std::abs(n.x * tangent.x + n.z * tangent.z) < 1e-6))
      return 1;
    // Incident ray (0,0,-1). The rested ray runs parallel to the screen.
    const double dx = 2 * n.z * n.x, dz = 2 * n.z * n.z - 1;
    if (width == 1) {
      if (!(std::abs(dz) < 1e-6 && dx > .999))
        return 1;
      std::cout << "Resting glint misses screen\n";
    } else {
      if (!(dz > 0))
        return 1;
      const double x = 300 * dx / dz;
      std::cout << "Stretched glint reaches screen at x = " << x << " mm\n";
      // Doubling X makes the normal proportional to (1,0,2).
      if (!(std::abs(x - 400) < .01))
        return 1;
    }
  }
}
