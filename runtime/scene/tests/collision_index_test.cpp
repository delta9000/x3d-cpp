// castCollidable answers from an index what a walk of the scene answers, while
// transforms, geometry, selection and the hierarchy change under it, with and
// without a propagation in between (ISO/IEC 19775-1 §23.4.2).
#include "AvatarSweep.hpp"
#include "BoundsSystem.hpp"
#include "DirtyTracker.hpp"
#include "PickSystem.hpp"
#include "TransformSystem.hpp"
#include "X3DScene.hpp"
#include "scene_test_helpers.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include "doctest/doctest.h"
#include <algorithm>
#include <any>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::addChild;
using x3d::test::setF;

namespace {

using Node = std::shared_ptr<X3DNode>;
using Nodes = std::vector<Node>;

struct World {
  explicit World(unsigned seed) : random(seed) {
    for (int i = 0; i < 6; ++i) scene.addRootNode(group(0));
    transforms.buildIndex(scene);
    picks.build(scene);
    reference.build(scene);
  }

  float number(float range) { return (float(random() % 2001) / 1000.0f - 1.0f) * range; }
  SFVec3f vector(float range) { return {number(range), number(range), number(range)}; }
  Node &any(Nodes &nodes) { return nodes[random() % nodes.size()]; }

  Node shape() {
    if (!shapes.empty() && random() % 4 == 0) return any(shapes); // USE
    static constexpr std::array types{"Box", "Sphere", "Cone", "Cylinder", "IndexedFaceSet", "IndexedFaceSet",
                                      "ElevationGrid", "Extrusion", "Text", "LineSet", "Rectangle2D"};
    const std::string type = types[random() % types.size()];
    auto geometry = createX3DNode(type);
    if (type == "IndexedFaceSet") {
      auto coord = createX3DNode("Coordinate");
      setF(coord, "point", std::any(corners()));
      setF(geometry, "coord", std::any(coord));
      setF(geometry, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1, 0, 2, 3, -1}));
      coords.push_back(coord);
    } else if (type == "ElevationGrid") {
      setF(geometry, "xDimension", std::any(2));
      setF(geometry, "zDimension", std::any(2));
      setF(geometry, "height", std::any(std::vector<float>{0, number(1), 0, number(1)}));
    } else if (type == "Text") {
      auto style = createX3DNode("FontStyle");
      setF(geometry, "string", std::any(std::vector<std::string>{"wall"}));
      setF(geometry, "fontStyle", std::any(style));
      styles.push_back(style);
    } else if (type == "Box") {
      boxes.push_back(geometry);
    }
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(geometry));
    if (random() % 5 == 0) setF(shape, "bboxSize", std::any(SFVec3f{0.1f, 0.1f, 0.1f})); // a wrong hint
    shapes.push_back(shape);
    return shape;
  }

  // A few metres either way on the equator.
  SFVec3d place() { return {number(2e-5f), number(2e-5f), number(2)}; }

  std::vector<SFVec3f> corners() { return {vector(1), vector(1), vector(1), vector(1)}; }

  Node group(int depth) {
    static constexpr std::array types{"Transform", "Transform", "Transform", "Group", "Collision",
                                      "GeoLocation", "Switch", "LOD", "Billboard"};
    const std::string type = types[random() % types.size()];
    auto node = createX3DNode(type);
    if (type == "Transform") {
      setF(node, "translation", std::any(vector(4)));
      setF(node, "rotation", std::any(SFRotation{0, 1, 0, number(3)}));
      movers.push_back(node);
    } else if (type == "Collision") {
      if (random() % 2) setF(node, "proxy", std::any(shape()));
      collisions.push_back(node);
    } else if (type == "Switch") {
      setF(node, "whichChoice", std::any(int(random() % 3)));
      switches.push_back(node);
    } else if (type == "LOD") {
      setF(node, "range", std::any(std::vector<float>{2 + number(1), 6 + number(1)}));
    }
    if (type == "GeoLocation") {
      auto origin = createX3DNode("GeoOrigin");
      setF(origin, "geoCoords", std::any(place()));
      setF(node, "geoOrigin", std::any(origin));
      setF(node, "geoCoords", std::any(place()));
      origins.push_back(origin);
      locations.push_back(node);
    }
    parents.push_back(node);
    for (unsigned i = 0, n = 1 + random() % 3; i < n; ++i)
      addChild(node, depth < 4 && random() % 3 ? group(depth + 1) : shape());
    return node;
  }

  void write(const Node &node, const char *field, std::any value, unsigned flags, bool source = false) {
    setF(node, field, std::move(value));
    dirty.markDirty(node.get(), flags);
    if (source) picks.invalidateMeshes(node.get());
    reference.invalidateMeshes();
  }

  void edit() {
    switch (random() % 11) {
    case 0: case 1:
      if (!movers.empty()) write(any(movers), "translation", std::any(vector(4)), DirtyLocalTransform);
      break;
    case 2:
      if (!coords.empty()) write(any(coords), "point", std::any(corners()), DirtyField | DirtyBounds, true);
      break;
    case 3:
      if (!boxes.empty())
        write(any(boxes), "size", std::any(SFVec3f{1 + number(1), 1 + number(1), 1 + number(1)}),
              DirtyField | DirtyBounds, true);
      break;
    case 4:
      if (!styles.empty())
        write(any(styles), "size", std::any(1.5f + number(1)), DirtyField | DirtyBounds, true);
      break;
    case 5:
      if (!switches.empty())
        write(any(switches), "whichChoice", std::any(int(random() % 4) - 1), DirtyActiveChild);
      break;
    case 6:
      if (!collisions.empty())
        write(any(collisions), "enabled", std::any(random() % 2 == 0), DirtyField);
      break;
    case 7:
      if (random() % 4 == 0) {
        auto parent = any(parents);
        addChild(parent, shape());
        dirty.markDirty(parent.get(), DirtyChildren | DirtyBounds);
      }
      break;
    case 8: {
      const auto parent = any(parents);
      auto children = dynamic_cast<X3DGroupingNode &>(*parent).getChildren();
      if (random() % 2) std::reverse(children.begin(), children.end());
      else if (children.size() > 1) children.pop_back();
      write(parent, "children", std::any(children), DirtyChildren | DirtyBounds);
      picks.invalidateOrder();
      break;
    }
    case 9:
      if (!origins.empty())
        write(any(origins), "geoCoords", std::any(place()), DirtyField, true);
      break;
    case 10:
      if (!locations.empty())
        write(any(locations), "geoCoords", std::any(place()), DirtyLocalTransform);
      break;
    }
  }

  void compare() {
    const std::array<const DirtyTracker *, 1> unsettled{&dirty};
    for (int i = 0; i < 12; ++i) {
      Ray ray{vector(6), vector(1)};
      if (ray.direction == SFVec3f{}) ray.direction.y = -1;
      AvatarSweep sweep{ray, 0.5f, 0.25f, std::nullopt};
      const auto length = std::sqrt(ray.direction.x * ray.direction.x + ray.direction.y * ray.direction.y +
                                    ray.direction.z * ray.direction.z);
      for (auto axis : {&SFVec3f::x, &SFVec3f::y, &SFVec3f::z}) sweep.centerPath.direction.*axis /= length;
      sweep.landing = i % 3 == 0;
      for (const AvatarSweep *avatar : {static_cast<const AvatarSweep *>(nullptr), &std::as_const(sweep)}) {
        const float reach = avatar ? avatar->travel : i % 2 ? 100.0f : 3.0f;
        const auto layer = i % 4 ? std::optional<const X3DNode *>(nullptr) : std::nullopt;
        const CollisionViewer viewer{vector(4)};
        std::vector<X3DNode *> groups, expected;
        const auto a = picks.castCollidable(ray, reach, viewer, &groups, x3d::kMaxGraphWalkVisits, layer, avatar,
                                            &transforms, unsettled);
        const auto b = reference.castCollidable(ray, reach, viewer, &expected, x3d::kMaxGraphWalkVisits, layer, avatar);
        REQUIRE(a.hit == b.hit);
        hits += a.hit;
        CHECK(a.node == b.node);
        CHECK(a.path == b.path);
        CHECK(groups == expected);
        // Walk and index multiply the same matrices in the same order.
        CHECK(a.distance == b.distance);
        CHECK(a.point == b.point);
        CHECK(a.normal == b.normal);
        for (std::size_t n = 0; a.hit && n + 1 < a.path.size(); ++n)
          if (const auto *lod = dynamic_cast<const LOD *>(a.path[n]))
            coarse += lod->getChildren().front().get() != a.path[n + 1];
      }
    }
  }

  void settle() {
    transforms.propagate(dirty);
    dirty.clear();
  }

  std::mt19937 random;
  Scene scene;
  Nodes shapes, boxes, coords, styles, movers, switches, collisions, parents, origins, locations;
  TransformSystem transforms;
  DirtyTracker dirty;
  PickSystem picks, reference;
  int hits = 0;
  int coarse = 0; // hits on an LOD level past the first
};

} // namespace

