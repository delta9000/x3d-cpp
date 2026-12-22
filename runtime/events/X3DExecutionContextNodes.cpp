// Scene membership, node identity and system attachment.

#include "execution_context/X3DExecutionContextDetail.hpp"
#include "FieldRead.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/StaticGroup.hpp"

#include <algorithm>
#include <unordered_map>

namespace x3d::runtime {

std::shared_ptr<X3DNode> X3DExecutionContext::sceneNodeRef(const X3DNode *node) const {
  const auto it = state_->nodeRefs_.find(node);
  return it == state_->nodeRefs_.end() ? nullptr : it->second.lock();
}

bool X3DExecutionContext::isStaticDescendant(const X3DNode *node) const {
  return !cascade_.frozen_.empty() && cascade_.frozen_.contains(node);
}

NodeId X3DExecutionContext::idOf(const X3DNode *node) {
  return node && sceneNodes_.count(node) ? state_->identity_.idOf(node) : NodeId{};
}

NodeId X3DExecutionContext::idOf(const std::shared_ptr<X3DNode> &node) {
  return state_->identity_.idOf(node);
}

std::shared_ptr<X3DNode> X3DExecutionContext::lockById(NodeId id) const {
  return state_->identity_.lock(id);
}

X3DNode *X3DExecutionContext::nodeById(NodeId id) const { return state_->identity_.resolve(id); }

const std::unordered_set<const X3DNode *> &X3DExecutionContext::sceneNodes() const {
  return sceneNodes_;
}

bool X3DExecutionContext::addRootNode(Scene &scene, std::shared_ptr<X3DNode> node,
                                      std::size_t index) {
  if (!node || wouldCrossStaticGroup(std::any(node))) return false;
  if (scene.sourceVersion == core::X3DVersion{4, 0} &&
      dynamic_cast<const nodes::HAnimJoint *>(node.get())) return false;
  for (const auto &root : scene.rootNodes)
    if (root == node) return false;
  scene.rootNodes.insert(scene.rootNodes.begin() +
                             static_cast<std::ptrdiff_t>(std::min(index, scene.rootNodes.size())),
                         std::move(node));
  rootNodesChanged(scene);
  return true;
}

bool X3DExecutionContext::removeRootNode(Scene &scene, const X3DNode *node) {
  const auto it = std::find_if(scene.rootNodes.begin(), scene.rootNodes.end(),
                               [&](const auto &root) { return root.get() == node; });
  if (!node || it == scene.rootNodes.end()) return false;
  const std::shared_ptr<X3DNode> removed = *it; // alive until its removal is recorded
  scene.rootNodes.erase(it);
  rootNodesChanged(scene);
  return true;
}

void X3DExecutionContext::attachNewSubtree(X3DNode *root) {
  std::unordered_set<const X3DNode *> seen;
  std::vector<const X3DNode *> order;
  collectSubtreeNodes(root, seen, 0, &order);
  for (const auto *n : order)
    if (hasNodeKind(n, kKindStaticGroup)) freezeStaticChildren(n, cascade_.frozen_);
  for (const auto *n : order) attachNode(const_cast<X3DNode *>(n));
}

void X3DExecutionContext::collectSubtreeNodes(const X3DNode *root,
                                              std::unordered_set<const X3DNode *> &nodes,
                                              std::size_t depth,
                                              std::vector<const X3DNode *> *order) const {
  if (!root || depth >= kMaxNestingDepth || !nodes.insert(root).second) return;
  if (order) order->push_back(root);
  forEachSceneChild(inlineScenes(), *root, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
    collectSubtreeNodes(child.get(), nodes, depth + 1, order);
  });
  for (const auto &field : authorFields_->authorFields(*root)) {
    if (!field.get) continue;
    if (field.type == X3DFieldType::SFNode) {
      const auto value = field.get(*root);
      if (const auto *child = std::any_cast<SFNode>(&value))
        collectSubtreeNodes(child->get(), nodes, depth + 1, order);
    } else if (field.type == X3DFieldType::MFNode) {
      const auto value = field.get(*root);
      if (const auto *children = std::any_cast<MFNode>(&value))
        for (const auto &child : *children)
          collectSubtreeNodes(child.get(), nodes, depth + 1, order);
    }
  }
}

