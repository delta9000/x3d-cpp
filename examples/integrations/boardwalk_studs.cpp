// A seaside boardwalk is marked by directional lights. Under an orthographic
// viewing model, find the widest dark gap in a line of studs through spray.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;
int main() {
  constexpr auto row = R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><PointSet>
   <Coordinate point="0 0 0  4 0 0  9 0 0  13 0 0  18 0 0"/>
   <Normal vector="0 0 1  .6 0 .8  0 0 -1  0 0 1  0 0 1"/>
   <FogCoordinate depth="0 .5 0 .75"/>
   <FloatVertexAttribute name="millicandela" numComponents="1" value="50 75 200 100 180">
     <MetadataFloat DEF="Min" containerField="metadata" name="detection" reference="urn:stud:mcd" value="30"/>
   </FloatVertexAttribute>
 </PointSet></Shape></Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(row, sdk::Encoding::XML));
  auto threshold =
      sdk::readField<x3d::core::MFFloat>(*s->scene().defs.at("Min"), "value")
          .value()
          .at(0);
  auto id = s->fullSnapshot().added.at(0);
  const auto &m = *s->extractor().item(id).mesh;
  const auto &peak = m.vertexAttributes.at(0);
  if (m.topology != sdk::Topology::Points || peak.name != "millicandela" ||
      peak.components != 1)
    return 1;
  std::vector<float> visible;
  float gap = 0;
  for (auto i : m.indices) {
    const float intensity = peak.values.at(i) *
                            std::max(0.f, m.normals.at(i).z) *
                            (1 - m.fogDepths.at(i));
    if (intensity < threshold)
      continue;
    auto x = m.positions.at(i).x;
    if (!visible.empty())
      gap = std::max(gap, x - visible.back());
    visible.push_back(x);
  }
  // The stud at 4 m meets the threshold exactly. The brightest aims away.
  std::cout << visible.size() << " lights at or above " << threshold
            << " mcd, largest gap " << gap << " m\n";
  return !(visible == std::vector<float>{0, 4, 18} && gap == 14 &&
           m.fogDepths.back() == .75f);
}