// Returns how many rays hit something, so a caller can tell the worlds were not empty.
static int compareThroughEdits(unsigned firstSeed, unsigned lastSeed) {
  int hits = 0, coarse = 0;
  for (unsigned seed = firstSeed; seed <= lastSeed; ++seed) {
    CAPTURE(seed);
    World world(seed);
    for (int round = 0; round < 40; ++round) {
      CAPTURE(round);
      for (unsigned i = 0, n = world.random() % 4; i < n; ++i) world.edit();
      if (round % 2) world.compare(); // before the propagation
      world.settle();
      if (round % 3) world.compare();
    }
    hits += world.hits;
    coarse += world.coarse;
  }
  CHECK(coarse > 20);
  return hits;
}

// Two cases, so that each stays well inside the test time limit under the sanitizers.
TEST_CASE("collision index matches a walk of the scene through edits, first worlds") {
  CHECK(compareThroughEdits(1, 12) > 1000);
}

TEST_CASE("collision index matches a walk of the scene through edits, other worlds") {
  CHECK(compareThroughEdits(13, 25) > 1000);
}

TEST_CASE("collision index keeps to one layer") {
  Scene scene;
  auto set = createX3DNode("LayerSet");
  auto layer = createX3DNode("Layer");
  auto box = [] {
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(createX3DNode("Box")));
    return shape;
  };
  auto inside = box(), outside = box();
  addChild(layer, inside);
  setF(set, "layers", std::any(Nodes{layer}));
  scene.addRootNode(set);
  scene.addRootNode(outside);
  TransformSystem transforms;
  transforms.buildIndex(scene);
  PickSystem picks;
  picks.build(scene);
  const Ray ray{{0, 0, 5}, {0, 0, -1}};
  for (const X3DNode *active : {static_cast<const X3DNode *>(nullptr), static_cast<const X3DNode *>(layer.get())}) {
    const auto walked = picks.castCollidable(ray, 10, {}, nullptr, x3d::kMaxGraphWalkVisits, active);
    const auto found = picks.castCollidable(ray, 10, {}, nullptr, x3d::kMaxGraphWalkVisits, active, nullptr, &transforms);
    REQUIRE(found.hit);
    CHECK(found.node == (active ? inside : outside).get());
    CHECK(found.path == walked.path);
    CHECK(found.layer == active);
  }
}

