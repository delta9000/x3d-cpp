// Budget truckloads of loose spoil for a 30 m utility bore. Four quadratic
// corners enclose the section. Compare a preview mesh with the haul estimate.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
int loads(int segments) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><NurbsPatchSurface DEF="Bore" uDimension="2" vDimension="5" uOrder="2" vOrder="3"
          uTessellation="1" vClosed="true" vTessellation=")" +
                             std::to_string(segments) + R"(">
      <MetadataDouble containerField="metadata" name="swell" reference="urn:haul:ratio" value="1.15"/>
      <Coordinate containerField="controlPoint" point="-1 -1 0 -1 -1 30   1 -1 0 1 -1 30
        1 1 0 1 1 30   -1 1 0 -1 1 30   -1 -1 0 -1 -1 30"/>
    </NurbsPatchSurface></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &bore = *session->scene().defs.at("Bore");
  const double swell =
      sdk::readField<x3d::core::MFDouble>(*bore.getMetadata(), "value")
          .value()
          .at(0);
  const auto id = session->fullSnapshot().added.at(0);
  const auto mesh = session->extractor().item(id).mesh;
  if (!mesh)
    throw std::runtime_error("missing bore wall");
  // A wall triangle with two corners at the portal contributes one chord.
  // Its third corner fixes the length of the parallel-sided bore.
  double volume = 0;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    auto at = [&](int j) {
      return mesh->positions.at(mesh->indices.at(i + j % 3));
    };
    for (int j = 0; j < 3; ++j) {
      auto a = at(j), b = at(j + 1), far = at(j + 2);
      if (a.z == 0 && b.z == 0)
        volume += .5 * (a.x * b.y - b.x * a.y) * far.z;
    }
  }
  const double loose = std::abs(volume) * swell;
  const int trucks = int(std::ceil(loose / 8));
  std::cout << segments << " chords, " << loose << " m^3 loose, " << trucks
            << " loads\n";
  // Each quadrant has x=2t-t², y=1-t² and integral y dx = 5/6 m².
  if (!(std::abs(loose - (segments == 8 ? 103.5 : 115)) < .02))
    throw std::runtime_error("wrong section area");
  return trucks;
}
int main() { return !(loads(8) == 13 && loads(256) == 15); }
