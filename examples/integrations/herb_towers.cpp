// Budget potting mix for two towers assembled from a shared three-level kit.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  auto garden = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Interchange" version="4.0"><Scene>
      <Group DEF="Tower">
        <Group DEF="Tray"/>
        <Transform translation="0 .4 0"><Group USE="Tray"/></Transform>
        <Transform translation="0 .8 0"><Group USE="Tray"/></Transform>
      </Group>
      <Transform translation="1 0 0"><Group USE="Tower"/></Transform>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto tray = garden->scene().defs.at("Tray");
  const auto pockets = garden->createNodes(
      R"(<Shape><Box size=".2 .2 .2"/></Shape><Shape><Box size=".2 .12 .2"/></Shape>)");
  using Edit = sdk::SceneEdit;
  std::array change{Edit{Edit::Kind::Insert, pockets.at(0), tray}};
  double quote = 0;
  const auto stock = [&](const sdk::SceneEditStep &step) {
    auto geometry =
        sdk::readField<x3d::core::SFNode>(*step.node, "geometry").value();
    auto size = sdk::readField<x3d::core::SFVec3f>(*geometry, "size").value();
    quote = 1000.0 * size.x * size.y * size.z * step.copies;
    if (quote > 36)
      throw std::length_error("one bag per job");
  };
  try {
    garden->editScene(change, stock);
    return 1;
  } catch (const std::length_error &) {
    if (std::abs(quote - 48) > .001 ||
        !garden->childNodes(tray.get(), "children").empty())
      return 1;
  }
  std::cout << "Rejected " << quote << " L, ";
  change[0].node = pockets.at(1);
  garden->editScene(change, stock);
  garden->tick(1);
  const auto installed = garden->fullSnapshot().added.size();
  const auto slots = garden->placements(pockets.at(1)).size();
  std::cout << slots << " insertion, " << installed << " pockets, " << quote
            << " L\n";
  return !(installed == 6 && slots == 1 && std::abs(quote - 28.8) < .001);
}
