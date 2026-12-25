#include "BoundsSystem.hpp"

#include "DirtyTracker.hpp"
#include "FieldRead.hpp"
#include "GeometryBounds.hpp"
#include "GeometryFields.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "SceneEdge.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/Collision.hpp"
#include "x3d/nodes/Cone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <typeinfo>
#include <utility>

namespace x3d::runtime {

namespace {

bool identical(const Aabb &a, const Aabb &b) {
  return a.empty == b.empty && std::memcmp(&a.min, &b.min, sizeof(a.min)) == 0 &&
         std::memcmp(&a.max, &b.max, sizeof(a.max)) == 0;
}

constexpr auto laterUpdate = [](const auto &a, const auto &b) { return a.order > b.order; };

} // namespace

void BoundsSystem::setFontMetrics(extract::FontMetrics fm, extract::FontShaper shaper) {
  fontMetrics_ = std::move(fm);
  fontShaper_ = std::move(shaper);
}

void BoundsSystem::setParticleSource(ParticleSource source) { particleSource_ = std::move(source); }

std::optional<Aabb> BoundsSystem::particleBounds(const X3DNode *system) const {
  if (!particleSource_) return std::nullopt;
  return particleSource_(system);
}

void BoundsSystem::buildBounds(const Scene &scene, const TransformSystem &ts) {
  buildInitialBounds(scene, ts, nullptr);
}

const Aabb &BoundsSystem::localBounds(const X3DNode *n) const {
  static const Aabb kEmpty{};
  auto it = local_.find(n);
  return it == local_.end() ? kEmpty : it->second.box;
}

Aabb BoundsSystem::worldBounds(const X3DNode *n, const TransformSystem &ts) const {
  return localBounds(n).transformed(ts.worldTransform(n));
}

void BoundsSystem::schedule(const Edge &target, bool fieldsChanged) {
  Entry &entry = *target.entry;
  if (entry.queuedBy == propagation_) {
    entry.fieldsChanged |= fieldsChanged;
    return;
  }
  pending_.push_back({entry.order, target});
  std::push_heap(pending_.begin(), pending_.end(), laterUpdate);
  entry.queuedBy = propagation_;
  entry.fieldsChanged = fieldsChanged;
}

void BoundsSystem::scheduleParents(const Entry &entry, bool fieldsChanged) {
  for (const auto &parent : entry.parents) schedule(parent, fieldsChanged);
}

void BoundsSystem::propagate(DirtyTracker &dirty, const TransformSystem &ts) {
  // A malformed cycle has no bottom-up update order. Reuse the bounded
  // build walk so even geometry reading fields across a back edge refreshes.
  if (hasCycle_ && !dirty.changedNodes().empty()) {
    rebuildDirty(dirty, ts);
    return;
  }
  // Postorder indices put a shared parent after every contributing child.
  // A queued entry combines all placements and all reasons to refresh it.
  pending_.clear();
  ++propagation_;
  std::vector<const X3DNode *> edited; // child lists differ from the index
  const auto changes = dirty.changes();
  const auto count = std::min(changes.size(), local_.size());
  if (independent_.size() < count) independent_.resize(count);
  for (std::size_t i = 0; i < changes.size(); ++i) {
    const auto [n, flags] = changes[i];
    auto *hint = i < count ? &independent_[i] : nullptr;
    if (!(flags & (DirtyChildren | DirtyBounds | DirtyField | DirtyLocalTransform))) continue;
    const bool matrixOnly = !(flags & (DirtyChildren | DirtyBounds | DirtyField));
    if (hint && hint->matches(n, matrixOnly)) continue;
    auto it = local_.find(n);
    if (it == local_.end()) continue;
    Entry &entry = it->second;
    entry.placedCurrent = false;
    if (!matrixOnly) {
      // Unclassified field writes can replace node references too. Validate
      // all such seeds before recomputing through any cached child pointer.
      if (childrenChanged(entry)) {
        edited.push_back(n);
        if (entry.transform) scheduleParents(entry, false);
        continue;
      }
      if (entry.kind.author || entry.kind.geometry || entry.kind.particles)
        schedule({n, &entry}, true);
      else if (hint && entry.baseLeaf && !entry.fieldsReadAbove && !entry.transform)
        *hint = {n, false, entry.lifetime};
      // A Coordinate or FontStyle can change the geometry that reads it
      // even though its own box stays empty.
      if (entry.fieldsReadAbove) scheduleParents(entry, true);
    } else {
      if (hint && !entry.parents.size()) *hint = {n, true, {}};
      // Validate each containing node once: a field setter may have
      // detached another child before the transform write.
      for (const auto &[p, parent] : entry.parents) {
        if (std::exchange(parent->checkedBy, propagation_) != propagation_ && childrenChanged(*parent))
          edited.push_back(p);
      }
    }
    // A matrix write moves a nonempty contribution in every parent's frame.
    // A simultaneous local-box change will also reach these parents below.
    if (entry.transform && !entry.box.empty) scheduleParents(entry, false);
  }

  bool changed = false;
  if (!edited.empty()) {
    independent_.clear();
    std::vector<const X3DNode *> built, departed;
    for (const auto *n : edited) {
      const auto it = local_.find(n);
      if (it == local_.end()) continue; // an earlier edit dropped it
      if (it->second.lifetime.expired()) {
        departed.push_back(n); // its parent's edit drops it
      } else if (!syncChildren(n, ts, built)) {
        rebuildDirty(dirty, ts);
        return;
      }
    }
    if (hasCycle_ || std::any_of(departed.begin(), departed.end(),
                                 [&](const auto *n) { return local_.contains(n); })) {
      rebuildDirty(dirty, ts);
      return;
    }
    for (const auto *n : built)
      if (local_.contains(n)) {
        dirty.markDirty(n, DirtyBounds);
        changedBounds_.add(revision_ + 1, n);
      }
    // An edit can drop a queued entry, and index a new node at its address.
    std::erase_if(pending_, [&](const Update &update) {
      const auto it = local_.find(update.target.node);
      return it == local_.end() || &it->second != update.target.entry ||
             it->second.queuedBy != propagation_;
    });
    std::make_heap(pending_.begin(), pending_.end(), laterUpdate);
    for (const auto *n : edited)
      if (const auto it = local_.find(n); it != local_.end()) schedule({n, &it->second}, true);
    changed = true;
  }
  while (!pending_.empty()) {
    std::pop_heap(pending_.begin(), pending_.end(), laterUpdate);
    const auto [n, target] = pending_.back().target;
    pending_.pop_back();
    Entry &entry = *target;
    const bool fieldsChanged = entry.fieldsChanged;
    const Aabb before = entry.box;
    refresh(n, entry, ts, fieldsChanged);
    // Any change counts: a small one can grow under an ancestor's scale.
    const bool boxChanged = !identical(before, entry.box);
    if (boxChanged) {
      dirty.markDirty(n, DirtyBounds);
      changedBounds_.add(revision_ + 1, n);
      changed = true;
    }
    const bool forwardFields = fieldsChanged && entry.fieldsReadAbove;
    if (boxChanged || forwardFields || (fieldsChanged && entry.geoFrame && !entry.box.empty))
      scheduleParents(entry, forwardFields);
  }
  if (changed) ++revision_;
}

BoundsSystem::Edges::View BoundsSystem::Edges::view() const {
  if (const auto *many = std::get_if<std::vector<Edge>>(&edges_)) return *many;
  const auto &first = std::get<Small>(edges_);
  return {first.data(), first[1].node ? 2u : first[0].node ? 1u : 0u};
}

BoundsSystem::Edges::Edges(Edge first) : edges_(Small{first}) {}

void BoundsSystem::Edges::append(Edge next) {
  if (auto *many = std::get_if<std::vector<Edge>>(&edges_)) {
    many->push_back(next);
  } else {
    auto &first = std::get<Small>(edges_);
    if (!first[0].node) first[0] = next;
    else if (!first[1].node) first[1] = next;
    else edges_ = std::vector<Edge>{first[0], first[1], next};
  }
}

void BoundsSystem::Edges::remove(const std::unordered_set<const X3DNode *> &nodes) {
  if (auto *many = std::get_if<std::vector<Edge>>(&edges_)) {
    std::erase_if(*many, [&](const Edge &edge) { return nodes.contains(edge.node); });
    // Release the backing store when a wide Inline is unloaded.
    if (many->size() <= 2) {
      Small first{};
      std::copy(many->begin(), many->end(), first.begin());
      edges_ = first;
    }
  } else {
    auto &first = std::get<Small>(edges_);
    if (nodes.contains(first[1].node)) first[1] = {};
    if (nodes.contains(first[0].node)) first[0] = std::exchange(first[1], {});
  }
}

void BoundsSystem::Edges::remove(const X3DNode *node) {
  if (auto *many = std::get_if<std::vector<Edge>>(&edges_)) {
    std::erase_if(*many, [&](const Edge &edge) { return edge.node == node; });
  } else {
    auto &first = std::get<Small>(edges_);
    if (first[1].node == node) first[1] = {};
    if (first[0].node == node) first[0] = std::exchange(first[1], {});
  }
}

BoundsSystem::Edges::View::iterator BoundsSystem::Edges::begin() const { return view().begin(); }

BoundsSystem::Edges::View::iterator BoundsSystem::Edges::end() const { return view().end(); }

std::size_t BoundsSystem::Edges::size() const { return view().size(); }

BoundsSystem::Entry::Entry(const SceneTreeEntry &placement, Entry *parent)
    : lifetime(placement.node), indexed(true), parents(Edge{placement.parent, parent}) {}

void BoundsSystem::buildInitialBounds(const Scene &scene, const TransformSystem &ts,
                                      const std::vector<SceneTreeEntry> *tree) {
  inlineScenes_ = scene.expandedInlineScenes;
  roots_.clear();
  boundsKinds_.clear();
  roots_.reserve(scene.rootNodes.size());
  for (const auto &root : scene.rootNodes)
    if (root) roots_.push_back(root);
  if (tree) {
    clearIndex();
    local_.reserve(tree->size());
    std::size_t nextOrder = 0;
    std::span<const SceneTreeEntry> remaining(*tree);
    while (!remaining.empty()) buildSubtree(remaining, ts, nullptr, false, nextOrder);
    for (const auto &root : scene.rootNodes)
      if (root) local_.at(root.get()).root = true;
  } else {
    rebuild(ts);
  }
  postorder_.clear();
  changedBounds_.reset(++revision_);
}

// The membership walk already verified a depth-bounded forest. Each
// subtree occupies a contiguous slice of the captured preorder.
// Pass field dependencies down and finish boxes in original child order.
BoundsSystem::Entry &BoundsSystem::buildSubtree(std::span<const SceneTreeEntry> &remaining,
                                                const TransformSystem &ts, Entry *parent,
                                                bool fieldsReadAbove, std::size_t &nextOrder) {
  const auto &placement = remaining.front();
  remaining = remaining.subspan(1);
  const auto *n = placement.node.get();
  Entry &entry = local_.try_emplace(n, placement, parent).first->second;
  classify(*n, entry);
  entry.fieldsReadAbove = fieldsReadAbove;
  const bool readChildren = fieldsReadAbove || entry.kind.geometry || entry.geoFrame;
  while (!remaining.empty() && remaining.front().parent == n) {
    const auto *child = remaining.front().node.get();
    entry.children.append({child, &buildSubtree(remaining, ts, &entry, readChildren, nextOrder)});
  }
  entry.order = {nextOrder++, kLast};
  entry.baseLeaf = entry.kind.baseChildrenOnly && entry.children.size() == 0;
  // A fresh leaf with no override or particle source has only its own extent.
  if (entry.baseLeaf && !entry.kind.author && !entry.kind.particles) {
    if (entry.kind.geometry) entry.box = entry.geometry = geometryBounds(*n, ts);
    return entry;
  }
  refresh(n, entry, ts, true);
  return entry;
}

void BoundsSystem::indexTree(std::span<const SceneTreeEntry> tree) {
  independent_.clear();
  for (const auto &[node, parent, mount] : tree) {
    Entry &entry = local_[node.get()];
    entry.lifetime = node;
    entry.indexed = true;
    if (parent) {
      Entry &above = local_.at(parent);
      entry.parents.append({parent, &above});
      above.children.append({node.get(), &entry});
    }
  }
}

void BoundsSystem::refreshAncestors(const X3DNode *node, const TransformSystem &ts) {
  while (node) {
    auto &entry = local_.at(node);
    refresh(node, entry, ts, false);
    node = entry.parents.size() ? entry.parents.begin()->node : nullptr;
  }
}

void BoundsSystem::addMount(const X3DNode *mount, std::span<const SceneTreeEntry> tree,
                            const TransformSystem &ts) {
  indexTree(tree);
  const auto position = local_.at(mount).order.first;
  reserveLateOrders(tree.size());
  for (const auto &entry : tree)
    if (entry.parent == mount) buildLocal(entry.node.get(), ts, position);
  markFieldDependencies();
  postorder_.clear();
}

// Several sites can share a wide parent. Refit it once after every
// contributing Inline and in the original bottom-up order.
void BoundsSystem::finishMounts(const Scene::InlineScenes &scenes, const TransformSystem &ts) {
  std::map<Order, const X3DNode *> ancestors;
  for (const auto &[site, child] : scenes) {
    if (inlineScenes_.contains(site)) continue;
    for (const auto *node = site.get(); node;) {
      const auto &entry = local_.at(node);
      if (!ancestors.try_emplace(entry.order, node).second) break;
      node = entry.parents.size() ? entry.parents.begin()->node : nullptr;
    }
  }
  inlineScenes_ = scenes;
  for (const auto &[_, node] : ancestors) refresh(node, local_.at(node), ts, false);
  changedBounds_.reset(++revision_);
}

void BoundsSystem::removeMount(const X3DNode *mount, const std::unordered_set<const X3DNode *> &nodes,
                               const TransformSystem &ts) {
  independent_.clear();
  local_.at(mount).children.remove(nodes);
  for (const auto *node : nodes) local_.erase(node);
  inlineScenes_.erase(inlineScenes_.find(mount));
  refreshAncestors(mount, ts);
  changedBounds_.reset(++revision_);
}

void BoundsSystem::rebuildDirty(DirtyTracker &dirty, const TransformSystem &ts) {
  auto before = std::move(local_);
  rebuild(ts);
  bool changed = before.size() != local_.size();
  for (const auto *n : postorder_) {
    const auto &entry = local_.at(n);
    auto it = before.find(n);
    if (it == before.end() || !identical(it->second.box, entry.box)) {
      dirty.markDirty(n, DirtyBounds);
      changed = true;
    }
  }
  postorder_.clear();
  if (changed) changedBounds_.reset(++revision_);
}

bool BoundsSystem::syncChildren(const X3DNode *n, const TransformSystem &ts,
                                std::vector<const X3DNode *> &built) {
  Entry &entry = local_.at(n);
  // Fields several references below such a node affect its extent.
  if (entry.fieldsReadAbove || entry.kind.geometry || entry.geoFrame) return false;

  const std::vector<Edge> before(entry.children.begin(), entry.children.end());
  const auto stays = listing_ += 2;
  // A new node can reuse a destroyed child's address.
  for (const auto &[c, child] : before)
    if (!child->lifetime.expired()) child->listedBy = stays;
  // Most children keep their neighbours, so the old edges name their entries.
  std::vector<Edge> now; // no entry yet for a node that joins the list
  std::vector<std::shared_ptr<X3DNode>> joined;
  std::unordered_set<const X3DNode *> joining;
  now.reserve(before.size() + 1);
  std::size_t at = 0;
  forEachSceneChild(inlineScenes_, *n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
    if (reportsOnly(f)) return;
    Entry *child = nullptr;
    if (at < before.size() && before[at].node == c.get()) {
      child = before[at++].entry;
    } else if (at + 1 < before.size() && before[at + 1].node == c.get()) {
      child = before[at + 1].entry;
      at += 2;
    } else if (const auto it = local_.find(c.get()); it != local_.end()) {
      child = &it->second;
    }
    if (child && child->listedBy == stays + 1) return; // named before
    if (child && child->listedBy == stays) {
      child->listedBy = stays + 1;
      now.push_back({c.get(), child});
    } else if (joining.insert(c.get()).second) {
      now.push_back({c.get(), nullptr});
      joined.push_back(c);
    }
  });
  // A drop erases only the entry it drops and what no other node holds.
  std::vector<const X3DNode *> left;
  for (const auto &[c, child] : before)
    if (child->listedBy != stays + 1) left.push_back(c);
  for (const auto *c : left) dropEdge(n, c);

