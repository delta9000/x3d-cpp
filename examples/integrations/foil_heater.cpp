// Estimate power dissipated by two orthogonal wings of a folded sheet heater.
// Electrodes run along the two constant-Y edges. Both wings see 12 V.
#include "Vec3.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;

double watts(const std::string &grain) {
  const auto doc =
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><IndexedQuadSet DEF="Foil" normalPerVertex="false" solid="false"
        ccw="false" index="0 3 2 1 1 2 5 4">
      <Coordinate point="0 0 0  .1 0 0  .1 .2 0  0 .2 0  .1 0 .2  .1 .2 .2"/>
      <Normal vector="0 0 1  -1 0 0"/>
      <Tangent vector=")" + grain +
                             R"("/>
      <FloatVertexAttribute name="ohmsPerSquare" numComponents="2"
        value="12 24  12 24  12 24  12 24  12 24  12 24"/>
    </IndexedQuadSet></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML);
  const auto mesh = x3d::runtime::extract::buildLocalMesh(
      doc.scene.defs.at("Foil").get(), x3d::runtime::geo::builtinProjection());
  if (!mesh.hasTangents)
    return -1; // Never assume a grain direction for an incomplete export.
  const auto &resistivity = mesh.vertexAttributes.at(0);
  if (resistivity.components != 2 || mesh.ccw || mesh.solid)
    return -1;
  double sum = 0;
  for (size_t i = 0; i < mesh.indices.size(); i += 3) {
    const auto j = mesh.indices[i];
    const auto p = mesh.positions.at(j),
               q = mesh.positions.at(mesh.indices.at(i + 1)),
               r = mesh.positions.at(mesh.indices.at(i + 2));
    const auto n = mesh.normals.at(j);
    const auto t = mesh.tangents.at(j);
    const auto s = vec::cross(n, {t.x, t.y, t.z});
    const double area =
        -.5 * vec::dot(n, vec::cross(vec::sub(q, p), vec::sub(r, p)));
    // Dissipation density in the two grain directions under a 60 V/m field.
    sum += area * 60 * 60 *
           (t.y * t.y / resistivity.values.at(2 * j) +
            s.y * s.y / resistivity.values.at(2 * j + 1));
  }
  return sum;
}

int main() {
  double cross = watts("0 1 0 1  0 0 1 1"),
         parallel = watts("0 1 0 1  0 1 0 1");
  std::cout << "Cross grain fold " << cross << " W, aligned fold " << parallel
            << " W\n";
  // The first wing has two squares in series and the second just one.
  return std::abs(cross - 12) < 1e-4 && std::abs(parallel - 18) < 1e-4 &&
                 watts("0 1 0 1") == -1
             ? 0
             : 1;
}
