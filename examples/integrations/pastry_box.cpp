// Quote board and scoring for a 240 x 160 x 50 mm pastry carton. The shop
// tapes the corners, so the flat pattern has six panels and no glue tabs.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

int main() try {
  // Base, front, back, left, right and a lid hinged to the back.
  constexpr auto blank = R"(<X3D profile="Full" version="4.0">
    <head><unit category="length" name="millimetre" conversionFactor="0.001"/></head>
    <Scene><Shape><QuadSet>
      <Coordinate point="0 0 0, 240 0 0, 240 160 0, 0 160 0,
                         0 -50 0, 240 -50 0, 240 0 0, 0 0 0,
                         0 160 0, 240 160 0, 240 210 0, 0 210 0,
                         -50 0 0, 0 0 0, 0 160 0, -50 160 0,
                         240 0 0, 290 0 0, 290 160 0, 240 160 0,
                         0 210 0, 240 210 0, 240 370 0, 0 370 0"/>
    </QuadSet></Shape></Scene>
  </X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(blank, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing carton blank");
  const auto &mesh = *session->extractor().item(frame.added.front()).mesh;
  if (mesh.topology != sdk::Topology::Triangles || mesh.indices.size() != 36 ||
      mesh.sourceCoordIndex.size() != mesh.positions.size())
    throw std::runtime_error("expected twelve triangles with source corners");

  // Each panel owns four distinct coordinate IDs. Match neighbours on the
  // shop's millimetre grid but keep panel IDs to recognise internal diagonals.
  using Point = std::pair<long, long>;
  using Edge = std::pair<Point, Point>;
  std::map<Edge, std::vector<unsigned>> owners;
  const auto corner = [&](std::size_t i) {
    const auto p = mesh.positions.at(mesh.indices.at(i));
    const Point grid{std::lround(1000. * p.x), std::lround(1000. * p.y)};
    if (!(std::hypot(1000. * p.x - grid.first, 1000. * p.y - grid.second) <
          .001))
      throw std::runtime_error("corner off the cutting grid");
    return grid;
  };
  long twiceArea = 0;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
    const auto panel = mesh.sourceCoordIndex.at(mesh.indices.at(i)) / 4;
    for (std::size_t j = 0; j < 3; ++j) {
      if (mesh.sourceCoordIndex.at(mesh.indices.at(i + j)) / 4 != panel)
        throw std::runtime_error("triangle spans two panels");
      const auto a = corner(i + j), b = corner(i + (j + 1) % 3);
      owners[std::minmax(a, b)].push_back(panel);
      twiceArea += a.first * b.second - a.second * b.first;
    }
  }
  int diagonals = 0, folds = 0;
  double score = 0;
  for (const auto &[edge, panels] : owners) {
    if (panels.size() == 1)
      continue; // Free edge.
    if (panels.size() != 2)
      throw std::runtime_error("overlapping panels");
    if (panels.front() == panels.back()) {
      ++diagonals;
      continue;
    }
    ++folds;
    const auto &[a, b] = edge;
    score += std::hypot(a.first - b.first, a.second - b.second);
  }
  const double grams = twiceArea * .5e-6 * 320; // 320 g/m² board.
  std::cout << folds << " folds, " << score << " mm to score, " << diagonals
            << " diagonals skipped, " << grams << " g per carton\n";
  // Three long hinges and two short ones. Check stock against the closed
  // cuboid's surface area, independently of the flat pattern.
  constexpr double area = 2 * (.24 * .16 + .24 * .05 + .16 * .05);
  if (!(folds == 5 && diagonals == 6 && score == 3 * 240 + 2 * 160 &&
        std::abs(grams - 320 * area) < .001))
    throw std::runtime_error("incorrect carton material or crease allowance");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Carton quote failed: " << e.what() << '\n';
  return 1;
}
