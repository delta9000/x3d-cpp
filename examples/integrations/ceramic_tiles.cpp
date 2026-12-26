// Sort a two-tile mosaic by glaze for a kiln order. A triangle with mixed
// corner colors cannot be assigned to either single-glaze batch.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
namespace {
// Both tiles are 10 cm high. The exporter welded the seam at x=10 cm,
// leaving the cobalt copies of those corners (4 and 7) unused.
constexpr auto mosaic = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <IndexedQuadSet DEF="Tiles" colorPerVertex="false" index="0 1 2 3  1 5 6 2">
      <Coordinate point="0 0 0  .10 0 0  .10 .10 0  0 .10 0
                         .10 0 0  .25 0 0  .25 .10 0  .10 .10 0"/>
      <Color color="1 0 0  1 0 0  1 0 0  1 0 0
                    0 0 1  0 0 1  0 0 1  0 0 1"/>
    </IndexedQuadSet>
  </Shape>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(mosaic, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected a single mosaic");
  const auto id = frame.added.front();
  const auto inspect = [&](bool split) {
    const auto &mesh = session->extractor().item(id).mesh;
    if (!mesh || mesh->indices.size() != 12 || !mesh->hasColors ||
        mesh->colors.size() != mesh->positions.size())
      throw std::runtime_error("expected four colored triangles");
    double red = 0, cobalt = 0, mixed = 0;
    for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
      const auto a = mesh->indices[i], b = mesh->indices[i + 1],
                 c = mesh->indices[i + 2];
      const auto p = mesh->positions.at(a), q = mesh->positions.at(b),
                 r = mesh->positions.at(c);
      const double area =
          5000.0 * ((q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x));
      if (!(area > 0))
        throw std::runtime_error("tile has zero area or reversed winding");
      const auto glaze = mesh->colors.at(a);
      if (mesh->colors.at(b) != glaze || mesh->colors.at(c) != glaze)
        mixed += area;
      else if (glaze.r == 1 && glaze.b == 0)
        red += area;
      else if (glaze.b == 1 && glaze.r == 0)
        cobalt += area;
      else
        throw std::runtime_error("unknown glaze");
    }
    std::cout << (split ? "Separate" : "Shared") << " seam corners, red " << red
              << ", cobalt " << cobalt << ", mixed " << mixed << " cm^2\n";
    if (!(std::abs(red - 100) < .001 &&
          std::abs(cobalt - (split ? 150 : 0)) < .001 &&
          std::abs(mixed - (split ? 0 : 150)) < .001))
      throw std::runtime_error("unexpected glaze coverage");
  };
  inspect(false);
  auto *tiles = session->scene().defs.at("Tiles").get();
  if (session->context().postEvent(tiles, "set_index",
                                   std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not separate seam corners");
  session->tick(1);
  if (session->delta().updatedGeometry != std::vector{id})
    throw std::runtime_error("missing seam correction");
  inspect(true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Mosaic inspection failed. " << e.what() << '\n';
  return 1;
}
