// Edits of long child lists: the running indexes match a fresh build, and one
// edit does not work through the nodes that stay.
#include "BoundsSystem.hpp"
#include "RuntimeSession.hpp"
#include "TransformSystem.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <any>
#include <cstddef>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;

TEST_SUITE_BEGIN("wide_group_edit");

namespace {

std::string kid(int i) {
  return "<Transform translation='" + std::to_string(i % 17) + " " + std::to_string(i % 5) + " " +
         std::to_string(i % 7) + "'><Shape><Appearance><Material/></Appearance><Box size='1 " +
         std::to_string(1 + i % 3) + " 1'/></Shape></Transform>";
}

std::unique_ptr<RuntimeSession> wide(int count, const std::string &open, const std::string &close) {
  std::string text = "<X3D profile='Full' version='4.0'><Scene>" + open;
  for (int i = 0; i < count; ++i) text += kid(i);
  auto session = RuntimeSession::create(x3d::codec::parseDocument(text + close + "</Scene></X3D>"));
  session->tick(0);
  session->fullSnapshot();
  return session;
}

bool sameBox(const Aabb &a, const Aabb &b) {
  if (a.empty || b.empty) return a.empty == b.empty;
  return a.min.x == b.min.x && a.min.y == b.min.y && a.min.z == b.min.z &&
         a.max.x == b.max.x && a.max.y == b.max.y && a.max.z == b.max.z;
}

// Boxes, matrices, parents and drawn placements against indexes built anew.
void checkIndexes(RuntimeSession &session) {
  auto &ctx = session.context();
  TransformSystem transforms;
  transforms.buildIndex(session.scene());
  BoundsSystem bounds;
  bounds.buildBounds(session.scene(), transforms);
  std::unordered_map<const X3DNode *, std::size_t> parents;
  for (const auto *node : ctx.sceneNodes())
    for (const auto &field : node->fields())
      if (field.isNode() && field.get) {
        const auto value = field.get(*node);
        std::unordered_map<const X3DNode *, bool> named;
        if (const auto *one = std::any_cast<SFNode>(&value)) named[one->get()] = true;
        else if (const auto *list = std::any_cast<MFNode>(&value))
          for (const auto &child : *list) named[child.get()] = true;
        for (const auto &[child, _] : named)
          if (child) ++parents[child];
      }
  std::size_t wrong = 0;
  for (const auto *node : ctx.sceneNodes()) {
    wrong += !sameBox(ctx.localBounds(node), bounds.localBounds(node));
    wrong += ctx.worldTransform(node) != transforms.worldTransform(node);
    wrong += ctx.parentsOf(node).size() != parents[node];
  }
  CHECK(wrong == 0);

  auto &extractor = session.extractor();
  extract::SceneExtractor fresh(ctx, session.scene());
  fresh.fullSnapshot();
  std::vector<extract::PathKey> drawn, expected;
  for (const auto id : extractor.placementOrder()) drawn.push_back(extractor.item(id).path);
  for (const auto id : fresh.placementOrder()) expected.push_back(fresh.item(id).path);
  CHECK(drawn == expected);
}

} // namespace

