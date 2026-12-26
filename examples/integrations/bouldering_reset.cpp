// A setter moves one of two identical holds and tells other setters which
// sockets need fresh labels.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto wall = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Interchange" version="4.0"><Scene>
      <Transform DEF="Start"><Shape DEF="Jug"><Sphere radius=".065"/></Shape></Transform>
      <Transform DEF="Low" translation=".3 .4 0"><Shape USE="Jug"/></Transform>
      <Transform DEF="High" translation=".45 .6 0"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  wall->tick(0);
  const auto &anchors = wall->scene().defs;
  const auto hold = anchors.at("Jug"), low = anchors.at("Low"),
             high = anchors.at("High");
  const auto revision = wall->context().sceneTopologyRevision();
  const auto reach = [&] {
    const auto frame = wall->fullSnapshot();
    if (frame.added.size() != 2)
      return -1.f;
    const auto &feed = wall->extractor();
    const auto a =
        feed.item(frame.added.front()).worldTransform.transformPoint({});
    const auto b =
        feed.item(frame.added.back()).worldTransform.transformPoint({});
    return std::hypot(a.x - b.x, a.y - b.y);
  };
  const auto old = reach();
  using Edit = sdk::SceneEdit;
  std::array reset{Edit{Edit::Kind::Move, hold, high}};
  try {
    wall->editScene(reset);
    return 1;
  } catch (const sdk::SceneEditError &e) {
    if (e.kind != sdk::SceneEditError::Kind::Ambiguous)
      return 1;
  }
  reset[0].from = Edit::From{low, "children", 0};
  wall->editScene(reset);
  wall->tick(1);
  const auto changed = wall->authored().changedSince(revision);
  const auto revised = reach();
  if (!changed || changed->size() != 2 ||
      std::ranges::find(*changed, low.get()) == changed->end() ||
      std::ranges::find(*changed, high.get()) == changed->end())
    return 1;
  std::cout << "Hold spacing " << old * 100 << " to " << revised * 100
            << " cm, refresh " << changed->size() << " sockets\n";
  return !(std::abs(old - .5) < .001 && std::abs(revised - .75) < .001 &&
           wall->placements(hold).size() == 2);
}
