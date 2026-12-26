// An isotropic 1000 lm lamp sits at the centre of the lower rim of a
// conical shade. How much direct light leaves through the vent at its top?
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
constexpr double lamp = 1000;

struct Reading {
  double intercepted = 0;
  int collapsed = 0;
};

Reading inspect(double ventRadius) {
  // The trajectory is a rational unit circle in XZ. The intermediate
  // control points already include the quarter-arc weight sqrt(1/2).
  const auto xml = R"(<X3D profile="Full" version="4.0"><Scene><Shape>
    <NurbsSwungSurface solid="false">
      <NurbsCurve2D containerField="profileCurve" order="2" tessellation="1"
          controlPoint=".16 0  )" +
                   std::to_string(ventRadius) + R"( .12"/>
      <NurbsCurve2D containerField="trajectoryCurve" order="3" tessellation="128"
          knot="0 0 0 1 1 2 2 3 3 4 4 4"
          weight="1 .707106781 1 .707106781 1 .707106781 1 .707106781 1"
          controlPoint="1 0  .707106781 .707106781  0 1  -.707106781 .707106781
                        -1 0  -.707106781 -.707106781  0 -1  .707106781 -.707106781  1 0"/>
    </NurbsSwungSurface>
  </Shape></Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one shade");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.empty())
    throw std::runtime_error("missing shade mesh");

  // Each ray from the lamp meets at most one face. Sum the solid angles
  // of the triangles at the origin using the van Oosterom-Strackee formula.
  const auto point = [&](std::size_t i) {
    return mesh->positions.at(mesh->indices.at(i));
  };
  const auto dot = [](auto a, auto b) {
    return double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
  };
  Reading reading;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = point(i), b = point(i + 1), c = point(i + 2);
    // With no opening, each pair of upper corners meets at the pole.
    if (a == b || b == c || c == a) {
      ++reading.collapsed;
      continue;
    }
    const double x = std::sqrt(dot(a, a)), y = std::sqrt(dot(b, b)),
                 z = std::sqrt(dot(c, c));
    const double det = a.x * (b.y * c.z - b.z * c.y) +
                       a.y * (b.z * c.x - b.x * c.z) +
                       a.z * (b.x * c.y - b.y * c.x);
    const double sum =
        x * y * z + dot(a, b) * z + dot(b, c) * x + dot(c, a) * y;
    const double angle = 2 * std::atan2(std::abs(det), sum);
    reading.intercepted += lamp * angle / (4 * std::numbers::pi);
  }
  // Report vent flux to the nearest millilumen.
  const double spill =
      std::lround((lamp / 2 - reading.intercepted) * 1000) / 1000.;
  std::cout << ventRadius * 1000 << " mm vent radius, " << reading.intercepted
            << " lm intercepted, " << spill << " lm through vent, "
            << reading.collapsed << " collapsed faces\n";
  return reading;
}
} // namespace

int main() try {
  const auto vented = inspect(.09);
  const auto closed = inspect(0);
  // The shade covers the upper hemisphere minus a cone of half-angle
  // atan(9/12). The polygonal vent is slightly smaller than the design.
  const double expected = lamp / 2 * 12 / std::hypot(9, 12);
  if (!(vented.collapsed == 0 &&
        std::abs(vented.intercepted - expected) < .05 &&
        closed.collapsed == 128 &&
        std::abs(closed.intercepted - lamp / 2) < .001))
    throw std::runtime_error("unexpected direct light distribution");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Lantern check failed: " << error.what() << '\n';
  return 1;
}
