// Register the two halves of a printed sail on a 2 m square cutting bed.
// The shop punches alignment marks where mesh rows meet the curved seam.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
struct Cut {
  int marks = 0;
  double error = 0;
};

Cut inspect(bool grouped) {
  std::string xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape>
      <NurbsPatchSurface DEF="Luff" uOrder="2" vOrder="3" uDimension="2" vDimension="3"
          uTessellation="2" vTessellation="2" uKnot="0 0 1 1" vKnot="0 0 0 1 1 1">
        <Coordinate containerField="controlPoint" point="0 0 0 .8 0 0  0 1 0 .8 1 0  0 2 0 .4 2 0"/>
        <NurbsTextureCoordinate containerField="texCoord" uOrder="2" vOrder="3"
            uDimension="2" vDimension="3" uKnot="0 0 1 1" vKnot="0 0 0 1 1 1"
            controlPoint="0 0 .4 0  0 .5 .4 .5  0 1 .2 1"/>
      </NurbsPatchSurface>
    </Shape>
    <Shape>
      <NurbsPatchSurface DEF="Leech" uOrder="2" vOrder="3" uDimension="2" vDimension="3"
          uTessellation="4" vTessellation="3" uKnot="0 0 1 1" vKnot="0 0 0 1 1 1">
        <Coordinate containerField="controlPoint" point=".8 0 0 2 0 0  .8 1 0 1.5 1 0  .4 2 0 1 2 0"/>
        <NurbsTextureCoordinate containerField="texCoord" uOrder="2" vOrder="3"
            uDimension="2" vDimension="3" uKnot="0 0 1 1" vKnot="0 0 0 1 1 1"
            controlPoint=".4 0 1 0  .4 .5 .75 .5  .2 1 .5 1"/>
      </NurbsPatchSurface>
    </Shape>)";
  if (grouped)
    xml += R"(<NurbsSet tessellationScale="3">
      <NurbsPatchSurface USE="Luff" containerField="geometry"/>
      <NurbsPatchSurface USE="Leech" containerField="geometry"/>
    </NurbsSet>)";
  xml += "</Scene></X3D>";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 2)
    throw std::runtime_error("expected two panels");

  // The seam is x = .8 - .4v² at y = 2v. Deduplicate triangle corners
  // using the printed vertical coordinate, so each mark is punched once.
  const auto seam = [](double v) { return .8 - .4 * v * v; };
  std::array<std::map<double, double>, 2> edges;
  Cut cut;
  for (int side = 0; side < 2; ++side) {
    const auto &mesh = session->extractor().item(snapshot.added.at(side)).mesh;
    if (!mesh || mesh->topology != sdk::Topology::Triangles)
      throw std::runtime_error("missing panel mesh");
    auto &edge = edges.at(side);
    for (auto index : mesh->indices) {
      const auto p = mesh->positions.at(index);
      const auto uv = mesh->texcoords.at(index);
      if (!(std::hypot(2 * uv.x - p.x, 2 * uv.y - p.y) < 1e-6))
        throw std::runtime_error("print shifted relative to cut");
      if (std::abs(p.x - seam(uv.y)) < 1e-6)
        edge.emplace(uv.y, 2. * uv.x);
    }

    // For a quadratic, the horizontal gap between the drawing and each
    // straight knife stroke peaks exactly halfway along that stroke.
    if (edge.size() < 2)
      throw std::runtime_error("missing seam endpoints");
    auto previous = edge.begin();
    for (auto mark = edge.begin(); mark != edge.end(); ++mark) {
      const double mid = (previous->first + mark->first) / 2;
      const double x = (previous->second + mark->second) / 2;
      cut.error = std::max(cut.error, 1000 * std::abs(x - seam(mid)));
      previous = mark;
    }
  }
  for (const auto &[v, x] : edges[0])
    if (edges[1].contains(v) && std::abs(edges[1].at(v) - x) < 1e-6)
      ++cut.marks;
  std::cout << (grouped ? "Shared" : "Separate") << " grid, " << cut.marks
            << " matching marks, maximum cut error " << cut.error << " mm\n";
  return cut;
}
} // namespace

int main() try {
  const auto loose = inspect(false), joined = inspect(true);
  // Two and three spans share only endpoints. The set uses 4 * 3 spans.
  // For n equal spans the quadratic's midpoint error is 100/n² mm.
  if (!(loose.marks == 2 && joined.marks == 13 &&
        std::abs(loose.error - 25) < .001 &&
        std::abs(joined.error - 100. / 144) < .001))
    throw std::runtime_error("incorrect seam registration or cut accuracy");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Sail cutting failed: " << e.what() << '\n';
  return 1;
}
