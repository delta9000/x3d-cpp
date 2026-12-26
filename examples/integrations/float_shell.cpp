// Estimate the radial wall thickness of a hollow fishing float from an
// off-centre chord. Scene units on the measuring jig are centimetres.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="1 3 0" scale=".01 .01 .01">
      <PickableGroup DEF="Float" objectType='"shell" "trial"'>
        <Shape><Sphere DEF="Air" radius="4"/></Shape>
        <Shape><Sphere DEF="Skin" radius="5"/></Shape>
      </PickableGroup>
      <LinePickSensor DEF="Beam" enabled="true" description="Chord scan"
        objectType='"shell" "trial"' matchCriterion="MATCH_EVERY" sortOrder="ALL_SORTED" intersectionType="GEOMETRY">
        <LineSet vertexCount="2" containerField="pickingGeometry"><Coordinate point="3 0 6  3 0 -6"/></LineSet>
        <PickableGroup USE="Float" containerField="pickTarget"/>
      </LinePickSensor>
    </Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  session->tick(0);
  const auto &defs = session->scene().defs;
  const auto &beam = *defs.at("Beam");
  auto surfaces =
      sdk::readField<x3d::core::MFNode>(beam, "pickedGeometry").value();
  auto points = sdk::readField<x3d::core::MFVec3f>(beam, "pickedPoint").value();
  const auto normals =
      sdk::readField<x3d::core::MFVec3f>(beam, "pickedNormal").value();
  // ALL_SORTED orders surfaces. Each surface contributes its own entry and
  // exit.
  if (surfaces != x3d::core::MFNode{defs.at("Skin"), defs.at("Air")} ||
      points.size() != 4 || normals.size() != 4 || !(points[1].z < points[2].z))
    return 1;
  std::vector<float> radii;
  for (size_t i = 0; i < 4; i++) {
    auto p = points[i], n = normals[i];
    radii.push_back(p.x * n.x + p.y * n.y + p.z * n.z);
  }
  std::ranges::sort(points, [](auto a, auto b) { return a.z > b.z; });
  float nearWall = 10 * (points[0].z - points[1].z),
        farWall = 10 * (points[2].z - points[3].z);
  float gauge = 10 * (radii[0] - radii[2]);
  std::cout << "Beam paths " << nearWall << " and " << farWall
            << " mm, radial wall " << gauge << " mm\n";
  return !(std::abs(gauge - 10) < .002 &&
           std::abs(nearWall - 13.54249) < .002 &&
           std::abs(farWall - nearWall) < .002);
}
