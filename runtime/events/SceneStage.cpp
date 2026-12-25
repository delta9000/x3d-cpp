// Node lists written ahead of the scene that will hold them (SceneStage.hpp).
#include "SceneStage.hpp"

#include "FieldRead.hpp"
#include "NodeListDiff.hpp"
#include "X3DScene.hpp"
#include "execution_context/X3DExecutionContextDetail.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace x3d::runtime {

SceneStage::SceneStage(X3DExecutionContext &ctx, Scene &scene) : ctx_(ctx), scene_(scene) {
  if (ctx.ticking_ || ctx.draining_ || ctx.state_->synchronizingScene_ || ctx.cascade_.processDepth_ != 0)
    throw std::logic_error("a batch of scene edits belongs between ticks, outside callbacks");
}

SceneStage::~SceneStage() {
  if (!committed_) putBack();
}

void SceneStage::putBack() noexcept {
  for (auto write = writes_.rbegin(); write != writes_.rend(); ++write)
    write->info.set(*write->at.node, write->before);
  if (rootsBefore_) scene_.rootNodes.swap(*rootsBefore_);
  // plan() brought it up to these lists.
  if (!planned_) return;
  if (contextRoots_) ctx_.sceneRoots_ = std::move(*contextRoots_);
  ctx_.state_->parents_.discard();
}

FieldWriteResult SceneStage::write(X3DNode *node, const std::string &field, const std::any &value) {
  const auto iface = ctx_.protoInterfaceField(node, field, false);
  if (!iface) return store({node, field}, value);
  if (ctx_.removedNode(node)) return FieldWriteResult::DetachedNode;
  if (ctx_.isStaticDescendant(node)) return FieldWriteResult::Filtered;
  if (iface->access == AccessType::OutputOnly) return FieldWriteResult::NotWritable;
  for (const FieldAddress &target : iface->targets)
    if (const auto r = ctx_.nodeWriteResult(target.node, target.field, value); r != FieldWriteResult::Ok) return r;
  for (const FieldAddress &target : iface->targets)
    if (const auto r = store(target, value); r != FieldWriteResult::Ok) return r;
  return FieldWriteResult::Ok;
}

FieldWriteResult SceneStage::store(const FieldAddress &target, const std::any &value) {
  if (const auto r = ctx_.nodeWriteResult(target.node, target.field, value); r != FieldWriteResult::Ok) return r;
  const FieldAddress at{target.node, resolveFieldAlias(target.node, ctx_.authorFields(), target.field)};
  auto info = findEffectiveField(*at.node, ctx_.authorFields(), at.field);
  const std::any added = info ? ctx_.addedNodes(*at.node, *info, value) : value;
  const bool frozen = !frozen_.empty() || !ctx_.cascade_.frozen_.empty();
  if (frozen_.contains(target.node) || ctx_.wouldCrossStaticGroup(frozen ? value : added, &placed_, &frozen_))
    return FieldWriteResult::Filtered;
  if (planned_) throw std::logic_error("SceneStage: written after its result was read");
  auto known = std::ranges::find(writes_, at, &Write::at);
  if (known == writes_.end()) {
    if (!info || !info->get) return FieldWriteResult::NotWritable;
    auto before = info->get(*at.node);
    writes_.push_back({at, std::move(*info), std::move(before)});
    known = writes_.end() - 1;
  }
  known->info.set(*at.node, value);
  track(added);
  return FieldWriteResult::Ok;
}

MFNode &SceneStage::changedRoots() {
  if (planned_) throw std::logic_error("SceneStage: written after its result was read");
  if (!rootsBefore_) rootsBefore_ = scene_.rootNodes;
  return scene_.rootNodes;
}

bool SceneStage::insertRoot(std::size_t index, const SFNode &node) {
  if (!node || std::ranges::find(scene_.rootNodes, node) != scene_.rootNodes.end() || !ctx_.mayBecomeRoot(scene_, node) ||
      ctx_.wouldCrossStaticGroup(std::any(node), &placed_, &frozen_))
    return false;
  auto &roots = changedRoots();
  roots.insert(roots.begin() + static_cast<std::ptrdiff_t>(std::min(index, roots.size())), node);
  track(std::any(node));
  return true;
}

void SceneStage::removeRoot(std::size_t index) {
  auto &roots = changedRoots();
  roots.erase(roots.begin() + static_cast<std::ptrdiff_t>(index));
}

// A node that an earlier write placed counts as placed for the later ones.
void SceneStage::track(const std::any &value) {
  std::unordered_set<const X3DNode *> below;
  std::vector<X3DNode *> order;
  const auto add = [&](const SFNode &node) {
    if (node && !ctx_.sceneNodes().contains(node.get()) && !placed_.contains(node.get()))
      ctx_.collectSubtreeRefs(node, below, placedRefs_, order);
  };
  if (const auto *one = std::any_cast<SFNode>(&value)) add(*one);
  else if (const auto *list = std::any_cast<MFNode>(&value)) std::ranges::for_each(*list, add);
  for (const auto *node : below)
    if (!ctx_.sceneNodes().contains(node) && placed_.insert(node).second) ctx_.freezeStaticChildren(node, frozen_);
}