TEST_CASE("the walk of one layer shows its LOD level through the layer's own camera") {
  Scene scene;
  auto set = createX3DNode("LayerSet");
  auto layer = createX3DNode("LayoutLayer");
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5}));
  for (int level = 0; level < 2; ++level) {
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(createX3DNode("Box")));
    addChild(lod, shape);
  }
  addChild(layer, lod);
  setF(layer, "layout", std::any(createX3DNode("Layout")));
  setF(set, "layers", std::any(Nodes{layer}));
  scene.addRootNode(set);
  TransformSystem transforms;
  transforms.buildIndex(scene);
  PickSystem picks;
  picks.build(scene);
  layout::FrameSource frames;
  frames.surface.width = frames.surface.height = 100;
  frames.camera = [&](const X3DNode *of) {
    extract::CameraDesc camera;
    camera.viewMatrix = Mat4::translation({0, 0, of == layer.get() ? -20.0f : 0.0f});
    return camera;
  };
  const Ray ray{{0, 0, 50}, {0, 0, -1}};
  std::set<const X3DNode *> shown;
  for (int z = 1; z < 40; ++z) {
    CAPTURE(z);
    const CollisionViewer viewer{{0, 0, static_cast<float>(z)}, {0, 1, 0}, &frames};
    const auto walked = picks.castCollidable(ray, 100, viewer, nullptr, x3d::kMaxGraphWalkVisits, layer.get());
    const auto found = picks.castCollidable(ray, 100, viewer, nullptr, x3d::kMaxGraphWalkVisits, layer.get(),
                                            nullptr, &transforms);
    REQUIRE(found.hit);
    CHECK(walked.path == found.path);
    shown.insert(found.node);
  }
  CHECK(shown.size() == 2);
}

TEST_CASE("collision query over the visit budget falls back to the walk") {
  Scene scene;
  auto near = createX3DNode("Shape");
  setF(near, "geometry", std::any(createX3DNode("Box")));
  scene.addRootNode(near);
  for (int i = 0; i < 10; ++i) scene.addRootNode(createX3DNode("Group"));
  TransformSystem transforms;
  transforms.buildIndex(scene);
  PickSystem picks;
  picks.build(scene);
  for (int i = 0; i < 2; ++i) {
    const auto hit = picks.castCollidable({{0, 0, 5}, {0, 0, -1}}, 10, {}, nullptr, 5, std::nullopt, nullptr, &transforms);
    CHECK(hit.hit);
    CHECK(hit.budgetExceeded);
  }
}

TEST_CASE("collision index and picks reach all of a Text laid out without font metrics") {
  auto text = createX3DNode("Text"), shape = createX3DNode("Shape");
  setF(text, "string", std::any(std::vector<std::string>{"wide"}));
  setF(text, "length", std::any(std::vector<float>{12}));
  setF(shape, "geometry", std::any(text));
  Scene scene;
  scene.addRootNode(shape);
  TransformSystem transforms;
  transforms.buildIndex(scene);
  BoundsSystem bounds;
  bounds.buildBounds(scene, transforms);
  PickSystem picks;
  picks.build(scene);
  const Ray ray{{10.5f, 0.3f, 5}, {0, 0, -1}}; // the last glyph
  CHECK(picks.castCollidable(ray, 10, {}).hit);
  CHECK(picks.castCollidable(ray, 10, {}, nullptr, x3d::kMaxGraphWalkVisits, std::nullopt, nullptr, &transforms).hit);
  CHECK(picks.pickClosest(ray, bounds).hit);
}
