// Sort round fruit in a tray with four pockets on a 100 mm pitch.
// Each pocket has a presence probe and three diagonal diameter probes.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// Local coordinates in mm. The 3:4:5 offsets sample radii 30, 35 and 40 mm.
constexpr auto tray = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform scale=".001 .001 .001">
    <Group DEF="Fruit">
      <Shape><Sphere radius="29"/></Shape>
      <Transform translation="100 0 0"><Shape><Sphere radius="35"/></Shape></Transform>
      <Transform translation="200 0 0"><Shape><Sphere radius="41"/></Shape></Transform>
    </Group>
    <PointPickSensor DEF="Grade" sortOrder="ALL" intersectionType="GEOMETRY">
      <PointSet DEF="Probes" containerField="pickingGeometry">
        <Coordinate point="0 0 0    18 24 0   21 28 0   24 32 0
                           100 0 0  118 24 0  121 28 0  124 32 0
                           200 0 0  218 24 0  221 28 0  224 32 0
                           300 0 0  318 24 0  321 28 0  324 32 0"/>
      </PointSet>
      <Group USE="Fruit" containerField="pickTarget"/>
    </PointPickSensor>
    <PointPickSensor DEF="Boxes" sortOrder="ALL" intersectionType="BOUNDS">
      <PointSet USE="Probes" containerField="pickingGeometry"/>
      <Group USE="Fruit" containerField="pickTarget"/>
    </PointPickSensor>
  </Transform>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(tray, sdk::Encoding::XML));
  session->tick(0);
  const auto sample = [&](const char *name) {
    const auto sensor = session->scene().defs.at(name);
    const auto hits =
        sdk::readField<x3d::core::MFVec3f>(*sensor, "pickedPoint").value();
    const auto fruit =
        sdk::readField<x3d::core::MFNode>(*sensor, "pickedGeometry").value();
    std::cout << name << " found " << hits.size() << " probes in "
              << fruit.size() << " fruit\n";
    if (fruit.size() != 3)
      throw std::runtime_error("wrong number of fruit");

    // Multiple probes can hit one sphere. Group points by tray position.
    std::array<int, 4> counts{};
    for (const auto &p : hits)
      ++counts.at(static_cast<std::size_t>(std::lround(p.x / 100)));
    return counts;
  };

  const auto exact = sample("Grade");
  const auto boxes = sample("Boxes");
  constexpr std::array labels{"empty", "under 60 mm", "60 to <70 mm",
                              "70 to <80 mm", "80 mm or larger"};
  for (std::size_t i = 0; i < exact.size(); ++i)
    std::cout << "Pocket " << i + 1 << "  " << labels.at(exact[i])
              << "  (bounds: " << labels.at(boxes[i]) << ")\n";

  // The 70 mm fruit touches the second size probe. The last pocket is empty.
  if (exact != std::array{1, 3, 4, 0} || boxes != std::array{3, 4, 4, 0})
    throw std::runtime_error("unexpected diameter grade");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Fruit grader: " << error.what() << '\n';
  return 1;
}
