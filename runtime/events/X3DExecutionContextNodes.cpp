// Scene membership, node identity and system attachment.

#include "execution_context/X3DExecutionContextDetail.hpp"
#include "FieldRead.hpp"
#include "NodeKind.hpp"
#include "NodeListDiff.hpp"
#include "RecursionLimits.hpp"
#include "UnitConversion.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/StaticGroup.hpp"

#include <algorithm>
#include <iterator>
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

bool X3DExecutionContext::mayBecomeRoot(const Scene &scene,
                                        const std::shared_ptr<X3DNode> &node) const {
  return !wouldCrossStaticGroup(std::any(node)) &&
         !(scene.sourceVersion == core::X3DVersion{4, 0} &&
           dynamic_cast<const nodes::HAnimJoint *>(node.get()));
}

bool X3DExecutionContext::addRootNode(Scene &scene, std::shared_ptr<X3DNode> node,
                                      std::size_t index) {
  if (!node || !mayBecomeRoot(scene, node)) return false;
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

void X3DExecutionContext::setRootNodes(Scene &scene,
                                       const std::vector<std::shared_ptr<X3DNode>> &roots) {
  const auto before = scene.rootNodes; // alive until their removal is recorded
  const std::unordered_set<std::shared_ptr<X3DNode>> present(before.begin(), before.end());
  std::unordered_set<std::shared_ptr<X3DNode>> taken;
  std::vector<std::shared_ptr<X3DNode>> after;
  for (const auto &node : roots) {
    if (!node || taken.count(node)) continue;
    if (!present.count(node) && !mayBecomeRoot(scene, node)) continue;
    taken.insert(node);
    after.push_back(node);
  }
  scene.rootNodes = std::move(after);
  rootNodesChanged(scene);
}

void X3DExecutionContext::attachNewSubtree(X3DNode *root) {
  std::unordered_set<const X3DNode *> seen;
  attachNewSubtree(root, seen);
}

void X3DExecutionContext::attachNewSubtree(X3DNode *root, std::unordered_set<const X3DNode *> &seen) {
  std::vector<const X3DNode *> order;
  collectSubtreeNodes(root, seen, 0, &order);
  for (const auto *n : order)
    if (hasNodeKind(n, kKindStaticGroup)) freezeStaticChildren(n, cascade_.frozen_);
  for (const auto *n : order) attachNode(const_cast<X3DNode *>(n));
}

// Every node a node's fields name, including author fields and mounted Inline content.
template <class F>
void X3DExecutionContext::forEachReferencedNode(const X3DNode &node, F &&visit) const {
  forEachSceneChild(inlineScenes(), node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
    if (child) visit(child);
  });
  for (const auto &field : authorFields_->authorFields(node)) {
    if (!field.get || !field.isNode()) continue;
    const auto value = field.get(node);
    if (const auto *one = std::any_cast<SFNode>(&value)) {
      if (*one) visit(*one);
    } else if (const auto *list = std::any_cast<MFNode>(&value)) {
      for (const auto &child : *list)
        if (child) visit(child);
    }
  }
}

void X3DExecutionContext::collectSubtreeNodes(const X3DNode *root,
                                              std::unordered_set<const X3DNode *> &nodes,
                                              std::size_t depth,
                                              std::vector<const X3DNode *> *order) const {
  if (!root || depth >= kMaxNestingDepth || !nodes.insert(root).second) return;
  if (order) order->push_back(root);
  forEachReferencedNode(*root, [&](const std::shared_ptr<X3DNode> &child) {
    collectSubtreeNodes(child.get(), nodes, depth + 1, order);
  });
}

void X3DExecutionContext::retainNodes(const std::vector<std::shared_ptr<X3DNode>> &nodes) {
  state_->parents_.discard();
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
  forEachReferencedNode(*root, [&](const std::shared_ptr<X3DNode> &child) {
    collectSubtreeRefs(child, nodes, refs, order, depth + 1);
  });
}

// While one lives, an edit of the scene is queued on `draining_`, or sets
// resyncScene_ when there is none.
struct X3DExecutionContext::Deferring {
  State &state;
  ChildEdit *&draining;
  const bool wasSynchronizing = std::exchange(state.synchronizingScene_, true);
  ChildEdit *const outer = std::exchange(draining, nullptr);
  ~Deferring() {
    state.synchronizingScene_ = wasSynchronizing;
    draining = outer;
  }
};

