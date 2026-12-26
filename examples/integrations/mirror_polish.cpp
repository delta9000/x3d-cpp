// Inspect a triangular sector of a parabolic mirror after polishing.
// Sample from the rim inward and trace parallel rays to the focal plane.
#include "x3d/session.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec2f;
using x3d::core::SFVec3f;

int main() try {
  // The quadratic net gives x = .1(2u-1)v, y = .1v, z = (x²+y²)/(4f).
  // At v=0 every u describes the same point at the mirror's centre.
  constexpr double focus = .5;
  constexpr auto blank = R"(<X3D profile="Full" version="4.0"><Scene>
    <NurbsSurfaceInterpolator DEF="Mirror" uDimension="3" vDimension="3"
        uOrder="3" vOrder="3" uKnot="0 0 0 1 1 1" vKnot="0 0 0 1 1 1">
      <Coordinate containerField="controlPoint"
        point="0 0 0  0 0 0  0 0 0
               -.05 .05 0  0 .05 0  .05 .05 0
               -.1 .1 .01  0 .1 0  .1 .1 .01"/>
    </NurbsSurfaceInterpolator>
  </Scene></X3D>)";
  std::optional<SFVec3f> position, normal;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(blank, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto mirror = session->scene().defs.at("Mirror");
  const auto points =
      ctx.observe(mirror.get(), "position_changed", [&](const auto &event) {
        position = std::any_cast<SFVec3f>(event.value);
      });
  const auto normals =
      ctx.observe(mirror.get(), "normal_changed", [&](const auto &event) {
        normal = std::any_cast<SFVec3f>(event.value);
      });

  int tick = 0, rays = 0;
  double maxMiss = 0, sag = 0;
  const auto probe = [&](float u, float v) {
    // A valid position can arrive alone. A normal left over from the
    // previous contact would tilt the polishing head at the centre.
    position.reset();
    normal.reset();
    if (ctx.postEvent(mirror.get(), "set_fraction", SFVec2f{u, v}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("probe request rejected");
    session->tick(++tick * .01);
    const auto p = position.value();
    const double x = .1 * (2 * u - 1) * v, y = .1 * v;
    if (!(std::hypot(p.x - x, p.y - y, p.z - (x * x + y * y) / (4 * focus)) <
          1e-7))
      throw std::runtime_error("incorrect surface height or location");
    sag = std::max(sag, 1000. * p.z);
    if (v == 0) {
      if (normal)
        throw std::runtime_error("unexpected normal at collapsed edge");
      return;
    }

    // Reflect (0,0,-1) about n and intersect z = focus.
    const auto n = normal.value();
    const double dz = 2. * n.z * n.z - 1;
    if (!(n.z > 0 && dz > 0 && std::abs(std::hypot(n.x, n.y, n.z) - 1) < 1e-6))
      throw std::runtime_error("invalid front surface normal");
    const double distance = (focus - p.z) / dz;
    const double miss = std::hypot(p.x + distance * 2 * n.z * n.x,
                                   p.y + distance * 2 * n.z * n.y);
    if (!(miss < 1e-7))
      throw std::runtime_error("reflected ray missed focus");
    maxMiss = std::max(maxMiss, miss);
    ++rays;
  };
  for (int row = 8; row > 0; --row)
    for (int i = 0; i <= 8; ++i)
      probe(i / 8.f, row / 8.f);
  probe(.5f, 0);
  ctx.removeListener(points);
  ctx.removeListener(normals);
  if (!(rays == 72 && std::abs(sag - 10) < .001))
    throw std::runtime_error("incomplete polishing sweep");
  std::cout << rays << " rays, peak sag " << sag
            << " mm, maximum miss at 500 mm " << maxMiss * 1e9
            << " nm, centre position only\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Mirror inspection failed: " << e.what() << '\n';
  return 1;
}
