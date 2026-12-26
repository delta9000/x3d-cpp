// Check the stopping mark for a 100 m shuttle run between tram platforms.
// The timetable allows 20 s of motion and 2 s at rest with the doors open.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // The dispatcher requested 12 s of acceleration and 18 s of braking.
  // Compare those overlapping ramps with the feasible 8 s and 12 s split.
  constexpr auto shuttle = R"(<X3D profile="Full" version="4.0"><Scene>
    <TimeSensor DEF="Trip" cycleInterval="20"/>
    <EaseInEaseOut DEF="Request" key="0 1" easeInEaseOut="0 .6  .9 0"/>
    <EaseInEaseOut DEF="Plan" key="0 1" easeInEaseOut="0 .4  .6 0"/>
    <PositionInterpolator DEF="Rail" key="0 1" keyValue="0 0 0  100 0 0"/>
    <Transform DEF="Car">
      <Transform translation="-6 1.5 0"><Shape><Box size="12 3 2.4"/></Shape></Transform>
    </Transform>
    <ROUTE fromNode="Trip" fromField="fraction_changed" toNode="Request" toField="set_fraction"/>
    <ROUTE fromNode="Trip" fromField="fraction_changed" toNode="Plan" toField="set_fraction"/>
    <ROUTE fromNode="Request" fromField="modifiedFraction_changed" toNode="Rail" toField="set_fraction"/>
    <ROUTE fromNode="Rail" fromField="value_changed" toNode="Car" toField="set_translation"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(shuttle, sdk::Encoding::XML));
  const auto &feed = session->extractor();
  const auto plan = session->scene().defs.at("Plan");
  // Area under a triangular speed curve is distance. A 20 s base and
  // 100 m area imply a 10 m/s peak and a 10/12 m/s² braking rate.
  constexpr double peak = 2 * 100. / 20;
  double previous = 0, brakeStart = 0, topSpeed = 0, difference = 0;
  for (int sample = 0; sample <= 88; ++sample) {
    const double time = sample / 4.;
    session->tick(time);
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("missing tram");
    const auto id = frame.added.front();
    const auto bounds =
        feed.localBounds(id).transformed(feed.item(id).worldTransform);
    const double nose = bounds.max.x;
    const double planned =
        100. * sdk::readField<float>(*plan, "modifiedFraction_changed").value();
    const double remaining = std::max(0., 20 - time);
    const double expected =
        time <= 8 ? .5 * (peak / 8) * time * time
                  : 100 - .5 * (peak / 12) * remaining * remaining;
    if (bounds.empty ||
        !(std::abs(nose - expected) < .0001 &&
          std::abs(nose - planned) < .0001 && nose >= previous && nose <= 100))
      throw std::runtime_error("tram departed braking profile");
    if (time == 8)
      brakeStart = nose;
    topSpeed = std::max(topSpeed, (nose - previous) * 4);
    difference = std::max(difference, std::abs(nose - planned));
    previous = nose;
  }
  // The fastest quarter-second lies just after the peak. Its mean speed
  // is the instantaneous speed 1/8 s into the braking phase.
  if (!(std::abs(topSpeed - (peak - peak / 12 / 8)) < .0002 &&
        std::abs(previous - brakeStart - 60) < .0001))
    throw std::runtime_error("incorrect approach speed or stopping distance");
  std::cout << std::fixed << std::setprecision(3) << "Braking from "
            << brakeStart << " m, stopping distance " << previous - brakeStart
            << " m, fastest 250 ms " << topSpeed
            << " m/s, peak difference from plan " << 1000 * difference
            << " mm\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Tram braking failed: " << error.what() << '\n';
  return 1;
}
