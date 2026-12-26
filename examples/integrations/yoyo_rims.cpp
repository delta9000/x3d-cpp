// Estimate stored spin energy in the two steel rims of a yo-yo at 3000 rpm.
// Integrate the polar second moment over one flat end of a turned ring.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
double spin(int facets) {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><NurbsSwungSurface solid="true" ccw="false">
      <NurbsCurve2D containerField="profileCurve" order="2" closed="false" tessellation="4"
         knot="0 0 1 2 3 4 4" controlPoint=".02 0 .03 0 .03 .006 .02 .006 .02 0"/>
      <NurbsCurve2D containerField="trajectoryCurve" order="3" tessellation=")" +
                                    std::to_string(facets) +
                                    R"(" knot="0 0 0 1 1 2 2 3 3 4 4 4"
         weight="1 .707106781 1 .707106781 1 .707106781 1 .707106781 1"
         controlPoint="1 0 .707106781 .707106781 0 1 -.707106781 .707106781 -1 0
            -.707106781 -.707106781 0 -1 .707106781 -.707106781 1 0"/>
    </NurbsSwungSurface></Shape>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  auto session = sdk::RuntimeSession::create(std::move(doc));
  auto frame = session->fullSnapshot();
  const auto mesh = session->extractor().item(frame.added.at(0)).mesh;
  if (frame.truncated || !mesh || mesh->ccw)
    throw std::runtime_error("missing turned rim");
  const auto at = [&](size_t i) {
    return mesh->positions.at(mesh->indices.at(i));
  };
  const auto dot = [](auto a, auto b) {
    return double(a.x) * b.x + double(a.z) * b.z;
  };
  double moment = 0;
  for (size_t i = 0; i < mesh->indices.size(); i += 3) {
    auto a = at(i), b = at(i + 1), c = at(i + 2);
    if (a.y != 0 || b.y != 0 || c.y != 0)
      continue;
    double area =
        .5 * std::abs((b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z));
    moment += area *
              (dot(a, a) + dot(b, b) + dot(c, c) + dot(a, b) + dot(a, c) +
               dot(b, c)) /
              6;
  }
  double energy = moment * .006 * 7600 * std::pow(100 * std::numbers::pi, 2);
  std::cout << facets << " angular segments, both rims " << energy << " J\n";
  return energy;
}

int main() {
  constexpr double pi = std::numbers::pi;
  const double mass = pi * (.03 * .03 - .02 * .02) * .006 * 7600;
  const double ideal =
      .5 * mass * (.03 * .03 + .02 * .02) * std::pow(100 * pi, 2);
  const double coarse = spin(8), fine = spin(128);
  return coarse < .85 * ideal && coarse > .8 * ideal &&
                 std::abs(fine - ideal) < .001 * ideal
             ? 0
             : 1;
}