bool X3DExecutionContext::deferEdits(const std::function<void()> &change) {
  const bool earlier = std::exchange(state_->resyncScene_, false);
  {
    const Deferring deferring{*state_, draining_};
    change();
  }
  const bool edited = std::exchange(state_->resyncScene_, earlier);
  if (edited) state_->layersValid_ = false;
  return edited;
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
  if (!state_->retired_.empty()) state_->retired_.erase(node);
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
    const auto [first, fresh] = placements.try_emplace(node, scope);
    if (!fresh) {
      if (first->second != scope) return true;
      continue;
    }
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

// Most writes of a list keep nearly all of it, and those nodes have been looked
// at. What a node outside the scene holds has not.
std::any X3DExecutionContext::addedNodes(const X3DNode &node, const FieldInfo &field, const std::any &value) const {
  const auto *list = std::any_cast<MFNode>(&value);
  if (!list || field.type != X3DFieldType::MFNode || !sceneNodes_.contains(&node)) return value;
  const FieldRef<MFNode> held(node, field);
  if (!held) return value;
  MFNode added;
  for (const std::size_t at : diffNodeLists(*held, *list).joined) added.push_back((*list)[at]);
  return std::any(std::move(added));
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
  for (const auto *node : nodes)
    if (attachedOwners_.contains(node)) order.push_back(node);
  attachedOwners_.sortByAttachment(order);
  // Direct callers can also remove nodes never enrolled by the context.
  if (order.size() != nodes.size())
    for (const auto *node : nodes)
      if (!attachedOwners_.contains(node)) order.push_back(node);
  return order;
}

std::unordered_map<X3DNode *, std::weak_ptr<X3DNode>> X3DExecutionContext::takeDetachedInstances() {
  return std::exchange(state_->detachedInstances_, {});
}

void X3DExecutionContext::noteDetachedInstances(const NodeSet &nodes) {
  if (!scene_) return;
  const auto note = [&](const X3DNode *node) {
    if (const auto owned = attachedOwners_.find(node); owned != attachedOwners_.end())
      state_->detachedInstances_.insert_or_assign(const_cast<X3DNode *>(node), owned->second);
  };
  const auto noteOf = [&](const auto &instances) {
    if (instances.size() < nodes.size()) {
      for (const auto &[node, _] : instances)
        if (nodes.contains(node)) note(node);
    } else {
      for (const auto *node : nodes)
        if (instances.contains(const_cast<X3DNode *>(node))) note(node);
    }
  };
  noteOf(scene_->expandedSources);
  for (const auto &[_, child] : scene_->expandedInlineScenes)
    if (child && !child->expandedSources.empty()) noteOf(child->expandedSources);
}

void X3DExecutionContext::detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                                      bool eraseAuthorFields) {
  detachNodes(nodes, eraseAuthorFields, nullptr);
}

