// A 45-degree prism disperses a pencil beam onto a screen at x = 1 m.
// X3D supplies the intersections. The host models refraction in the XY plane.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
// Snell's law for unit vectors. Orient the normal into the next medium,
// scale the tangent component by n1/n2 and recover the normal component.
std::optional<SFVec3f> refract(SFVec3f d, SFVec3f n, float ratio) {
  if (d.x * n.x + d.y * n.y < 0)
    n = {-n.x, -n.y, 0};
  const float sine = ratio * (n.x * d.y - n.y * d.x);
  if (std::abs(sine) > 1)
    return std::nullopt;
  const float cosine = std::sqrt(1 - sine * sine);
  return SFVec3f{cosine * n.x - sine * n.y, cosine * n.y + sine * n.x, 0};
}

struct Band {
  const char *colour;
  float index;
  double heightMM;
};
} // namespace

int main() try {
  constexpr auto prism = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Shape><IndexedFaceSet solid="false"
      coordIndex="0 2 1 -1 3 4 5 -1 0 1 4 3 -1 1 2 5 4 -1 2 0 3 5 -1">
      <Coordinate point="0 -0.1 -0.05  0.2 -0.1 -0.05  0 0.1 -0.05
                         0 -0.1  0.05  0.2 -0.1  0.05  0 0.1  0.05"/>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(prism, sdk::Encoding::XML));
  const auto trace = [&](SFVec3f d, float index) -> std::optional<double> {
    // Aim at (0, 0, 0.01) to avoid the face diagonal. pickAll returns
    // one surface for this placement, even though the beam crosses two.
    const auto hits = session->pickAll(sdk::Ray{{-d.x, -d.y, 0.01f}, d});
    if (hits.budgetExceeded || hits.total != 1 || hits.hits.size() != 1)
      throw std::runtime_error("expected one entry surface");
    const auto &entry = hits.hits.front();
    if (!(std::abs(entry.point.x) < 1e-6 && entry.normal.x < -0.99999f))
      throw std::runtime_error("missed the vertical face");

    // Begin 10 micrometres inside to avoid hitting the entry face again.
    const sdk::Ray inside{entry.point,
                          refract(d, entry.normal, 1 / index).value()};
    const auto exit =
        session->context().pick({inside.pointAt(1e-5f), inside.direction});
    if (exit.budgetExceeded || !exit.hit ||
        !(std::abs(exit.point.x + exit.point.y - 0.1) < 1e-6))
      throw std::runtime_error("missed the sloping face");
    const auto out = refract(inside.direction, exit.normal, index);
    if (!out)
      return std::nullopt;
    return 1000 * (exit.point.y + (1.0 - exit.point.x) * out->y / out->x);
  };

  // Synthetic indices. Reference heights use internal angle asin(0.5/n)
  // and the intersection of the internal ray with x + y = 0.1 m.
  constexpr Band bands[] = {{"red", 1.50f, 102.681},
                            {"green", 1.52f, 83.931},
                            {"blue", 1.55f, 55.358}};
  std::cout << std::fixed << std::setprecision(3);
  for (const auto &band : bands) {
    const auto mm = trace({std::sqrt(0.75f), 0.5f, 0}, band.index).value();
    std::cout << band.colour << " at " << mm << " mm\n";
    if (!(std::abs(mm - band.heightMM) < 0.01))
      throw std::runtime_error("beam missed its reference mark");
  }
  if (trace({1, 0, 0}, 1.50f))
    throw std::runtime_error("unexpected transmission at 45 degrees");
  std::cout << "Normal entry gives total internal reflection at the exit\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Prism spectrum: " << error.what() << '\n';
  return 1;
}
