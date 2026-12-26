// Portion a 4 cm thick wheel after trimming the rind. Each pixel in the
// scan is the solid fraction of one quadrant, averaged over the holes.
// Assume constant density within each quadrant, starting at the +X spoke.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto wheel = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance DEF="Scan"><PixelTexture image="2 2 1 255 255 255 204"/></Appearance>
      <ArcClose2D radius=".10" startAngle="0" endAngle="1.5707963"/></Shape>
    <Shape><Appearance USE="Scan"/>
      <ArcClose2D radius=".10" startAngle="1.5707963" endAngle="3.1415927"/></Shape>
    <Shape><Appearance USE="Scan"/>
      <ArcClose2D radius=".10" startAngle="3.1415927" endAngle="4.712389"/></Shape>
    <Shape><Appearance USE="Scan"/>
      <ArcClose2D radius=".10" startAngle="4.712389" endAngle="0"/></Shape>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(wheel, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 4)
    throw std::runtime_error("expected four scan sectors");

  std::array<double, 4> grams{};
  for (auto id : frame.added) {
    const auto &item = session->extractor().item(id);
    const auto &scan = item.material.textures.at(0).inlinePixels;
    if (!item.mesh || item.mesh->indices.empty() || scan.width != 2 ||
        scan.height != 2 || scan.numComponents != 1)
      throw std::runtime_error("incomplete cheese scan");

    // ArcClose2D maps the whole wheel. Average the sector's UVs to
    // sample inside its pixel, away from the shared hub and spokes.
    const auto &mesh = *item.mesh;
    double u = 0, v = 0, radius = 0;
    for (auto i : mesh.indices) {
      const auto uv = mesh.texcoords.at(i);
      u += uv.x;
      v += uv.y;
      const auto p = mesh.positions.at(i);
      radius = std::max(radius, 100.0 * std::hypot(p.x, p.y)); // cm
    }
    u /= mesh.indices.size();
    v /= mesh.indices.size();
    const int pixel = (u > .5) + 2 * (v > .5);
    constexpr int quadrant[] = {2, 3, 1, 0}; // SFImage starts at bottom left.
    const double fraction = scan.data.at(pixel) / 255.;
    const double area = std::numbers::pi * radius * radius / 4;
    grams[quadrant[pixel]] = area * 4 * 1.05 * fraction;
    std::cout << "Sector " << quadrant[pixel] + 1 << " mean UV " << u << ", "
              << v << ", solid " << 100 * fraction << "%\n";
  }

  // Walk the mass distribution counterclockwise. One fifth of the
  // first quarter is air, leaving 95% of a solid wheel in total.
  const double portion = std::accumulate(grams.begin(), grams.end(), 0.) / 4;
  if (!(std::abs(portion - 100 * std::numbers::pi * 1.05 * .95) < .001))
    throw std::runtime_error("unexpected portion mass");
  std::cout << "Four " << portion << " g portions. Cuts from +X (deg): 0";
  constexpr double expected[] = {103.5, 189, 274.5, 360};
  for (int piece = 1; piece <= 4; ++piece) {
    double left = portion * piece;
    double angle = 0;
    for (double mass : grams) {
      if (!(mass > 0))
        throw std::runtime_error("missing quadrant");
      angle += 90 * std::min(1., left / mass);
      left = std::max(0., left - mass);
    }
    if (!(std::abs(angle - expected[piece - 1]) < .001))
      throw std::runtime_error("incorrect wedge endpoint");
    if (piece < 4)
      std::cout << ", " << angle;
  }
  std::cout << '\n';
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Cheese slicing failed: " << e.what() << '\n';
  return 1;
}