void X3DExecutionContext::detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                                      bool eraseAuthorFields, const X3DNode *mount) {
  noteDetachedInstances(nodes);
  state_->protoInterfaces_.removeNodes(nodes);
  state_->hostViews_.removeNodes(nodes);
  std::unordered_set<const X3DNode *> unrouted;
  for (const X3DNode *n : nodes)
    if (eraseAuthorFields || !state_->parkedRoutes_.count(n)) {
      unrouted.insert(n);
      state_->parkedRoutes_.erase(n);
      if (const auto owned = attachedOwners_.find(n); owned != attachedOwners_.end() && owned->second)
        state_->retired_.insert_or_assign(n, owned->second);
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
    state_->fieldListeners_.notifyDetached(n);
    // Per-node listeners capture `node` by raw pointer; they must not outlive
    // it. detachNodes is the last gate before the caller drops the node's
    // shared_ptr (e.g. InlineRuntimeSystem tile retirement).
    removeFieldWriteListeners(n);
    state_->identity_.release(n);
    if (eraseAuthorFields) authorFields_->erase(*node);
    if (sceneNodes_.erase(n)) state_->parents_.discard();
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
  if (editRoots(scene)) return;
  indexStaticInstancePeers(scene); // read while the nodes join
  rebuildRoots(scene);
  indexStaticInstancePeers(scene); // with the owners of the new nodes
}

// Compare the scene's root lists with those last read. False when only
// rebuildRoots() can follow the change.
bool X3DExecutionContext::readRoots(const Scene &scene, RootChange &change) const {
  auto &[before, after, arrived, departed, owners] = change;
  if (scene_ != &scene || !sceneGraphBuilt_ || state_->synchronizingScene_) return false;
  before.reserve(sceneRoots_.size());
  for (const auto &root : sceneRoots_) {
    before.push_back(root.lock().get());
    if (!before.back()) return false;
  }
  if (!state_->rootsDistinct_ && NodeSet(before.begin(), before.end()).size() != before.size()) return false;
  state_->rootsDistinct_ = true;
  after = scene.rootNodes;
  after.insert(after.end(), scene.protoPeerNodes.begin(), scene.protoPeerNodes.end());
  const auto diff = diffNodeLists(before, after);
  // More entries than nodes: a null or repeated one.
  if (!diff.ordered || after.size() != before.size() - diff.left.size() + diff.joined.size()) return false;
  for (const std::size_t at : diff.joined) arrived.push_back(after[at]);
  departed.insert(diff.left.begin(), diff.left.end());
  for (const auto *root : diff.left) owners.push_back(sceneNodeRef(root));
  // A LayerSet decides the layer of the others.
  return std::ranges::none_of(diff.left, layering::isLayerSet) &&
         std::ranges::none_of(arrived, [](const auto &root) { return layering::isLayerSet(root.get()); });
}

// Follow a change of the root lists without walking the rest of the scene.
// False when only rebuildRoots() can.
bool X3DExecutionContext::editRoots(const Scene &scene) {
  RootChange change;
  if (!readRoots(scene, change)) return false;
  if (change.departed.empty() && change.arrived.empty()) return true;
  sceneRoots_.assign(change.after.begin(), change.after.end());
  const auto revision = sceneTopologyRevision_++;
  ChildEdit edit;
  edit.replaced = change.before;
  if (!editChildren(nullptr, edit, &change.after) || !applyDeferredEdits(edit)) {
    state_->layersValid_ = false; // may hold only the first part of the edit
    return false;
  }
  finishRoots(scene, change, edit, revision);
  return true;
}

// Everything but scene membership, which is up to date.
void X3DExecutionContext::finishRoots(const Scene &scene, RootChange &change, ChildEdit &edit,
                                      std::uint64_t revision) {
  // Named, not a structured binding, which Clang 14 cannot capture in a lambda.
  MFNode &arrived = change.arrived;
  NodeSet &departed = change.departed;
  const auto before = transforms_.sceneRoots(); // the former root nodes, without the peers

  // Bring the instances of new and departed peers along.
  auto &placements = state_->protoPeerPlacements_;
  std::erase_if(placements, [&](const auto &placement) {
    const auto peer = placement.peer.lock();
    return !peer || departed.contains(peer.get());
  });
  std::erase_if(state_->staticInstancePeers_, [&](const auto &entry) { return departed.contains(entry.second); });
  std::vector<const X3DNode *> peers;
  if (std::ranges::any_of(arrived, [&](const auto &root) {
        return std::ranges::find(scene.protoPeerNodes, root) != scene.protoPeerNodes.end();
      })) {
    NodeLookup joined(arrived);
    for (const auto &placement : scene.protoPeerPlacements) {
      const auto peer = placement.peer.lock();
      if (!peer || !joined.contains(peer.get())) continue;
      placements.push_back(placement);
      peers.push_back(peer.get());
      if (const auto primary = placement.primary.lock())
        state_->staticInstancePeers_.emplace(primary.get(), peer.get());
    }
  }

  const auto diff = diffNodeLists(before, scene.rootNodes);
  const bool sameRoots = diff.left.empty() && diff.joined.empty();
  if (!sameRoots) {
    structureChanges_.add(sceneTopologyRevision_, nullptr);
    NodeLookup roots(scene.rootNodes);
    NodeLookup former(before);
    std::erase_if(arrived, [&](const auto &root) { return !roots.contains(root.get()); });
    std::erase_if(departed, [&](const auto *root) { return !former.contains(root); });
    indexRoots(scene, arrived, departed, edit.added);
  }
  state_->viewpointFrame_.invalidate();
  if (sceneTopologyRevision_ != revision + 1 + edit.steps) return;
  if (sameRoots) recordPeerEdit(scene, peers, revision, std::move(edit));
  else recordChildEdit(nullptr, before, scene.rootNodes, revision, std::move(edit));
  if (!sameRoots && placementEdit_.after == sceneTopologyRevision_)
    placementEdit_.peers.insert(placementEdit_.peers.end(), peers.begin(), peers.end());
}

// The spatial indexes follow a change of the scene's root nodes at once.
void X3DExecutionContext::indexRoots(const Scene &scene, const MFNode &arrived, const NodeSet &departed,
                                     const MFNode &added) {
  // A node that moved here is still indexed where it was until its former
  // parent's new child list has been read.
  const auto indexed = [&](const auto &node) {
    return transforms_.indexes(node.get()) || bounds_.indexes(node.get());
  };
  if (std::ranges::any_of(added, indexed) || std::ranges::any_of(arrived, indexed)) settleChildLists();
  if (!state_->transforms_.editRoots(scene, arrived, departed, added)) state_->transforms_.buildIndex(scene);
  if (!state_->bounds_.editRoots(scene, arrived, departed, added, transforms_))
    state_->bounds_.buildBounds(scene, transforms_);
  state_->pick_.setRoots(scene);
}

// Read the child lists written since the last propagation into the spatial
// indexes now. The marks stay, and the next propagation finds nothing new.
void X3DExecutionContext::settleChildLists() {
  DirtyTracker edits;
  for (const auto [node, flags] : dirty_.changes())
    if (flags & DirtyChildren) edits.markDirty(node, DirtyChildren | DirtyBounds);
  state_->transforms_.propagate(edits);
  state_->bounds_.propagate(edits, transforms_);
  for (const auto [node, flags] : edits.changes()) {
    dirty_.markDirty(node, flags);
    if (!ticking_) pendingDirty_.markDirty(node, flags);
  }
}

void X3DExecutionContext::rebuildRoots(Scene &scene) {
  state_->rootsDistinct_ = false;
  sceneRoots_.clear();
  for (const auto &root : scene.rootNodes) sceneRoots_.push_back(root);
  for (const auto &peer : scene.protoPeerNodes) sceneRoots_.push_back(peer);
  state_->rootsUnread_ = state_->synchronizingScene_;
  synchronizeSceneNodes();
  indexProtoInterfaces(scene);
  state_->transforms_.buildIndex(scene);
  state_->bounds_.buildBounds(scene, transforms_);
  state_->layersValid_ = false;
  state_->pick_.build(scene);
  state_->viewpointFrame_.invalidate();
  state_->viewpointPaths_.invalidate();
  markSceneTopologyChanged();
}

void X3DExecutionContext::resourceNodesChanged(Scene &scene) {
  normalizeRuntimeUnits(scene);
  inlineScenes_ = scene.expandedInlineScenes;
  indexStaticInstancePeers(scene); // read while the nodes join
  rebuildRoots(scene);
  indexStaticInstancePeers(scene); // with the owners of the new nodes
}

bool X3DExecutionContext::synchronizeSceneNodes() {
  if (state_->synchronizingScene_) { state_->resyncScene_ = true; return true; }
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
    if (!state_->resyncScene_) break;
  }
  const bool settled = !state_->resyncScene_;
  // A write to a node that had not joined yet left no mark to follow.
  if (std::exchange(state_->rootsUnread_, false) && scene_) {
    state_->transforms_.buildIndex(*scene_);
    state_->bounds_.buildBounds(*scene_, transforms_);
  }
  return settled;
}

