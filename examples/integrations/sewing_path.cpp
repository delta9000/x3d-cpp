// Preview a curved seam at two feed rates. Check the vertical error at
// each needle drop, including the two drops after the pattern ends.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
using Point = x3d::core::SFVec2f;

double sew(int advance) {
  // Pattern coordinates in mm. The endpoint tangents give the parabola
  // x = 16u, y = 16u(1-u), a 4 mm rise across a 16 mm opening.
  constexpr auto pattern = R"(<X3D profile="Full" version="4.0"><Scene>
    <SplinePositionInterpolator2D DEF="Seam" key="0 1" keyValue="0 0  16 0"
                                  keyVelocity="16 16  16 -16"/>
    <PositionChaser2D DEF="Needle" initialValue="0 0" initialDestination="0 0"
                      duration=".125"/>
    <ROUTE fromNode="Seam" fromField="value_changed" toNode="Needle" toField="set_destination"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(pattern, sdk::Encoding::XML));
  const auto seam = session->scene().defs.at("Seam");
  const auto needle = session->scene().defs.at("Needle");
  const auto height = [](double x) { return x * (1 - x / 16); };

  const int last = 16 / advance;
  double worst = 0, remaining = 0;
  for (int drop = 0; drop <= last + 2; ++drop) {
    if (drop <= last && session->context().postEvent(seam.get(), "set_fraction",
                                                     float(drop) / last) !=
                            sdk::FieldWriteResult::Ok)
      throw std::runtime_error("pattern advance rejected");
    session->tick(drop / 16.);
    const auto target = sdk::readField<Point>(*seam, "value_changed").value();
    const auto actual = sdk::readField<Point>(*needle, "value_changed").value();
    const bool moving = sdk::readField<bool>(*needle, "isActive").value();
    const double x = std::min(drop, last) * advance;
    if (!(target.x == x && target.y == height(x)))
      throw std::runtime_error("pattern missed the seam");

    // The chaser takes two drops per move. At a drop, the previous
    // command has half weight and all earlier moves have finished.
    const double expected = std::clamp((drop - 1.5) * advance, 0., 16.);
    const double error = height(actual.x) - actual.y;
    if (!(std::abs(actual.x - expected) < 1e-5 && error >= -1e-5))
      throw std::runtime_error("unexpected needle position");
    worst = std::max(worst, error);
    if (drop == last) {
      remaining = target.x - actual.x;
      if (!moving || std::abs(remaining - 1.5 * advance) > 1e-5)
        throw std::runtime_error("lost the final approach");
    }
    if (drop == last + 2 && (moving || actual != Point{16, 0}))
      throw std::runtime_error("seam did not finish");
  }
  // A chord of horizontal span d lies d^2/64 below this arc at its centre.
  if (!(std::abs(worst - advance * advance / 64.) < 1e-5))
    throw std::runtime_error("wrong chord error");
  std::cout << advance * 16 << " mm/s, peak vertical error " << worst << " mm, "
            << remaining << " mm still to feed at last command\n";
  return worst;
}
} // namespace

int main() try {
  const double fast = sew(4), slow = sew(2);
  if (!(fast > .1 && slow <= .1))
    throw std::runtime_error("unexpected result for the 0.1 mm seam allowance");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Sewing path failed: " << e.what() << '\n';
  return 1;
}
