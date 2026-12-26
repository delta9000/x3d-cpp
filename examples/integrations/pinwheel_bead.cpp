// Count three flashes per turn in a faceted bead scan. Demodulate at
// triple the turntable frequency to suppress lower-order colour changes.
#include "Splats.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  auto scan = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<GaussianSplats positions="0 0 0" scales=".002 .002 .002" orientations="0 0 0 1"
 opacities="1" colorSpace="LIN_REC709_DISPLAY"
 sphericalHarmonicsDegree0Coef0="0 0 0" sphericalHarmonicsDegree1Coef0=".1 0 0"
 sphericalHarmonicsDegree1Coef1=".1 0 0" sphericalHarmonicsDegree1Coef2=".1 0 0"
 sphericalHarmonicsDegree2Coef0=".1 0 0" sphericalHarmonicsDegree2Coef1=".1 0 0"
 sphericalHarmonicsDegree2Coef2=".1 0 0" sphericalHarmonicsDegree2Coef3=".1 0 0"
 sphericalHarmonicsDegree2Coef4=".1 0 0" sphericalHarmonicsDegree3Coef0=".3 0 0"
 sphericalHarmonicsDegree3Coef1=".1 0 0" sphericalHarmonicsDegree3Coef2=".1 0 0"
 sphericalHarmonicsDegree3Coef3=".1 0 0" sphericalHarmonicsDegree3Coef4=".1 0 0"
 sphericalHarmonicsDegree3Coef5=".1 0 0" sphericalHarmonicsDegree3Coef6=".4 0 0">
 <MetadataInteger DEF="Ring" containerField="metadata" name="samples" reference="urn:beads:views-per-turn" value="24"/>
</GaussianSplats></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto n = dynamic_cast<const x3d::nodes::MetadataInteger &>(
                     *scan->scene().defs.at("Ring"))
                     .getValue()
                     .at(0);
  const auto &mesh =
      scan->extractor().item(scan->fullSnapshot().added.at(0)).mesh;
  if (!mesh || !mesh->splats || !mesh->splats->linearColor ||
      mesh->splats->count() != 1 || n <= 6)
    return 1;
  for (int degree : {2, 3}) {
    double sine = 0, cosine = 0;
    for (int i = 0; i < n; ++i) {
      const double a = i * 2 * std::numbers::pi / n;
      const auto c = x3d::runtime::extract::splatColor(
          *mesh->splats, 0,
          {float(.8 * std::cos(a)), float(.8 * std::sin(a)), .6f}, degree);
      sine += c.x * std::sin(3 * a);
      cosine += c.x * std::cos(3 * a);
    }
    // At radius 0.8 the third harmonic has amplitude 0.590044 * 0.8^3 * 0.5.
    const double amplitude = 200 * std::hypot(sine, cosine) / n;
    std::cout << "Degree " << degree << ", red modulation " << amplitude
              << " % of full scale\n";
    if (!(std::abs(amplitude - (degree == 3 ? 15.105116 : 0.)) < .0001))
      return 1;
  }
  return 0;
}