void X3DExecutionContext::synchronizeSceneNodesOnce() {
  // A destroyed node's ROUTEs go before any new node can reuse its address.
  purgeParkedRoutes();
  state_->parents_.discard();
  std::unordered_set<const X3DNode *> reachable;
  NodeRefs refs;
  std::vector<X3DNode *> order;
  order.reserve(sceneNodes_.size());
  for (const auto &root : sceneRoots_)
    if (const auto node = root.lock()) collectSubtreeRefs(node, reachable, refs, order);
  for (const auto &node : retainedNodes_) collectSubtreeRefs(node, reachable, refs, order);
  std::unordered_set<const X3DNode *> removed;
  for (const auto *node : sceneNodes_)
    if (!reachable.count(node)) removed.insert(node);
  // An event of a removal, or a system that a node leaves or joins, can take a
  // new node out of the scene again before its turn to attach.
  std::vector<std::shared_ptr<X3DNode>> joining;
  for (const auto *node : order)
    if (!sceneNodes_.contains(node)) joining.push_back(refs.at(node).lock());
  const NodeRefs previousRefs = std::exchange(state_->nodeRefs_, std::move(refs));
  {
    struct Arriving {
      const NodeSet *&nodes;
      ~Arriving() { nodes = nullptr; }
    } arriving{state_->arriving_ = &reachable};
    endSceneNodes(removed, previousRefs);
  }
  sceneNodes_ = std::move(reachable);
  rebuildStaticMembership(sceneNodes_);
  releaseSceneNodes(removed, previousRefs);
  for (const auto &node : joining)
    if (sceneNodes_.contains(node.get())) attachNode(node.get());
}