void X3DExecutionContext::retainNodes(const std::vector<std::shared_ptr<X3DNode>> &nodes) {
  std::unordered_set<const X3DNode *> retained;
  std::vector<X3DNode *> order;
  for (const auto &node : nodes) {
    if (!node) continue;
    retainedNodes_.push_back(node);
    collectSubtreeRefs(node, sceneNodes_, state_->nodeRefs_, order);
    collectSubtreeNodes(node.get(), retained);
  }
  for (auto *node : order) attachedOwners_.try_emplace(node, sceneNodeRef(node));
  for (const auto *node : retained) freezeStaticChildren(node, cascade_.frozen_);
}

void X3DExecutionContext::collectSubtreeRefs(const std::shared_ptr<X3DNode> &root,
                                             std::unordered_set<const X3DNode *> &nodes, NodeRefs &refs,
                                             std::vector<X3DNode *> &order, std::size_t depth) const {
  if (!root || depth >= kMaxNestingDepth || !nodes.insert(root.get()).second) return;
  refs[root.get()] = root;
  order.push_back(root.get());
  forEachSceneChild(inlineScenes(), *root, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
    collectSubtreeRefs(child, nodes, refs, order, depth + 1);
  });
  for (const auto &field : authorFields_->authorFields(*root)) {
    if (!field.get) continue;
    if (field.type == X3DFieldType::SFNode) {
      const auto value = field.get(*root);
      if (const auto *child = std::any_cast<SFNode>(&value))
        collectSubtreeRefs(*child, nodes, refs, order, depth + 1);
    } else if (field.type == X3DFieldType::MFNode) {
      const auto value = field.get(*root);
      if (const auto *children = std::any_cast<MFNode>(&value))
        for (const auto &child : *children) collectSubtreeRefs(child, nodes, refs, order, depth + 1);
    }
  }
}

void X3DExecutionContext::attachNode(X3DNode *node) {
  auto entry = attachedOwners_.try_emplace(node).first;
  if (auto owner = sceneNodeRef(node)) entry->second = std::move(owner);
  attachOwnedNode(node);
}

void X3DExecutionContext::attachOwnedNode(X3DNode *node, AttachmentLists *lists) {
  clearDeadLoose(node);
  cascade_.loose_.erase(node); // now tracked as a scene node
  if (auto parked = state_->parkedRoutes_.find(node); parked != state_->parkedRoutes_.end()) {
    // A new node at a destroyed node's address must not inherit its ROUTEs.
    if (parked->second.expired()) {
      graph_.removeNodes({node});
      cascade_.forgetDispatchHistory({node});
    }
    state_->parkedRoutes_.erase(parked);
  }
  cascade_.removed_.erase(node);
  if (state_->pendingDetach_.erase(node) || retiringBindingSources_.erase(node)) {
    if (!isStaticDescendant(node) && dynamic_cast<X3DBindableNode *>(node))
      state_->bindings_.enrollAdditional(node);
    return;
  }
  if (isStaticDescendant(node)) return;
  const auto kinds = nodeKind(node);
  const auto accepts = [kinds](const System &system) {
    return !system.attachmentKinds_ || (kinds & system.attachmentKinds_);
  };
  if (lists) {
    // Filter once per kind in this batch, retaining registration order even
    // for unfiltered host systems. Dispatch remains node-major.
    auto [it, first] = lists->try_emplace(kinds);
    if (first)
      for (const auto &system : systems_)
        if (accepts(*system)) it->second.push_back(system.get());
    for (auto *system : it->second) system->attach(node, *this);
  } else {
    for (const auto &system : systems_)
      if (accepts(*system)) system->attach(node, *this);
  }
  if (kinds & kKindBindable) state_->bindings_.enrollAdditional(node);
}

