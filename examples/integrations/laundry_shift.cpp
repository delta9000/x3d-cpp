// A laundry dashboard addresses dryers by exported station name. Each
// completed cycle handles 8 kg. Never schedule two jobs on one alias.
#include "x3d/sdk.hpp"
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  auto source = sdk::parseDocument(R"(<X3D profile="Immersive" version="4.1">
    <Scene>
      <TimeSensor DEF="Unit7" cycleInterval="720" loop="true"/>
      <TimeSensor DEF="Unit9" cycleInterval="900" loop="true"/>
      <EXPORT localDEF="Unit7" AS="West" description="Linen &amp; cotton"/>
      <EXPORT localDEF="Unit9" AS="West" description="Denim"/>
    </Scene></X3D>)",
                                   sdk::Encoding::XML);
  // Both descriptions raise the minimum edition, but the version report
  // lists the feature once. Alias conflicts must be checked separately.
  const auto notes = sdk::versionUsesAbove(source.scene, {4, 0});
  if (notes.size() != 1 || notes.front().label() != "EXPORT.description" ||
      !source.scene.exports.at(1).aliasConflict)
    throw std::runtime_error("missing dashboard diagnostics");
  const auto publish = [](const sdk::X3DDocument &d) {
    return sdk::parseDocument(sdk::VrmlWriter{}.writeDocument(d),
                              sdk::Encoding::ClassicVRML);
  };
  const auto capacity = [](const sdk::Scene &scene) {
    int kg = 0;
    for (const auto &port : scene.exports) {
      if (port.aliasConflict)
        continue;
      const auto &dryer = *scene.defs.at(port.localDEF);
      const auto period =
          sdk::readField<double>(dryer, "cycleInterval").value();
      if (!(period > 0))
        throw std::runtime_error("invalid dryer cycle");
      kg += 8 * static_cast<int>(std::floor(7200 / period));
    }
    return kg;
  };
  const auto limited = publish(source);
  const auto before = capacity(limited.scene);
  source.scene.exports.at(1).as = "East";
  const auto repaired = publish(source);
  const auto after = capacity(repaired.scene);
  std::cout << "Two-hour shift " << before << " kg with duplicate station, "
            << after << " kg after reassigning "
            << repaired.scene.exports.at(1).alias() << '\n';
  if (before != 80 || after != 144 || limited.scene.exports.size() != 2 ||
      !sdk::validate(repaired).valid() ||
      repaired.scene.exports.at(0).description != "Linen & cotton" ||
      repaired.scene.exports.at(1).description != "Denim")
    throw std::runtime_error("station metadata or capacity lost");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
