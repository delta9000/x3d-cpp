// Check the line of sight through an octagonal cut in a 1.20 by 0.80 m
// bulkhead. A reversed tool path selects the offcut instead of the wall.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
struct Inspection {
  double metal;
  bool centreBlocked, bevelBlocked;
};

Inspection inspect(const std::string &loop) {
  // The knot domain spans 12 by 8, so trim points are in decimetres here.
  const auto xml = R"(<X3D profile="Full" version="4.0"><Scene><Shape>
    <NurbsTrimmedSurface uOrder="2" vOrder="2" uDimension="2" vDimension="2"
        uKnot="0 0 12 12" vKnot="0 0 8 8" uTessellation="5" vTessellation="3">
      <Coordinate containerField="controlPoint" point="0 0 0  1.2 0 0  0 .8 0  1.2 .8 0"/>
      <Contour2D containerField="trimmingContour">
        <ContourPolyline2D controlPoint=")" +
                   loop + R"("/>
      </Contour2D>
    </NurbsTrimmedSurface>
  </Shape></Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing bulkhead");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.empty())
    throw std::runtime_error("no panel triangles");

  const auto point = [&](std::size_t i) {
    return mesh->positions.at(mesh->indices.at(i));
  };
  double metal = 0;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = point(i), b = point(i + 1), c = point(i + 2);
    metal +=
        .5 * std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
  }
  const auto blocked = [&](float x, float y) {
    const auto ray = session->context().pick({{x, y, 1}, {0, 0, -1}});
    if (ray.budgetExceeded)
      throw std::runtime_error("incomplete sight test");
    return ray.hit;
  };
  // The second ray passes inside the bounding square but outside the bevel.
  return {metal, blocked(.6f, .4f), blocked(.42f, .23f)};
}
} // namespace

int main() try {
  const auto wall = inspect("4 3  4 5  5 6  7 6  8 5  8 3  7 2  5 2  4 3");
  const auto plug = inspect("4 3  5 2  7 2  8 3  8 5  7 6  5 6  4 5  4 3");
  std::cout << "Clockwise trim retains " << wall.metal
            << " m^2, centre blocked " << std::boolalpha << wall.centreBlocked
            << "\nReversed trim retains " << plug.metal
            << " m^2, centre blocked " << plug.centreBlocked << '\n';
  constexpr double opening = .4 * .4 - 4 * (.1 * .1 / 2);
  if (!(std::abs(wall.metal - (1.2 * .8 - opening)) < 1e-6 &&
        std::abs(plug.metal - opening) < 1e-6 && !wall.centreBlocked &&
        wall.bevelBlocked && plug.centreBlocked && !plug.bevelBlocked))
    throw std::runtime_error("cut does not match the porthole drawing");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Porthole inspection failed: " << error.what() << '\n';
  return 1;
}