TEST_CASE("random edits of a long child list leave the indexes a fresh build makes") {
  for (const bool moved : {false, true}) {
    CAPTURE(moved);
    auto session = moved ? wide(60, "<Transform translation='1 2 3'><Viewpoint/>", "</Transform><Group/>")
                         : wide(60, "<Group><MetadataString/>", "</Group><Group/>");
    auto &ctx = session->context();
    const auto group = session->scene().rootNodes.at(0), other = session->scene().rootNodes.at(1);
    const auto list = [](const std::shared_ptr<X3DNode> &node) {
      return nodeCast<const x3d::nodes::X3DGroupingNode>(*node).getChildren();
    };
    std::mt19937 random(moved ? 3 : 5);
    const auto below = [&](std::size_t end) { return random() % end; };
    double now = 0;
    for (int step = 0; step < 150; ++step) {
      CAPTURE(step);
      for (auto writes = 1 + below(3); writes > 0; --writes) {
        auto children = list(group);
        const auto any = [&] { return children.begin() + static_cast<std::ptrdiff_t>(below(children.size())); };
        switch (below(children.size() < 20 ? 3 : 8)) {
        case 0: children.insert(any(), session->createNodes(kid(static_cast<int>(below(90)))).at(0)); break;
        case 1: {
          std::string text;
          for (auto many = 1 + below(12); many > 0; --many) text += kid(static_cast<int>(below(90)));
          const auto made = session->createNodes(text);
          children.insert(any(), made.begin(), made.end());
          break;
        }
        case 2: children.push_back(*any()); break; // a repeated USE
        case 3:
        case 4: children.erase(any()); break;
        case 5: std::erase_if(children, [&](const auto &) { return below(4) == 0; }); break;
        case 6: std::iter_swap(any(), any()); break;
        case 7: { // another group takes or shares one
          auto others = list(other);
          const auto at = any();
          if (others.size() > 5) others.erase(others.begin());
          if (std::ranges::find(others, *at) == others.end()) others.push_back(*at);
          CHECK(ctx.writeField(other.get(), "children", std::any(others)) == FieldWriteResult::Ok);
          if (below(2)) children.erase(at);
          break;
        }
        }
        CHECK(ctx.writeField(group.get(), "children", std::any(children)) == FieldWriteResult::Ok);
        if (const auto &child = *any(); child && child->nodeTypeName() == "Transform")
          CHECK(ctx.writeField(child.get(), "translation", std::any(SFVec3f{float(below(30)), 0, 1})) ==
                FieldWriteResult::Ok);
      }
      session->tick(now += 0.1);
      session->delta();
      checkIndexes(*session);
    }
  }
}

TEST_CASE("random edits of a long root list leave the indexes a fresh build makes") {
  auto session = wide(60, "", "");
  std::mt19937 random(11);
  double now = 0;
  for (int step = 0; step < 100; ++step) {
    CAPTURE(step);
    std::vector<SceneEdit> edits;
    for (auto count = 1 + random() % 4; count > 0; --count) {
      const auto &roots = session->scene().rootNodes;
      SceneEdit edit;
      edit.node = session->createNodes(kid(static_cast<int>(random() % 90))).at(0);
      edit.before = roots[random() % roots.size()];
      edits.push_back(edit);
    }
    const auto leaving = session->scene().rootNodes[random() % session->scene().rootNodes.size()];
    session->editScene(edits);
    edits.assign(1, {});
    edits[0].kind = SceneEdit::Kind::Remove;
    edits[0].node = leaving;
    session->editScene(edits);
    session->removeNode(nullptr, "", random() % session->scene().rootNodes.size());
    session->tick(now += 0.1);
    session->delta();
    checkIndexes(*session);
  }
}

TEST_CASE("an edit of a long child list recomputes the matrices of the nodes it moves only") {
  constexpr int kCount = 2000;
  auto session = wide(kCount, "<Group>", "</Group>");
  const auto group = session->scene().rootNodes.at(0);
  double now = 0;
  const auto cost = [&](auto &&edit) {
    edit();
    const auto before = TransformSystem::localMatrixCallCount();
    session->tick(now += 0.1);
    const auto delta = session->delta();
    CHECK_FALSE(delta.replacement);
    CHECK(delta.added.size() + delta.removed.size() == 1);
    return TransformSystem::localMatrixCallCount() - before;
  };
  // The first one reads every child once.
  cost([&] { session->insertNode(group.get(), "children", 5, session->createNodes(kid(1)).at(0)); });
  CHECK(cost([&] { session->insertNode(group.get(), "children", kCount / 2, session->createNodes(kid(2)).at(0)); }) < 20);
  CHECK(cost([&] { session->removeNode(group.get(), "children", kCount / 3); }) < 20);
}

TEST_SUITE_END();
