// Estimate the mass of a 200 mm candy stick extruded through a four-point
// star die. Assume a constant section and density of 1.25 g/cm^3.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
struct Outlet {
  double area = 0, reach = 0;
  int edges = 0;

  double grams() const { return area * 200 / 1000 * 1.25; }
};

Outlet measure(int samples) {
  const auto xml = R"(<X3D profile="Full" version="4.0"><Scene><Shape>
    <NurbsSweptSurface>
      <NurbsCurve2D containerField="crossSectionCurve" order="2" tessellation=")" +
                   std::to_string(samples) + R"(" knot="0 0 1 2 3 4 5 6 7 8 8"
          controlPoint=".004 0  .001 .001  0 .004  -.001 .001  -.004 0
                        -.001 -.001  0 -.004  .001 -.001  .004 0"/>
      <NurbsCurve containerField="trajectoryCurve" order="2" tessellation="1">
        <Coordinate containerField="controlPoint" point="0 -.02 0  0 0 0"/>
      </NurbsCurve>
    </NurbsSweptSurface>
  </Shape></Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected a single nozzle");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles)
    throw std::runtime_error("missing die wall");

  // The sweep has no end caps. Each outlet edge belongs to one wall
  // triangle. Sum its signed area about the centre, converting m^2 to mm^2.
  Outlet rim;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto point = [&](std::size_t j) {
      return mesh->positions.at(mesh->indices.at(i + j % 3));
    };
    for (std::size_t j = 0; j < 3; ++j) {
      const auto a = point(j), b = point(j + 1);
      if (std::abs(a.y) > 1e-8 || std::abs(b.y) > 1e-8)
        continue;
      ++rim.edges;
      rim.area += .5e6 * (a.x * b.z - b.x * a.z);
      rim.reach = std::max(rim.reach, 1000. * a.z);
    }
  }
  rim.area = std::abs(rim.area);
  std::cout << rim.edges << " outlet edges, tip " << rim.reach << " mm, area "
            << rim.area << " mm^2, " << rim.grams() << " g per stick\n";
  return rim;
}
} // namespace

int main() try {
  const auto coarse = measure(0);
  const auto aligned = measure(8);
  // Eight triangles each have a 4 mm radial base and 1 mm altitude.
  constexpr double star = 8 * 4 * 1 / 2.;
  if (!(aligned.edges == 8 && std::abs(aligned.area - star) < 1e-5 &&
        std::abs(aligned.reach - 4) < 1e-5 &&
        std::abs(aligned.grams() - 4) < 1e-5 && coarse.edges == 18 &&
        coarse.area > star && std::abs(coarse.reach - 10. / 3) < 1e-5))
    throw std::runtime_error("unexpected star profile");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Candy portion check failed: " << error.what() << '\n';
  return 1;
}
