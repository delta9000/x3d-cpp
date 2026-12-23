// What delta() keeps up to date for objects that move, against a new extractor
// and new bounds of the same scene: world matrices, light membership and boxes.
#include "SceneExtractor.hpp"

#include "BoundsSystem.hpp"
#include "GeometryFields.hpp"
#include "TransformSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"

#include <cstring>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::addChild;
using x3d::test::setF;

namespace {

SFNode makeBox() {
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", SFNode(createX3DNode("Box")));
  return shape;
}

SFNode makeLight(const char *type, bool global) {
  auto light = createX3DNode(type);
  setF(light, "global", global);
  return light;
}

struct Placed {
  Mat4 world;
  std::vector<const X3DNode *> lights;
  bool operator==(const Placed &o) const { return world.m == o.world.m && lights == o.lights; }
};

std::map<extract::PathKey, Placed> placements(extract::SceneExtractor &ex,
                                              const std::vector<extract::RenderItemId> &ids) {
  std::map<extract::PathKey, Placed> out;
  const auto frame = ex.lightFrame();
  CHECK(frame->lights == ex.snapshotLights());
  for (const auto id : ids) {
    Placed placed{ex.item(id).worldTransform, {}};
    std::vector<std::uint32_t> set;
    for (const auto i : ex.lightsOf(id)) {
      placed.lights.push_back(ex.snapshotLights().at(i).node);
      set.push_back(static_cast<std::uint32_t>(i));
    }
    CHECK(frame->sets.at(frame->setOf.at(id)) == set);
    out.emplace(ex.item(id).path, std::move(placed));
  }
  return out;
}

} // namespace

TEST_CASE("a light that moves keeps every placement's light set") {
  auto scoped = createX3DNode("Transform"), inside = makeBox(), outside = makeBox();
  auto light = makeLight("PointLight", false);
  addChild(scoped, light);
  addChild(scoped, inside);
  Scene scene;
  scene.rootNodes = {scoped, outside};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();
  const auto first = ex.lightFrame();

  ctx.postEvent(scoped.get(), "translation", SFVec3f{3, 0, 0});
  ctx.tick(1);
  CHECK(ex.delta().lightsChanged);
  const auto moved = ex.lightFrame();
  CHECK(moved->revision > first->revision);
  CHECK(moved->lights.at(0).worldLocation.x == 3);
  CHECK(moved->sets == first->sets);
  CHECK(moved->setOf == first->setOf);

  ctx.postEvent(light.get(), "global", true);
  ctx.tick(2);
  CHECK(ex.delta().lightsChanged);
  const auto global = ex.lightFrame();
  CHECK(global->sets.size() == 1);
  CHECK(global->sets.at(0).size() == 1);

  ctx.postEvent(light.get(), "on", false);
  ctx.tick(3);
  CHECK(ex.delta().lightsChanged);
  CHECK(ex.lightFrame()->sets.at(0).empty());
}

TEST_CASE("moving, switching, lighting and editing objects matches a new extractor and new bounds") {
  for (unsigned seed = 0; seed < 12; ++seed) {
    CAPTURE(seed);
    std::mt19937 random(seed);
    const auto pick = [&](std::size_t n) { return static_cast<std::size_t>(random() % n); };
    const char *groupings[] = {"Transform", "Transform", "Group",       "Switch",
                               "Collision", "Anchor",    "StaticGroup", "Billboard"};
    std::vector<SFNode> groups, movers, switches, lights;
    const auto grow = [&](std::size_t kind) {
      auto node = createX3DNode(groupings[kind]);
      if (kind < 2) movers.push_back(node);
      if (kind == 3) {
        setF(node, "whichChoice", 0);
        switches.push_back(node);
      }
      for (std::size_t i = pick(2) + 1; i; --i) addChild(node, makeBox());
      if (pick(3) == 0) {
        lights.push_back(makeLight(pick(2) ? "PointLight" : "SpotLight", pick(3) == 0));
        addChild(node, lights.back());
      }
      return node;
    };
    Scene scene;
    for (int i = 0; i < 25; ++i) {
      auto node = grow(pick(std::size(groupings)));
      if (groups.empty() || pick(5) == 0) scene.rootNodes.push_back(node);
      else addChild(groups[pick(groups.size())], node);
      // A second placement of an earlier leaf group.
      if (i > 3 && pick(4) == 0) {
        auto shared = createX3DNode("Transform");
        addChild(shared, node);
        movers.push_back(shared);
        scene.rootNodes.push_back(shared);
      }
      groups.push_back(node);
    }
    X3DExecutionContext ctx;
    ctx.buildSceneGraph(scene);
    extract::SceneExtractor ex(ctx, scene);
    ex.fullSnapshot();

    for (int tick = 1; tick <= 40; ++tick) {
      CAPTURE(tick);
      const auto coordinate = [&] { return static_cast<float>(pick(200)) / 10 - 10; };
      for (const auto &mover : movers)
        if (pick(3)) ctx.postEvent(mover.get(), "translation", SFVec3f{coordinate(), coordinate(), coordinate()});
      if (!switches.empty() && pick(4) == 0)
        ctx.postEvent(switches[pick(switches.size())].get(), "whichChoice", static_cast<int>(pick(4)) - 1);
      if (!lights.empty() && pick(4) == 0)
        ctx.postEvent(lights[pick(lights.size())].get(), pick(2) ? "on" : "global", pick(2) == 0);
      if (pick(4) == 0) {
        auto &parent = groups[pick(groups.size())];
        auto children = geombounds::getField<MFNode>(*parent, "children", {});
        if (children.size() > 1 && pick(2)) {
          children.erase(children.begin() + static_cast<std::ptrdiff_t>(pick(children.size())));
        } else {
          auto arrival = grow(pick(std::size(groupings)));
          children.insert(children.begin() + static_cast<std::ptrdiff_t>(pick(children.size() + 1)), arrival);
        }
        ctx.postEvent(parent.get(), "children", children);
      }
      ctx.tick(tick);
      ex.delta();

      extract::SceneExtractor fresh(ctx, scene);
      const auto all = fresh.fullSnapshot();
      CHECK(placements(ex, ex.placementOrder()) == placements(fresh, all.added));

      TransformSystem transforms;
      transforms.buildIndex(scene);
      BoundsSystem bounds;
      bounds.buildBounds(scene, transforms);
      for (const auto *node : ctx.sceneNodes()) {
        const Aabb &kept = ctx.localBounds(node), &rebuilt = bounds.localBounds(node);
        CHECK(kept.empty == rebuilt.empty);
        CHECK(kept.min == rebuilt.min);
        CHECK(kept.max == rebuilt.max);
      }
    }
  }
}
