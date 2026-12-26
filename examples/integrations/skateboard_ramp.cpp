// Model a skateboard coasting up a straight kicker under gravity and
// rolling resistance, then crossing a gap to a landing at lip height.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
std::optional<double> launch(bool complete) {
  // The tangent marks the forward line. Its sign puts the bitangent across
  // the two-metre deck toward +Z. Test an export missing the last vector.
  std::string xml = R"X3D(<X3D profile="Full" version="4.1"><Scene>
    <Shape><TriangleStripSet stripCount="6">
      <Coordinate point="0 0 -1  0 0 1  1 .75 -1  1 .75 1  2 1.5 -1  2 1.5 1"/>
      <Normal vector="-.6 .8 0  -.6 .8 0  -.6 .8 0
                      -.6 .8 0  -.6 .8 0  -.6 .8 0"/>
      <Tangent vector=".8 .6 0 -1  .8 .6 0 -1  .8 .6 0 -1
                       .8 .6 0 -1  .8 .6 0 -1)X3D";
  if (complete)
    xml += "  .8 .6 0 -1";
  xml += R"X3D("/></TriangleStripSet></Shape>
    </Scene></X3D>)X3D";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing ramp");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 12 || !mesh->hasNormals ||
      mesh->normals.size() != mesh->positions.size())
    throw std::runtime_error("expected four ramp triangles with normals");
  if (!mesh->hasTangents && mesh->tangents.empty()) {
    std::cout << "Missing direction data, launch prediction withheld\n";
    return std::nullopt;
  }
  if (!mesh->hasTangents || mesh->tangents.size() != mesh->positions.size())
    throw std::runtime_error("incomplete tangent array");

  constexpr double g = 9.81, resistance = .05, entrySpeed = 6;
  double speedSquared = entrySpeed * entrySpeed;
  const auto forward = mesh->tangents.front();
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = mesh->positions.at(mesh->indices.at(i));
    const auto b = mesh->positions.at(mesh->indices.at(i + 1));
    const auto c = mesh->positions.at(mesh->indices.at(i + 2));
    const double planArea =
        ((b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z)) / 2;
    if (!(planArea > 0))
      throw std::runtime_error("inconsistent strip winding");

    // For a plane, projected area / (width * normal.y) apportions
    // uphill travel to this triangle. Average the work at its corners.
    for (std::size_t j = i; j < i + 3; ++j) {
      const auto k = mesh->indices.at(j);
      const auto n = mesh->normals.at(k);
      const auto t = mesh->tangents.at(k);
      const double across = t.w * (n.x * t.y - n.y * t.x);
      if (!(n.y > 0 && n.z == 0 && t == forward && t.x > 0 && t.z == 0 &&
            std::abs(across - 1) < 1e-6 &&
            std::abs(n.x * t.x + n.y * t.y) < 1e-6))
        throw std::runtime_error("misaligned ramp frame");
      const double travel = planArea / (2 * n.y);
      speedSquared -= 2 * g * travel * (t.y + resistance * n.y) / 3;
    }
  }
  if (!(speedSquared > 0))
    throw std::runtime_error("board stalled before the lip");
  const double range = 2 * speedSquared * forward.x * forward.y / g;
  std::cout << "Lip speed " << std::sqrt(speedSquared) << " m/s, range "
            << range << " m at lip height\n";
  return range;
}
} // namespace

int main() try {
  if (launch(false))
    throw std::runtime_error("accepted an incomplete riding direction");
  const auto range = launch(true);
  // A 1.5 m rise and 2 m run cost g*(1.5 + .05*2) joules per kg.
  // That leaves v² = 4.608 at takeoff on a 3:4:5 slope.
  if (!range || !(std::abs(*range - .45093578) < 1e-6))
    throw std::runtime_error("unexpected landing distance");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Ramp prediction failed. " << e.what() << '\n';
  return 1;
}
