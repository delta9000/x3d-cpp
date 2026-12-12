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
  if (scene_ != &scene || !state_->layersValid_ || layersTopology_ != sceneTopologyRevision_ ||
      !state_->layers_.hasLayerZeroTree() || transforms_.initialEdges_.empty() || !retainedNodes_.empty() ||
      authorFields_->entryCount() || !scene.expandedSources.empty() ||
      !scene.protoPeerPlacements.empty() || !scene.protoPeerNodes.empty() ||
      !canCaptureUnits(scene) || scene.rootNodes.size() != sceneRoots_.size()) return false;
  if (!std::equal(scene.rootNodes.begin(), scene.rootNodes.end(), transforms_.roots_.begin(),
                  transforms_.roots_.end(), [](const auto &root, const auto *old) {
                    return root.get() == old;
                  })) return false;
  for (const auto *n : dirty_.changedNodes())
    if (dirty_.flags(n) & (DirtyChildren | DirtyActiveChild | DirtyBounds | DirtyLocalTransform))
      return false;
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
    if (it->second.transform &&
        transforms_.world_.at(n).local != TransformSystem::localMatrix(n, geoProjection()))
      return std::nullopt;
    if (it->second.parents.size() == 0) break;
    const auto *parent = *it->second.parents.begin();
    const auto &children = bounds_.local_.at(parent).children;
    auto expected = children.begin();
    bool changed = false;
    forEachChildNode(*parent, [&](const FieldInfo &, const SFNode &child) {
      if (expected == children.end() || *expected++ != child.get()) changed = true;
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

void X3DExecutionContext::finishInlineEdit(const Scene &scene) {
  state_->pick_.refreshInlineScenes(scene);
  state_->vpWorldValid_ = false;
  markSceneTopologyChanged();
  layersTopology_ = sceneTopologyRevision_;
}

std::vector<const X3DNode *> X3DExecutionContext::placementEditPath() const {
  std::vector<const X3DNode *> path;
  for (auto *node = placementEdit_.parent; node;) {
    const auto it = bounds_.local_.find(node);
    if (it == bounds_.local_.end() || it->second.parents.size() > 1 ||
        it->second.fieldsReadAbove || path.size() >= kMaxNestingDepth)
      return {};
    path.push_back(node);
    node = it->second.parents.size() ? *it->second.parents.begin() : nullptr;
  }
  std::reverse(path.begin(), path.end());
  return path;
}

std::vector<X3DNode *> X3DExecutionContext::refreshInlineMounts(
    Scene &scene, std::vector<InlineMount> &mounts) {
  bindSceneAuthorFields(scene);
  InitialTree tree;
  if (appendInlineTrees(scene, mounts, tree)) {
    finishInlineEdit(scene);
    return std::move(tree.order);
  }
  // A rejected prefix may have inserted membership and identity unit marks.
  // Recapture from the live roots, retaining the existing stacks and routes.
  tree = {};
  tree.mounting = true;
  tree.reusable = true;
  indexSceneTree(scene, tree);
  state_->pick_.build(scene);
  state_->vpWorldValid_ = false;
  markSceneTopologyChanged();
  layersTopology_ = sceneTopologyRevision_;
  return {};
}

void X3DExecutionContext::removeInlineTree(
    Scene &scene, const SFNode &mount, const std::unordered_set<const X3DNode *> &nodes) {
  // A direct edit to a child document can change what unload collected.
  // Never patch one index with a different node set from the other.
  const auto edges = transforms_.mountedEdges_.find(mount.get());
  const bool sameNodes = edges == transforms_.mountedEdges_.end() ? nodes.empty() :
      edges->second.size() == nodes.size() && std::ranges::all_of(edges->second,
          [&](const auto &edge) { return nodes.contains(edge.node); });
  if (!canEditInlineTree(scene) || !inlineDepth(mount.get()) ||
      !sameNodes || !inlineScenes_.contains(mount) ||
      scene.expandedInlineScenes.size() + 1 != inlineScenes_.size()) {
    refreshSceneTopology(scene);
    markSceneTopologyChanged();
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
  finishInlineEdit(scene);
}

} // namespace x3d::runtime
