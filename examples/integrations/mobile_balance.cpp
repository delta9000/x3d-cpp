// Locate the suspension line on a triangular hanging mobile. An ink gradient
// shifts the balance of the film, edge wire and three equal corner beads.
#include "x3d/nodes/ContourPolyline2D.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto doc =
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene><Shape>
    <NurbsTrimmedSurface DEF="Film" uOrder="2" vOrder="2" uDimension="2" vDimension="2"
        uKnot="0 0 .3 .3" vKnot="0 0 .4 .4" uTessellation="5" vTessellation="4">
      <MetadataDouble containerField="metadata" name="sheet" reference="urn:mobile:g-per-m2" value="100"/>
      <Coordinate containerField="controlPoint" point="0 0 0 .3 0 0 0 .4 0 .3 .4 0"/>
      <NurbsTextureCoordinate DEF="Ink" containerField="texCoord" uOrder="2" vOrder="2"
          uDimension="2" vDimension="2" controlPoint="0 0 1 0 0 1 1 1">
        <MetadataDouble containerField="metadata" name="peak" reference="urn:mobile:g-per-m2" value="100"/>
      </NurbsTextureCoordinate>
      <Contour2D DEF="Corners" containerField="trimmingContour">
        <MetadataDouble containerField="metadata" name="bead" reference="urn:mobile:g" value="1"/>
        <ContourPolyline2D DEF="Edge" controlPoint="0 0 .3 0 0 .4 0 0">
          <MetadataDouble containerField="metadata" name="wire" reference="urn:mobile:g-per-m" value="10"/>
        </ContourPolyline2D>
      </Contour2D>
    </NurbsTrimmedSurface></Shape></Scene></X3D>)",
                         sdk::Encoding::XML);
  auto &defs = doc.scene.defs;
  auto scale = [&](const char *key) {
    return sdk::readField<x3d::core::MFDouble>(*defs.at(key)->getMetadata(),
                                               "value")
        .value()
        .at(0);
  };
  auto mesh = x3d::runtime::extract::buildLocalMesh(
      defs.at("Film").get(), x3d::runtime::geo::builtinProjection());
  const auto &path =
      dynamic_cast<const x3d::nodes::ContourPolyline2D &>(*defs.at("Edge"))
          .getControlPoint();
  double mass = 0, moment = 0, dye = 0, shift = 0;
  for (std::size_t i = 1; i < path.size(); ++i) {
    auto a = path[i - 1], b = path[i];
    double wire = scale("Edge") * std::hypot(a.x - b.x, a.y - b.y);
    mass += wire + scale("Corners");
    moment += wire * (a.x + b.x) / 2 + scale("Corners") * a.x;
  }
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
    auto p = [&](int j) { return mesh.positions.at(mesh.indices.at(i + j)); };
    auto a = p(0), b = p(1), c = p(2);
    double area =
        .5 * std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y));
    double x = a.x + b.x + c.x, base = area * scale("Film");
    mass += base;
    moment += base * x / 3;
    // A linear tint attached to a single vertex has its centroid halfway
    // in barycentric weight toward that vertex, with 1/4 on each neighbour.
    for (int j = 0; j < 3; ++j) {
      double ink =
          area * scale("Ink") * mesh.texcoords.at(mesh.indices.at(i + j)).x / 3;
      dye += ink;
      shift += ink * (x + p(j).x) / 4;
    }
  }
  double bare = 1000 * moment / mass,
         printed = 1000 * (moment + shift) / (mass + dye);
  std::cout << "Balance " << bare << " mm bare, " << printed << " mm printed, "
            << mass + dye << " g total\n";
  return !(std::abs(bare - 100) < .001 &&
           std::abs(printed - 2400. / 23) < .001 && std::abs(dye - 2) < .001);
}
