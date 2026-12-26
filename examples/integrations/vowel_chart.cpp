// Measure a synthetic speaker's corner vowels and classify a point
// clicked on the chart. This lab uses Euclidean distances in raw Hz.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
// Columns are F2 and F1 in Hz for /i/, /a/, /u/. In the conventional
// vowel plot F2 increases to the left and F1 increases downwards.
constexpr auto chart = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform scale="-0.0005 -0.0015 1" translation="1.3 1.5 0">
    <Shape DEF="Vowels"><TriangleSet>
      <Coordinate point="2400 300 0   1400 800 0   800 300 0"/>
    </TriangleSet></Shape>
  </Transform>
</Scene></X3D>)";
using Triangle = std::array<SFVec3f, 3>;

double area(const Triangle &t) {
  const auto &[a, b, c] = t;
  return 0.5 * ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
}

char closest(const Triangle &t, SFVec3f sample) {
  const auto distance = [&](std::size_t i) {
    return std::hypot(sample.x - t[i].x, sample.y - t[i].y);
  };
  std::size_t best = 0;
  for (std::size_t i = 1; i < t.size(); ++i)
    if (distance(i) < distance(best))
      best = i;
  return "iau"[best];
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(chart, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("incomplete chart");
  const auto &item = session->extractor().item(frame.added.front());
  const auto &mesh = item.mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 3)
    throw std::runtime_error("expected a triangle of vowel centres");
  Triangle hz, plot;
  for (std::size_t i = 0; i < hz.size(); ++i) {
    hz[i] = mesh->positions.at(mesh->indices[i]);
    plot[i] = item.worldTransform.transformPoint(hz[i]);
  }
  // The high vowels are 1600 Hz apart and /a/ lies 500 Hz below them.
  if (!(std::abs(area(hz) - 400000) < 0.1 &&
        std::abs(area(plot) - 0.3) < 1e-6 && plot[0].x < plot[2].x &&
        plot[0].y > plot[1].y))
    throw std::runtime_error("incorrect area or axis direction");

  // The second click lies inside the bounding box but outside the triangle.
  const auto &ctx = session->context();
  const auto hit = ctx.pick({{0.65f, 0.9f, 1}, {0, 0, -1}});
  const auto miss = ctx.pick({{0.15f, 0.35f, 1}, {0, 0, -1}});
  if (hit.budgetExceeded || !hit.hit ||
      hit.node != session->scene().defs.at("Vowels").get() ||
      miss.budgetExceeded || miss.hit)
    throw std::runtime_error("vowel boundary test failed");
  const auto inverse = item.worldTransform.tryInverse();
  if (!inverse)
    throw std::runtime_error("cannot calibrate chart");
  const auto sample = inverse->transformPoint(hit.point);
  const char visual = closest(plot, hit.point), acoustic = closest(hz, sample);
  std::cout << std::fixed << std::setprecision(1) << "Vowel space " << area(hz)
            << " Hz^2, plotted area " << area(plot) << " m^2\nF1 " << sample.y
            << " Hz, F2 " << sample.x << " Hz. Nearest on chart /" << visual
            << "/, in Hz /" << acoustic << "/\n";
  if (!(std::abs(sample.y - 400) < 0.01 && std::abs(sample.x - 1300) < 0.01 &&
        visual == 'u' && acoustic == 'a'))
    throw std::runtime_error("vowel classification failed");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Vowel space failed: " << e.what() << '\n';
  return 1;
}