// Nodes leave in two steps around the change of sceneNodes_. First, systems
// report what the removal ends (§22.4.3) while the nodes and their ROUTEs are
// still live; the events drain in this timestamp.
void X3DExecutionContext::endSceneNodes(const std::unordered_set<const X3DNode *> &removed,
                                        const NodeRefs &refs) {
  if (removed.empty()) return;
  // Keep a node's ROUTEs while something still owns it.
  for (const auto *node : removed)
    if (auto known = refs.find(node); known != refs.end()) state_->parkedRoutes_[node] = known->second;
  state_->pick_.invalidateMeshes();
  state_->pick_.invalidateOrder(); // its paths name the removed nodes
  state_->bindings_.removeNodes(removed, [](const auto *) { return true; });
  for (const X3DNode *n : detachOrder(removed))
    for (const auto &s : systems_) s->beforeDetach(const_cast<X3DNode *>(n), *this);
  cascade_.process(/*freshTimestamp=*/!ticking_);
}

void X3DExecutionContext::releaseSceneNodes(const std::unordered_set<const X3DNode *> &removed,
                                            const NodeRefs &refs) {
  if (!ticking_ && cascade_.processDepth_ == 0) {
    detachNodes(removed, false);
    return;
  }
  // §4.4.3: a removed node lives until the detach that follows the drain,
  // even when the edit dropped its last owner.
  for (const X3DNode *n : removed)
    if (auto known = refs.find(n); known != refs.end())
      if (auto owner = known->second.lock()) retainedNodeValues_.emplace_back(std::move(owner));
  state_->pendingDetach_.insert(removed.begin(), removed.end());
  cascade_.suspendNodes(removed);
}

void X3DExecutionContext::flushDetachedNodes() {
  if (cascade_.processDepth_ != 0) return;
  // Scripts that leave can bring in others that leave in turn, without end.
  // Past this many rounds in a tick, or one whose edits never settle, the rest
  // leaves in the next one.
  constexpr int kMaxDetachRounds = 4;
  if (!ticking_) state_->detachRounds_ = 0;
  while (!state_->pendingDetach_.empty() || !retiringBindingSources_.empty()) {
    if (state_->detachRounds_++ >= kMaxDetachRounds) return;
    auto nodes = std::exchange(state_->pendingDetach_, {});
    auto retained = std::exchange(retainedNodeValues_, {});
    auto departing = std::exchange(retiringBindingSources_, {});
    std::unordered_set<const X3DNode *> resourceNodes;
    for (const auto &[node, _] : departing) resourceNodes.insert(node);
    // An edit from a detach() can bring back a node of this batch. Apply such
    // edits once the whole batch is out.
    if (deferEdits([&] {
          if (!resourceNodes.empty()) detachNodes(resourceNodes);
          if (!nodes.empty()) detachNodes(nodes, false);
        }) &&
        !synchronizeSceneNodes())
      state_->detachRounds_ = kMaxDetachRounds;
  }
  retainedNodeValues_.clear();
}