  entry.children = {};
  entry.baseLeaf = entry.kind.baseChildrenOnly && now.empty();
  const auto size = local_.size();
  std::vector<const X3DNode *> arrivals;
  auto next = joined.begin();
  for (const auto &edge : now) {
    if (edge.entry) {
      entry.children.append(edge);
      continue;
    }
    const auto &c = *next++;
    if (const auto it = local_.find(c.get()); it != local_.end()) {
      // A USE of a node that now sorts after this parent needs a new order.
      if (it->second.lifetime.expired() || it->second.order >= entry.order) return false;
    } else {
      arrivals.push_back(c.get());
    }
    Entry &child = local_[c.get()];
    entry.children.append({c.get(), &child});
    child.parents.append({n, &entry});
    index(c);
  }
  if (arrivals.empty()) return true;

  reserveLateOrders(local_.size() - size);
  const Order first{entry.order.first, lateOrder_};
  postorder_.clear();
  for (const auto *c : arrivals) buildLocal(c, ts, entry.order.first);
  const Order end{entry.order.first, lateOrder_ + postorder_.size()};
  bool ordered = true;
  for (const auto *c : postorder_) {
    const Entry &arrival = local_.at(c);
    const bool reads = arrival.kind.geometry || arrival.geoFrame;
    for (const auto &[_, child] : arrival.children) {
      const Entry &used = *child;
      if (used.order >= first && used.order < end) continue; // arrived too
      ordered = ordered && !used.lifetime.expired() && used.order < first &&
                (!reads || used.children.size() == 0);
    }
  }
  if (ordered) {
    markFieldDependencies();
    built.insert(built.end(), postorder_.begin(), postorder_.end());
  }
  postorder_.clear();
  return ordered;
}

