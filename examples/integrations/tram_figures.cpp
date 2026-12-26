// Stage miniature passengers under a one-figure-per-frame animation budget.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
#include <utility>
#include <vector>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

int main() {
  constexpr auto stop = R"(<X3D profile="Full" version="4.1"><Scene>
    <DISEntityManager DEF="Stop" applicationID="17" address="figures.invalid">
      <MetadataInteger DEF="Budget" containerField="metadata" name="figures_per_frame" reference="urn:tram:budget" value="1"/>
    </DISEntityManager>
    <Group DEF="Riders"/>
    <ROUTE fromNode="Stop" fromField="addedEntities" toNode="Riders" toField="addChildren"/>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(stop, sdk::Encoding::XML);
  auto film = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = film;
  const int budget =
      sdk::readField<x3d::core::MFInt32>(*doc.scene.defs.at("Budget"), "value")
          .value()
          .at(0);
  if (budget < 1)
    return 1;
  options.disOptions.maxNewEntities = budget;
  auto shot = sdk::RuntimeSession::create(std::move(doc), options);
  shot->tick(0);
  dis::Endpoint track;
  track.address = "figures.invalid";
  const auto queue = [&](int take, int tag, double x) {
    dis::EntityStatePdu figure;
    figure.entity = {1, take, tag};
    figure.location.x = x;
    film->inject(track, {.body = figure});
  };
  queue(16, 1, 100); // Passenger from the previous take.
  queue(17, 6, 4);
  queue(17, 3, 2);
  queue(17, 5, 3);
  const auto &cast = *shot->scene().defs.at("Riders");
  std::vector<float> marks;
  for (int frame = 1; frame <= 3; ++frame) {
    if (frame == 2)
      queue(17, 6, 4.5);
    shot->tick(frame / 24.);
    const auto figures =
        sdk::readField<x3d::core::MFNode>(cast, "children").value();
    if (figures.size() != marks.size() + 1)
      return 2;
    const auto x =
        sdk::readField<x3d::core::SFVec3f>(*figures.back(), "translation")
            .value()
            .x;
    marks.push_back(x);
    std::cout << "Frame " << frame << " adds rider at " << x << " m\n";
  }
  return marks != std::vector<float>{2, 3, 4.5f};
}
