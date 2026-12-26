// Feed a synthetic bifacial panel with two linear radiance ramps.
// Calibration gives equivalent W/m² for a unit hemisphere on each face.
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  auto rack = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Background DEF="Irradiance" skyAngle="1.5707963" skyColor="1 1 1 .2 .2 .2"
 groundAngle="1.5707963" groundColor=".4 .4 .4 .2 .2 .2" transparency=".25">
 <MetadataDouble containerField="metadata" DEF="Gain" name="frontRear" reference="urn:pv:watts-per-square-metre" value="1000 500"/>
</Background></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &gain = dynamic_cast<const x3d::nodes::MetadataDouble &>(
                         *rack->scene().defs.at("Gain"))
                         .getValue();
  const auto integrate = [](const auto &colors, float stop) {
    double sum = 0;
    constexpr double step = std::numbers::pi / 2048;
    for (int i = 0; i < 1024; ++i) {
      const auto a = (i + .5) * step;
      const auto radiance =
          std::lerp(double(colors.at(0).r), double(colors.at(1).r), a / stop);
      sum += radiance * std::sin(2 * a) * step;
    }
    return sum;
  };
  for (int pass = 0; pass < 2; ++pass) {
    if (pass && rack->context().postEvent(
                    rack->scene().defs.at("Irradiance").get(),
                    "set_transparency", 1.f) != sdk::FieldWriteResult::Ok)
      return 1;
    rack->tick(pass);
    const auto bg = rack->extractor().background();
    const auto front = integrate(bg.skyColor, bg.skyAngle.at(0)) * gain.at(0);
    const auto rear =
        integrate(bg.groundColor, bg.groundAngle.at(0)) * gain.at(1);
    const auto effective = (front + rear) * (1 - bg.transparency);
    std::cout << front << " front, " << rear << " rear, " << effective
              << " effective W/m^2\n";
    // The cosine weight is symmetric about 45 degrees, so the mean is
    // the midpoint of each ramp, even with a black backing behind it.
    if (!(std::abs(front - 600) < .001 && std::abs(rear - 150) < .001 &&
          std::abs(effective - (pass ? 0 : 562.5)) < .001))
      return 1;
  }
  return 0;
}
