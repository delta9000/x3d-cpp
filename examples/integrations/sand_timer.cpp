// Calibrate an eight-second timer with constant flow. The upper cone
// shrinks toward the neck and the lower pile grows from a fixed floor.
#include "Vec3.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;

namespace {
// Each oriented triangle and the world origin bound a signed tetrahedron.
// Summing both cap and wall cancels contributions from outside the pile.
double millilitres(const sdk::RenderItem &item) {
  if (!item.mesh || item.mesh->topology != sdk::Topology::Triangles)
    throw std::runtime_error("missing sand mesh");
  const auto &mesh = *item.mesh;
  const auto point = [&](std::size_t i) {
    return item.worldTransform.transformPoint(
        mesh.positions.at(mesh.indices.at(i)));
  };
  double sum = 0;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
    sum += vec::dot(point(i), vec::cross(point(i + 1), point(i + 2)));
  return sum * 1e6 / 6;
}
} // namespace

int main() try {
  constexpr auto timer = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform DEF="Upper" center="0 .03 0" translation="0 -.03 0"
               rotation="0 0 1 3.14159265">
      <Shape DEF="Sand">
        <Appearance><Material diffuseColor=".9 .65 .25"/></Appearance>
        <Cone bottomRadius=".02" height=".06"/>
      </Shape>
    </Transform>
    <Transform DEF="Lower" center="0 -.03 0" translation="0 -.05 0" scale="0 0 0">
      <Shape USE="Sand"/>
    </Transform>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.meshOptions.radialSlices = 128;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(timer, sdk::Encoding::XML), std::move(options));
  const auto &defs = session->scene().defs;
  const auto fill = [&](const char *chamber, double fraction) {
    const float s = static_cast<float>(std::cbrt(fraction));
    if (session->context().postEvent(defs.at(chamber).get(), "set_scale",
                                     x3d::core::SFVec3f{s, s, s}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("sand level rejected");
  };

  // Analytic capacity in cm^3. Allow 0.05% for the inscribed 128-gon.
  constexpr double capacity = std::numbers::pi * 2 * 2 * 6 / 3;
  for (int seconds = 0; seconds <= 8; ++seconds) {
    const double elapsed = seconds / 8.;
    if (seconds) {
      fill("Upper", 1 - elapsed);
      fill("Lower", elapsed);
    }
    session->tick(seconds);
    const auto frame = seconds ? session->delta() : session->fullSnapshot();
    const bool crossing = seconds == 1 || seconds == 8;
    if (frame.truncated ||
        (crossing ? frame.replacement != sdk::ReplacementReason::ZeroScale
                  : frame.replacement.has_value()))
      throw std::runtime_error("unexpected chamber visibility change");

    // Both levels change each second. On crossing zero, take the new
    // placements from added, since IDs from the prior frame can be reused.
    const auto &piles =
        !seconds || crossing ? frame.added : frame.updatedTransform;
    if (piles.size() != (seconds == 0 || seconds == 8 ? 1u : 2u))
      throw std::runtime_error("incorrect number of visible piles");
    double upper = 0, lower = 0;
    for (auto id : piles) {
      const auto &item = session->extractor().item(id);
      const bool top = item.path.at(0) == defs.at("Upper").get();
      const auto pivot =
          item.worldTransform.transformPoint({0, top ? .03f : -.03f, 0});
      if (!(std::abs(pivot.y - (top ? 0 : -.08)) < 1e-7))
        throw std::runtime_error("sand detached from neck or floor");
      (top ? upper : lower) += millilitres(item);
    }
    std::cout << seconds << " s, upper " << upper << " mL, lower " << lower
              << " mL\n";
    if (!(std::abs(upper + lower - capacity) < .0005 * capacity &&
          std::abs(lower - elapsed * capacity) < .0005 * capacity))
      throw std::runtime_error("sand loss or incorrect flow");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Sand timer failed: " << error.what() << '\n';
  return 1;
}
