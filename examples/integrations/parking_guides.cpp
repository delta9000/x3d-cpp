// Calibrate a monochrome parking display filmed through tinted, misted glass.
// Choose the smallest integral gain revealing every end of each guide stroke.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;
int main() {
  auto demo = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><LineSet vertexCount="3 2 2">
   <Coordinate point="-1 0 0 -1 1 0 -1 2 0  1 0 0 1 2 0  -1 3 0 1 3 0"/>
   <Color color="0 1 0 0 1 0 0 1 0  1 0 0 1 0 0  1 1 1 1 1 1">
     <MetadataFloat DEF="Filter" containerField="metadata" name="redGreenBlue" reference="urn:display:response" value=".25 .625 .125"/>
   </Color>
   <FogCoordinate depth="0 .25 .5  0 .5  .75 1"/>
 </LineSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto rgb = sdk::readField<x3d::core::MFFloat>(
                 *demo->scene().defs.at("Filter"), "value")
                 .value();
  auto id = demo->fullSnapshot().added.at(0);
  const auto &m = *demo->extractor().item(id).mesh;
  if (m.indices.size() != 8)
    return 1;
  auto signal = [&](auto i) {
    auto c = m.colors.at(i);
    return (rgb.at(0) * c.r + rgb.at(1) * c.g + rgb.at(2) * c.b) *
           (1 - m.fogDepths.at(i));
  };
  // Reconstruct each stroke by index continuity. Zero denotes a blocked guide.
  std::vector<int> gains;
  float weakest = 1;
  for (size_t j = 0; j < m.indices.size(); j += 2) {
    weakest = std::min(
        {weakest, signal(m.indices.at(j)), signal(m.indices.at(j + 1))});
    if (j + 2 < m.indices.size() && m.indices.at(j + 1) == m.indices.at(j + 2))
      continue;
    gains.push_back(weakest == 0 ? 0
                                 : static_cast<int>(std::ceil(.6 / weakest)));
    weakest = 1;
  }
  if (gains.size() != 3)
    return 2;
  std::cout << "Left " << gains[0] << "x, right " << gains[1]
            << "x, blocked guides " << std::count(gains.begin(), gains.end(), 0)
            << '\n';
  return gains != std::vector<int>{2, 5, 0};
}