// Which nodes of the scene name each node, from one walk of the scene. False
// when a field setter dropped a node that is still attached.
bool X3DExecutionContext::indexParents(const std::vector<const X3DNode *> &dropped) {
  state_->parents_.build(sceneNodes_, [this](const X3DNode &node, auto &&visit) {
    forEachReferencedNode(node, visit);
  });
  std::unordered_set<const X3DNode *> placed(dropped.begin(), dropped.end());
  for (const auto &root : sceneRoots_) placed.insert(root.lock().get());
  for (const auto &node : retainedNodes_) placed.insert(node.get());
  return std::all_of(sceneNodes_.begin(), sceneNodes_.end(), [&](const auto *node) {
    return state_->parents_.contains(node) || placed.contains(node);
  });
}

std::vector<const X3DNode *> X3DExecutionContext::parentsOf(const X3DNode *node) {
  if (!state_->parents_.valid()) indexParents({});
  std::vector<const X3DNode *> parents;
  std::unordered_set<const X3DNode *> seen;
  state_->parents_.eachParent(node, [&](const X3DNode *parent) {
    if (sceneNodes_.contains(parent) && seen.insert(parent).second) parents.push_back(parent);
  });
  return parents;
}

std::unordered_set<const X3DNode *> X3DExecutionContext::removedInstances(const Scene &scene) {
  const bool keepIndex = state_->parents_.valid() || indexParents({});
  NodeSet placed, removed;
  for (const auto &root : scene.rootNodes) placed.insert(root.get());
  for (const auto &node : retainedNodes_) placed.insert(node.get());
  // A peer is a scene root only on behalf of its instance.
  std::unordered_map<const X3DNode *, const X3DNode *> instanceOf;
  for (const auto &placement : scene.protoPeerPlacements)
    if (const auto peer = placement.peer.lock()) instanceOf.emplace(peer.get(), placement.primary.lock().get());
  std::unordered_map<const X3DNode *, const X3DNode *> reachedFrom; // climbing from one instance
  std::vector<const X3DNode *> pending;
  for (const auto &[_, instance] : instanceOf) {
    if (!instance || placed.contains(instance) || removed.contains(instance)) continue;
    reachedFrom.clear();
    reachedFrom.emplace(instance, nullptr);
    pending.assign(1, instance);
    const X3DNode *top = nullptr;
    while (!top && !pending.empty()) {
      const auto *node = pending.back();
      pending.pop_back();
      const auto climb = [&](const X3DNode *parent) {
        if (!parent || removed.contains(parent) || !reachedFrom.emplace(parent, node).second) return;
        if (placed.contains(parent)) top = parent;
        pending.push_back(parent);
      };
      if (const auto peer = instanceOf.find(node); peer != instanceOf.end()) climb(peer->second);
      state_->parents_.eachParent(node, climb);
    }
    if (!top)
      for (const auto &[node, from] : reachedFrom) removed.insert(node);
    for (; top; top = reachedFrom.at(top)) placed.insert(top);
  }
  if (!keepIndex) state_->parents_.discard();
  return removed;
}

// The nodes below `edit.dropped` that nothing in the scene names any more. A node
// keeps its place through a parent outside those subtrees, or as a scene root.
std::unordered_set<const X3DNode *> X3DExecutionContext::unreachableBelow(
    ChildEdit &edit) const {
  std::unordered_set<const X3DNode *> below(edit.dropped.begin(), edit.dropped.end());
  std::vector<const X3DNode *> pending(edit.dropped);
  while (!pending.empty()) {
    const auto *node = pending.back();
    pending.pop_back();
    forEachReferencedNode(*node, [&](const std::shared_ptr<X3DNode> &child) {
      if (sceneNodes_.contains(child.get()) && below.insert(child.get()).second)
        pending.push_back(child.get());
    });
  }
  std::unordered_set<const X3DNode *> removed = below;
  const auto keep = [&](const X3DNode *node) {
    if (removed.erase(node)) pending.push_back(node);
  };
  for (const auto &root : sceneRoots_) keep(root.lock().get());
  for (const auto &node : retainedNodes_) keep(node.get());
  for (const auto *node : below)
    if (state_->parents_.namedOutside(node, below)) keep(node);
  while (!pending.empty()) {
    const auto *node = pending.back();
    pending.pop_back();
    forEachReferencedNode(*node, [&](const std::shared_ptr<X3DNode> &child) { keep(child.get()); });
  }
  for (const auto *node : below) (removed.contains(node) ? edit.retired : edit.kept).push_back(node);
  return removed;
}

