// Fold the top-right corner of a 100 mm square back over a pencil mark.
// The crease runs between (40,100) and (100,40) mm. Ignore paper thickness.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto paper = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Shape DEF="Sheet">
    <IndexedFaceSet solid="false" coordIndex="0 1 2 3 4 -1">
      <Coordinate point="0 0 0  .1 0 0  .1 .04 0  .04 .1 0  0 .1 0"/>
    </IndexedFaceSet>
  </Shape>
  <Transform DEF="Crease" center=".04 .1 0">
    <Shape DEF="Flap">
      <TriangleSet solid="false">
        <Coordinate point=".1 .04 0  .1 .1 0  .04 .1 0"/>
      </TriangleSet>
    </Shape>
  </Transform>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(paper, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  auto *crease = defs.at("Crease").get();
  // The pencil mark at (60,60) is 10 sqrt(2) mm from the crease.
  const sdk::Ray mark{{.06f, .06f, .2f}, {0, 0, -1}};
  constexpr float axis = std::numbers::sqrt2_v<float> / 2;
  for (int degrees : {0, 90, 120, 180}) {
    const auto angle = degrees * std::numbers::pi_v<float> / 180;
    if (session->context().postEvent(
            crease, "set_rotation",
            x3d::core::SFRotation{axis, -axis, 0, angle}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("crease rotation rejected");
    session->tick(degrees / 90.0);

    // A closed fold puts the two surfaces at the same depth. Use the
    // shape identity to tell the sheets apart even when the distances tie.
    const auto layers = session->pickAll(mark);
    if (layers.budgetExceeded || layers.hits.size() != (degrees > 90 ? 2u : 1u))
      throw std::runtime_error("unexpected layer count over mark");
    std::cout << degrees << " deg, " << layers.hits.size() << " layers";
    bool sheet = false, flap = false;
    for (const auto &hit : layers.hits) {
      if (hit.node == defs.at("Sheet").get()) {
        sheet = std::abs(hit.point.z) < 1e-6 && hit.normal.z > .999f;
      } else if (hit.node == defs.at("Flap").get()) {
        const auto gap = hit.point.z * 1000;
        // At 120 degrees the flap makes a 60 degree angle with the sheet.
        const double expected = degrees == 120 ? 10 * std::sqrt(6.) : 0;
        flap = std::abs(gap - expected) < .001 &&
               std::abs(hit.normal.z - (degrees == 120 ? -.5 : -1.)) < 1e-5;
        std::cout << ", gap " << gap << " mm, face normal z " << hit.normal.z;
      }
    }
    std::cout << '\n';
    if (!sheet || flap != (degrees > 90))
      throw std::runtime_error("wrong contact or printed face orientation");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Paper fold failed: " << e.what() << '\n';
  return 1;
}
