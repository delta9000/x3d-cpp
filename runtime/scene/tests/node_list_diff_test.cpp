// diffNodeLists against the plain set definition of what it reports.
#include "NodeListDiff.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/Group.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <random>
#include <set>
#include <vector>

using namespace x3d::runtime;

namespace {

using Nodes = std::vector<const X3DNode *>;

Nodes distinct(const Nodes &list, const Nodes &without) {
  std::set<const X3DNode *> seen(without.begin(), without.end());
  Nodes nodes;
  for (const auto *node : list)
    if (node && seen.insert(node).second) nodes.push_back(node);
  return nodes;
}

void checkDiff(const Nodes &before, const Nodes &after) {
  const auto diff = diffNodeLists(before, after);
  Nodes joined;
  for (const std::size_t at : diff.joined) {
    joined.push_back(after.at(at));
    CHECK(std::find(after.begin(), after.end(), after[at]) == after.begin() + static_cast<std::ptrdiff_t>(at));
  }
  CHECK(diff.left == distinct(before, after));
  CHECK(joined == distinct(after, before));
  CHECK(diff.ordered == (distinct(before, diff.left) == distinct(after, joined)));
}

} // namespace

TEST_SUITE_BEGIN("node_list_diff");

TEST_CASE("a diff names what left, what joined and whether the rest kept its order") {
  std::array<x3d::nodes::Group, 6> n;
  const auto *a = &n[0], *b = &n[1], *c = &n[2], *d = &n[3];
  checkDiff({}, {});
  checkDiff({}, {a, b});
  checkDiff({a, b}, {});
  checkDiff({a, b, c}, {a, d, b, c});
  checkDiff({a, b, c}, {a, c});
  checkDiff({a, b}, {b, a});
  checkDiff({a, b}, {a, b, a});      // a repeated USE changes nothing
  checkDiff({a, b, a}, {b, a});      // its first place moved
  checkDiff({a, nullptr, b}, {nullptr, a, b, nullptr});
  checkDiff({a, b, c}, {d, d, c});
}

TEST_CASE("a diff of random edits agrees with sets of the nodes") {
  std::array<x3d::nodes::Group, 60> nodes;
  std::mt19937 random(7);
  const auto below = [&](std::size_t end) { return random() % end; };
  const auto any = [&]() -> const X3DNode * { return below(20) ? &nodes[below(nodes.size())] : nullptr; };
  for (int round = 0; round < 3000; ++round) {
    Nodes before(below(40));
    for (auto &node : before) node = any();
    if (round % 2) before = distinct(before, {});
    Nodes after = before;
    for (auto edits = below(round % 5 ? 4 : 40); edits > 0; --edits) {
      const auto at = static_cast<std::ptrdiff_t>(below(after.size() + 1));
      if (below(2) || after.empty()) after.insert(after.begin() + at, any());
      else if (at < std::ssize(after)) after.erase(after.begin() + at);
    }
    if (round % 11 == 0) std::shuffle(after.begin(), after.end(), random);
    checkDiff(before, after);
  }
}

TEST_CASE("a lookup answers alike before and after it builds its table") {
  std::array<x3d::nodes::Group, 3> nodes;
  const std::vector<const X3DNode *> list{&nodes[0], &nodes[1]};
  NodeLookup lookup(list);
  for (int i = 0; i < 20; ++i) {
    CHECK(lookup.contains(&nodes[1]));
    CHECK_FALSE(lookup.contains(&nodes[2]));
  }
}

TEST_SUITE_END();
