// Stagger the two rails of a 16.5 mm gauge model railway at a quarter bend.
// The path is a rational quarter circle of radius one metre in the XY plane.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
double stagger(int steps) {
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene><Shape>
      <NurbsSweptSurface solid="false" ccw="false">
        <NurbsCurve2D containerField="crossSectionCurve" order="2" closed="false"
          tessellation="1" controlPoint="-.00825 0  .00825 0"/>
        <NurbsCurve containerField="trajectoryCurve" order="3" closed="false"
          weight="1 .707106781 1" knot="0 0 0 1 1 1" tessellation=")" +
          std::to_string(steps) + R"(">
          <Coordinate containerField="controlPoint" point="1 0 0 .707106781 .707106781 0 0 1 0"/>
        </NurbsCurve>
      </NurbsSweptSurface></Shape></Scene></X3D>)",
      sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  const auto mesh = session->extractor().item(frame.added.at(0)).mesh;
  if (frame.truncated || !mesh || mesh->solid || mesh->ccw)
    throw std::runtime_error("missing rail bed");
  std::array<double, 2> rail{};
  // Each longitudinal edge occurs on just one triangle. Its transverse
  // texture coordinate remains constant, unlike that of a diagonal.
  for (size_t i = 0; i < mesh->indices.size(); i += 3) {
    for (int j = 0; j < 3; ++j) {
      auto a = mesh->indices.at(i + j), b = mesh->indices.at(i + (j + 1) % 3);
      auto s = mesh->texcoords.at(a).x;
      if (s != mesh->texcoords.at(b).x)
        continue;
      auto p = mesh->positions.at(a), q = mesh->positions.at(b);
      rail[s > .5] += 1000. * std::hypot(p.x - q.x, p.y - q.y);
    }
  }
  const auto delta = std::abs(rail[1] - rail[0]);
  std::cout << steps << " spans, rails " << rail[0] << " and " << rail[1]
            << " mm, stagger " << delta << " mm\n";
  if (std::abs(rail[0] + rail[1] - 1000 * std::numbers::pi) > 25)
    throw std::runtime_error("incorrect quarter turn");
  return delta;
}

int main() {
  const double design = 16.5 * std::numbers::pi / 2;
  const double coarse = stagger(4), fine = stagger(256);
  return design - coarse > 4 && std::abs(fine - design) < .12 ? 0 : 1;
}
