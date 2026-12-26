// Estimate the brimful capacity of a square, flared ceramic vessel.
// Its interior is 80 mm wide at the foot and 120 mm at the lip.
#include "Vec3.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;
using x3d::core::SFVec3f;

namespace {
constexpr auto vessel = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Transform DEF="Clay">
    <Shape>
      <Extrusion spine="0 0 0  0 .1 0" scale="1 1  1.5 1.5"
          crossSection=".04 .04  .04 -.04  -.04 -.04  -.04 .04  .04 .04"
          endCap="false"/>
    </Shape>
  </Transform>
</Scene></X3D>)";

// Sum the signed volumes of tetrahedra with a common apex. A virtual
// water surface contributes zero when the apex lies in the rim plane.
double millilitres(const sdk::RenderItem &item, SFVec3f apex) {
  if (!item.mesh || item.mesh->topology != sdk::Topology::Triangles ||
      item.mesh->indices.empty())
    throw std::runtime_error("missing interior triangles");
  const auto &mesh = *item.mesh;
  const auto vertex = [&](std::size_t corner) {
    const auto &p = mesh.positions.at(mesh.indices.at(corner));
    return vec::sub(item.worldTransform.transformPoint(p), apex);
  };
  double sum = 0;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
    sum += vec::dot(vertex(i), vec::cross(vertex(i + 1), vertex(i + 2)));
  return sum * 1e6 / 6;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(vessel, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one vessel");
  const auto id = frame.added.front();
  auto measure = [&](const char *stage, double height, double capacity) {
    const auto &feed = session->extractor();
    const auto &item = feed.item(id);
    const auto bounds = feed.localBounds(id).transformed(item.worldTransform);
    if (bounds.empty || !(std::abs(bounds.max.y * 1000 - height) < .001))
      throw std::runtime_error("incorrect rim height");
    const auto openSum = millilitres(item, {});
    const auto filled = millilitres(item, {0, bounds.max.y, 0});
    std::cout << stage << " height " << height << " mm, capacity " << filled
              << " mL, sum from foot " << openSum << " mL\n";
    // A foot-level apex omits a pyramid of height h and base the rim.
    const auto rimArea =
        (bounds.max.x - bounds.min.x) * (bounds.max.z - bounds.min.z);
    if (!(std::abs(filled - capacity) < .001 &&
          std::abs(filled - openSum - rimArea * height * 1000 / 3) < .001))
      throw std::runtime_error("volume disagrees with tapered cavity");
    return filled;
  };
  // Square frustum in cm. Firing retains 90%, 80%, 95% along X, Y, Z.
  constexpr double green = 10. * (8 * 8 + 8 * 12 + 12 * 12) / 3;
  const double before = measure("Unfired", 100, green);
  auto *clay = session->scene().defs.at("Clay").get();
  if (session->context().postEvent(clay, "set_scale",
                                   SFVec3f{.9f, .8f, .95f}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("shrinkage rejected");
  session->tick(1);
  session->delta();
  const double after = measure("Fired", 80, green * .9 * .8 * .95);
  std::cout << "Capacity lost " << (1 - after / before) * 100 << "%\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Kiln calculation failed: " << e.what() << '\n';
  return 1;
}
