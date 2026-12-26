// A radial point follower taps a leather stippling stylus once per cam lobe.
// Count minima on the periodic rim, including the one at the UV seam.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><NurbsPatchSurface DEF="Cam" uDimension="5" vDimension="2" uOrder="3" vOrder="2"
        uClosed="true" uTessellation="64" vTessellation="1">
      <MetadataInteger containerField="metadata" name="shaft" reference="urn:stipple:rpm" value="900"/>
      <Coordinate containerField="controlPoint" point=".04 0 0 0 0 .04 -.04 0 0 0 0 -.04 .04 0 0
                        .04 .01 0 0 .01 .04 -.04 .01 0 0 .01 -.04 .04 .01 0"/>
    </NurbsPatchSurface></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &cam = *s->scene().defs.at("Cam");
  const int rpm =
      sdk::readField<x3d::core::MFInt32>(*cam.getMetadata(), "value")
          .value()
          .at(0);
  const auto mesh = s->extractor().item(s->fullSnapshot().added.at(0)).mesh;
  if (!mesh)
    return 1;
  std::map<float, x3d::core::SFVec3f> rim;
  for (auto i : mesh->indices)
    if (mesh->texcoords.at(i).y == 0)
      rim.emplace(mesh->texcoords.at(i).x, mesh->positions.at(i));
  if (rim.size() != 65 || rim.at(0) != rim.at(1))
    return 1;
  std::vector<double> radius;
  for (auto [u, p] : rim)
    if (u < 1)
      radius.push_back(1000. * std::hypot(p.x, p.z));
  int dips = 0;
  const auto n = radius.size();
  for (std::size_t i = 0; i < n; ++i)
    dips +=
        radius[i] < radius[(i + n - 1) % n] && radius[i] < radius[(i + 1) % n];
  auto [low, high] = std::minmax_element(radius.begin(), radius.end());
  std::cout << "Stroke " << *high - *low << " mm, " << rpm * dips / 60.
            << " taps/s\n";
  // At a knot two controls contribute equally. Halfway, the central
  // control contributes 3/4 while its two neighbours cancel.
  return !(rpm * dips == 3600 && std::abs(*low - std::sqrt(800.)) < .0001 &&
           std::abs(*high - 30) < .0001);
}