void X3DExecutionContext::indexStaticInstancePeers(const Scene &scene) {
  state_->staticInstancePeers_.clear();
  state_->protoPeerPlacements_.clear();
  for (const auto &[group, original] : scene.expandedInlines)
    state_->staticInstancePeers_.emplace(group, original.get());
  for (const auto &[primary, peers] : protoPeersInSceneOrder(scene)) {
    const auto primaryRef = sceneNodeRef(primary);
    for (const auto *peer : peers) {
      if (primary) state_->staticInstancePeers_.emplace(primary, peer);
      if (const auto peerRef = sceneNodeRef(peer))
        state_->protoPeerPlacements_.push_back({primaryRef, peerRef});
    }
  }
}

ProtoPeersByPrimary X3DExecutionContext::orderedProtoPeers() const {
  ProtoPeersByPrimary out;
  for (const auto &placement : state_->protoPeerPlacements_) {
    const auto primary = placement.primary.lock();
    const auto peer = placement.peer.lock();
    if (peer) out[primary.get()].push_back(peer.get());
  }
  return out;
}

void X3DExecutionContext::freezeStaticChildren(const X3DNode *node,
                                                std::unordered_set<const X3DNode *> &frozen) const {
  const auto *group = dynamic_cast<const x3d::nodes::StaticGroup *>(node);
  if (!group) return;
  std::vector<const X3DNode *> pending;
  auto push = [&](const std::shared_ptr<X3DNode> &child) {
    if (child) pending.push_back(child.get());
  };
  for (const auto &child : group->getChildren()) push(child);
  while (!pending.empty()) {
    const auto *child = pending.back();
    pending.pop_back();
    if (!frozen.insert(child).second) continue;
    const auto [first, last] = state_->staticInstancePeers_.equal_range(child);
    for (auto peer = first; peer != last; ++peer) pending.push_back(peer->second);
    forEachSceneChild(inlineScenes(), *child, [&](const FieldInfo &field, const auto &value) {
      if (!reportsOnly(field)) push(value);
    });
    for (const auto &field : authorFields_->authorFields(*child)) {
      if (!field.get || !field.isNode() || reportsOnly(field)) continue;
      const auto value = field.get(*child);
      if (const auto *one = std::any_cast<SFNode>(&value)) push(*one);
      else if (const auto *list = std::any_cast<MFNode>(&value))
        for (const auto &entry : *list) push(entry);
    }
  }
}

void X3DExecutionContext::rebuildStaticMembership(const std::unordered_set<const X3DNode *> &nodes) {
  cascade_.frozen_.clear();
  for (const auto *node : nodes) freezeStaticChildren(node, cascade_.frozen_);
}