// Removes one edge, and the child with everything only it held once no parent
// or root is left. The nodes may already be destroyed: only keys are read.
void BoundsSystem::dropEdge(const X3DNode *parent, const X3DNode *child) {
  std::vector<std::pair<const X3DNode *, const X3DNode *>> edges{{parent, child}};
  while (!edges.empty()) {
    const auto [from, to] = edges.back();
    edges.pop_back();
    const auto it = local_.find(to);
    if (it == local_.end()) continue;
    it->second.parents.remove(from);
    if (it->second.root || it->second.parents.size() != 0) continue;
    for (const auto &c : it->second.children) edges.emplace_back(to, c.node);
    local_.erase(it);
  }
}

bool BoundsSystem::indexes(const X3DNode *n) const { return local_.contains(n); }

bool BoundsSystem::editRoots(const Scene &scene, std::span<const SFNode> arrived,
                             const std::unordered_set<const X3DNode *> &departed,
                             std::span<const SFNode> added, const TransformSystem &ts) {
  if (hasCycle_) return false;
  independent_.clear();
  for (const auto *root : departed)
    if (const auto it = local_.find(root); it != local_.end()) {
      it->second.root = false;
      dropEdge(nullptr, root);
    }
  const auto indexed = [&](const auto &node) { return indexes(node.get()); };
  if (std::ranges::any_of(added, indexed) || std::ranges::any_of(arrived, indexed)) return false;
  roots_.assign(scene.rootNodes.begin(), scene.rootNodes.end());

  const auto size = local_.size();
  for (const auto &root : arrived) {
    index(root);
    local_.at(root.get()).root = true;
  }
  reserveLateOrders(local_.size() - size);
  // They sort after every root there was, which cannot refer to them.
  const Order first{kLast - 1, lateOrder_};
  postorder_.clear();
  for (const auto &root : arrived) buildLocal(root.get(), ts, first.first);
  const Order end{first.first, lateOrder_ + postorder_.size()};
  bool apart = !hasCycle_;
  for (const auto *n : postorder_)
    for (const auto &child : local_.at(n).children)
      apart = apart && child.entry->order >= first && child.entry->order < end;
  if (apart) {
    markFieldDependencies();
    for (const auto *n : postorder_) changedBounds_.add(revision_ + 1, n);
    ++revision_;
  }
  postorder_.clear();
  return apart;
}

