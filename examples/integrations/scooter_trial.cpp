// Compare wheel revolutions over one kilometre while two designers share a
// baseline.
#include "X3DProtoClone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <unordered_map>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  auto draft =
      sdk::parseDocument(R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Group DEF="Axles">
      <Transform rotation="1 0 0 1.5707963">
        <Shape><Cylinder DEF="Tyre" radius=".10" height=".03"/></Shape>
      </Transform>
      <Transform translation=".85 0 0" rotation="1 0 0 1.5707963">
        <Shape><Cylinder USE="Tyre"/></Shape>
      </Transform>
    </Group>
  </Scene></X3D>)",
                         sdk::Encoding::XML);
  const auto original = draft.scene.defs.at("Tyre");
  std::unordered_map<const sdk::X3DNode *, x3d::core::SFNode> copies;
  auto axles = x3d::runtime::deepClone(draft.scene.rootNodes.at(0), copies);
  auto tyre = std::dynamic_pointer_cast<x3d::nodes::Cylinder>(
      copies.at(original.get()));
  if (!tyre || tyre == original || tyre->getDEF() != original->getDEF())
    return 1;
  // A clone retains the old DEF strings. Rename both before merging the
  // designs.
  axles->setDEF("Trial");
  tyre->setDEF("Wide");
  tyre->setRadiusUnchecked(.125f);
  sdk::SceneBuilder comparison(std::move(draft));
  comparison.add("Transform").set("translation", "0 0 1").add(axles);
  auto model = sdk::RuntimeSession::create(comparison.take());
  model->tick(0);
  const auto turns = [](const auto &wheel) {
    return 1000 / (2 * std::numbers::pi *
                   sdk::readField<float>(*wheel, "radius").value());
  };
  const auto baseline = turns(original), revised = turns(tyre);
  const auto saved = 100 * (1 - revised / baseline);
  std::cout << "Turns per km " << baseline << " vs " << revised
            << ", reduction " << saved << "%\n";
  return !(model->placements(tyre).size() == 2 &&
           model->placements(original).size() == 2 &&
           model->fullSnapshot().added.size() == 4 &&
           std::abs(baseline - 1591.55) < .01 && std::abs(saved - 20) < .001);
}