bool X3DExecutionContext::wouldCrossStaticGroup(const std::any &value,
    const std::unordered_set<const X3DNode *> *stagedNodes,
    const std::unordered_set<const X3DNode *> *stagedFrozen) const {
  using Placement = std::pair<const X3DNode *, const X3DNode *>;
  std::vector<Placement> pending;
  const auto push = [&](const std::any &nodes, const X3DNode *scope) {
    if (const auto *one = std::any_cast<SFNode>(&nodes)) {
      if (*one) pending.emplace_back(one->get(), scope);
    } else if (const auto *list = std::any_cast<MFNode>(&nodes)) {
      for (const auto &entry : *list)
        if (entry) pending.emplace_back(entry.get(), scope);
    }
  };
  push(value, nullptr);
  const auto placed = [&](const X3DNode *node) {
    return sceneNodes_.contains(node) || (stagedNodes && stagedNodes->contains(node));
  };
  const auto frozen = [&](const X3DNode *node) {
    return isStaticDescendant(node) || (stagedFrozen && stagedFrozen->contains(node));
  };
  std::unordered_map<const X3DNode *, const X3DNode *> placements;
  while (!pending.empty()) {
    // Not bound: clang 14 cannot capture structured bindings in the lambdas below.
    const X3DNode *const node = pending.back().first;
    const X3DNode *const scope = pending.back().second;
    pending.pop_back();
    const auto [first, fresh] = placements.try_emplace(node, scope);
    if (!fresh) {
      if (first->second != scope) return true;
      continue;
    }
    const bool inScene = placed(node);
    if (scope) {
      // A newly inserted StaticGroup cannot capture a node already in use.
      // A group already in the scene may be reused with its whole subtree.
      if (inScene && (!placed(scope) || !frozen(node)))
        return true;
    } else if (frozen(node)) {
      return true;
    }
    if (inScene) continue;
    const bool isGroup = dynamic_cast<const x3d::nodes::StaticGroup *>(node) != nullptr;
    forEachSceneChild(inlineScenes(), *node, [&](const FieldInfo &field, const auto &child) {
      if (!reportsOnly(field))
        pending.emplace_back(child.get(), isGroup && field.x3dName == "children" ? node : scope);
    });
    for (const auto &field : authorFields_->authorFields(*node))
      if (field.get && field.isNode() && !reportsOnly(field)) push(field.get(*node), scope);
  }
  return false;
}

bool X3DExecutionContext::wouldContain(const X3DNode &node, const std::any &value) const {
  std::vector<const X3DNode *> pending;
  if (const auto *one = std::any_cast<SFNode>(&value)) {
    if (*one) pending.push_back(one->get());
  } else if (const auto *list = std::any_cast<MFNode>(&value)) {
    for (const auto &n : *list)
      if (n) pending.push_back(n.get());
  }
  if (pending.empty()) return false;
  // Only containment fields count, as for CycleBreaker: a Script's SFNode
  // field may name its ancestor.
  std::unordered_set<const X3DNode *> seen;
  while (!pending.empty()) {
    const X3DNode *n = pending.back();
    pending.pop_back();
    if (n == &node) return true;
    if (!seen.insert(n).second) continue;
    forEachSceneChild(inlineScenes(), *n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &child) {
      if (!reportsOnly(f)) pending.push_back(child.get());
    });
  }
  return false;
}

void X3DExecutionContext::retireResourceNodes(const std::unordered_set<const X3DNode *> &nodes) {
  retireResourceNodes(nodes, nullptr);
}

void X3DExecutionContext::retireResourceNodes(const std::unordered_set<const X3DNode *> &nodes,
                                              const X3DNode *mount) {
  auto immediate = nodes;
  std::erase_if(immediate, [&](const auto *node) { return retiringBindingSources_.contains(node); });
  decltype(retiringBindingSources_) departing;
  state_->bindings_.removeNodes(immediate, [&](X3DNode *node) {
    auto owner = sceneNodeRef(node);
    if (!owner || isStaticDescendant(node)) return false;
    departing.emplace(node, std::move(owner));
    return true;
  });
  for (const auto &[node, _] : departing) immediate.erase(node);
  retiringBindingSources_.merge(departing);
  detachNodes(immediate, true, mount);
}

// A batch can deliver beforeDetach events and run Script shutdown handlers.
// Snapshot the order before callbacks can change the live set.
std::vector<const X3DNode *> X3DExecutionContext::detachOrder(
    const std::unordered_set<const X3DNode *> &nodes, const X3DNode *mount) const {
  if (nodes.size() <= 1) return {nodes.begin(), nodes.end()};
  std::vector<const X3DNode *> order;
  order.reserve(nodes.size());
  // The compact forest is already in attachment order. A departing bound
  // node can be absent from this first detach while its outputs drain.
  if (mount) {
    auto it = transforms_.mountedEdges_.find(mount);
    if (it != transforms_.mountedEdges_.end()) {
      for (const auto &edge : it->second)
        if (nodes.contains(edge.node)) order.push_back(edge.node);
      if (order.size() == nodes.size()) return order;
      order.clear();
    }
  }
  for (const auto &[node, owner] : attachedOwners_)
    if (nodes.contains(node)) order.push_back(node);
  // Direct callers can also remove nodes never enrolled by the context.
  if (order.size() != nodes.size())
    for (const auto *node : nodes)
      if (!attachedOwners_.contains(node)) order.push_back(node);
  return order;
}

