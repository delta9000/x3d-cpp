// Estimate stock for a wire arch between two circuit pads.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace sdk = x3d::sdk;
using x3d::core::SFVec2f;
int main() {
  auto jig =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
<SplinePositionInterpolator2D DEF="Loop" key="0 1" keyValue="0 0  8 0"
 keyVelocity="0 1  0 -3" normalizeVelocity="true">
 <MetadataDouble name="stock" reference="urn:wire:mm" containerField="metadata" value="9.4"/>
</SplinePositionInterpolator2D>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto loop = jig->scene().defs.at("Loop");
  auto label = sdk::readField<x3d::core::SFNode>(*loop, "metadata").value();
  double stock =
      sdk::readField<x3d::core::MFDouble>(*label, "value").value().at(0);
  int tick = 0;
  auto length = [&](int count) {
    SFVec2f last{};
    double sum = 0;
    for (int i = 0; i <= count; ++i) {
      if (jig->context().postEvent(loop.get(), "set_fraction",
                                   float(i) / count) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("wire sample rejected");
      jig->tick(++tick);
      auto p = sdk::readField<SFVec2f>(*loop, "value_changed").value();
      // Both vertical slopes gain the same 8 mm magnitude.
      if (2 * i == count && p != SFVec2f{4, 2})
        throw std::runtime_error("asymmetric arch");
      sum += std::hypot(double(p.x - last.x), double(p.y - last.y));
      last = p;
    }
    return sum;
  };
  double rough = length(2), fine = length(16);
  std::cout << "Two spans " << rough << " mm, sixteen spans " << fine
            << " mm, stock deficit " << fine - stock << " mm\n";
  return !(rough < stock && fine > stock &&
           std::abs(rough - std::sqrt(80.)) < 1e-6 &&
           std::abs(fine - 9.752774826) < 1e-5);
}