// Apply one node's new child list, or the new roots for a null node, as a full
// synchronization would, walking only the subtrees that enter or leave the scene.
bool X3DExecutionContext::editChildren(const X3DNode *node, ChildEdit &edit, const MFNode *roots) {
  const ChildList list{node, edit.replaced, roots};
  const auto change = planLists({&list, 1}, edit);
  return change && applyLists(edit, *change);
}

// Which nodes these lists, already written, bring in and take out. A node that
// goes from one of them to another stays. Changes nothing but the parent index.
// Nothing when only a walk of the whole scene can tell.
std::optional<X3DExecutionContext::ListChange> X3DExecutionContext::planLists(
    std::span<const ChildList> lists, ChildEdit &edit) {
  auto &dropped = edit.dropped;
  std::vector<std::shared_ptr<X3DNode>> children; // that the lists did not hold before
  struct Range {
    std::size_t child, dropped;
  };
  std::vector<Range> starts;
  for (const auto &list : lists) {
    starts.push_back({children.size(), dropped.size()});
    const auto eachChild = [&](auto &&visit) {
      if (list.node) forEachReferencedNode(*list.node, visit);
      else std::ranges::for_each(*list.roots, visit);
    };
    std::vector<const X3DNode *> now;
    now.reserve(list.replaced.size() + 1);
    eachChild([&](const std::shared_ptr<X3DNode> &child) { now.push_back(child.get()); });
    const auto diff = diffNodeLists(list.replaced, now);
    for (const X3DNode *old : diff.left)
      if (sceneNodes_.contains(old)) dropped.push_back(old);
    // A Script host stores an author field before the write that reports it, so
    // `replaced` can name new nodes.
    const bool all = list.node && authorFields_->hasAuthorFields(*list.node);
    std::size_t at = 0;
    auto joined = diff.joined.begin();
    if (all || joined != diff.joined.end())
      eachChild([&](const std::shared_ptr<X3DNode> &child) {
        const bool joins = joined != diff.joined.end() && *joined == at++;
        if (joins) ++joined;
        if (joins || all) children.push_back(child);
      });
  }
  starts.push_back({children.size(), dropped.size()});
  if (!dropped.empty()) purgeParkedRoutes();
  for (const auto &list : lists)
    if (list.node && authorFields_->hasAuthorFields(*list.node)) state_->parents_.discard();
  if (state_->parents_.valid()) {
    for (std::size_t l = 0; l < lists.size(); ++l) {
      const X3DNode *node = lists[l].node;
      if (!node) continue;
      for (std::size_t i = starts[l].child; i < starts[l + 1].child; ++i)
        state_->parents_.add(children[i].get(), node);
      for (std::size_t i = starts[l].dropped; i < starts[l + 1].dropped; ++i)
        state_->parents_.remove(dropped[i], node);
    }
  } else if (!dropped.empty() && !indexParents(dropped)) {
    return std::nullopt;
  }
  const bool parents = state_->parents_.valid();

  ListChange change;
  auto &seen = change.arrived;
  auto &added = edit.added;
  const std::function<void(const std::shared_ptr<X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<X3DNode> &n, std::size_t depth) {
        if (depth >= kMaxNestingDepth) return;
        if (sceneNodes_.contains(n.get())) {
          // The layer index leaves out what only an author field named so far.
          if (state_->layersValid_ && !state_->layers_.contains(n.get())) state_->layersValid_ = false;
          return;
        }
        if (!seen.insert(n.get()).second) return;
        added.push_back(n);
        forEachReferencedNode(*n, [&](const std::shared_ptr<X3DNode> &child) {
          if (parents) state_->parents_.add(child.get(), n.get());
          walk(child, depth + 1);
        });
      };
  for (const auto &child : children) walk(child, 1);

  if (!dropped.empty()) change.removed = unreachableBelow(edit);
  // What a StaticGroup holds is frozen as a whole, so none of it leaves alone.
  const auto frozen = [&](const X3DNode *n) { return isStaticDescendant(n); };
  if (std::ranges::any_of(edit.retired, frozen) || std::ranges::any_of(edit.kept, frozen)) {
    state_->parents_.discard();
    return std::nullopt;
  }
  // What a list below a removed node gained does not reach the scene.
  if (lists.size() > 1 && !change.arrived.empty())
    for (const auto &list : lists)
      if (change.removed.contains(list.node)) {
        state_->parents_.discard();
        return std::nullopt;
      }
  return change;
}

