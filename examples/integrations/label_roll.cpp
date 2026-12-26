// A die reaches a 100 mm square label at 400 ms. Replay a camera correction
// at two display rates and decide whether all four corners are in register.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
double inspect(int frameMs, int stepMs) {
  // The bottom edge is aligned. At the top, the left and right marks
  // miss their targets by (3,-4) mm and (-6,-8) mm respectively.
  constexpr auto roll = R"(<X3D profile="Full" version="4.0"><Scene>
    <TexCoordDamper2D DEF="Align" order="2" tau=".1" tolerance=".0001"
        initialValue="0 0  1 0  .94 .92  .03 .96"
        initialDestination="0 0  1 0  1 1  0 1"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(roll, sdk::Encoding::XML));
  const auto align = session->scene().defs.at("Align");
  using Marks = x3d::core::MFVec2f;
  const Marks corners{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  const Marks initialError{{0, 0}, {0, 0}, {-6, -8}, {3, -4}};
  constexpr double limitMm = .75;
  int firstPass = -1;
  double atDie = -1;
  for (int ms = 0; ms <= 500; ms += stepMs) {
    // A slow display can still advance the damper on a fixed clock.
    session->tick(ms / 1000.);
    if (ms % frameMs != 0)
      continue;
    const auto marks = sdk::readField<Marks>(*align, "value_changed").value();
    if (marks.size() != corners.size() ||
        !sdk::readField<bool>(*align, "isActive").value())
      throw std::runtime_error("lost a mark or settled too early");

    // Two equal exponential stages leave a^n * (1 + n*(1-a))
    // of each original offset after n equal steps, a = exp(-step/tau).
    const double residual =
        std::exp(-ms / 100.) *
        (1 + (ms / stepMs) * (1 - std::exp(-stepMs / 100.)));
    double worst = 0;
    for (std::size_t i = 0; i < marks.size(); ++i) {
      const double dx = 100. * (marks[i].x - corners[i].x);
      const double dy = 100. * (marks[i].y - corners[i].y);
      if (!(std::abs(dx - initialError[i].x * residual) < 1e-5 &&
            std::abs(dy - initialError[i].y * residual) < 1e-5))
        throw std::runtime_error("corner correction disagrees with reference");
      worst = std::max(worst, std::hypot(dx, dy));
    }
    if (worst <= limitMm && firstPass < 0)
      firstPass = ms;
    if (ms == 400)
      atDie = worst;
  }
  if (firstPass != (stepMs == 100 ? 400 : frameMs == 25 ? 425 : 500))
    throw std::runtime_error("wrong first acceptable frame");
  for (int t = 500 + stepMs; t <= 2000; t += stepMs)
    session->tick(t / 1000.);
  if (sdk::readField<bool>(*align, "isActive").value() ||
      sdk::readField<Marks>(*align, "value_changed").value() != corners)
    throw std::runtime_error("label never settled");
  std::cout << frameMs << " ms display, " << stepMs
            << " ms steps, worst corner " << atDie << " mm at die, "
            << (atDie <= limitMm ? "cut" : "hold")
            << ", first acceptable frame " << firstPass << " ms\n";
  return atDie;
}
} // namespace

int main() try {
  std::cout << std::fixed << std::setprecision(3);
  const double slow = inspect(100, 100);
  const double fast = inspect(25, 25);
  const double fixed = inspect(100, 25);
  if (!(slow < .75 && fast > .75 && std::abs(fixed - fast) < 1e-5))
    throw std::runtime_error("fixed clock did not reproduce the inspection");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Label alignment failed: " << error.what() << '\n';
  return 1;
}
