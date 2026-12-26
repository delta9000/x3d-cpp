// Scan the centreline of a freight wagon under a 4.4 m loading gauge.
// The fixed gantry intersects the scan too, above the cargo.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto yard = R"(<X3D profile="Full" version="4.0"><Scene>
  <PickableGroup DEF="Gantry" objectType='"FIXED"'>
    <Transform translation="0 5.5 0"><Shape><Box size="5 .2 .2"/></Shape></Transform>
  </PickableGroup>
  <PickableGroup DEF="Wagon" objectType='"LOAD"'>
    <Transform DEF="Crate" translation="0 2.8 0">
      <Shape><Box size="2.4 3 6"/></Shape>
    </Transform>
  </PickableGroup>
  <LinePickSensor DEF="Gauge" objectType='"LOAD"' sortOrder="CLOSEST"
                  intersectionType="GEOMETRY">
    <IndexedLineSet containerField="pickingGeometry" coordIndex="0 1 -1">
      <Coordinate point="0 6 0  0 0 0"/>
    </IndexedLineSet>
    <PickableGroup USE="Gantry" containerField="pickTarget"/>
    <PickableGroup USE="Wagon" containerField="pickTarget"/>
  </LinePickSensor>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(yard, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto gauge = defs.at("Gauge");
  const auto points = [&] {
    return sdk::readField<x3d::core::MFVec3f>(*gauge, "pickedPoint").value();
  };
  const auto active = [&] {
    return sdk::readField<bool>(*gauge, "isActive").value();
  };
  const auto check = [&](const char *stage, double expected) {
    const auto hits = points();
    // CLOSEST selects the crate, but reports both entry and exit faces.
    if (!active() || hits.size() != 2 ||
        !(std::abs(hits[0].y - hits[1].y - 3) < .0001))
      throw std::runtime_error("scan did not span the crate");
    const auto clearance = 1000 * (4.4 - hits.front().y);
    std::cout << stage << " clearance " << std::lround(clearance) << " mm\n";
    if (!(std::abs(clearance - expected) < .1))
      throw std::runtime_error("wrong loading gauge decision");
  };

  session->tick(0);
  check("Flat wagon", 100);
  // Place 250 mm packing blocks between the 1.30 m deck and the crate.
  const auto move = [&](float z) {
    if (session->context().postEvent(defs.at("Crate").get(), "set_translation",
                                     x3d::core::SFVec3f{0, 3.05f, z}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("load movement rejected");
  };
  move(0);
  session->tick(1);
  // Pick results describe the load before this tick's events.
  check("Movement tick", 100);
  session->tick(2);
  check("Raised load", -150);
  move(7);
  session->tick(3);
  session->tick(4);
  if (active() || !points().empty())
    throw std::runtime_error("gantry or stale load on empty track");
  std::cout << "Track clear after departure\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Gauge inspection failed: " << error.what() << '\n';
  return 1;
}