bool X3DExecutionContext::applyLists(ChildEdit &edit, const ListChange &change) {
  const auto &added = edit.added;
  const auto &removed = change.removed;
  state_->resyncScene_ = false;
  {
    // Edits made while the removal's events drain, or by a system that a node
    // leaves or joins, are applied afterwards.
    const Deferring deferring{*state_, draining_};
    draining_ = &edit;
    edit.arriving = &change.arrived;
    if (!removed.empty()) {
      NodeRefs refs;
      for (const auto *n : removed)
        if (auto known = state_->nodeRefs_.extract(n)) refs.insert(std::move(known));
      endSceneNodes(removed, refs);
      if (state_->parents_.valid())
        state_->parents_.forget(removed, [this](const X3DNode &n, auto &&visit) { forEachReferencedNode(n, visit); });
      for (const auto *n : removed) sceneNodes_.erase(n);
      releaseSceneNodes(removed, refs);
    }
    // Without a LayerSet every node is on layer zero.
    // The writes have already advanced the topology.
    if (state_->layersValid_ && layersTopology_ + !edit.joined + edit.steps == sceneTopologyRevision_ && !state_->layers_.layerSet()) {
      for (const auto *n : removed) state_->layers_.removeLayerZero(n);
      for (const auto &n : added) state_->layers_.addLayerZero(n.get());
      layersTopology_ = sceneTopologyRevision_;
    }
    for (const auto &n : added) {
      sceneNodes_.insert(n.get());
      state_->nodeRefs_[n.get()] = n;
    }
    edit.arriving = nullptr;
    // An instance that was removed comes back without its interface.
    if (scene_)
      for (const auto &n : added) state_->protoInterfaces_.add(*scene_, n.get(), *authorFields_);
    for (const auto &n : added) freezeStaticChildren(n.get(), cascade_.frozen_);
    for (const auto &n : added) attachNode(n.get());
  }
  return !std::exchange(state_->resyncScene_, false);
}

bool X3DExecutionContext::applyDeferredEdits(ChildEdit &edit) {
  // A scene that keeps rewiring itself from its own removal events ends in
  // synchronizeSceneNodes, which gives up after a few passes.
  constexpr std::size_t kMaxDeferredEdits = 4096;
  const auto append = [](auto &to, auto &from) {
    to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end()));
  };
  for (std::size_t i = 0; i < edit.deferred.size(); ++i) {
    if (i == kMaxDeferredEdits) return false;
    ChildEdit next = std::move(edit.deferred[i]);
    if (!sceneNodes_.contains(next.parent)) {
      // The parent left without what this write took from it.
      for (const auto *old : next.replaced)
        if (sceneNodes_.contains(old)) return false;
      state_->parents_.discard(); // the edges below it changed unseen
      continue;
    }
    next.joined = true;
    if (!editChildren(next.parent, next)) return false;
    append(edit.deferred, next.deferred);
    if (next.parent != edit.parent) continue; // its revisions stay unexplained
    edit.steps += next.steps;
    append(edit.dropped, next.dropped);
    append(edit.retired, next.retired);
    append(edit.kept, next.kept);
    append(edit.added, next.added);
  }
  return true;
}

void X3DExecutionContext::updateChildReferences(const FieldAddress &a,
                                                ChildEdit *edit) {
  // A write to a node outside the scene cannot change what the scene reaches,
  // and any other needs only the subtrees that enter or leave it: a Script
  // that builds thousands of nodes in one callback stays linear (issue 348).
  if (state_->committing_) return;
  if (draining_ && edit) {
    draining_->deferred.push_back(std::move(*edit));
  } else if (state_->synchronizingScene_ || !sceneGraphBuilt_) {
    synchronizeSceneNodes();
  } else if (!sceneNodes_.count(a.node)) {
    return;
  } else if (!edit || !editChildren(a.node, *edit) || !applyDeferredEdits(*edit)) {
    state_->layersValid_ = false; // may hold only the first part of the edit
    synchronizeSceneNodes();
  } else {
    edit->scoped = true;
  }
}

} // namespace x3d::runtime
