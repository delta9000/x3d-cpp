// Audit a fictional transit map. Green districts can reach the clinic in
// ten minutes by bus, orange districts take longer and grey has no service.
// Each line segment carries a two-way travel time with free transfers.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto map = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Shape><IndexedLineSet coordIndex="0 2 3 -1 0 1 2 -1">
      <MetadataInteger DEF="Ride" containerField="metadata"
                       name="minutes" value="12 1 4 6"/>
      <Coordinate DEF="Stops" point="0 0 0  2 2 0  4 0 0  5 0 0  0 -1 0"/>
    </IndexedLineSet></Shape>
    <Shape><PointSet>
      <MetadataInteger DEF="Census" containerField="metadata"
                       name="residents" value="300 500 400 600 200"/>
      <Coordinate USE="Stops"/>
      <Color color="0 1 0  0 1 0  0 1 0  1 .5 0  .5 .5 .5"/>
    </PointSet></Shape>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(map, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto read = [&](const char *name) {
    return sdk::readField<x3d::core::MFInt32>(*defs.at(name), "value").value();
  };
  const auto ride = read("Ride"), population = read("Census");
  const auto frame = session->fullSnapshot();
  const sdk::RenderItem *lines = nullptr, *points = nullptr;
  for (auto id : frame.added) {
    const auto &item = session->extractor().item(id);
    if (item.mesh && item.mesh->topology == sdk::Topology::Lines)
      lines = &item;
    if (item.mesh && item.mesh->topology == sdk::Topology::Points)
      points = &item;
  }
  if (frame.truncated || !lines || !points || !points->mesh->hasColors ||
      lines->mesh->indices.size() != 2 * ride.size() ||
      points->mesh->indices.size() != population.size() ||
      population.size() != 5)
    throw std::runtime_error("incomplete district map");

  // Repeatedly relax both directions from the clinic at district zero.
  // The direct ride to district two is slower than changing buses at one.
  constexpr double offline = std::numeric_limits<double>::infinity();
  std::array<double, 5> minutes{0, offline, offline, offline, offline};
  const auto &routes = *lines->mesh;
  std::set<std::size_t> served;
  for (auto i : routes.indices)
    served.insert(routes.sourceCoordIndex.at(i));
  for (std::size_t pass = 1; pass < minutes.size(); ++pass) {
    for (std::size_t i = 0; i < ride.size(); ++i) {
      const auto a = routes.sourceCoordIndex.at(routes.indices[2 * i]);
      const auto b = routes.sourceCoordIndex.at(routes.indices[2 * i + 1]);
      minutes.at(a) = std::min(minutes.at(a), minutes.at(b) + ride[i]);
      minutes.at(b) = std::min(minutes.at(b), minutes.at(a) + ride[i]);
    }
  }
  if (minutes != std::array{0., 4., 10., 11., offline} || served.size() != 4)
    throw std::runtime_error("incorrect travel times or phantom connection");

  // Counting only route endpoints would drop the unserved island entirely.
  int covered = 0, residents = 0;
  const auto &markers = *points->mesh;
  for (auto i : markers.indices) {
    const auto id = markers.sourceCoordIndex.at(i);
    const auto time = minutes.at(id);
    using x3d::core::SFColorRGBA;
    constexpr SFColorRGBA green{0, 1, 0, 1}, orange{1, .5, 0, 1},
        grey{.5, .5, .5, 1};
    const auto expected = time == offline ? grey : time <= 10 ? green : orange;
    if (markers.colors.at(i) != expected)
      throw std::runtime_error("incorrect service colour");
    residents += population.at(id);
    if (time <= 10)
      covered += population.at(id);
  }
  std::cout << served.size() << " districts on routes, "
            << markers.indices.size() << " on map, " << covered << " of "
            << residents << " within 10 min\n"
            << "District 2 via transfer " << minutes[2] << " min, district 3 "
            << minutes[3] << " min, island unserved\n";
  return covered == 1200 && residents == 2000 ? 0 : 1;
} catch (const std::exception &e) {
  std::cerr << "District access failed: " << e.what() << '\n';
  return 1;
}
