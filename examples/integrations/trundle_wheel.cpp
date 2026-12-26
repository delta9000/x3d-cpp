// Convert 80 survey encoder pulses to distance after changing measuring wheels.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
namespace sdk = x3d::sdk;
int main() {
  auto counter = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Switch DEF="Wheel" whichChoice="-1" bboxDisplay="true" bboxCenter=".025 0 0" bboxSize=".45 .4 0">
      <MetadataInteger name="pulses_per_turn" reference="urn:survey:encoder" value="16" containerField="metadata"/>
      <Shape><Disk2D outerRadius=".125"/></Shape>
      <Shape><Disk2D outerRadius=".2"/></Shape>
    </Switch>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &feed = counter->extractor();
  // An empty axle still advertises its service envelope.
  if (!counter->fullSnapshot().added.empty() || !feed.sceneWorldBounds().empty)
    return 1;
  const auto axle = feed.boundingBoxDisplays().at(0);
  const auto encoder =
      sdk::readField<x3d::core::SFNode>(*axle.node, "metadata").value();
  const int pulses =
      sdk::readField<x3d::core::MFInt32>(*encoder, "value").value().at(0);
  const auto maxRadius = axle.size.x / 2 - std::abs(axle.center.x);
  auto *selector = counter->scene().defs.at("Wheel").get();
  for (int choice = 0; choice < 2; ++choice) {
    if (counter->context().writeField(selector, "whichChoice", choice) !=
        sdk::FieldWriteResult::Ok)
      return 2;
    counter->tick(choice + 1);
    counter->delta();
    // The extractor retains the first wheel's slot after the swap.
    if (feed.placementOrder().size() != 1)
      return 3;
    const auto diameter = feed.sceneWorldBounds().size().x;
    const double travel = std::numbers::pi * diameter * 80 / pulses;
    const double spare = 1000 * (maxRadius - diameter / 2);
    std::cout << diameter * 1000 << " mm wheel covers " << travel << " m with "
              << std::lround(spare) << " mm radial allowance, allocated slots "
              << feed.itemCount() << ", active wheels "
              << feed.placementOrder().size() << '\n';
    if (!(std::abs(travel - (choice ? 6.28318531 : 3.92699082)) < 1e-5 &&
          std::abs(spare - (choice ? 0 : 75)) < .001))
      return 4;
  }
}
