// Preflight a planetarium souvenir. The proof is a 100 mm square printed
// at 254 dpi. Nearby stars grow brighter by covering more paper.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto sky = R"(<X3D profile="Full" version="4.0"><Scene>
  <OrthoViewpoint position="0 0 10" fieldOfView="-5 -5 5 5"/>
  <Shape DEF="Stars">
    <Appearance>
      <PointProperties pointSizeScaleFactor="48" attenuation="0 1 0"
                       pointSizeMinValue="2" pointSizeMaxValue="20"/>
    </Appearance>
    <PointSet>
      <Coordinate point="-.6 0 9.2  0 0 6  1 0 -22"/>
    </PointSet>
  </Shape>
</Scene></X3D>)";

double diameterPixels(const sdk::PointPropertiesDesc &style, double distance) {
  const auto a = style.attenuation;
  const double divisor = a.x + distance * (a.y + distance * a.z);
  if (!(divisor > 0 && style.pointSizeMinValue <= style.pointSizeMaxValue))
    throw std::runtime_error("invalid proof settings");
  return std::clamp<double>(style.pointSizeScaleFactor / divisor,
                            style.pointSizeMinValue, style.pointSizeMaxValue);
}
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(sky, sdk::Encoding::XML));
  auto &ctx = session->context();
  ctx.setSurface({1000, 1000});
  session->tick(0);
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing star field");
  const auto &stars = session->extractor().item(frame.added.front());
  const auto &mesh = stars.mesh;
  if (!mesh || mesh->topology != sdk::Topology::Points ||
      mesh->indices.size() != 3 || stars.material.point.sprite)
    throw std::runtime_error("expected three plain star points");

  // At distances 1, 4 and just over 32 m, the unclipped sizes are 48,
  // 12 and just under 1.5 pixels. The printer uses circular dots.
  constexpr std::array widths{20., 12., 2.};
  constexpr double pixelsPerMm = 10;
  double area = 0;
  for (std::size_t i = 0; i < widths.size(); ++i) {
    const auto p = stars.worldTransform.transformPoint(
        mesh->positions.at(mesh->indices[i]));
    const double distance = std::hypot(p.x, p.y, 10. - p.z);
    const double width = diameterPixels(stars.material.point, distance);
    if (!(std::abs(width - widths[i]) < .001))
      throw std::runtime_error("wrong dot diameter");
    const double radius = width / (2 * pixelsPerMm);
    area += std::numbers::pi * radius * radius;

    // The picker allows a three-pixel radius even for the faintest star.
    // Check both sides of the selection boundary with orthographic rays.
    const auto selected = [&](double pixels) {
      const float y = p.y + static_cast<float>(pixels * 10 / 1000);
      const auto hit = ctx.pick({{p.x, y, 10}, {0, 0, -1}});
      if (hit.budgetExceeded)
        throw std::runtime_error("incomplete star pick");
      return hit.hit;
    };
    const double reach = std::max(3., widths[i] / 2);
    if (!selected(reach - .25) || selected(reach + .25))
      throw std::runtime_error("unexpected star selection radius");
    std::cout << distance << " m, print diameter " << 2 * radius
              << " mm, selection radius " << reach << " px\n";
  }
  // Independent sum for radii of 1, 0.6 and 0.1 mm.
  if (!(std::abs(area - 1.37 * std::numbers::pi) < .0001))
    throw std::runtime_error("incorrect exposed area");
  std::cout << "Total exposed paper " << area << " mm^2\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Planetarium proof failed. " << e.what() << '\n';
  return 1;
}