void X3DExecutionContext::detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                                      bool eraseAuthorFields) {
  detachNodes(nodes, eraseAuthorFields, nullptr);
}

void X3DExecutionContext::detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                                      bool eraseAuthorFields, const X3DNode *mount) {
  std::erase_if(protoInterfaces_, [&](const auto &entry) { return nodes.contains(entry.first.node); });
  for (auto &[_, iface] : protoInterfaces_)
    std::erase_if(iface.targets, [&](const auto &target) { return nodes.contains(target.node); });
  std::erase_if(protoOutputs_, [&](const auto &entry) { return nodes.contains(entry.first.node); });
  for (auto &[_, output] : protoOutputs_)
    std::erase_if(output.sources, [&](const auto &source) { return nodes.contains(source.node); });
  for (auto it = protoOutputsBySource_.begin(); it != protoOutputsBySource_.end();) {
    std::erase_if(it->second, [&](const auto &output) { return nodes.contains(output.node); });
    if (nodes.contains(it->first.node) || it->second.empty())
      it = protoOutputsBySource_.erase(it);
    else
      ++it;
  }
  const auto detachedPath = [&](const auto &entry) {
    return std::any_of(entry.first.begin(), entry.first.end(),
                       [&](const X3DNode *node) { return nodes.contains(node); });
  };
  std::erase_if(state_->forcedLodLevels_, detachedPath);
  for (auto &view : views_) std::erase_if(view.levels, detachedPath);
  std::unordered_set<const X3DNode *> unrouted;
  for (const X3DNode *n : nodes)
    if (eraseAuthorFields || !state_->parkedRoutes_.count(n)) {
      unrouted.insert(n);
      state_->parkedRoutes_.erase(n);
    }
  graph_.removeNodes(unrouted);
  cascade_.suspendNodes(nodes);
  cascade_.forgetDispatchHistory(unrouted);
  dirty_.removeNodes(nodes);
  pendingDirty_.removeNodes(nodes);
  state_->bindings_.removeNodes(nodes);
  // Released only after every node in `nodes` is detached: dropping one owner
  // can destroy others in the set (its descendants).
  std::vector<std::shared_ptr<X3DNode>> released;
  for (const X3DNode *n : detachOrder(nodes, mount)) {
    auto *node = const_cast<X3DNode *>(n);
    if (const auto owned = attachedOwners_.find(n); owned != attachedOwners_.end()) {
      released.push_back(std::move(owned->second));
      attachedOwners_.erase(n);
    }
    for (const auto &s : systems_) s->detach(node, *this);
    if (!state_->detachListeners_->empty()) {
      const auto listeners = state_->detachListeners_;
      for (const auto &l : *listeners) l.fn(n);
    }
    // Per-node listeners capture `node` by raw pointer; they must not outlive
    // it. detachNodes is the last gate before the caller drops the node's
    // shared_ptr (e.g. InlineRuntimeSystem tile retirement).
    removeFieldWriteListeners(n);
    state_->identity_.release(n);
    if (eraseAuthorFields) authorFields_->erase(*node);
    sceneNodes_.erase(n);
    cascade_.frozen_.erase(n);
    state_->pendingDetach_.erase(n);
    state_->offsets_.erase(node);
    if (const auto implicit = state_->defaultViewpoints_.find(node); implicit != state_->defaultViewpoints_.end()) {
      state_->offsets_.erase(implicit->second.get());
      state_->defaultViewpoints_.erase(implicit);
    }
  }
  cascade_.suspendNodes(nodes); // discard unbind events addressed to removed nodes
  released.clear();
}