std::shared_ptr<X3DNode> SceneStage::placedRef(const X3DNode *node) const {
  const auto known = placedRefs_.find(node);
  return known == placedRefs_.end() ? nullptr : known->second.lock();
}

std::vector<X3DNode *> SceneStage::written() const {
  std::vector<X3DNode *> nodes;
  for (const auto &write : writes_)
    if (std::ranges::find(nodes, write.at.node) == nodes.end()) nodes.push_back(write.at.node);
  return nodes;
}

void SceneStage::plan() {
  if (std::exchange(planned_, true)) return;
  bool followed = true;
  if (rootsBefore_ && *rootsBefore_ != scene_.rootNodes) {
    rootsChanged_ = true;
    followed = ctx_.readRoots(scene_, roots_);
  }
  if (followed) {
    std::vector<X3DExecutionContext::ChildList> lists;
    for (const auto &write : writes_) {
      if (!ctx_.sceneNodes().contains(write.at.node)) continue;
      auto list = std::ranges::find(lists, write.at.node, &X3DExecutionContext::ChildList::node);
      if (list == lists.end()) list = lists.insert(lists.end(), {write.at.node, {}, nullptr});
      if (const auto *one = std::any_cast<SFNode>(&write.before)) {
        if (*one) list->replaced.push_back(one->get());
      } else if (const auto *many = std::any_cast<MFNode>(&write.before)) {
        for (const auto &node : *many)
          if (node) list->replaced.push_back(node.get());
      }
    }
    if (rootsChanged_) {
      contextRoots_ = std::exchange(ctx_.sceneRoots_, {roots_.after.begin(), roots_.after.end()});
      lists.push_back({nullptr, roots_.before, &roots_.after});
    }
    change_ = ctx_.planLists(lists, edit_);
  }
  if (change_) return;
  for (const auto *list : {&scene_.rootNodes, &scene_.protoPeerNodes, &ctx_.retainedNodes_})
    for (const auto &node : *list) ctx_.collectSubtreeNodes(node.get(), reached_);
}

bool SceneStage::holds(const X3DNode *node) {
  plan();
  if (!change_) return reached_.contains(node);
  return change_->arrived.contains(node) || (ctx_.sceneNodes().contains(node) && !change_->removed.contains(node));
}

void SceneStage::commit() {
  plan();
  committed_ = true;
  // Only an edit of one list says which placements changed.
  std::vector<const Write *> placed;
  for (const auto &write : writes_)
    if (ctx_.sceneNodes().contains(write.at.node)) placed.push_back(&write);
  const Write *only = placed.size() == 1 && !rootsChanged_ ? placed.front() : nullptr;
  const auto revision = ctx_.sceneTopologyRevision_;
  {
    // The marks a write leaves, without the walk that follows each one.
    struct Quiet {
      bool &flag;
      ~Quiet() { flag = false; }
    } quiet{ctx_.state_->committing_ = true};
    for (const auto &write : writes_) ctx_.classifyDirty(write.at, nullptr, nullptr);
  }
  if (rootsChanged_) ++ctx_.sceneTopologyRevision_;
  const auto advanced = ctx_.sceneTopologyRevision_ - revision;
  if (advanced) edit_.steps = advanced - 1;
  if (only) edit_.parent = only->at.node;
  if (!change_ || !ctx_.applyLists(edit_, *change_) || !ctx_.applyDeferredEdits(edit_)) {
    ctx_.state_->layersValid_ = false;
    if (rootsChanged_) {
      ctx_.indexStaticInstancePeers(scene_); // read while the nodes join
      ctx_.rebuildRoots(scene_);
      ctx_.indexStaticInstancePeers(scene_); // with the owners of the new nodes
    } else {
      ctx_.synchronizeSceneNodes();
    }
  } else if (rootsChanged_) {
    ctx_.finishRoots(scene_, roots_, edit_, placed.empty() ? revision : revision + 1);
  } else if (only && ctx_.sceneTopologyRevision_ == revision + 1 + edit_.steps) {
    const auto &node = *only->at.node;
    if (only->at.field == "children" && (typeid(node) == typeid(nodes::Group) || typeid(node) == typeid(nodes::Transform)))
      ctx_.recordChildEdit(&node, rawNodes(std::any_cast<const MFNode &>(only->before)),
                           core::nodeCast<const nodes::X3DGroupingNode>(node).getChildren(), revision, std::move(edit_));
  }
  if (ctx_.state_->fieldListeners_.empty() && !ctx_.state_->protoInterfaces_.hasSources()) return;
  for (const auto &write : writes_) ctx_.notifyFieldListeners(write.at, write.info.get(*write.at.node));
}

} // namespace x3d::runtime
