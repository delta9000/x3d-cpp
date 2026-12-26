// Estimate shade under a pitched parasol at solar noon with the sun overhead.
// This synthetic fabric uses alpha as the fraction of direct light blocked.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
double shade(bool complete) {
  // Two half-canopies meet at the hub and the ends of a diagonal. The
  // eastern corners are clear. Simulate losing the last swatch on export.
  std::string xml = R"X3D(<X3D profile="Full" version="4.0"><Scene>
    <Shape><IndexedTriangleFanSet index="0 1 2 3 -1 0 3 4 1" solid="false">
      <Coordinate point="0 3 0  -2 2 -1  -2 2 1  2 2 1  2 2 -1"/>
      <ColorRGBA color="0 .3 .5 1  0 .3 .5 .75  0 .3 .5 .75  0 .3 .5 0)X3D";
  if (complete)
    xml += "  0 .3 .5 0";
  xml += R"X3D("/></IndexedTriangleFanSet></Shape>
    </Scene></X3D>)X3D";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected a single canopy");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 12 || !mesh->hasColors ||
      !mesh->colorsHaveAlpha || mesh->positions.size() != mesh->colors.size())
    throw std::runtime_error("expected four triangles with opacity");

  double footprint = 0, blocked = 0;
  int opaqueWhite = 0;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto p = mesh->positions.at(mesh->indices.at(i));
    const auto q = mesh->positions.at(mesh->indices.at(i + 1));
    const auto r = mesh->positions.at(mesh->indices.at(i + 2));
    const double area =
        ((q.z - p.z) * (r.x - p.x) - (q.x - p.x) * (r.z - p.z)) / 2;
    if (!(area > 0))
      throw std::runtime_error("folded or reversed canopy");
    footprint += area;
    // The mean of linearly interpolated opacity over a triangle equals
    // the mean at its three corners, even for the sloped panels.
    for (std::size_t j = i; j < i + 3; ++j) {
      const auto k = mesh->indices.at(j);
      const auto color = mesh->colors.at(k);
      blocked += area * color.a / 3;
      if (mesh->sourceCoordIndex.at(k) == 4 && color.r == 1 && color.g == 1 &&
          color.b == 1 && color.a == 1)
        ++opaqueWhite;
    }
  }
  if (footprint != 8 || opaqueWhite != (complete ? 0 : 2))
    throw std::runtime_error("unexpected outline or swatch fallback");
  std::cout << (complete ? "Five" : "Four") << " swatches, " << blocked
            << " m^2 equivalent opaque shade over " << footprint << " m^2\n";
  return blocked;
}
} // namespace

int main() try {
  const double shortList = shade(false);
  const double repaired = shade(true);
  // Each quarter covers 2 m². The hub contributes 8/3 and the two dyed
  // corners contribute 1 each. One extra opaque corner adds 4/3.
  if (!(std::abs(repaired - 14. / 3) < 1e-6 && std::abs(shortList - 6) < 1e-6))
    throw std::runtime_error("incorrect shade estimate");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Parasol test failed. " << e.what() << '\n';
  return 1;
}
