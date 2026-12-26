// Flag overload in an offline hand-controller spring profile.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto pad =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
<SplineScalarInterpolator DEF="Force" key="0 1" keyValue="0 8"
 keyVelocity="1 -1" normalizeVelocity="true">
 <MetadataFloat name="limit" reference="urn:grip:newtons" containerField="metadata" value="8"/>
</SplineScalarInterpolator>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  const auto force = pad->scene().defs.at("Force");
  const auto tag =
      sdk::readField<x3d::core::SFNode>(*force, "metadata").value();
  const auto limit =
      sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
  float peak = 0;
  int clips = 0;
  double work = 0;
  // Eight 1 mm travel increments. Integrate capped force by trapezoids.
  float previous = 0;
  for (int mm = 0; mm <= 8; ++mm) {
    if (pad->context().postEvent(force.get(), "set_fraction", mm / 8.f) !=
        sdk::FieldWriteResult::Ok)
      return 1;
    pad->tick(mm * .01);
    float sample = sdk::readField<float>(*force, "value_changed").value();
    peak = std::max(sample, peak);
    clips += sample > limit;
    float capped = std::clamp(sample, 0.f, limit);
    work += (previous + capped) * .5;
    previous = capped;
    // Normalized endpoint slopes are +8 and -8 N per full stroke.
    if ((mm == 4 && sample != 6) || (mm == 8 && sample != limit))
      return 2;
  }
  std::cout << "Sampled peak " << peak << " N, " << clips
            << " clipped samples, " << work << " mJ delivered\n";
  return !(peak == 8.53125 && clips == 2 && work == 41.71875);
}
