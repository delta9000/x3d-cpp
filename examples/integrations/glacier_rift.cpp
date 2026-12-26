// Track an opening crack from two synthetic aerial surveys. Each row
// starts at the tip, followed by opposite banks at the bend and mouth.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// The static footprint predates the first survey. For animation, explicitly
// send fraction zero so the initial survey reaches the Coordinate node.
constexpr auto ice = R"(<X3D profile="Interchange" version="4.0"><Scene>
  <Shape>
    <IndexedTriangleSet index="0 1 2  1 3 2  2 3 4">
      <Coordinate DEF="Banks" point="0 0 0  3 0 4.5  3 0 3.5  9 0 5  9 0 3"/>
    </IndexedTriangleSet>
  </Shape>
  <CoordinateInterpolator DEF="Survey" key="0 1"
    keyValue="0 0 0  3 0 5  3 0 3   9 0 6   9 0 2
              0 0 0  3 0 6  3 0 2  13 0 8  13 0 0"/>
  <ROUTE fromNode="Survey" fromField="value_changed" toNode="Banks" toField="set_point"/>
</Scene></X3D>)";

double openArea(const sdk::RenderItem &item) {
  const auto &mesh = item.mesh;
  if (!mesh || mesh->topology != sdk::Topology::Triangles ||
      mesh->indices.size() != 9)
    throw std::runtime_error("expected three open-water triangles");
  double sum = 0;
  for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = mesh->positions.at(mesh->indices[i]);
    const auto b = mesh->positions.at(mesh->indices[i + 1]);
    const auto c = mesh->positions.at(mesh->indices[i + 2]);
    const double twice = (b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z);
    if (!(twice > 0))
      throw std::runtime_error("banks crossed or collapsed");
    sum += twice / 2;
  }
  return sum;
}
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(ice, sdk::Encoding::XML));
  const auto scene = session->fullSnapshot();
  if (scene.added.size() != 1)
    throw std::runtime_error("missing ice fracture");
  const auto &defs = session->scene().defs;
  const auto area = [&] {
    return openArea(session->extractor().item(scene.added.front()));
  };
  std::cout << "Static footprint " << area() << " m^2\n";
  if (!(std::abs(area() - 10.5) < 1e-5))
    throw std::runtime_error("wrong pre-survey footprint");

  double time = 0;
  const auto sample = [&](float fraction, double length, double expectedArea) {
    if (session->context().postEvent(defs.at("Survey").get(), "set_fraction",
                                     fraction) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("survey fraction rejected");
    session->tick(++time);
    session->delta();

    const auto p =
        sdk::readField<x3d::core::MFVec3f>(*defs.at("Banks"), "point").value();
    if (p.size() != 5)
      throw std::runtime_error("broken bank correspondence");
    const double x = (p[1].x + p[2].x) / 2, z = (p[1].z + p[2].z) / 2;
    const double centreline =
        std::hypot(x - p[0].x, z - p[0].z) +
        std::hypot((p[3].x + p[4].x) / 2 - x, (p[3].z + p[4].z) / 2 - z);
    const double exposed = area();
    std::cout << "Survey fraction " << fraction << ", centreline " << centreline
              << " m, opening " << exposed << " m^2\n";
    if (!(std::abs(centreline - length) < 1e-5 &&
          std::abs(exposed - expectedArea) < 1e-5))
      throw std::runtime_error("rift dimensions disagree with survey");
  };
  // A 3-4-5 leg plus a 6 to 10 m reach. At halfway the tip triangle
  // and trapezoid give 3*3/2 + 8*(3+6)/2 = 40.5, below the mean of 43.5.
  sample(0, 11, 21);
  sample(0.5f, 13, 40.5);
  sample(1, 15, 66);
  sample(1.25f, 15, 66); // Hold the last survey beyond the final key.
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Rift survey failed: " << e.what() << '\n';
  return 1;
}