void X3DExecutionContext::rootNodesChanged(Scene &scene) {
  sceneRoots_.clear();
  for (const auto &root : scene.rootNodes) sceneRoots_.push_back(root);
  for (const auto &peer : scene.protoPeerNodes) sceneRoots_.push_back(peer);
  synchronizeSceneNodes();
  indexProtoInterfaces(scene);
  state_->transforms_.buildIndex(scene);
  state_->bounds_.buildBounds(scene, transforms_);
  state_->layersValid_ = false;
  state_->pick_.build(scene);
  state_->vpWorldValid_ = false;
  markSceneTopologyChanged();
}

void X3DExecutionContext::synchronizeSceneNodes() {
  if (state_->synchronizingScene_) { state_->resyncScene_ = true; return; }
  state_->synchronizingScene_ = true;
  struct Reset {
    bool &flag;
    ~Reset() { flag = false; }
  } reset{state_->synchronizingScene_};
  // Each pass reports only nodes that left since the previous one; a scene
  // that keeps rewiring itself from its own removal events stops here and
  // is caught up by the next structural write or scene build.
  constexpr int kMaxSceneSyncPasses = 64;
  for (int pass = 0; pass < kMaxSceneSyncPasses; ++pass) {
    state_->resyncScene_ = false;
    synchronizeSceneNodesOnce();
    if (!state_->resyncScene_) return;
  }
}

void X3DExecutionContext::synchronizeSceneNodesOnce() {
  // A destroyed node's ROUTEs go before any new node can reuse its address.
  purgeParkedRoutes();
  std::unordered_set<const X3DNode *> reachable;
  NodeRefs refs;
  std::vector<X3DNode *> order;
  order.reserve(sceneNodes_.size());
  for (const auto &root : sceneRoots_)
    if (const auto node = root.lock()) collectSubtreeRefs(node, reachable, refs, order);
  for (const auto &node : retainedNodes_) collectSubtreeRefs(node, reachable, refs, order);
  std::unordered_set<const X3DNode *> removed;
  for (const auto *node : sceneNodes_)
    if (!reachable.count(node)) {
      removed.insert(node);
      // Keep its ROUTEs while something still owns it.
      if (auto known = state_->nodeRefs_.find(node); known != state_->nodeRefs_.end())
        state_->parkedRoutes_[node] = known->second;
    }
  const NodeRefs previousRefs = std::exchange(state_->nodeRefs_, std::move(refs));
  // Systems report what the removal ends (§22.4.3) while the nodes and
  // their ROUTEs are still live; the events drain in this timestamp.
  if (!removed.empty()) {
    state_->pick_.invalidateMeshes();
    state_->bindings_.removeNodes(removed, [](const auto *) { return true; });
    for (const X3DNode *n : detachOrder(removed))
      for (const auto &s : systems_) s->beforeDetach(const_cast<X3DNode *>(n), *this);
    cascade_.process(/*freshTimestamp=*/!ticking_);
  }
  const auto previous = std::move(sceneNodes_);
  sceneNodes_ = std::move(reachable);
  rebuildStaticMembership(sceneNodes_);
  if (ticking_ || cascade_.processDepth_ != 0) {
    // §4.4.3: a removed node lives until the detach that follows the drain,
    // even when the edit dropped its last owner.
    for (const X3DNode *n : removed)
      if (auto known = previousRefs.find(n); known != previousRefs.end())
        if (auto owner = known->second.lock()) retainedNodeValues_.emplace_back(std::move(owner));
    state_->pendingDetach_.insert(removed.begin(), removed.end());
    cascade_.suspendNodes(removed);
  } else {
    detachNodes(removed, false);
  }
  for (auto *node : order)
    if (!previous.contains(node) && sceneNodes_.contains(node)) attachNode(node);
}

