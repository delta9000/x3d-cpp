// Measure a transverse section of a cave whose roof and floor were surveyed
// as one mesh. The passage has a single air gap at each station.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto passage = R"(<X3D profile="Interchange" version="4.0"><Scene>
  <Transform translation="0 -30 0">
    <Shape DEF="Gallery">
      <IndexedFaceSet solid="false" coordIndex="0 1 3 2 -1  2 3 5 4 -1
                                               6 8 9 7 -1  8 10 11 9 -1">
        <Coordinate point="-4 1 -2  -4 1 2    0 5 -2   0 5 2   4 1 -2  4 1 2
                           -4 0 -2  -4 0 2    0 -2 -2  0 -2 2  4 0 -2  4 0 2"/>
      </IndexedFaceSet>
    </Shape>
  </Transform>
</Scene></X3D>)";

// pickAll reports the closest intersection for each placement. For the
// opposite boundary of this same mesh, also survey from below the passage.
std::optional<double> clearance(const sdk::RuntimeSession &session, float x) {
  const auto down = session.pickAll(sdk::Ray{{x, 0, 0}, {0, -1, 0}});
  const auto up = session.pickAll(sdk::Ray{{x, -40, 0}, {0, 1, 0}});
  if (down.budgetExceeded || up.budgetExceeded)
    throw std::runtime_error("incomplete cave survey");
  if (!down.total && !up.total)
    return std::nullopt;
  if (down.total != 1 || up.total != 1 ||
      down.hits.at(0).node != up.hits.at(0).node)
    throw std::runtime_error("ambiguous section");
  const auto roof = down.hits.at(0).point.y;
  const auto floor = up.hits.at(0).point.y;
  const double height = roof - floor;
  std::cout << "Offset " << x << " m, roof depth " << -roof
            << " m, floor depth " << -floor << " m, clearance " << height
            << " m\n";
  if (!(std::abs(roof - (-25 - std::abs(x))) < 1e-4 &&
        std::abs(floor - (-32 + 0.5 * std::abs(x))) < 1e-4))
    throw std::runtime_error("section disagrees with surveyed slopes");
  return height;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(passage, sdk::Encoding::XML));
  // Midpoint integration is exact on each linear, one-metre strip.
  double area = 0;
  for (float x = -3.5f; x < 4; x += 1)
    area += clearance(*session, x).value();
  const auto centre = clearance(*session, 0).value();
  std::cout << "Section area " << area << " m^2, central clearance " << centre
            << " m\n";
  // A 1 m slot across 8 m plus a triangle 8 m wide and 6 m high.
  if (!(std::abs(area - 32) < 1e-4 && std::abs(centre - 7) < 1e-4) ||
      clearance(*session, 4.5f))
    throw std::runtime_error("wrong area, centre height or survey boundary");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Cave section failed: " << e.what() << '\n';
  return 1;
}
