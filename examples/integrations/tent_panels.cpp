// Order exterior orange sealant and white lining paint for a synthetic
// A-frame tent fly. Each material color identifies one coating recipe.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto fly = R"X3D(<X3D profile="Full" version="4.0"><Scene>
    <Shape>
      <Appearance>
        <TwoSidedMaterial DEF="Finish" diffuseColor="1 .5 0" backDiffuseColor="1 1 1"/>
      </Appearance>
      <TriangleFanSet fanCount="4 4" solid="false">
        <Coordinate point="0 2 -1.5  0 2 1.5   1.5 0 1.5   1.5 0 -1.5
                           0 2 1.5   0 2 -1.5 -1.5 0 -1.5 -1.5 0 1.5"/>
      </TriangleFanSet>
    </Shape>
  </Scene></X3D>)X3D";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(fly, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing tent fly");
  const auto id = frame.added.front();
  const auto &mesh = session->extractor().item(id).mesh;
  if (!mesh || mesh->solid || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 12)
    throw std::runtime_error("expected two rectangular cloth panels");

  double left = 0, right = 0;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = mesh->positions.at(mesh->indices.at(i));
    const auto b = mesh->positions.at(mesh->indices.at(i + 1));
    const auto c = mesh->positions.at(mesh->indices.at(i + 2));
    // The cross product must point up and away from the central ridge.
    const double x = (b.y - a.y) * (c.z - a.z) - (b.z - a.z) * (c.y - a.y);
    const double y = (b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z);
    const double z = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (!(y > 0 && x * (a.x + b.x + c.x) > 0))
      throw std::runtime_error("exterior coating faces into the tent");
    (x < 0 ? left : right) += std::hypot(x, y, z) / 2;
  }
  // Each panel is 3 m long with a 1.5 m run and 2 m rise.
  if (!(std::abs(left - 7.5) < 1e-6 && std::abs(right - 7.5) < 1e-6))
    throw std::runtime_error("incorrect fabric area");

  const auto order = [&](bool separate) {
    const auto &front = session->extractor().item(id).material;
    if (!front.doubleSided || bool(front.backMaterial) != separate)
      throw std::runtime_error("unexpected number of distinct finishes");
    const auto &back = front.backMaterial ? *front.backMaterial : front;
    double sealant = 0, lining = 0;
    for (const auto &color : {front.toRGBA(), back.toRGBA()}) {
      if (color.r == 1 && color.g == .5f && color.b == 0)
        sealant += .14 * (left + right);
      else if (color.r == 1 && color.g == 1 && color.b == 1)
        lining += .08 * (left + right);
      else
        throw std::runtime_error("unknown coating recipe");
    }
    std::cout << left + right << " m^2 of fabric, " << sealant
              << " L sealant and " << lining << " L lining paint\n";
    if (!(std::abs(sealant - (separate ? 2.1 : 4.2)) < 1e-6 &&
          std::abs(lining - (separate ? 1.2 : 0)) < 1e-6))
      throw std::runtime_error("coating order mismatch");
  };

  order(false);
  auto *finish = session->scene().defs.at("Finish").get();
  if (session->context().postEvent(finish, "set_separateBackColor", true) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("cannot enable lining");
  session->tick(1);
  const auto changes = session->delta();
  if (changes.updatedMaterial != std::vector{id} ||
      !changes.updatedGeometry.empty())
    throw std::runtime_error("expected a finish-only update");
  order(true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Tent order failed. " << e.what() << '\n';
  return 1;
}
