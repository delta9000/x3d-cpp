// Preview a fabric swatch in a dye bath. Compare two acceptance tests on
// normalized RGB values, using the same material a renderer would display.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto vat = R"(<X3D profile="Full" version="4.0"><Scene>
    <ColorDamper DEF="Bath" order="1" tau="0.5" tolerance="0.01"
        initialValue=".875 .75 .625" initialDestination=".125 .25 .375"/>
    <Shape>
      <Appearance><Material DEF="Cloth" diffuseColor=".875 .75 .625"/></Appearance>
      <Box size=".1 .1 .001"/>
    </Shape>
    <ROUTE fromNode="Bath" fromField="value_changed"
           toNode="Cloth" toField="set_diffuseColor"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(vat, sdk::Encoding::XML));
  const auto bath = session->scene().defs.at("Bath");
  session->tick(0);
  const auto initial = session->fullSnapshot();
  if (initial.truncated || initial.added.size() != 1)
    throw std::runtime_error("missing fabric swatch");
  const auto swatch = initial.added.front();
  double channelMatch = -1, rgbMatch = -1, settled = -1;
  std::cout << std::fixed << std::setprecision(6);
  for (int frame = 0; frame <= 12; ++frame) {
    const double seconds = frame * .25;
    if (frame > 0) {
      session->tick(seconds);
      const auto changes = session->delta();
      if (changes.truncated || !changes.updatedGeometry.empty() ||
          (settled < 0 && (changes.updatedMaterial.size() != 1 ||
                           changes.updatedMaterial.front() != swatch)))
        throw std::runtime_error("missing or misdirected colour update");
    }
    const auto rgb = session->extractor().item(swatch).material.phong.diffuse;
    const double dr = rgb.r - .125, dg = rgb.g - .25, db = rgb.b - .375;
    const double worst = std::max({std::abs(dr), std::abs(dg), std::abs(db)});
    const double distance = std::hypot(dr, dg, db);
    const bool active = sdk::readField<bool>(*bath, "isActive").value();
    // A first-order step leaves exp(-t/tau) of the initial difference.
    // The damper tests the preceding sample before taking the next step.
    const double fraction = seconds < 2.75 ? std::exp(-seconds / .5) : 0;
    if (!(std::abs(dr - .75 * fraction) < 1e-6 &&
          std::abs(dg - .50 * fraction) < 1e-6 &&
          std::abs(db - .25 * fraction) < 1e-6) ||
        active != (seconds < 2.75))
      throw std::runtime_error("unexpected swatch colour or bath state");
    if (channelMatch < 0 && worst <= .01)
      channelMatch = seconds;
    if (rgbMatch < 0 && distance <= .01)
      rgbMatch = seconds;
    if (settled < 0 && !active)
      settled = seconds;
    if (frame == 0 || seconds >= 2)
      std::cout << seconds << " s, largest channel error " << worst
                << ", RGB distance " << distance << ", active " << active
                << '\n';
  }
  std::cout << "Channel match at " << channelMatch << " s, RGB match at "
            << rgbMatch << " s, settled at " << settled << " s\n";
  if (channelMatch != 2.25 || rgbMatch != 2.5 || settled != 2.75)
    throw std::runtime_error("incorrect match times");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Dye bath failed: " << error.what() << '\n';
  return 1;
}
