// Mark minutes on a flared water clock supplied at constant flow. Use the
// first whole millimetre at or above each intended water level.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <numbers>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><NurbsSwungSurface DEF="Bowl" solid="false">
      <MetadataDouble containerField="metadata" name="flow" reference="urn:clock:ml-per-s" value="10"/>
      <NurbsCurve2D DEF="Gauge" containerField="profileCurve" order="2" tessellation="100"
          controlPoint=".05 0 .1 .1">
        <MetadataInteger containerField="metadata" name="interval" reference="urn:clock:s" value="60"/>
      </NurbsCurve2D>
      <NurbsCurve2D containerField="trajectoryCurve" order="3" tessellation="32"
        knot="0 0 0 1 1 2 2 3 3 4 4 4" weight="1 .707106781 1 .707106781 1 .707106781 1 .707106781 1"
        controlPoint="1 0 .707106781 .707106781 0 1 -.707106781 .707106781 -1 0
          -.707106781 -.707106781 0 -1 .707106781 -.707106781 1 0"/>
    </NurbsSwungSurface></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &defs = session->scene().defs;
  double flow = sdk::readField<x3d::core::MFDouble>(
                    *defs.at("Bowl")->getMetadata(), "value")
                    .value()
                    .at(0);
  int interval = sdk::readField<x3d::core::MFInt32>(
                     *defs.at("Gauge")->getMetadata(), "value")
                     .value()
                     .at(0);
  auto id = session->fullSnapshot().added.at(0);
  auto mesh = session->extractor().item(id).mesh;
  if (!mesh)
    return 1;
  std::map<int, double> radii;
  for (auto i : mesh->indices) {
    auto p = mesh->positions.at(i);
    radii.emplace(std::lround(p.y * 1000), std::hypot(p.x, p.z) * 1000);
  }
  if (radii.size() != 101)
    return 1;
  std::vector<int> marks;
  double ml = 0;
  for (int mm = 1; mm <= 100; ++mm) {
    double a = radii.at(mm - 1), b = radii.at(mm);
    ml += std::numbers::pi * (a * a + a * b + b * b) / 3000;
    if (ml >= (marks.size() + 1) * interval * flow)
      marks.push_back(mm);
  }
  for (int mm : marks)
    std::cout << "Minute mark at " << mm << " mm\n";
  std::cout << "Overflow after " << ml / flow << " s\n";
  // Inverting V=2π(r³-r0³)/3 gives heights 48.76, 77.41, 98.96
  // and 116.64 mm. The fourth mark is beyond the lip.
  return !(marks == std::vector<int>{49, 78, 99} &&
           std::abs(ml / flow - 183.26) < .01);
}
