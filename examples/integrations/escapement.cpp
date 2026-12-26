// Check the going train of a longcase clock. A seconds pendulum releases
// half a tooth per beat on a 30-tooth escape wheel. Sample after each beat.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto clockwork = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <OrientationInterpolator DEF="Endpoints" key="0 1"
      keyValue="0 0 -1 0  0 0 -1 6.283185307"/>
  <OrientationInterpolator DEF="Wheel" key="0 .25 .5 .75 1"
      keyValue="0 0 -1 0  0 0 -1 1.570796327  0 0 -1 3.141592654
                0 0 -1 4.712388980  0 0 -1 6.283185307"/>
</Scene></X3D>)";

// Read the bearing of a painted tooth, clockwise from twelve o'clock.
double bearing(const sdk::X3DNode &track) {
  const auto pose =
      sdk::readField<x3d::core::SFRotation>(track, "value_changed").value();
  const auto tooth = sdk::Mat4::rotation(pose).transformDirection({0, 1, 0});
  return std::atan2(tooth.x, tooth.y) * 180. / std::numbers::pi;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(clockwork, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  auto *wheel = defs.at("Wheel").get();
  auto *endpoints = defs.at("Endpoints").get();
  // Two external gear meshes. The third wheel has 64 teeth, the centre
  // wheel has 60, and each mating pinion has 8 leaves.
  constexpr double reduction = (64. / 8) * (60. / 8);
  double previous = 0, travel = 0;
  for (int beat = 0; beat <= 135; ++beat) {
    const float fraction = (beat % 60) / 60.f;
    for (auto *track : {wheel, endpoints})
      if (session->context().postEvent(track, "set_fraction", fraction) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("wheel input rejected");
    session->tick(beat);
    const auto current = bearing(*wheel);
    // A beat moves much less than half a turn. Keep the signed step
    // through the +180 to -180 wrap before applying the gear reduction.
    const auto step = std::remainder(current - previous, 360.);
    previous = current;
    travel += step;
    const double minuteAngle = travel / reduction;
    if (!(std::abs(step - (beat ? 6 : 0)) < .001 &&
          std::abs(minuteAngle - beat / 10.) < .0001))
      throw std::runtime_error("missed tooth or incorrect minute reading");
    if (beat == 15) {
      // The shorter arc between the two endpoint poses barely moves.
      const auto shortArc = bearing(*endpoints);
      std::cout << "First quarter turn, endpoints alone " << shortArc
                << " deg, quarter keys " << current << " deg\n";
      if (!(std::abs(shortArc) < .001 && std::abs(current - 90) < .001))
        throw std::runtime_error("unexpected orientation interpolation");
    }
    if (beat % 60 == 0 || beat == 135)
      std::cout << beat << " beats, escape wheel " << travel / 360
                << " turns, minute hand " << minuteAngle << " deg\n";
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Escapement failed: " << e.what() << '\n';
  return 1;
}
