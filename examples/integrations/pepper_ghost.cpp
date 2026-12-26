// Pepper's Ghost. A triangular flame on a hidden floor display appears
// upright behind a 45-degree pane. Eye height is y=0 and the pane is y=z.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  constexpr auto stage = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform DEF="Display" translation="0 -2 0" rotation="1 0 0 -1.570796327">
      <Shape><TriangleSet solid="true">
        <Coordinate point="0.5 0.75 0  -0.5 0.75 0  0 -0.75 0"/>
      </TriangleSet></Shape>
    </Transform>
    <Transform DEF="Reflection" scaleOrientation="1 0 0 0.785398163" scale="1 1 -1">
      <Transform USE="Display"/>
    </Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(stage, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("expected the floor display and its reflection");
  const auto &feed = session->extractor();
  auto *source = &feed.item(frame.added.front());
  auto *ghost = &feed.item(frame.added.back());
  if (source->path.at(0)->getDEF() == "Reflection")
    std::swap(source, ghost);
  const auto &mesh = *ghost->mesh;
  if (source->mesh != ghost->mesh || ghost->material.doubleSided ||
      mesh.topology != sdk::Topology::Triangles || mesh.indices.size() != 3)
    throw std::runtime_error("expected a shared one-sided flame");

  // Reflection in y=z exchanges the height and depth of every vertex.
  std::array<SFVec3f, 3> image;
  for (std::size_t i = 0; i < image.size(); ++i) {
    const auto vertex = mesh.positions.at(mesh.indices[i]);
    const auto p = source->worldTransform.transformPoint(vertex);
    const auto q = ghost->worldTransform.transformPoint(vertex);
    if (!(std::hypot(q.x - p.x, q.y - p.z, q.z - p.y) < 1e-5 &&
          std::abs(q.z + 2) < 1e-5))
      throw std::runtime_error("image misses the stage mark");
    image[i] = q;
  }

  // A single shared index order now faces away from the audience. Reverse
  // just this draw's front face and leave the floor mesh untouched.
  const auto &[a, b, c] = image;
  const float area =
      ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
  const auto normal = ghost->worldTransform.transformDirection(
      mesh.normals.at(mesh.indices.front()));
  if (!(std::abs(area + 0.75f) < 1e-5 && normal.z > 0.9999f))
    throw std::runtime_error("mirror parity lost");
  std::cout << "Ghost at z=" << a.z << " m, signed area " << area
            << " m^2, clockwise front face\n";

  // Intersect each line of sight from (seat, 0, 4) with the 1.5 x 2 m pane.
  for (float seat : {0.f, 2.f, 6.f}) {
    int visible = 0;
    for (const auto &q : image) {
      const float t = 4 / (4 + q.y - q.z);
      const float x = seat + t * (q.x - seat), y = t * q.y;
      if (std::abs(x) <= 0.75f && std::hypot(y, y) <= 1)
        ++visible;
    }
    std::cout << "Seat x=" << seat << " m sees " << visible << "/3 corners\n";
    if (visible != (seat == 0 ? 3 : seat == 2 ? 1 : 0))
      throw std::runtime_error("unexpected clipping by the pane");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Pepper's Ghost failed: " << e.what() << '\n';
  return 1;
}
