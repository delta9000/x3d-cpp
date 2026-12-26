// Digitise two perpendicular strokes in millimetres. Lift the pen before
// smoothing finishes and measure stray ink across the second stroke.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using Point = x3d::core::SFVec2f;

void writeStrokes(bool aimAtNextTip) {
  constexpr auto tablet = R"(<X3D profile="Full" version="4.0"><Scene>
    <PositionDamper2D DEF="Nib" initialValue="0 0" initialDestination="3 4"
        tau=".025" order="1" tolerance=".01"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(tablet, sdk::Encoding::XML));
  const auto nib = session->scene().defs.at("Nib");
  auto sample = [&](int milliseconds) {
    session->tick(milliseconds / 1000.);
    return sdk::readField<Point>(*nib, "value_changed").value();
  };
  auto active = [&] { return sdk::readField<bool>(*nib, "isActive").value(); };
  auto post = [&](const char *event, Point point) {
    if (session->context().postEvent(nib.get(), event, point) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("tablet event rejected");
  };
  const auto start = sample(0);
  const auto first = sample(25);
  const double progress = 1 - std::exp(-1.);
  if (start != Point{0, 0} || !active() ||
      !(std::abs(first.x - 3 * progress) < 1e-5 &&
        std::abs(first.y - 4 * progress) < 1e-5))
    throw std::runtime_error("first stroke did not follow the stylus");

  // Pen up. Break the polyline, then plant the nib on a fresh baseline.
  // Both events belong to one timestamp, before the next ink sample.
  const Point anchor{9, 12}, tip{13, 9};
  post("set_value", anchor);
  if (aimAtNextTip)
    post("set_destination", tip);
  if (sample(50) != anchor || active())
    throw std::runtime_error("pen lift did not interrupt the stroke");

  const auto next = sample(75);
  // Resolve the step along the intended (4,-3) stroke and its normal (3,4).
  const double dx = next.x - anchor.x, dy = next.y - anchor.y;
  const double along = (4 * dx - 3 * dy) / 5;
  const double stray = std::abs((3 * dx + 4 * dy) / 5);
  if (!active() ||
      !(std::abs(along - (aimAtNextTip ? 5 * progress : 0)) < 1e-5 &&
        std::abs(stray - (aimAtNextTip ? 0 : 10 * progress)) < 1e-5))
    throw std::runtime_error("unexpected stroke direction after pen lift");
  Point end = next;
  for (int ms = 100; ms <= 250; ms += 25)
    end = sample(ms);
  if (active() || end != (aimAtNextTip ? tip : Point{3, 4}))
    throw std::runtime_error("nib did not settle on the expected endpoint");
  std::cout << (aimAtNextTip ? "Reset and retarget" : "Reset only")
            << ", first 25 ms " << along << " mm along stroke, " << stray
            << " mm sideways, endpoint (" << end.x << ", " << end.y << ") mm\n";
}
} // namespace

int main() try {
  std::cout << std::fixed << std::setprecision(3);
  writeStrokes(false);
  writeStrokes(true);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Calligraphy failed: " << error.what() << '\n';
  return 1;
}
