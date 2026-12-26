// Count guide stars through a diamond cutout on a finder card. The mock
// catalogue is already projected onto the card at 10 mm per degree.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  // Slide the mask one degree east. Its two halves are drawn in opposite
  // winding orders and share the full east-west diagonal.
  constexpr auto chart = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform scale=".01 .01 .01">
      <Shape><Polypoint2D point="1 0, 3 0, 5 0, -2 .75, 2 2.25,
                                 2 2.26, 1 -2, -1 -1, -1 -2, -4 0"/></Shape>
      <Transform translation="1 0 0">
        <Shape><TriangleSet2D vertices="-4 0, 4 0, 0 3, -4 0, 4 0, 0 -3"/></Shape>
      </Transform>
    </Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(chart, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("incomplete finder card");
  const sdk::RenderItem *stars = nullptr, *mask = nullptr;
  for (auto id : frame.added) {
    const auto &item = session->extractor().item(id);
    if (item.mesh->topology == sdk::Topology::Points)
      stars = &item;
    else if (item.mesh->topology == sdk::Topology::Triangles)
      mask = &item;
  }
  if (!stars || !mask || stars->mesh->indices.size() != 10 ||
      mask->mesh->indices.size() != 6)
    throw std::runtime_error("missing catalogue points or mask triangles");

  // Convert both meshes to the same physical coordinates before testing.
  struct Point {
    double x, y;
  };
  const auto mm = [](const sdk::RenderItem &item, std::size_t i) {
    const auto p = item.worldTransform.transformPoint(
        item.mesh->positions.at(item.mesh->indices.at(i)));
    return Point{1000. * p.x, 1000. * p.y};
  };
  // The SDK winds both faces toward +Z. A positive perpendicular distance
  // is inside. Include stars on an edge to within one micrometre.
  const auto side = [](Point a, Point b, Point p) {
    const double dx = b.x - a.x, dy = b.y - a.y;
    return (dx * (p.y - a.y) - dy * (p.x - a.x)) / std::hypot(dx, dy);
  };
  int visible = 0, shared = 0;
  for (std::size_t i = 0; i < stars->mesh->indices.size(); ++i) {
    const auto p = mm(*stars, i);
    int hits = 0;
    for (std::size_t j = 0; j < mask->mesh->indices.size(); j += 3) {
      const auto a = mm(*mask, j), b = mm(*mask, j + 1), c = mm(*mask, j + 2);
      if (std::min({side(a, b, p), side(b, c, p), side(c, a, p)}) >= -.001)
        ++hits;
    }
    // Check each star against the diamond equation, including one just
    // 0.1 mm above the north-east rim and another exactly on it.
    const double offset = std::abs(p.x - 10) / 40 + std::abs(p.y) / 30;
    if ((hits > 0) != (offset <= 1.000001))
      throw std::runtime_error("wrong visibility at star " + std::to_string(i));
    visible += hits > 0;
    shared += hits == 2;
  }
  std::cout << visible << " visible of " << stars->mesh->indices.size()
            << " stars, " << shared << " on the shared diagonal, "
            << visible + shared << " triangle hits\n";
  if (visible != 7 || shared != 3)
    throw std::runtime_error("incorrect guide star selection");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Finder card failed: " << e.what() << '\n';
  return 1;
}
