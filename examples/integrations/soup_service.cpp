// A caterer revises the internal dimensions of soup pans in a serving line.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
using Pan = x3d::core::SFVec3f;
int main() {
  auto counter = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Interchange" version="4.0"><Scene>
      <Group DEF="Buffet"><Transform DEF="Sign"/></Group>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &buffet = *counter->scene().defs.at("Buffet");
  sdk::ManagedChildren pans;
  int builds = 0;
  const auto entry = [&](std::shared_ptr<Pan> key, float x) {
    return sdk::ManagedChildren::Entry{key, [&, key, x] {
                                         ++builds;
                                         sdk::SceneBuilder shape;
                                         shape.add("Transform")
                                             .set("translation", Pan{x, 0, 0})
                                             .add("Shape", "children")
                                             .add("Box", "geometry")
                                             .set("size", *key);
                                         return shape.take();
                                       }};
  };
  const auto servings = [&](const auto &order, double time) {
    pans.show(*counter, buffet, order);
    counter->tick(time);
    double litres = 0;
    auto &feed = counter->extractor();
    for (auto id : counter->fullSnapshot().added) {
      auto size = feed.localBounds(id).size();
      litres += size.x * size.y * size.z * 1000;
    }
    // Reserve 10 percent headroom and ladle 250 mL portions.
    return std::floor(litres * .9 / .25);
  };
  auto broth = std::make_shared<Pan>(.4f, .1f, .2f);
  auto stew = std::make_shared<Pan>(.5f, .1f, .2f);
  std::array order{entry(broth, 0), entry(stew, .6f)};
  const auto quoted = servings(order, 0);
  stew->y = .15f;
  const auto cached = servings(order, 1);
  if (cached != quoted || builds != 2)
    return 1;
  // Supply a fresh identity for the deeper pan.
  order[1] = entry(std::make_shared<Pan>(*stew), .6f);
  const auto revised = servings(order, 2);
  std::cout << "Portions " << quoted << ", cached " << cached << ", revised "
            << revised << " from " << builds << " pan builds\n";
  return !(quoted == 64 && revised == 82 && builds == 3 &&
           counter->childNodes(&buffet, "children").at(0) ==
               counter->scene().defs.at("Sign"));
}