bool BoundsSystem::childrenChanged(const Entry &entry) const {
  auto live = entry.lifetime.lock();
  if (!live) return true;
  if (entry.baseLeaf && !live->getIS() && !live->getMetadata()) return false;
  const auto &n = *live;
  // Unchanged children usually arrive in index order. Only build the
  // distinct set on a mismatch (including a repeated USE of one child).
  auto next = entry.children.begin();
  const auto end = entry.children.end();
  std::size_t count = 0;
  bool ordered = true, changed = false;
  forEachSceneChild(inlineScenes_, n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
    if (changed || reportsOnly(f)) return;
    ++count;
    ordered = ordered && next != end && next->node == c.get();
    if (ordered) {
      changed = next++->entry->lifetime.expired();
      return;
    }
    const auto it = local_.find(c.get());
    changed = it == local_.end() || it->second.lifetime.expired();
  });
  if (changed || count < entry.children.size()) return true;
  if (ordered) return false;
  std::unordered_set<const X3DNode *> now;
  forEachSceneChild(inlineScenes_, n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
    if (!reportsOnly(f)) now.insert(c.get());
  });
  return entry.children.size() != now.size() ||
         std::ranges::any_of(entry.children, [&](const Edge &c) { return !now.contains(c.node); });
}

void BoundsSystem::clearIndex() {
  independent_.clear();
  hasCycle_ = false;
  lateOrder_ = kLast;
  local_.clear(); postorder_.clear();
}

