// Price the electrical load of a retro marquee. The red tube is
// rated 10 W/m and the blue tube 20 W/m. Ignore transformer losses.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto sign = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><LineProperties DEF="Draft" applied="false" linewidthScaleFactor="3"/></Appearance>
      <IndexedLineSet DEF="Tubes" coordIndex="0 1 2 -1 2 0 -1" colorPerVertex="false" colorIndex="0 1">
        <Coordinate point="0 0 0  3 0 0  3 4 0"/>
        <Color color="1 0 0  0 0 1"/>
      </IndexedLineSet>
    </Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(sign, sdk::Encoding::XML));
  const auto id = s->fullSnapshot().added.at(0);
  const auto &feed = s->extractor();
  const auto watts = [&] {
    const auto &mesh = *feed.item(id).mesh;
    if (mesh.topology != sdk::Topology::Lines || !mesh.hasColors ||
        mesh.indices.size() != 6)
      return -1.f;
    float power = 0;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 2) {
      auto a = mesh.indices[i], b = mesh.indices[i + 1];
      auto p = mesh.positions.at(a), q = mesh.positions.at(b);
      const auto color = mesh.colors.at(a);
      if (color != mesh.colors.at(b))
        return -1.f;
      power += std::hypot(p.x - q.x, p.y - q.y) * (10 * color.r + 20 * color.b);
    }
    return power;
  };
  const auto before = watts();
  if (feed.item(id).material.line.applied)
    return 1;
  // Swap the two tube types and turn on the wide preview in one tick.
  auto *tubes = s->scene().defs.at("Tubes").get();
  auto *draft = s->scene().defs.at("Draft").get();
  if (s->context().postEvent(tubes, "set_colorIndex", std::vector<int>{1, 0}) !=
          sdk::FieldWriteResult::Ok ||
      s->context().writeField(draft, "applied", true) !=
          sdk::FieldWriteResult::Ok)
    return 2;
  s->tick(1);
  const auto change = s->delta();
  const auto after = watts();
  const auto &style = feed.item(id).material.line;
  std::cout << "Marquee " << before << " to " << after << " W, extra "
            << (after - before) * 6 << " Wh per 6 h show\n";
  return before != 170 || after != 190 || !style.applied ||
         style.linewidthScaleFactor != 3 ||
         change.updatedGeometry != std::vector{id} ||
         change.updatedMaterial != std::vector{id};
}
