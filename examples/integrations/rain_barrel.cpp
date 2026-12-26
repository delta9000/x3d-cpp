// Merge a late calibration reading into a tapered rain barrel level gauge.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
using Values = x3d::core::MFFloat;
int main() {
  sdk::SceneBuilder gauge(sdk::parseDocument(
      R"(<X3D profile="Immersive" version="4.0"><Scene>
        <ScalarInterpolator DEF="Litres" key="0 .75 1" keyValue="0 74 120"/>
      </Scene></X3D>)",
      sdk::Encoding::XML));
  auto curve = gauge.find("Litres");
  auto fractions = sdk::readField<Values>(*curve, "key").value();
  auto litres = sdk::readField<Values>(*curve, "keyValue").value();
  fractions.push_back(.25f);
  litres.push_back(16);
  curve.set("key", fractions).set("keyValue", litres);
  const auto rejected = sdk::collectRangeWarnings(*curve);
  if (rejected.size() != 1 || rejected.front().fieldName != "key")
    return 1;
  // A key and the corresponding fill volume must travel together.
  std::vector<std::pair<float, float>> points;
  for (std::size_t i = 0; i < fractions.size(); ++i)
    points.emplace_back(fractions[i], litres.at(i));
  std::ranges::sort(points);
  fractions.clear();
  litres.clear();
  for (const auto &[height, volume] : points) {
    fractions.push_back(height);
    litres.push_back(volume);
  }
  curve.set("key", fractions).set("keyValue", litres);
  if (!sdk::collectRangeWarnings(*curve).empty())
    return 1;
  auto display = sdk::RuntimeSession::create(gauge.take());
  display->tick(0);
  const auto sample = [&](float height, double time) {
    if (display->context().postEvent(curve.shared(), "set_fraction", height) !=
        sdk::FieldWriteResult::Ok)
      return -1.f;
    display->tick(time);
    return sdk::readField<float>(*curve, "value_changed").value();
  };
  const float half = sample(.5f, 1), high = sample(.875f, 2);
  std::cout << rejected.front().message() << "\nCorrected half depth " << half
            << " L, seven eighths " << high << " L\n";
  return !(std::abs(half - 45) < .001 && std::abs(high - 97) < .001);
}
