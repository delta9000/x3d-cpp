// Estimate obscuration on a strip of synthetic solar images. The sky is
// a tangent plane in arcminutes. Assume a uniformly bright solar disc.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;
namespace {
// Sum the rendered triangles to measure the area lost at the limb.
void measureLimb(const sdk::MeshData &mesh, double radius) {
  if (mesh.topology != sdk::Topology::Triangles || mesh.indices.empty())
    throw std::runtime_error("missing disc surface");
  const auto point = [&](std::size_t i) {
    return mesh.positions.at(mesh.indices.at(i));
  };
  double area = 0;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
    const auto a = point(i), b = point(i + 1), c = point(i + 2);
    area += std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) / 2;
  }
  const double error = 1 - area / (std::numbers::pi * radius * radius);
  if (!(std::abs(error) < 0.002))
    throw std::runtime_error("unexpected disc area");
  std::cout << mesh.indices.size() / 3 << " triangles, missing area "
            << 100 * error << "%\n";
}

// Mask both circular limbs at pixel centres using the authored radius.
double obscuration(double radius, double dx, double dy) {
  constexpr int side = 1024;
  int solar = 0, blocked = 0;
  for (int row = 0; row < side; ++row) {
    const double y = (2 * row + 1 - side) * radius / side;
    for (int col = 0; col < side; ++col) {
      const double x = (2 * col + 1 - side) * radius / side;
      if (x * x + y * y > radius * radius)
        continue;
      ++solar;
      blocked += (x - dx) * (x - dx) + (y - dy) * (y - dy) <= radius * radius;
    }
  }
  return double(blocked) / solar;
}
} // namespace

int main() try {
  constexpr auto eclipse = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Disk2D DEF="Limb" outerRadius="16"/></Shape>
    <Transform DEF="Moon"><Shape><Disk2D USE="Limb"/></Shape></Transform>
    <TimeSensor DEF="Clock" cycleInterval="11520"/>
    <PositionInterpolator DEF="Track" key="0 1" keyValue="-48 0 1  48 0 1"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Track" toField="set_fraction"/>
    <ROUTE fromNode="Track" fromField="value_changed" toNode="Moon" toField="set_translation"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(eclipse, sdk::Encoding::XML));
  const auto limb = session->scene().defs.at("Limb");
  const double radius = sdk::readField<float>(*limb, "outerRadius").value();
  for (int step = -3; step <= 3; ++step) {
    session->tick((step + 3) * 1920);
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 2)
      throw std::runtime_error("expected two discs");
    const auto &a = session->extractor().item(frame.added.front());
    const auto &b = session->extractor().item(frame.added.back());
    if (step == -3)
      measureLimb(*a.mesh, radius);
    auto sun = a.worldTransform.transformPoint({});
    auto moon = b.worldTransform.transformPoint({});
    if (sun.z > moon.z)
      std::swap(sun, moon);
    const double covered = obscuration(radius, moon.x - sun.x, moon.y - sun.y);
    // Equal-circle lens from two circular segments. At 0.5 arcmin/min,
    // exposures 32 minutes apart differ by one solar radius.
    const double u = std::abs(step) / 2.0;
    const double expected =
        u >= 1
            ? 0
            : 2 * (std::acos(u) - u * std::sqrt(1 - u * u)) / std::numbers::pi;
    std::cout << step * 32 << " min from maximum, " << 100 * covered
              << "% obscured\n";
    if (!(moon.z > sun.z && std::abs(moon.x - sun.x - step * 16) < 0.001 &&
          std::abs(covered - expected) < 0.0001))
      throw std::runtime_error("unexpected contact or solar coverage");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Eclipse strip failed: " << error.what() << '\n';
  return 1;
}
