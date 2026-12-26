// Choose a replacement velvet panel for a curtain. The three patches
// agree head-on. Aisle seats reveal a reversal of the pile on cut A.
#include "Splats.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto stage = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<GaussianSplats positions="-.01 0 0 0 0 0 .01 0 0" scales=".004 .004 .001 .004 .004 .001 .004 .004 .001"
 orientations="0 0 0 1 0 0 0 1 0 0 0 1" opacities="1 1 1" colorSpace="LIN_REC709_DISPLAY"
 sphericalHarmonicsDegree0Coef0="0 -1 -1 0 -1 -1 0 -1 -1"
 sphericalHarmonicsDegree1Coef0="0 0 0 0 0 0 0 0 0"
 sphericalHarmonicsDegree1Coef1="0 0 0 0 0 0 0 0 0"
 sphericalHarmonicsDegree1Coef2="0 0 0 0 0 0 0 0 0"
 sphericalHarmonicsDegree2Coef0="0 0 0 0 0 0 0 0 0"
 sphericalHarmonicsDegree2Coef1="0 0 0 0 0 0 0 0 0"
 sphericalHarmonicsDegree2Coef2=".1 0 0 .1 0 0 .1 0 0"
 sphericalHarmonicsDegree2Coef3=".4 0 0 -.4 0 0 .35 0 0"
 sphericalHarmonicsDegree2Coef4="0 0 0 0 0 0 0 0 0">
 <MetadataFloat DEF="Limit" containerField="metadata" name="tolerance" reference="urn:curtain:red-difference" value=".03"/>
</GaussianSplats></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto id = stage->fullSnapshot().added.at(0);
  const auto &mesh = stage->extractor().item(id).mesh;
  if (!mesh || !mesh->splats || mesh->splats->count() != 3 ||
      mesh->splats->shDegree != 2)
    return 1;
  const auto limit = dynamic_cast<const x3d::nodes::MetadataFloat &>(
                         *stage->scene().defs.at("Limit"))
                         .getValue()
                         .at(0);
  int accepted = 0;
  for (int cut : {1, 2}) {
    float worst = 0;
    for (float x : {-.6f, 0.f, .6f}) {
      const x3d::core::SFVec3f view{x, 0, -std::sqrt(1 - x * x)};
      using x3d::runtime::extract::splatColor;
      const auto &swatch = *mesh->splats;
      const float error = std::abs(splatColor(swatch, cut, view).x -
                                   splatColor(swatch, 0, view).x);
      if (x == 0 && error != 0)
        return 1;
      worst = std::max(worst, error);
    }
    accepted += worst < limit;
    std::cout << "Cut " << cut << ", peak red difference " << 100 * worst
              << " percentage points\n";
    if (!(std::abs(worst - (cut == 1 ? .419539 : .0262212)) < 1e-5))
      return 1;
  }
  return accepted == 1 ? 0 : 1;
}
