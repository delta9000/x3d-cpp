// Find the wavelength interval admitted by a mask over a spectrograph.
// Physical detector position and the 400 to 700 nm calibration texture
// have different rational maps from the same optical parameter.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  const auto doc =
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><NurbsTrimmedSurface DEF="Slit" solid="false" uClosed="false" vClosed="false"
       uDimension="2" vDimension="2" uOrder="2" vOrder="2" weight="1 2 1 2"
       uKnot="0 0 4 4" vKnot="0 0 1 1" uTessellation="8" vTessellation="2">
      <Coordinate containerField="controlPoint" point="0 0 0 .2 0 0 0 .01 0 .2 .02 0"/>
      <NurbsTextureCoordinate containerField="texCoord" weight="1 3 1 3"
         uDimension="2" vDimension="2" uOrder="2" vOrder="2"
         uKnot="0 0 1 1" vKnot="0 0 1 1" controlPoint="0 0  3 0  0 1  3 3"/>
      <Contour2D containerField="trimmingContour">
        <ContourPolyline2D controlPoint="1 .1  3 .1  3 .9  1 .9  1 .1"/>
      </Contour2D>
    </NurbsTrimmedSurface></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML);
  const auto mesh = x3d::runtime::extract::buildLocalMesh(
      doc.scene.defs.at("Slit").get(), x3d::runtime::geo::builtinProjection());
  if (mesh.indices.empty() || mesh.solid)
    throw std::runtime_error("missing mask opening");
  double blue = 700, red = 400, left = 100, right = 0;
  for (auto i : mesh.indices) {
    const double x = 1000 * mesh.positions.at(i).x;
    const double nm = 400 + 300. * mesh.texcoords.at(i).x;
    // Eliminate u from x=200u/(1+u) mm and s=3u/(1+2u).
    if (!(std::abs(nm - (400 + 900 * x / (200 + x))) < .001))
      throw std::runtime_error("detector calibration drift");
    left = std::min(left, x);
    right = std::max(right, x);
    blue = std::min(blue, nm);
    red = std::max(red, nm);
  }
  std::cout << right - left << " mm active, " << blue << " to " << red
            << " nm\n";
  const auto admits = [&](int nm) { return nm >= blue && nm <= red; };
  return std::abs(left - 40) < .001 && std::abs(right - 600. / 7) < .001 &&
                 std::abs(blue - 550) < .001 && std::abs(red - 670) < .001 &&
                 !admits(549) && admits(620) && !admits(671)
             ? 0
             : 1;
}
