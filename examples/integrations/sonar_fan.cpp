// Sound a sloping seabed with a fan of straight beams. Assume constant
// sound speed, a stationary boat and one return per beam.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // The survey was drawn at twice the vertical scale. In world metres
  // the bed runs from (-18, -16.5) to (18, -7.5) across the track.
  constexpr auto chart = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform translation="0 -12 0" scale="2 1 2">
      <Shape DEF="Bed"><IndexedFaceSet coordIndex="0 1 2 3 -1">
        <Coordinate point="-9 -4.5 -2   -9 -4.5 2   9 4.5 2   9 4.5 -2"/>
      </IndexedFaceSet></Shape>
    </Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(chart, sdk::Encoding::XML));
  const auto &ctx = session->context();
  constexpr double degrees = 180 / std::numbers::pi;
  constexpr double soundSpeed = 1500; // m/s
  std::cout << std::fixed << std::setprecision(3);
  // Steering commands are metres across per metre down. The SDK returns
  // world distance even for these non-unit rays. Use the hit point directly.
  for (float across : {-2.f, -1.f, -0.5f, 0.f, 0.25f, 0.5f, 1.f, 2.f, 4.f}) {
    const sdk::Ray beam{{0, 0, 0}, {across, -1, 0}};
    const auto echo = ctx.pick(beam);
    const double angle = std::atan(static_cast<double>(across));
    std::cout << angle * degrees << " deg off vertical, ";
    if (echo.budgetExceeded)
      throw std::runtime_error("incomplete seabed search");
    if (across == -2 || across == 4) {
      if (echo.hit)
        throw std::runtime_error("return beyond the surveyed strip");
      std::cout << "no return\n";
      continue;
    }
    if (!echo.hit || !echo.node || echo.node->getDEF() != "Bed")
      throw std::runtime_error("missing seabed echo");

    // Compare the return direction to the world normal using cross and
    // dot products. atan2 stays accurate close to normal incidence.
    const auto n = echo.normal;
    const double incidence =
        std::atan2(std::abs(across * n.y + n.x), n.y - across * n.x);
    const double ms = 2000 * echo.distance / soundSpeed;
    std::cout << echo.distance << " m range, " << -echo.point.y << " m depth, "
              << incidence * degrees << " deg incidence, " << ms
              << " ms round trip\n";

    // The control plane is depth = 12 - x/4 and x = across * depth.
    const double depth = 12 / (1 + across / 4);
    if (!(std::abs(echo.point.y + depth) < 1e-4 &&
          std::abs(echo.point.x - depth * across) < 1e-4 &&
          std::abs(echo.point.z) < 1e-4 &&
          std::abs(echo.distance - depth / std::cos(angle)) < 1e-4))
      throw std::runtime_error("echo disagrees with the control sounding");
    if (!(std::hypot(n.x + 1 / std::sqrt(17.), n.y - 4 / std::sqrt(17.), n.z) <
              1e-5 &&
          std::abs(incidence - std::abs(angle - std::atan(0.25))) < 1e-5))
      throw std::runtime_error("incorrect seabed normal or incidence");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Sonar fan: " << error.what() << '\n';
  return 1;
}
