// A BoxTree query finds what testing every box finds, in the same order, while
// boxes move, empty, return and force rebuilds.
#include "BoxTree.hpp"
#include "Intersect.hpp"

#include "doctest/doctest.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>
#include <vector>

using namespace x3d::runtime;

namespace {

using Hits = std::vector<std::pair<float, std::uint32_t>>;

Hits scan(const std::vector<Aabb> &boxes, const Ray &ray) {
  const auto &o = ray.origin, &d = ray.direction;
  const float length = std::hypot(std::hypot(d.x, d.y), d.z);
  Hits hits;
  for (std::uint32_t i = 0; i < boxes.size(); ++i) {
    const auto &b = boxes[i];
    const auto t = rayAabb(ray, b);
    if (!t) continue;
    const bool inside = o.x >= b.min.x && o.x <= b.max.x && o.y >= b.min.y && o.y <= b.max.y &&
                        o.z >= b.min.z && o.z <= b.max.z;
    hits.emplace_back(inside ? 0.0f : *t * length, i);
  }
  std::sort(hits.begin(), hits.end());
  return hits;
}

Hits walk(BoxTree::RayQuery query) {
  Hits hits;
  while (const auto found = query.next()) hits.emplace_back(found->entry, found->box);
  return hits;
}

struct Random {
  std::mt19937 engine{20261222};
  // Coarse coordinates make rays graze faces and share entry distances.
  float coordinate() { return float(int(engine() % 81) - 40) * 0.5f; }
  SFVec3f point() { return {coordinate(), coordinate(), coordinate()}; }
  Aabb box() {
    const auto kind = engine() % 16;
    if (kind == 0) return {};
    const SFVec3f size{float(engine() % 4), float(engine() % 4), float(engine() % 4)};
    Aabb b = Aabb::fromCenterSize(point(), size);
    if (kind == 1) std::swap(b.min, b.max); // a negative bboxSize
    if (kind == 2) b.max.x = 3e38f;
    return b;
  }
  Ray ray() {
    Ray r{point(), point()};
    const auto kind = engine() % 8;
    if (kind < 3) r.direction = {kind == 0 ? 1.0f : 0.0f, kind == 1 ? -2.0f : 0.0f, kind == 2 ? 0.1f : 0.0f};
    if (kind == 3) r.direction = {0, 0, 0};
    if (kind == 4) r.direction.y = 1e-13f;
    return r;
  }
};

} // namespace

TEST_CASE("box tree queries match a scan of every box through edits") {
  Random random;
  for (const std::size_t count : {0u, 1u, 4u, 5u, 63u, 700u}) {
    CAPTURE(count);
    std::vector<Aabb> boxes(count);
    for (auto &b : boxes) b = random.box();
    BoxTree tree;
    tree.reset(boxes);
    for (int round = 0; round < 60; ++round) {
      tree.update();
      for (int i = 0; i < 20; ++i) {
        const Ray ray = random.ray();
        REQUIRE(walk({tree, ray}) == scan(boxes, ray));
      }
      if (count == 0) continue;
      // Few edits leave most boxes in the tree; many add up to a rebuild.
      const std::size_t edits = round % 3 ? 1 + random.engine() % 5 : count;
      for (std::size_t i = 0; i < edits; ++i) {
        const auto at = random.engine() % count;
        boxes[at] = random.box();
        tree.set(at, boxes[at]);
      }
    }
  }
}

TEST_CASE("box tree queries place outside boxes among the tree's") {
  const auto at = [](float z) { return Aabb::fromCenterSize({0, 0, z}, {1, 1, 1}); };
  BoxTree tree;
  tree.reset({at(-8), {}, at(-2)});
  tree.update();
  BoxTree::RayQuery query(tree, {{0, 0, 0}, {0, 0, -2}});
  CHECK(query.add(at(-2), 1));
  CHECK_FALSE(query.add(at(5), 7));
  CHECK(walk(query) == Hits{{1.5f, 1}, {1.5f, 2}, {7.5f, 0}});
}

TEST_CASE("box tree queries match a scan for rays that are not finite") {
  constexpr float inf = std::numeric_limits<float>::infinity();
  Random random;
  std::vector<Aabb> boxes(100);
  for (auto &b : boxes) b = random.box();
  BoxTree tree;
  tree.reset(boxes);
  tree.update();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  for (const Ray &ray : {Ray{{nan, 0, 0}, {1, 0, 0}}, Ray{{0, 0, 0}, {0, nan, 0}}, Ray{{inf, 0, 0}, {-1, 0, 0}},
                         Ray{{0, 0, 0}, {inf, 0, 0}}, Ray{{0, 0, 0}, {1e30f, 0, 0}}}) {
    auto expected = scan(boxes, ray);
    for (auto &[entry, box] : expected)
      if (std::isnan(entry)) entry = 0.0f;
    std::sort(expected.begin(), expected.end());
    CHECK(walk({tree, ray}) == expected);
  }
}

TEST_CASE("box tree queries with a reach find every box that grows into the ray") {
  Random random;
  std::vector<Aabb> boxes(300);
  for (auto &b : boxes) b = random.box();
  BoxTree tree, none;
  tree.reset(boxes);
  tree.update();
  std::size_t more = 0;
  for (const RayReach reach : {RayReach{.3, 0}, RayReach{0, .02}, RayReach{.1, .1}})
    for (int i = 0; i < 300; ++i) {
      const Ray ray = random.ray();
      // Boxes added from outside the tree are tested one by one.
      BoxTree::RayQuery each(none, ray, reach);
      for (std::uint32_t k = 0; k < boxes.size(); ++k) each.add(boxes[k], k);
      const auto found = walk({tree, ray, reach});
      REQUIRE(found == walk(each));
      more += found.size() > scan(boxes, ray).size();
    }
  CHECK(more > 500);
}
