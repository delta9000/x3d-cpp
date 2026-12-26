// Two hinged 3 by 4 m wings share one deployment angle. Model ideal
// reflection from the coated front only, with no secondary reflections.
#include "Vec3.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;

int main() try {
  constexpr auto sail = R"(<X3D profile="Full" version="4.0"><Scene>
    <DirectionalLight global="true" direction="0 0 -1"/>
    <Transform DEF="Craft">
      <Transform DEF="Wing">
        <Transform translation="1.5 0 0">
          <Shape><Rectangle2D size="3 4" solid="false"/></Shape>
        </Transform>
      </Transform>
      <Transform rotation="0 0 1 3.14159265"><Transform USE="Wing"/></Transform>
    </Transform>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(sail, sdk::Encoding::XML));
  auto &feed = session->extractor();
  const auto turn = [&](const char *name, int degrees) {
    auto *node = session->scene().defs.at(name).get();
    const float angle = degrees * std::numbers::pi_v<float> / 180;
    if (session->context().writeField(node, "rotation",
                                      x3d::core::SFRotation{0, 1, 0, angle}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("rotation rejected");
  };

  // Normal-incidence pressure in micropascals at 1361 W per square metre.
  constexpr double pressure = 2e6 * 1361 / 299792458;
  const auto measure = [&](int fold, bool reversed, double expectedArea,
                           double expectedForce) {
    turn("Wing", fold);
    turn("Craft", reversed ? 180 : 0);
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 2)
      throw std::runtime_error("missing sail wing");
    const auto lights = feed.lightFrame();
    double projected = 0, thrust = 0;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      const auto &mesh = *item.mesh;
      const auto &sources = lights->lightsOf(id);
      if (mesh.topology != sdk::Topology::Triangles ||
          mesh.indices.size() != 6 || sources.size() != 1)
        throw std::runtime_error("expected two triangles and one Sun per wing");
      const auto ray = lights->lights.at(sources.at(0)).worldDirection;
      const auto point = [&](std::size_t i) {
        return item.worldTransform.transformPoint(
            mesh.positions.at(mesh.indices.at(i)));
      };
      // Light scope includes both wings even when the coating faces away.
      for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto a = point(i), b = point(i + 1), c = point(i + 2);
        const auto n = vec::cross(vec::sub(b, a), vec::sub(c, a));
        const double area = vec::length(n) / 2;
        const double mu = std::max(0.f, -vec::dot(vec::normalize(n), ray));
        projected += area * mu;
        // Incident power, reflected momentum and axial projection each
        // contribute one factor of the incidence cosine.
        thrust += pressure * area * mu * mu * mu;
      }
    }
    std::cout << fold << " deg fold, " << (reversed ? "back" : "front")
              << " toward Sun, " << projected << " m^2 coated aperture, "
              << thrust << " microN axial thrust\n";
    if (!(std::abs(projected - expectedArea) < 1e-4 &&
          std::abs(thrust - expectedForce) < .001))
      throw std::runtime_error("unexpected aperture or thrust");
  };
  measure(90, false, 0, 0);
  measure(60, false, 12,
          27.238844); // Half the aperture, one eighth the thrust.
  measure(0, false, 24, 217.910752);
  measure(0, true, 0, 0);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Solar sail failed: " << e.what() << '\n';
  return 1;
}