void BoundsSystem::rebuild(const TransformSystem &ts) {
  clearIndex();
  for (const auto &root : roots_)
    if (auto live = root.lock()) {
      index(live);
      local_.at(live.get()).root = true;
    }
  computeRoots(ts);
}

void BoundsSystem::computeRoots(const TransformSystem &ts) {
  for (const auto &root : roots_)
    if (auto live = root.lock()) buildLocal(live.get(), ts);
  markFieldDependencies();
}

void BoundsSystem::markFieldDependencies() {
  // Geometry and geographic frames can read fields several references away
  // (e.g. trajectoryCurve.controlPoint.point and geoOrigin.geoCoords).
  for (auto it = postorder_.rbegin(); it != postorder_.rend(); ++it) {
    const Entry &entry = local_.at(*it);
    if (!(entry.kind.geometry || entry.geoFrame || entry.fieldsReadAbove)) continue;
    for (const auto &c : entry.children) c.entry->fieldsReadAbove = true;
  }
}

// Record every distinct parent edge, but recurse each shared subtree once.
// Weak identities keep the tables non-owning and let propagation recognize
// nodes destroyed by a field replacement without reading the old object.
// Descent stops at kMaxNestingDepth, as TransformSystem::walk does.
void BoundsSystem::index(const std::shared_ptr<X3DNode> &node, std::size_t depth) {
  const X3DNode *n = node.get();
  Entry &entry = local_[n];
  entry.lifetime = node;
  if (depth >= kMaxNestingDepth || entry.indexed) return;
  entry.indexed = true;
  std::unordered_set<const X3DNode *> seenChildren;
  forEachSceneChild(inlineScenes_, *n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
    if (reportsOnly(f) || !seenChildren.insert(c.get()).second) return;
    Entry &child = local_[c.get()];
    entry.children.append({c.get(), &child});
    child.parents.append({n, &entry});
    index(c, depth + 1);
  });
}

