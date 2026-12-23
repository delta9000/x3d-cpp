#include "BoxTree.hpp"

#include "Intersect.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace x3d::runtime {

namespace {

constexpr std::uint32_t kLeafSize = 4;
// Building over a box costs about as much as testing it this many times.
constexpr std::size_t kTestsPerBuild = 12;
constexpr std::array<float SFVec3f::*, 3> kAxes{&SFVec3f::x, &SFVec3f::y, &SFVec3f::z};

bool same(const Aabb &a, const Aabb &b) {
  return a.empty == b.empty && a.min == b.min && a.max == b.max;
}

bool finite(const SFVec3f &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// rayAabb's slab arithmetic on a node, ending at the nearest distance any box
// inside it can have. Rounding is monotone, so no such box is hit where its
// node is missed or closer than its node.
std::optional<float> nodeEntry(const Ray &ray, const SFVec3f &lo, const SFVec3f &hi) {
  float tmin = 0.0f, tmax = 1e30f;
  for (const auto axis : kAxes) {
    const float o = ray.origin.*axis, d = ray.direction.*axis;
    if (std::fabs(d) < 1e-12f) {
      if (o < lo.*axis || o > hi.*axis) return std::nullopt;
      continue;
    }
    float t1 = (lo.*axis - o) / d, t2 = (hi.*axis - o) / d;
    if (t1 > t2) std::swap(t1, t2);
    tmin = std::max(tmin, t1);
    tmax = std::min(tmax, t2);
  }
  if (tmax < tmin) return std::nullopt;
  return tmin;
}

} // namespace

void BoxTree::reset(std::vector<Aabb> boxes) {
  built_ = false;
  boxes_ = std::move(boxes);
}

void BoxTree::set(std::size_t i, const Aabb &box) {
  if (same(boxes_[i], box)) return;
  if (built_ && !isLoose_[i]) {
    loose_.push_back(static_cast<std::uint32_t>(i));
    isLoose_[i] = 1;
  }
  boxes_[i] = box;
}

void BoxTree::update() {
  looseTests_ += loose_.size();
  if (built_ && looseTests_ <= kTestsPerBuild * boxes_.size()) return;
  built_ = false;
  looseTests_ = 0;
  loose_.clear();
  isLoose_.assign(boxes_.size(), 0);
  nodes_.clear();
  items_.resize(boxes_.size());
  for (std::size_t i = 0; i < items_.size(); ++i) items_[i] = static_cast<std::uint32_t>(i);
  if (!items_.empty()) build(0, static_cast<std::uint32_t>(items_.size()));
  built_ = true;
}

// Splits at the median, so the depth is log2 of the box count.
void BoxTree::build(std::uint32_t first, std::uint32_t last) {
  constexpr float inf = std::numeric_limits<float>::infinity();
  SFVec3f min{inf, inf, inf}, max{-inf, -inf, -inf};
  for (auto i = first; i < last; ++i) {
    const Aabb &b = boxes_[items_[i]];
    if (b.empty) continue;
    for (const auto axis : kAxes) { // a negative bboxSize swaps the corners
      min.*axis = std::min({min.*axis, b.min.*axis, b.max.*axis});
      max.*axis = std::max({max.*axis, b.min.*axis, b.max.*axis});
    }
  }
  const auto self = nodes_.size();
  nodes_.push_back({min, max, first, last - first});
  if (last - first <= kLeafSize) return;
  const auto centre = [&](std::uint32_t item, float SFVec3f::*axis) {
    const Aabb &b = boxes_[item];
    return b.empty ? 0.0f : 0.5f * (b.min.*axis) + 0.5f * (b.max.*axis);
  };
  auto widest = kAxes[0];
  float width = -1.0f;
  for (const auto axis : kAxes) {
    float lo = inf, hi = -inf;
    for (auto i = first; i < last; ++i) {
      if (boxes_[items_[i]].empty) continue;
      const float c = centre(items_[i], axis);
      lo = std::min(lo, c);
      hi = std::max(hi, c);
    }
    if (0.5f * hi - 0.5f * lo > width) {
      width = 0.5f * hi - 0.5f * lo;
      widest = axis;
    }
  }
  const auto middle = first + (last - first) / 2;
  std::nth_element(items_.begin() + first, items_.begin() + middle, items_.begin() + last,
                   [&](std::uint32_t a, std::uint32_t b) {
                     return centre(a, widest) < centre(b, widest);
                   });
  build(first, middle);
  nodes_[self].next = static_cast<std::uint32_t>(nodes_.size());
  nodes_[self].count = 0;
  build(middle, last);
}

std::vector<std::uint32_t> BoxTree::touching(const Aabb &region) const {
  const auto touches = [&](const auto &b) {
    return region.min.x <= b.max.x && region.max.x >= b.min.x && region.min.y <= b.max.y &&
           region.max.y >= b.min.y && region.min.z <= b.max.z && region.max.z >= b.min.z;
  };
  std::vector<std::uint32_t> found, pending;
  const auto test = [&](std::uint32_t i) {
    if (!boxes_[i].empty && touches(boxes_[i])) found.push_back(i);
  };
  for (const auto i : loose_) test(i);
  if (!nodes_.empty()) pending.push_back(0);
  while (!pending.empty()) {
    const auto index = pending.back();
    pending.pop_back();
    const Node &node = nodes_[index];
    if (!touches(node)) continue;
    if (node.count) {
      for (auto i = node.next; i < node.next + node.count; ++i)
        if (!isLoose_[items_[i]]) test(items_[i]);
    } else {
      pending.push_back(index + 1);
      pending.push_back(node.next);
    }
  }
  std::sort(found.begin(), found.end());
  return found;
}

BoxTree::RayQuery::RayQuery(const BoxTree &tree, const Ray &ray, const RayReach &reach)
    : tree_(tree), ray_(ray),
      // Squares overflow, also in the three-argument std::hypot of libc++ before LLVM 19.
      length_(std::hypot(std::hypot(ray.direction.x, ray.direction.y), ray.direction.z)),
      finite_(finite(ray.origin) && finite(ray.direction) && std::isfinite(length_)),
      reach_(reach), reaching_(reach.base > 0 || reach.perDistance > 0) {
  if (!tree_.nodes_.empty()) addNode(0);
  for (const auto i : tree_.loose_) add(tree_.boxes_[i], i);
}

// Rounded so that the box around a node holds those inside it, and each holds
// everything within reach of its content.
Aabb BoxTree::RayQuery::reached(const SFVec3f &min, const SFVec3f &max) const {
  double far = 0, size = 0;
  for (const auto axis : kAxes) {
    const double lo = min.*axis, hi = max.*axis, o = ray_.origin.*axis;
    far = std::hypot(far, std::max(std::abs(lo - o), std::abs(hi - o)));
    size = std::max({size, std::abs(lo), std::abs(hi)});
  }
  const double grow = reach_.at(far) * (1 + 1e-5) + 2e-7 * size;
  return Aabb{{std::min(min.x, max.x), std::min(min.y, max.y), std::min(min.z, max.z)},
              {std::max(min.x, max.x), std::max(min.y, max.y), std::max(min.z, max.z)}, false}
      .grownBy(static_cast<float>(std::min(grow, 1e38)));
}

bool BoxTree::RayQuery::add(const Aabb &placed, std::uint32_t number) {
  const Aabb box = reaching_ && !placed.empty ? reached(placed.min, placed.max) : placed;
  const auto t = rayAabb(ray_, box);
  if (!t) return false;
  const SFVec3f &o = ray_.origin;
  const bool inside = o.x >= box.min.x && o.x <= box.max.x && o.y >= box.min.y &&
                      o.y <= box.max.y && o.z >= box.min.z && o.z <= box.max.z;
  const float entry = inside ? 0.0f : *t * length_;
  push({std::isnan(entry) ? 0.0f : entry, false, number});
  return true;
}

std::optional<BoxTree::RayQuery::Found> BoxTree::RayQuery::next() {
  const auto found = peek();
  if (found) pop();
  return found;
}

void BoxTree::RayQuery::pop() {
  std::pop_heap(heap_.begin(), heap_.end(), later);
  heap_.pop_back();
}

std::optional<BoxTree::RayQuery::Found> BoxTree::RayQuery::peek() {
  while (!heap_.empty()) {
    const Pending nearest = heap_.front();
    if (!nearest.node) return Found{nearest.entry, nearest.index};
    pop();
    const Node &node = tree_.nodes_[nearest.index];
    if (node.count) {
      for (auto i = node.next; i < node.next + node.count; ++i)
        if (const auto item = tree_.items_[i]; !tree_.isLoose_[item]) add(tree_.boxes_[item], item);
    } else {
      addNode(nearest.index + 1);
      addNode(node.next);
    }
  }
  return std::nullopt;
}

// Heap order: nearest first. A node opens before a box at the same distance,
// which might have to wait for a lower number inside the node.
bool BoxTree::RayQuery::later(const Pending &a, const Pending &b) {
  if (a.entry != b.entry) return a.entry > b.entry;
  if (a.node != b.node) return b.node;
  return a.index > b.index;
}

void BoxTree::RayQuery::push(const Pending &pending) {
  heap_.push_back(pending);
  std::push_heap(heap_.begin(), heap_.end(), later);
}

void BoxTree::RayQuery::addNode(std::uint32_t index) {
  const Node &node = tree_.nodes_[index];
  if (!(node.min.x <= node.max.x)) return;
  // The bound holds for finite arithmetic. Any other ray opens every node.
  const Aabb box = reaching_ ? reached(node.min, node.max) : Aabb{node.min, node.max, false};
  const auto t = finite_ ? nodeEntry(ray_, box.min, box.max) : 0.0f;
  if (t) push({finite_ ? *t * length_ : 0.0f, true, index});
}

} // namespace x3d::runtime
