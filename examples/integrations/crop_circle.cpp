// Plan one 8 mm watering pass of a centre pivot. The map shows straight
// chords, but the sprinkler tip follows a circle between their endpoints.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // Sweep from south to east, crossing the angle wrap at the east gate.
  constexpr auto field = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape DEF="Track"><Arc2D radius="80" startAngle="4.71238898" endAngle="0"/></Shape>
    <Shape DEF="Gates"><Polyline2D lineSegments="80 0, 0 0, 0 -80"/></Shape>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(field, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("expected a track and two radial boundaries");
  sdk::MeshRef track, gates;
  for (const auto id : frame.added) {
    const auto &item = session->extractor().item(id);
    if (item.path.empty() || item.mesh->topology != sdk::Topology::Lines)
      throw std::runtime_error("expected named line geometry");
    if (item.path.back()->getDEF() == "Track")
      track = item.mesh;
    else if (item.path.back()->getDEF() == "Gates")
      gates = item.mesh;
  }
  if (!track || !gates || gates->indices.size() != 4 ||
      track->indices.empty() || track->indices.size() % 2)
    throw std::runtime_error("missing boundary segments");

  const auto point = [](const sdk::MeshData &mesh, std::size_t i) {
    return mesh.positions.at(mesh.indices.at(i));
  };
  const auto distance = [](auto a, auto b) {
    return std::hypot(double(a.x) - b.x, double(a.y) - b.y);
  };
  const auto pivot = point(*gates, 1);
  const double radius = distance(pivot, point(*gates, 0));
  if (!(distance(pivot, point(*gates, 2)) < .001 &&
        std::abs(radius - 80) < .001))
    throw std::runtime_error("invalid irrigation pivot");

  // Join separately tessellated endpoints within a millimetre. Use the
  // signed turn of each chord to avoid subtracting wrapped bearings.
  auto previous = point(*gates, 3);
  double sweep = 0, mapArea = 0;
  for (std::size_t i = 0; i < track->indices.size(); i += 2) {
    const auto a = point(*track, i), b = point(*track, i + 1);
    if (!(distance(previous, a) < .001 &&
          std::abs(distance(a, pivot) - radius) < .001 &&
          std::abs(distance(b, pivot) - radius) < .001))
      throw std::runtime_error("gap in circular track");
    const double ax = a.x - pivot.x, ay = a.y - pivot.y;
    const double bx = b.x - pivot.x, by = b.y - pivot.y;
    const double cross = ax * by - ay * bx;
    mapArea += cross / 2;
    sweep += std::atan2(cross, ax * bx + ay * by);
    previous = b;
  }
  const double area = radius * radius * sweep / 2;
  const double litres = area * 8; // 1 mm over 1 m² takes one litre.
  std::cout << std::fixed << std::setprecision(2) << track->indices.size() / 2
            << " chords, map " << mapArea << " m², irrigated " << area
            << " m², pump " << litres << " L, chord shortfall "
            << (area - mapArea) * 8 << " L\n";
  if (!(distance(previous, point(*gates, 0)) < .001 &&
        std::abs(litres - 12800 * std::numbers::pi) < .02 &&
        mapArea > .99 * area && mapArea < area))
    throw std::runtime_error("boundary disagrees with the quarter field");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Irrigation plan failed: " << e.what() << '\n';
  return 1;
}