BoundsSystem::BoundsKind BoundsSystem::classifyBounds(const X3DNode &n) {
  const bool collision = dynamic_cast<const x3d::nodes::Collision *>(&n) != nullptr;
  const bool particles = dynamic_cast<const x3d::nodes::ParticleSystem *>(&n) != nullptr;
  // Only generated classes guarantee the same type name and reflected
  // fields for every instance. Extensions keep the full dispatch.
  const auto builtin = x3d::nodes::createX3DNode(n.nodeTypeName());
  if (!builtin)
    return {true, true, particles, false, collision};
  const X3DNode &builtinNode = *builtin;
  if (typeid(builtinNode) != typeid(n))
    return {true, true, particles, false, collision};

  // GeometryBounds also reads coordinate fields on nodes outside the
  // geometry hierarchy, for example HAnimSegment.
  const auto *controlPoint = findField(n, "controlPoint");
  // Generated field views are stable. Some types shadow the base fields,
  // so check the actual storage before using the base accessors.
  const auto baseField = [&](const FieldInfo &f) {
    if (!f.isNode() || reportsOnly(f)) return true;
    if (f.type != X3DFieldType::SFNode) return false;
    const auto *slot = fieldPtr<SFNode>(n, f);
    return slot == &n.getIS() || slot == &n.getMetadata();
  };
  const auto *bboxSize = findField(n, "bboxSize");
  const bool namesNodes = std::any_of(n.fields().begin(), n.fields().end(), [&](const FieldInfo &f) {
    return f.isNode() && sceneEdge(n, f) == SceneEdge::Named;
  });
  return {bboxSize != nullptr,
          dynamic_cast<const x3d::nodes::X3DGeometryNode *>(&n) ||
              dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&n) ||
              dynamic_cast<const x3d::nodes::GaussianSplats *>(&n) ||
              findField(n, "coord") ||
              (controlPoint && controlPoint->type == X3DFieldType::SFNode),
          particles,
          // An Inline's mounted roots are not in any field.
          n.nodeTypeName() != "Inline" && std::all_of(n.fields().begin(), n.fields().end(), baseField),
          collision, bboxSize, namesNodes};
}

