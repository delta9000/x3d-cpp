// Inspect the glints on a foil stamp as a die deepens an embossed ridge.
// The proof models the two bevels with shading normals on a flat sheet.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// A shallow pre-stamp starts at 15 degrees. The die stops at 45 degrees.
// Each key holds two normals, one per face in left-to-right order.
constexpr auto foil = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <IndexedFaceSet normalPerVertex="false" coordIndex="0 1 4 3 -1  1 2 5 4 -1">
      <Coordinate point="-.002 0 0  0 0 0  .002 0 0
                         -.002 .01 0  0 .01 0  .002 .01 0"/>
      <Normal DEF="Bevels" vector="0 0 1  0 0 1"/>
    </IndexedFaceSet>
  </Shape>
  <NormalInterpolator DEF="Die" key="0 1"
    keyValue="-.25881905 0 .96592583  .25881905 0 .96592583
              -.70710678 0 .70710678  .70710678 0 .70710678"/>
  <ROUTE fromNode="Die" fromField="value_changed" toNode="Bevels" toField="set_vector"/>
</Scene></X3D>)";

// A light shines along -Z. Trace the specular reflection at every corner
// and compare with the law of reflection for the nominal die angle.
void inspect(sdk::RuntimeSession &session, double tilt) {
  const auto frame = session.fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing foil stamp");
  const auto &mesh = session.extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 12)
    throw std::runtime_error("expected two triangulated bevels");

  std::array<double, 2> glints{};
  std::array<int, 2> corners{};
  for (std::size_t t = 0; t < 12; t += 3) {
    // Seam vertices have x=0 on both sides, so use the triangle centroid.
    double x = 0;
    for (std::size_t j = 0; j < 3; ++j)
      x += mesh->positions.at(mesh->indices[t + j]).x;
    const int side = x > 0;
    for (std::size_t j = 0; j < 3; ++j) {
      const auto n = mesh->normals.at(mesh->indices[t + j]);
      const double rx = 2. * n.x * n.z, rz = 2. * n.z * n.z - 1;
      const double angle = std::atan2(rx, rz) * 180 / std::numbers::pi;
      if (!(std::abs(std::hypot(n.x, n.y, n.z) - 1) < 1e-6 &&
            std::abs(n.y) < 1e-6 &&
            std::abs(angle - (side ? 2 : -2) * tilt) < .001))
        throw std::runtime_error("unexpected bevel reflection");
      glints[side] = angle;
      ++corners[side];
    }
  }
  if (corners != std::array{6, 6})
    throw std::runtime_error("missing bevel");
  std::cout << "Reflected beams at " << glints[0] << " and " << glints[1]
            << " degrees from vertical\n";
}
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(foil, sdk::Encoding::XML));
  auto *die = session->scene().defs.at("Die").get();
  // The first key initializes the interpolator without firing the ROUTE.
  session->tick(0);
  inspect(*session, 0);
  int sample = 0;
  const auto press = [&](float fraction, double tilt) {
    if (session->context().postEvent(die, "set_fraction", fraction) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("die stroke rejected");
    session->tick(++sample);
    inspect(*session, tilt);
  };
  press(0, 15);
  press(.25f, 22.5);
  press(.5f, 30);
  press(1, 45);
  press(1.1f, 45); // Overtravel must leave both beams grazing the foil.
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Foil inspection failed. " << e.what() << '\n';
  return 1;
}
