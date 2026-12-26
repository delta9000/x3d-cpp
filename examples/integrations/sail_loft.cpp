// Size a curved sail panel. The loft supplies Euclidean control points and
// separate weights for a 60 degree arc of radius 2 m, swept vertically 4 m.
#include "Vec3.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;
using x3d::runtime::extract::nurbs::NurbsWeightMode;

namespace {
constexpr auto panel = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <NurbsPatchSurface uDimension="3" vDimension="2" uOrder="3" vOrder="2"
        uKnot="0 0 0 1 1 1" vKnot="0 0 1 1" uTessellation="64" vTessellation="2"
        weight="1 0.866025403784 1  1 0.866025403784 1" solid="false">
      <Coordinate containerField="controlPoint"
          point="-1 0 0  0 0 0.577350269  1 0 0
                 -1 4 0  0 4 0.577350269  1 4 0"/>
    </NurbsPatchSurface>
  </Shape>
</Scene></X3D>)";

struct Pattern {
  double cloth = 0;
  double height = 0;
};

Pattern measure(NurbsWeightMode mode) {
  sdk::SessionOptions options;
  options.meshOptions.nurbsWeightMode = mode;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(panel, sdk::Encoding::XML), options);
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("incomplete panel");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.empty())
    throw std::runtime_error("missing NURBS surface mesh");

  Pattern result;
  const auto vertex = [&](std::size_t i) {
    const auto p = mesh->positions.at(mesh->indices.at(i));
    result.height = std::max(result.height, double(p.y));
    return p;
  };
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = vertex(i), b = vertex(i + 1), c = vertex(i + 2);
    result.cloth +=
        0.5 * vec::length(vec::cross(vec::sub(b, a), vec::sub(c, a)));
  }
  return result;
}
} // namespace

int main() try {
  const auto cut = measure(NurbsWeightMode::Euclidean);
  // The SDK also accepts coordinates already multiplied by the weights.
  // Treating this file that way would stretch the top edge above 4 m.
  const auto mismatch = measure(NurbsWeightMode::Premultiplied);
  constexpr double area = 4 * 2 * std::numbers::pi / 3;
  std::cout << "Cloth " << cut.cloth << " m^2, developed width "
            << cut.cloth / 4 << " m\nWrong weight convention adds "
            << mismatch.cloth - cut.cloth << " m^2, peak height "
            << mismatch.height << " m\n";
  // The chord mesh slightly underestimates the true circular arc.
  if (!(std::abs(cut.cloth - area) < 0.0002 &&
        std::abs(cut.height - 4) < 1e-5 && mismatch.height > 4.28 &&
        mismatch.cloth > area))
    throw std::runtime_error("unexpected panel dimensions or weight handling");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Sail measurement failed: " << error.what() << '\n';
  return 1;
}