void BoundsSystem::classify(const X3DNode &n, Entry &entry) {
  const auto *type = &typeid(n);
  auto it = boundsKinds_.find(type);
  if (it == boundsKinds_.end())
    it = boundsKinds_.emplace(type, NodeTraits{classifyBounds(n), nodeKind(&n)}).first;
  const auto &[bounds, flags] = it->second;
  entry.kind = bounds;
  entry.transform = flags & kKindTransform;
  entry.geoFrame = flags & (kKindGeoLocation | kKindGeoTransform | kKindEspduTransform);
}

// Author bbox override iff every component of bboxSize >= 0.
bool BoundsSystem::authorBounds(const X3DNode *n, const BoundsKind &kind, Aabb &out) const {
  // Generated field tables are static. Only borrow the current value.
  const auto *size = kind.bboxSize ? fieldPtr<SFVec3f>(*n, *kind.bboxSize) : nullptr;
  const SFVec3f sz = size ? *size : geombounds::getField<SFVec3f>(*n, "bboxSize", {-1,-1,-1});
  if (sz.x < 0 || sz.y < 0 || sz.z < 0) return false;
  SFVec3f c = geombounds::getField<SFVec3f>(*n, "bboxCenter", {0,0,0});
  out = Aabb::fromCenterSize(c, sz);
  return true;
}

void BoundsSystem::buildLocal(const X3DNode *n, const TransformSystem &ts, std::size_t mountOrder) {
  Entry &entry = local_.at(n);
  if (entry.order != kUnvisited) {
    if (entry.order == kInProgress) hasCycle_ = true;
    return;
  }
  entry.order = kInProgress;
  for (const auto &c : entry.children) buildLocal(c.node, ts, mountOrder);
  entry.order = mountOrder == kLast ? Order{postorder_.size(), kLast}
                                    : Order{mountOrder, lateOrder_ + postorder_.size()};
  postorder_.push_back(n);
  classify(*n, entry);
  entry.baseLeaf = entry.kind.baseChildrenOnly && entry.children.size() == 0;
  refresh(n, entry, ts, true);
}

