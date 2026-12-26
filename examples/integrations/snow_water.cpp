// Estimate water stored across a ski basin from snow depth along the
// surface normal. Unmeasured corners must remain distinguishable from rock.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <set>
namespace sdk = x3d::sdk;
int main() {
  auto basin = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><ElevationGrid xDimension="3" zDimension="2" xSpacing="4" zSpacing="8"
      height="0 3 3 0 3 3" normalPerVertex="false">
  <MetadataDouble DEF="Ratio" containerField="metadata" name="waterFraction"
      reference="urn:snow:bulk" value=".25"/>
  <Normal containerField="normal" vector="-.6 .8 0  0 1 0"/>
  <FloatVertexAttribute DEF="Sounding" containerField="attrib" name="depthMetres"
      numComponents="1" value="1 2 0 1 2"/>
 </ElevationGrid></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &defs = basin->scene().defs;
  const auto ratio =
      sdk::readField<x3d::core::MFDouble>(*defs.at("Ratio"), "value")
          .value()
          .at(0);
  const auto readings =
      sdk::readField<x3d::core::MFFloat>(*defs.at("Sounding"), "value")
          .value()
          .size();
  const auto id = basin->fullSnapshot().added.at(0);
  const auto &m = *basin->extractor().item(id).mesh;
  const auto &depth = m.vertexAttributes.at(0);
  if (depth.name != "depthMetres" || depth.components != 1 ||
      m.indices.size() != 12)
    return 1;
  double water = 0;
  std::set<unsigned> dry, missing;
  for (auto i : m.indices) {
    auto station = m.latticeIndex.at(i);
    double metres = depth.values.at(i);
    if (metres == 0)
      (station < readings ? dry : missing).insert(station);
    // Each corner carries one third of a triangle's surface area.
    water += metres * ratio * (4 * 8 / 6.) / m.normals.at(i).y;
  }
  // The incomplete survey gives a lower bound. Slopes hold 60 and 32 cubic
  // metres of snow.
  std::cout << "At least " << water << " m^3 water, " << dry.size()
            << " dry stations, " << missing.size() << " missing\n";
  return !(std::abs(water - 23) < 1e-5 && dry == std::set<unsigned>{2} &&
           missing == std::set<unsigned>{5});
}
