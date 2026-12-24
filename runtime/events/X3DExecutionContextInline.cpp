#include "execution_context/X3DExecutionContextDetail.hpp"
#include "FieldRead.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "X3DScene.hpp"

#include <algorithm>

namespace x3d::runtime {

using execution_context_detail::canCaptureUnits;

const Scene::InlineScenes &X3DExecutionContext::inlineScenes() const { return inlineScenes_; }

bool X3DExecutionContext::canEditInlineTree(const Scene &scene) const {
  if (!canEditInlineGraph(scene) || !state_->layersValid_ || layersTopology_ != sceneTopologyRevision_ ||
      !state_->layers_.hasLayerZeroTree() || transforms_.initialEdges_.empty()) return false;
  for (const auto *n : dirty_.changedNodes())
    if (dirty_.flags(n) & (DirtyActiveChild | DirtyBounds | DirtyLocalTransform))
      return false;
  return true;
}

// Whether one mount can change without a new walk of the scene. An index that
// is behind on another child list would be read through replaced nodes.
bool X3DExecutionContext::canEditInlineGraph(const Scene &scene) const {
  if (scene_ != &scene || !sceneGraphBuilt_ || state_->synchronizingScene_ || !retainedNodes_.empty() ||
      authorFields_->entryCount() || !scene.expandedSources.empty() ||
      !scene.protoPeerPlacements.empty() || !scene.protoPeerNodes.empty() ||
      !canCaptureUnits(scene) || scene.rootNodes.size() != sceneRoots_.size()) return false;
  if (!std::equal(scene.rootNodes.begin(), scene.rootNodes.end(), transforms_.roots_.begin(),
                  transforms_.roots_.end(), [](const auto &root, const auto *old) {
                    return root.get() == old;
                  })) return false;
  for (const auto *n : dirty_.changedNodes())
    if (dirty_.flags(n) & DirtyChildren) return false;
  return true;
}

// The bounds index holds the complete containment path, including nodes
// that inherit their transform. Selection and private scopes use the full walk.
std::optional<std::size_t> X3DExecutionContext::inlineDepth(const X3DNode *mount) const {
  if (!mount || mount->nodeTypeName() != "Inline" || !sceneNodes_.contains(mount))
    return std::nullopt;
  std::size_t depth = 0;
  for (const auto *n = mount; n;) {
    if (depth >= kMaxNestingDepth ||
        hasNodeKind(n, kKindLOD | kKindGeoLOD | kKindSwitch | kKindStaticGroup |
                       kKindRenderedTexture | kKindLayerSet) ||
        (n != mount && hasNodeKind(n, kKindInline))) return std::nullopt;
    const auto it = bounds_.local_.find(n);
    if (it == bounds_.local_.end() || it->second.fieldsReadAbove ||
        it->second.parents.size() > 1) return std::nullopt;
    // A resolver may have edited a containing transform directly, without
    // going through the cascade. Never inherit its old frame in that case.
    // One in a slot that places nothing (HAnimHumanoid.segments) has no frame.
    if (it->second.transform) {
      const auto placed = transforms_.world_.find(n);
      if (placed == transforms_.world_.end() ||
          placed->second.local != TransformSystem::localMatrix(n, geoProjection()))
        return std::nullopt;
    }
    if (it->second.parents.size() == 0) break;
    const auto &[parent, above] = *it->second.parents.begin();
    const auto &children = above->children;
    auto expected = children.begin();
    bool changed = false;
    forEachChildNode(*parent, [&](const FieldInfo &, const SFNode &child) {
      if (expected == children.end() || (expected++)->node != child.get()) changed = true;
    });
    if (changed || expected != children.end()) return std::nullopt;
    n = parent;
    ++depth;
  }
  return depth;
}

bool X3DExecutionContext::appendInlineTrees(Scene &scene, std::vector<InlineMount> &mounts,
                                            InitialTree &tree) {
  if (!canEditInlineTree(scene) || sceneNodes_.size() != state_->nodeRefs_.size() ||
      scene.expandedInlineScenes.size() != inlineScenes_.size() + mounts.size()) return false;
  for (const auto &[node, old] : inlineScenes_) {
    const auto live = scene.expandedInlineScenes.find(node);
    if (live == scene.expandedInlineScenes.end() || live->second != old) return false;
  }
  tree.incremental = true;
  const auto hint = std::min(scene.nodeBaseUrls.size(), kMaxGraphWalkVisits);
  if (hint > sceneNodes_.size()) {
    tree.order.reserve(hint - sceneNodes_.size());
    tree.placements.reserve(hint - sceneNodes_.size());
    sceneNodes_.reserve(hint);
    state_->nodeRefs_.reserve(hint);
  }
  for (auto &mount : mounts) {
    const auto *node = mount.node.get();
    const auto depth = inlineDepth(node);
    auto site = scene.expandedInlineScenes.find(node);
    if (mount.geometryParent || !depth || site == scene.expandedInlineScenes.end() ||
        inlineScenes_.contains(node)) return false;
    // Appending transform edges is valid only at the end of a serving
    // transform's existing children. Earlier insertions need the DFS order.
    if (const auto *ancestor = transforms_.servingTransformOf(node)) {
      auto kids = transforms_.children_.find(ancestor);
      if (kids != transforms_.children_.end() && !kids->second.empty() &&
          bounds_.local_.at(kids->second.back()).order > bounds_.local_.at(node).order)
        return false;
    }
    auto &child = *site->second;
    for (const auto &root : child.rootNodes)
      if (!captureUnitlessSubtree(child, root, node, *depth + 1, tree, node) ||
          !tree.spatialForest) return false;
    mount.end = tree.order.size();
  }

  // All sites have passed the same forest checks as the initial walk. Install
  // every owner and index before the first system can observe the batch.
  const auto size = sceneNodes_.size();
  attachedOwners_.reserve(size);
  state_->transforms_.nearestTransform_.reserve(size);
  state_->bounds_.local_.reserve(size);
  state_->layers_.reserveLayerZero(size);
  std::size_t first = 0;
  for (const auto &mount : mounts) {
    const auto entries = std::span(tree.placements).subspan(first, mount.end - first);
    for (const auto &entry : entries) {
      attachedOwners_.try_emplace(entry.node.get(), entry.node);
      state_->layers_.addLayerZero(entry.node.get());
    }
    state_->transforms_.mountedEdges_[mount.node.get()].reserve(entries.size());
    state_->transforms_.indexTree(entries);
    state_->bounds_.addMount(mount.node.get(), entries, transforms_);
    first = mount.end;
  }
  inlineScenes_ = scene.expandedInlineScenes;
  state_->transforms_.inlineScenes_ = inlineScenes_;
  ++state_->transforms_.structureRevision_;
  ++state_->transforms_.revision_;
  state_->bounds_.finishMounts(inlineScenes_, transforms_);
  return true;
}

void X3DExecutionContext::markMountsChanged(const std::vector<InlineMount> &mounts) {
  ++sceneTopologyRevision_;
  state_->parents_.discard();
  for (const auto &mount : mounts)
    structureChanges_.add(sceneTopologyRevision_, mount.geometryParent ? mount.geometryParent : mount.node.get());
}

void X3DExecutionContext::finishInlineEdit(const Scene &scene, const std::vector<InlineMount> &mounts) {
  state_->pick_.refreshInlineScenes(scene);
  state_->viewpointFrame_.invalidate();
  state_->viewpointPaths_.invalidate();
  markMountsChanged(mounts);
  layersTopology_ = sceneTopologyRevision_;
}

// A resolver may have edited a node above these Inlines directly, without the
// cascade. Its indexed frame or child list is then out of date.
bool X3DExecutionContext::ancestorsCurrent(std::vector<const X3DNode *> nodes) const {
  std::unordered_set<const X3DNode *> seen(nodes.begin(), nodes.end());
  while (!nodes.empty()) {
    const auto *node = nodes.back();
    nodes.pop_back();
    const auto it = bounds_.local_.find(node);
    if (it == bounds_.local_.end() || it->second.lifetime.expired()) return false;
    if (it->second.transform) {
      const auto world = transforms_.world_.find(node);
      if (world == transforms_.world_.end() ||
          world->second.local != TransformSystem::localMatrix(node, geoProjection())) return false;
    }
    for (const auto &[parent, above] : it->second.parents) {
      if (!seen.insert(parent).second) continue;
      if (bounds_.childrenChanged(*above)) return false;
      nodes.push_back(parent);
    }
  }
  return true;
}

// Bring the indexes of a scene with shared nodes or earlier child edits up to
// date with inlineScenes_, below these Inlines only.
void X3DExecutionContext::syncInlineSites(const std::vector<const X3DNode *> &sites) {
  state_->transforms_.inlineScenes_ = inlineScenes_;
  state_->bounds_.inlineScenes_ = inlineScenes_;
  DirtyTracker edits;
  for (const auto *site : sites) edits.markDirty(site, DirtyChildren | DirtyBounds);
  state_->transforms_.propagate(edits);
  state_->bounds_.propagate(edits, transforms_);
}

// Without a LayerSet every node is on layer zero, so a current index can follow.
bool X3DExecutionContext::layersFollowEdits() const {
  return state_->layersValid_ && layersTopology_ == sceneTopologyRevision_ && !state_->layers_.layerSet();
}

bool X3DExecutionContext::appendInlineGraphs(Scene &scene, std::vector<InlineMount> &mounts,
                                             InitialTree &tree) {
  if (!canEditInlineGraph(scene) ||
      scene.expandedInlineScenes.size() != inlineScenes_.size() + mounts.size()) return false;
  std::vector<const X3DNode *> sites;
  std::unordered_set<const X3DNode *> arriving;
  for (const auto &mount : mounts) {
    const auto *node = mount.node.get();
    const auto site = scene.expandedInlineScenes.find(node);
    if (mount.geometryParent || !node || site == scene.expandedInlineScenes.end() ||
        inlineScenes_.contains(node) || isStaticDescendant(node)) return false;
    // An Inline inside this batch arrives with the content that holds it.
    if (sceneNodes_.contains(node)) sites.push_back(node);
    else arriving.insert(node);
  }
  if (!ancestorsCurrent(sites)) return false;
  tree.spatialForest = false;
  for (auto &mount : mounts) {
    auto &child = *scene.expandedInlineScenes.at(mount.node);
    for (const auto &root : child.rootNodes)
      if (!captureUnitlessSubtree(child, root, mount.node.get(), 1, tree, mount.node.get())) return false;
    mount.end = tree.order.size();
  }
  if (std::any_of(arriving.begin(), arriving.end(),
                  [&](const auto *node) { return !sceneNodes_.contains(node); })) return false;

  for (auto *node : tree.order)
    if (auto owner = sceneNodeRef(node)) attachedOwners_.try_emplace(node, std::move(owner));
  for (const auto *node : tree.order) freezeStaticChildren(node, cascade_.frozen_);
  inlineScenes_ = scene.expandedInlineScenes;
  syncInlineSites(sites);
  if (layersFollowEdits())
    for (const auto *node : tree.order) state_->layers_.addLayerZero(node);
  else state_->layersValid_ = false;
  return true;
}

std::vector<const X3DNode *> X3DExecutionContext::uniquePlacementPath(const X3DNode *node) const {
  std::vector<const X3DNode *> path;
  while (node) {
    const auto it = bounds_.local_.find(node);
    if (it == bounds_.local_.end() || it->second.parents.size() > 1 ||
        it->second.fieldsReadAbove || path.size() >= kMaxNestingDepth)
      return {};
    path.push_back(node);
    node = it->second.parents.size() ? it->second.parents.begin()->node : nullptr;
  }
  std::reverse(path.begin(), path.end());
  return path;
}

std::vector<X3DNode *> X3DExecutionContext::refreshInlineMounts(
    Scene &scene, std::vector<InlineMount> &mounts) {
  bindSceneAuthorFields(scene);
  InitialTree tree;
  if (appendInlineTrees(scene, mounts, tree)) {
    finishInlineEdit(scene, mounts);
    return std::move(tree.order);
  }
  // Take back what a rejected tree enrolled: a graph allows shared nodes.
  for (const auto *node : tree.order) {
    sceneNodes_.erase(node);
    state_->nodeRefs_.erase(node);
  }
  tree = {};
  if (appendInlineGraphs(scene, mounts, tree)) {
    finishInlineEdit(scene, mounts);
    return std::move(tree.order);
  }
  // A rejected prefix may have inserted membership and identity unit marks.
  // Recapture from the live roots, retaining the existing stacks and routes.
  tree = {};
  tree.mounting = true;
  tree.reusable = true;
  indexSceneTree(scene, tree);
  state_->pick_.build(scene);
  state_->viewpointFrame_.invalidate();
  state_->viewpointPaths_.invalidate();
  markMountsChanged(mounts);
  layersTopology_ = sceneTopologyRevision_;
  return {};
}

long X3DExecutionContext::inlineSnapshotOwners(const X3DNode *inl) const {
  long owners = 0;
  for (const Scene::InlineScenes *scenes : {&inlineScenes_, &transforms_.inlineScenes_, &bounds_.inlineScenes_,
                                            &std::as_const(state_->pick_).inlineScenes_})
    if (scenes->contains(inl)) ++owners;
  return owners;
}

void X3DExecutionContext::dropInlineSnapshots(const X3DNode *inl) {
  for (auto *scenes : {&inlineScenes_, &state_->transforms_.inlineScenes_, &state_->bounds_.inlineScenes_,
                       &state_->pick_.inlineScenes_})
    if (const auto it = scenes->find(inl); it != scenes->end()) scenes->erase(it);
}

bool X3DExecutionContext::removeInlineGraph(
    Scene &scene, const SFNode &mount, const std::unordered_set<const X3DNode *> &nodes) {
  if (!canEditInlineGraph(scene) || !sceneNodes_.contains(mount.get()) || isStaticDescendant(mount.get()) ||
      !ancestorsCurrent({mount.get()})) return false;
  inlineScenes_.erase(mount);
  syncInlineSites({mount.get()});
  // An exported node can still be placed outside its Inline.
  if (std::any_of(nodes.begin(), nodes.end(), [&](const auto *node) {
        return bounds_.local_.contains(node) || transforms_.lifetime_.contains(node);
      })) return false;
  const bool layers = layersFollowEdits();
  for (const auto *node : nodes) {
    if (layers) state_->layers_.removeLayerZero(node);
    sceneNodes_.erase(node);
    state_->nodeRefs_.erase(node);
  }
  state_->layersValid_ = layers;
  finishInlineEdit(scene, {{nullptr, mount}});
  return true;
}

void X3DExecutionContext::removeInlineTree(
    Scene &scene, const SFNode &mount, const std::unordered_set<const X3DNode *> &nodes) {
  // A direct edit to a child document can change what unload collected.
  // Never patch one index with a different node set from the other.
  const auto edges = transforms_.mountedEdges_.find(mount.get());
  const bool sameNodes = edges == transforms_.mountedEdges_.end() ? nodes.empty() :
      edges->second.size() == nodes.size() && std::ranges::all_of(edges->second,
          [&](const auto &edge) { return nodes.contains(edge.node); });
  const bool oneSite = inlineScenes_.contains(mount) &&
      scene.expandedInlineScenes.size() + 1 == inlineScenes_.size();
  if (!oneSite || !canEditInlineTree(scene) || !inlineDepth(mount.get()) || !sameNodes) {
    if (oneSite && removeInlineGraph(scene, mount, nodes)) return;
    refreshSceneTopology(scene);
    markMountsChanged({{nullptr, mount}});
    return;
  }
  state_->transforms_.removeMount(mount.get());
  state_->bounds_.removeMount(mount.get(), nodes, transforms_);
  for (const auto *node : nodes) {
    state_->layers_.removeLayerZero(node);
    sceneNodes_.erase(node);
    state_->nodeRefs_.erase(node);
  }
  inlineScenes_.erase(mount);
  finishInlineEdit(scene, {{nullptr, mount}});
}

} // namespace x3d::runtime
