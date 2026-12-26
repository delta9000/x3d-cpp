// Set a mesh tolerance for projecting a festival animation onto a castle
// turret. Compare laser picks with the preview at the middle of a facet.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
double survey(int slices) {
  sdk::SessionOptions options;
  options.meshOptions.radialSlices = slices;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Cylinder radius="1" height="2" side="true" top="false" bottom="false" solid="false"/></Shape>
    <Transform translation="0 2 0">
      <Shape><Cone bottomRadius="1" height="2" side="true" bottom="false" solid="false"/></Shape>
    </Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("incomplete turret");
  const float x = std::sin(std::numbers::pi / slices),
              z = std::cos(std::numbers::pi / slices);
  const auto offset = [&](bool roof) {
    const auto mesh = session->extractor().item(frame.added.at(roof)).mesh;
    if (!mesh || mesh->solid)
      throw std::runtime_error("missing open shell");
    const float y = roof ? 2 : 0;
    const auto hit = session->context().pick({{3 * x, y, 3 * z}, {-x, 0, -z}});
    if (hit.budgetExceeded || !hit.hit)
      throw std::runtime_error("lost survey return");
    const double laser = std::hypot(hit.point.x, hit.point.z);
    // Project rim vertices onto the survey axis. The roof narrows
    // linearly to zero radius, so halfway up it spans half the rim.
    double rim = 0;
    for (auto p : mesh->positions)
      rim = std::max(rim, double(p.x) * x + double(p.z) * z);
    const double radius = roof ? .5 : 1;
    if (!(std::abs(laser - radius) < 1e-5))
      throw std::runtime_error("wrong laser range");
    return 1000 * (laser - rim * radius);
  };
  double wall = offset(false), roof = offset(true);
  std::cout << slices << " slices, projection offsets " << wall
            << " mm on wall and " << roof << " mm on roof\n";
  // An upward shot must cross the open base and the eaves unobstructed.
  auto inside = session->context().pick({{.5f, -2, 0}, {0, 1, 0}});
  if (!inside.hit || inside.budgetExceeded ||
      std::abs(inside.point.y - 2) > 1e-5 || std::abs(roof - .5 * wall) > .002)
    throw std::runtime_error("roof profile mismatch");
  return wall;
}

int main() {
  const auto coarse = survey(8), fine = survey(128);
  return std::abs(coarse - 1000 * (1 - std::cos(std::numbers::pi / 8))) <
                     .002 &&
                 fine > .29 && fine < .31
             ? 0
             : 1;
}
