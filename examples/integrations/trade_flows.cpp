// Audit a schematic trade chart. Each corridor spans ten horizontal units.
// One vertical unit of ribbon width represents USD 20 million per year.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// Vertices are interleaved by corridor. The westbound strip starts at
// its lower edge to keep the same front face while travelling right to left.
constexpr auto chart = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <IndexedTriangleStripSet index="0 3 6 9 12 15 -1
                                    1 4 7 10 13 16 -1
                                    2 5 8 11 14 17">
      <MetadataSet containerField="metadata" name="annual_trade">
        <MetadataString DEF="Routes" containerField="value" name="port_pairs"
          value='"Newark to Rotterdam" "Rotterdam to Newark" "Durban to Singapore"'/>
        <MetadataDouble DEF="Ledger" containerField="value" name="million_usd"
                        value="80 40 55"/>
      </MetadataSet>
      <Coordinate DEF="Edges" point="
         0  6 0   10 -2 0    0 -6    0
         0  2 0   10  0 0    0 -8.75 0
         5  7 0    5 -3 0    5 -5    0
         5  3 0    5 -1 0    5 -7.75 0
        10  6 0    0 -2 0   10 -6    0
        10  2 0    0  0 0   10 -8.75 0"/>
    </IndexedTriangleStripSet>
  </Shape>
</Scene></X3D>)";
} // namespace

int main() try {
  using namespace x3d::core;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(chart, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto ports =
      sdk::readField<MFString>(*defs.at("Routes"), "value").value();
  const auto amounts =
      sdk::readField<MFDouble>(*defs.at("Ledger"), "value").value();
  const auto edges =
      sdk::readField<MFVec3f>(*defs.at("Edges"), "point").value();
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("incomplete trade chart");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 36 || !mesh->ccw)
    throw std::runtime_error("expected twelve counterclockwise triangles");

  std::array<double, 3> area{};
  if (ports.size() != area.size() || amounts.size() != area.size())
    throw std::runtime_error("missing trade metadata");
  std::cout << edges.size() << " source points, " << mesh->positions.size()
            << " mesh vertices\n";
  // Extraction expands the strips. Follow sourceCoordIndex back to each
  // interleaved point to recover the metadata row of all three corners.
  const auto route = [&](std::size_t i) {
    return mesh->sourceCoordIndex.at(mesh->indices.at(i)) % area.size();
  };
  const auto point = [&](std::size_t i) {
    return mesh->positions.at(mesh->indices.at(i));
  };
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    if (route(i) != route(i + 1) || route(i) != route(i + 2))
      throw std::runtime_error("triangle spans two trade corridors");
    const auto a = point(i), b = point(i + 1), c = point(i + 2);
    const double cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (!(cross > 0))
      throw std::runtime_error("flipped or collapsed ribbon");
    area[route(i)] += cross / 2;
  }
  double total = 0;
  for (std::size_t i = 0; i < area.size(); ++i) {
    const double flow = area[i] / 10 * 20;
    if (!(std::abs(flow - amounts[i]) < 1e-6))
      throw std::runtime_error("ribbon width disagrees with ledger");
    std::cout << ports[i] << " $" << flow << " million\n";
    total += flow;
  }
  std::cout << "Gross annual trade $" << total << " million\n";
  return total == 175 ? 0 : 1;
} catch (const std::exception &error) {
  std::cerr << "Trade chart failed: " << error.what() << '\n';
  return 1;
}
