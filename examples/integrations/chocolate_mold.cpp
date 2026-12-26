// Test whether a rigid chocolate bar can lift straight up (+Y) past a
// decorative shoulder. Inspect one long wall of the mould from inside.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// The wall flares from 10 to 12 mm from the centre, then narrows to
// 11 mm at the lip. The artist smoothed the joint for product renders.
constexpr auto mold = R"(<X3D profile="Interchange" version="4.0"><Scene>
  <Shape>
    <IndexedFaceSet creaseAngle="0.4" coordIndex="0 1 3 2 -1  2 3 5 4 -1">
      <Coordinate point=".010 0 -.008     .010 0 .008
                         .012 .010 -.008  .012 .010 .008
                         .011 .020 -.008  .011 .020 .008"/>
    </IndexedFaceSet>
  </Shape>
</Scene></X3D>)";

// Positive draft widens the opening. Negative draft traps the casting.
double draft(double nx, double ny) {
  return std::atan2(ny, -nx) * 180 / std::numbers::pi;
}

double shadedDraft(const sdk::MeshData &mesh, const sdk::PickResult &hit) {
  const auto corner = [&](std::size_t i) {
    return mesh.normals.at(
        mesh.indices.at(3 * std::size_t{hit.triangleIndex} + i));
  };
  const auto a = corner(0), b = corner(1), c = corner(2);
  const auto w = hit.barycentric;
  return draft(w.x * a.x + w.y * b.x + w.z * c.x,
               w.x * a.y + w.y * b.y + w.z * c.y);
}
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(mold, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected a single mould wall");
  const auto &mesh = session->extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles)
    throw std::runtime_error("missing mould triangles");

  const auto scan = [&](float height) {
    const auto hit =
        session->context().pick({{0, height / 1000, .002f}, {1, 0, 0}});
    if (hit.budgetExceeded)
      throw std::runtime_error("incomplete wall search");
    return hit;
  };
  if (scan(21).hit)
    throw std::runtime_error("unexpected wall above lip");

  const auto inspect = [&](float height, double width, double slope) {
    const auto hit = scan(height);
    if (!hit.hit || !(std::abs(1000 * hit.distance - width) < .001))
      throw std::runtime_error("incorrect clearance");
    const double angle = draft(hit.normal.x, hit.normal.y);
    const double shaded = shadedDraft(*mesh, hit);
    std::cout << height << " mm up, face draft " << angle
              << " deg, shaded draft " << shaded << " deg\n";
    if (!(std::abs(angle - std::atan(slope) * 180 / std::numbers::pi) < .001 &&
          shaded > 0))
      throw std::runtime_error("unexpected wall normals");
    return angle;
  };
  const double lower = inspect(5, 11, .2);
  const double upper = inspect(11, 11.9, -.1);
  if (!(lower > 0 && upper < 0))
    throw std::runtime_error("missed undercut");
  std::cout << "Reject mould. Upper wall traps chocolate during lift.\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Chocolate mould inspection failed: " << e.what() << '\n';
  return 1;
}