void X3DExecutionContext::flushDetachedNodes() {
  if (cascade_.processDepth_ != 0) return;
  while (!state_->pendingDetach_.empty() || !retiringBindingSources_.empty()) {
    auto nodes = std::exchange(state_->pendingDetach_, {});
    auto retained = std::exchange(retainedNodeValues_, {});
    auto departing = std::exchange(retiringBindingSources_, {});
    std::unordered_set<const X3DNode *> resourceNodes;
    for (const auto &[node, _] : departing) resourceNodes.insert(node);
    if (!resourceNodes.empty()) detachNodes(resourceNodes);
    if (!nodes.empty()) detachNodes(nodes, false);
  }
  retainedNodeValues_.clear();
}

bool X3DExecutionContext::attachAddedChildren(const X3DNode *node,
                                              const std::vector<const X3DNode *> &replaced) {
  std::vector<std::shared_ptr<X3DNode>> children;
  const auto take = [&](const std::shared_ptr<X3DNode> &child) {
    if (child) children.push_back(child);
  };
  forEachSceneChild(inlineScenes(), *node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) { take(child); });
  for (const auto &field : authorFields_->authorFields(*node)) {
    if (!field.get || !field.isNode()) continue;
    const auto value = field.get(*node);
    if (const auto *one = std::any_cast<SFNode>(&value)) take(*one);
    else if (const auto *list = std::any_cast<MFNode>(&value))
      for (const auto &child : *list) take(child);
  }
  if (!replaced.empty()) {
    std::unordered_set<const X3DNode *> current;
    for (const auto &child : children) current.insert(child.get());
    for (const X3DNode *old : replaced)
      if (!current.count(old)) return false; // something may have left the scene
  }
  // Only additions: walk the subtrees new to the scene, then attach them as
  // a full synchronization would, without walking the whole scene.
  std::vector<X3DNode *> added;
  const std::function<void(const std::shared_ptr<X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<X3DNode> &n, std::size_t depth) {
        if (!n || depth >= kMaxNestingDepth || !sceneNodes_.insert(n.get()).second) return;
        state_->nodeRefs_[n.get()] = n;
        added.push_back(n.get());
        forEachSceneChild(inlineScenes(), *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
          walk(child, depth + 1);
        });
        for (const auto &field : authorFields_->authorFields(*n)) {
          if (!field.get || !field.isNode()) continue;
          const auto value = field.get(*n);
          if (const auto *one = std::any_cast<SFNode>(&value)) walk(*one, depth + 1);
          else if (const auto *list = std::any_cast<MFNode>(&value))
            for (const auto &child : *list) walk(child, depth + 1);
        }
      };
  for (const auto &child : children) walk(child, 1);
  // Without a LayerSet every node is on layer zero, so the index only grows.
  // The write has already advanced the topology by one.
  if (state_->layersValid_ && layersTopology_ + 1 == sceneTopologyRevision_ && !state_->layers_.layerSet() &&
      orderedProtoPeers().empty() && authorFields_->entryCount() == 0) {
    for (const auto *n : added) state_->layers_.addLayerZero(n);
    layersTopology_ = sceneTopologyRevision_;
  }
  for (const auto *n : added) freezeStaticChildren(n, cascade_.frozen_);
  for (X3DNode *n : added) attachNode(n);
  return true;
}

void X3DExecutionContext::updateChildReferences(const FieldAddress &a,
                                                const std::vector<const X3DNode *> *replaced) {
  // A write to a node outside the scene cannot change what the scene reaches,
  // and one that only adds nodes needs only the new subtrees: a Script that
  // builds thousands of nodes in one callback stays linear (issue 348).
  if (state_->synchronizingScene_ || !sceneGraphBuilt_) {
    synchronizeSceneNodes();
  } else if (!sceneNodes_.count(a.node)) {
    return;
  } else if (!replaced || !attachAddedChildren(a.node, *replaced)) {
    synchronizeSceneNodes();
  }
}

} // namespace x3d::runtime
