// Estimate sheet metal for an open-ended reducer and its straight outlet.
// A drawing export repeats the station where the two parts join.
#include "Vec3.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;

namespace {
constexpr auto duct = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Shape>
    <Extrusion beginCap="false" endCap="false"
        crossSection="0.3 0.2  0.3 -0.2  -0.3 -0.2  -0.3 0.2  0.3 0.2"
        spine="0 0 0  0 1 0  0 1 0  0 3.5 0"
        scale="1 1  0.5 0.5  0.5 0.5  0.5 0.5"/>
  </Shape>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(duct, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one complete duct");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles)
    throw std::runtime_error("missing duct wall mesh");
  const auto vertex = [&](std::size_t i) {
    return mesh->positions.at(mesh->indices.at(i));
  };
  double reducer = 0, outlet = 0;
  int collapsed = 0;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = vertex(i), b = vertex(i + 1), c = vertex(i + 2);
    const auto area =
        0.5 * vec::length(vec::cross(vec::sub(b, a), vec::sub(c, a)));
    // Coincident stations can emit degenerate triangles. Count them before
    // testing for unexpected caps so the joint is not billed as an end plate.
    if (area == 0) {
      ++collapsed;
      continue;
    }
    if (a.y == b.y && a.y == c.y)
      throw std::runtime_error("unexpected end plate");
    if ((a.y + b.y + c.y) / 3 < 1)
      reducer += area;
    else
      outlet += area;
  }

  // Two pairs of trapezoids with distinct slant heights. The outlet is
  // 2.5 m long with a 0.30 by 0.20 m rectangular cross-section.
  const double design =
      (0.6 + 0.3) * std::hypot(1, 0.1) + (0.4 + 0.2) * std::hypot(1, 0.15);
  std::cout << "Reducer " << reducer << " m^2, outlet " << outlet
            << " m^2, zero-area triangles skipped " << collapsed
            << "\nStock with 8% waste " << 1.08 * (reducer + outlet)
            << " m^2\n";
  if (!(std::abs(reducer - design) < 1e-5 && std::abs(outlet - 2.5) < 1e-5))
    throw std::runtime_error("sheet area disagrees with developed pattern");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Duct estimate failed: " << error.what() << '\n';
  return 1;
}
