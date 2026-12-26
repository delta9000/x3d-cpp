// Recover geological dip from two bedding planes. +Y is up and -Z is grid
// north. The tangent follows strike, with its handedness marking down dip.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><TriangleSet ccw="false" normalPerVertex="false">
      <MetadataDouble DEF="Grid" containerField="metadata" name="northCorrectionDeg"
          reference="urn:strata:grid-to-true" value="12"/>
      <Coordinate point="0 3 0  4 0 0  0 3 2  5 0 0  9 0 0  5 0 2"/>
      <Normal vector=".6 .8 0  0 1 0"/>
      <Tangent vector="0 0 -1 -1  1 0 0 1"/>
    </TriangleSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const double correction =
      sdk::readField<x3d::core::MFDouble>(*s->scene().defs.at("Grid"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  if (m.ccw || m.indices.size() != 6)
    return 1;
  int flat = 0;
  constexpr double degrees = 180 / std::numbers::pi;
  for (size_t j = 0; j < m.indices.size(); j += 3) {
    auto i = m.indices.at(j);
    auto n = m.normals.at(i);
    auto t = m.tangents.at(i);
    double east = t.w * (n.y * t.z - n.z * t.y),
           up = t.w * (n.z * t.x - n.x * t.z);
    double north = t.w * (n.y * t.x - n.x * t.y);
    if (up == 0) {
      ++flat; // A level bed has no preferred azimuth.
      continue;
    }
    double dip = degrees * std::atan2(-up, std::hypot(east, north));
    double bearing =
        std::fmod(360 + degrees * std::atan2(east, north) + correction, 360.);
    std::cout << "Dip " << dip << " degrees toward " << bearing
              << " degrees true\n";
    if (!(std::abs(dip - 36.86989765) < 1e-4 && bearing == 102))
      return 2;
  }
  std::cout << flat << " level bed with undefined bearing\n";
  return flat != 1;
}