// Exact generated primitives expose the same scalars as their field views.
// An extension can override those views even when it keeps the type name.
Aabb BoundsSystem::geometryBounds(const X3DNode &n, const TransformSystem &ts) const {
  using x3d::core::nodeCast;
  const auto &type = typeid(n);
  if (type == typeid(x3d::nodes::Box))
    return Aabb::fromCenterSize({}, nodeCast<const x3d::nodes::Box>(n).getSize());
  if (type == typeid(x3d::nodes::Sphere)) {
    const float d = 2 * nodeCast<const x3d::nodes::Sphere>(n).getRadius();
    return Aabb::fromCenterSize({}, {d, d, d});
  }
  if (type == typeid(x3d::nodes::Cone)) {
    const auto &cone = nodeCast<const x3d::nodes::Cone>(n);
    const float d = 2 * cone.getBottomRadius();
    return Aabb::fromCenterSize({}, {d, cone.getHeight(), d});
  }
  if (type == typeid(x3d::nodes::Cylinder)) {
    const auto &cylinder = nodeCast<const x3d::nodes::Cylinder>(n);
    const float d = 2 * cylinder.getRadius();
    return Aabb::fromCenterSize({}, {d, cylinder.getHeight(), d});
  }
  return localGeometryBounds(&n, ts.geoProjection(), fontMetrics_, fontShaper_);
}

void BoundsSystem::refresh(const X3DNode *n, Entry &entry, const TransformSystem &ts, bool fieldsChanged) {
  entry.placedCurrent = false;
  if (entry.kind.author && authorBounds(n, entry.kind, entry.box)) return;
  if (entry.kind.particles) {
    entry.box = particleSource_ ? particleSource_(n) : Aabb{};
    return;
  }
  if (entry.kind.geometry && fieldsChanged)
    entry.geometry = geometryBounds(*n, ts);

  if (entry.children.size() == 0) {
    entry.box = entry.geometry;
    return;
  }
  Aabb childUnion;
  // A sensor names what it watches; it has no extent of its own. A humanoid's
  // lists repeat parts of its skeleton in the wrong frame (§26.3.2).
  std::vector<const X3DNode *> placed;
  if (entry.kind.names)
    forEachSceneChild(inlineScenes_, *n, [&](const FieldInfo &f, const SFNode &c) {
      if (sceneEdge(*n, f) == SceneEdge::Placed) placed.push_back(c.get());
    });
  const X3DNode *proxyOnly = nullptr;
  if (entry.kind.collision) {
    const auto *collision = dynamic_cast<const x3d::nodes::Collision *>(n);
    const auto &children = collision->getChildren();
    const auto &proxy = collision->getProxy();
    // §23.4.2: the box encloses the children. A separately placed USE
    // of the proxy is also a child and contributes to the box.
    if (proxy && std::find(children.begin(), children.end(), proxy) == children.end())
      proxyOnly = proxy.get();
  }
  for (const auto &[c, childEntry] : entry.children) {
    Entry &child = *childEntry;
    // A DFS back edge contributed an empty box during the initial build.
    if (child.order >= entry.order || child.box.empty || c == proxyOnly) continue;
    if (entry.kind.names && std::find(placed.begin(), placed.end(), c) == placed.end()) continue;
    // A geographic frame also follows its GeoOrigin.
    if (!child.placedCurrent || child.geoFrame) {
      child.placed = child.transform
          ? child.box.transformed(TransformSystem::localMatrix(c, ts.geoProjection())) : child.box;
      child.placedCurrent = true;
    }
    childUnion.unionWith(child.placed);
  }
  // The union already contains the finite extrema in child order.
  if (entry.geometry.empty) {
    entry.box = childUnion;
  } else {
    entry.box = entry.geometry;
    entry.box.unionWith(childUnion);
  }
}

} // namespace x3d::runtime
