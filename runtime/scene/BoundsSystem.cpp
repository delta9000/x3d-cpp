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

bool equalish(const Aabb &a, const Aabb &b) {
  if (a.empty != b.empty) return false;
  if (a.empty) return true;
  auto f = [](float x, float y) { return (x - y) * (x - y) < 1e-10f; };
  return f(a.min.x,b.min.x) && f(a.min.y,b.min.y) && f(a.min.z,b.min.z) &&
         f(a.max.x,b.max.x) && f(a.max.y,b.max.y) && f(a.max.z,b.max.z);
}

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

void BoundsSystem::propagate(DirtyTracker &dirty, const TransformSystem &ts) {
  // A malformed cycle has no bottom-up update order. Reuse the bounded
  // build walk so even geometry reading fields across a back edge refreshes.
  if (hasCycle_ && !dirty.changedNodes().empty()) {
    rebuildDirty(dirty, ts);
    return;
  }
  // Postorder indices put a shared parent after every contributing child.
  // A pending entry combines all placements and all reasons to refresh it.
  struct Update { const X3DNode *node; bool fieldsChanged; };
  std::map<Order, Update> pending;
  auto schedule = [&](const X3DNode *node, const Entry &entry, bool fieldsChanged) {
    auto &update = pending[entry.order];
    update.node = node;
    update.fieldsChanged |= fieldsChanged;
  };
  auto scheduleParents = [&](const Entry &entry, bool fieldsChanged) {
    for (const X3DNode *p : entry.parents)
      schedule(p, local_.at(p), fieldsChanged);
  };
  std::unordered_set<const X3DNode *> checkedParents;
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
    const Entry &entry = it->second;
    if (!matrixOnly) {
      // Unclassified field writes can replace node references too. Validate
      // all such seeds before recomputing through any cached child pointer.
      if (childrenChanged(entry)) {
        edited.push_back(n);
        if (entry.transform) scheduleParents(entry, false);
        continue;
      }
      if (entry.kind.author || entry.kind.geometry || entry.kind.particles)
        schedule(n, entry, true);
      else if (hint && entry.baseLeaf && !entry.fieldsReadAbove && !entry.transform)
        *hint = {n, false, entry.lifetime};
      // A Coordinate or FontStyle can change the geometry that reads it
      // even though its own box stays empty.
      if (entry.fieldsReadAbove) scheduleParents(entry, true);
    } else {
      if (hint && !entry.parents.size()) *hint = {n, true, {}};
      // Validate each containing node once: a field setter may have
      // detached another child before the transform write.
      for (const auto *p : entry.parents) {
        if (checkedParents.insert(p).second && childrenChanged(local_.at(p)))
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
    for (const auto *n : edited)
      if (const auto it = local_.find(n); it != local_.end()) schedule(n, it->second, true);
    changed = true;
  }
  while (!pending.empty()) {
    const auto [n, fieldsChanged] = pending.begin()->second;
    pending.erase(pending.begin());
    const auto found = local_.find(n);
    if (found == local_.end()) continue; // an edit dropped it
    Entry &entry = found->second;
    const Aabb before = entry.box;
    refresh(n, entry, ts, fieldsChanged);
    // A sub-epsilon change can grow under an ancestor's scale. Only the
    // public revision uses the tolerance; propagation compares float bits.
    const bool boxChanged = !identical(before, entry.box);
    if (boxChanged) {
      dirty.markDirty(n, DirtyBounds);
      changedBounds_.add(revision_ + 1, n);
      changed |= !equalish(before, entry.box);
    }
    const bool forwardFields = fieldsChanged && entry.fieldsReadAbove;
    if (boxChanged || forwardFields || (fieldsChanged && entry.geoFrame && !entry.box.empty))
      scheduleParents(entry, forwardFields);
  }
  if (changed) ++revision_;
}

BoundsSystem::Edges::View BoundsSystem::Edges::view() const {
  if (const auto *many = std::get_if<std::vector<Node>>(&nodes_)) return *many;
  const auto &first = std::get<Small>(nodes_);
  return {first.data(), first[1] ? 2u : first[0] ? 1u : 0u};
}

BoundsSystem::Edges::Edges(Node first) : nodes_(Small{first}) {}

void BoundsSystem::Edges::append(Node next) {
  if (auto *many = std::get_if<std::vector<Node>>(&nodes_)) {
    many->push_back(next);
  } else {
    auto &first = std::get<Small>(nodes_);
    if (!first[0]) first[0] = next;
    else if (!first[1]) first[1] = next;
    else nodes_ = std::vector<Node>{first[0], first[1], next};
  }
}

void BoundsSystem::Edges::remove(const std::unordered_set<const X3DNode *> &nodes) {
  if (auto *many = std::get_if<std::vector<Node>>(&nodes_)) {
    std::erase_if(*many, [&](Node n) { return nodes.contains(n); });
    // Release the backing store when a wide Inline is unloaded.
    if (many->size() <= 2) {
      Small first{};
      std::copy(many->begin(), many->end(), first.begin());
      nodes_ = first;
    }
  } else {
    auto &first = std::get<Small>(nodes_);
    if (nodes.contains(first[1])) first[1] = nullptr;
    if (nodes.contains(first[0])) first[0] = std::exchange(first[1], nullptr);
  }
}

void BoundsSystem::Edges::remove(Node node) {
  if (auto *many = std::get_if<std::vector<Node>>(&nodes_)) {
    std::erase(*many, node);
  } else {
    auto &first = std::get<Small>(nodes_);
    if (first[1] == node) first[1] = nullptr;
    if (first[0] == node) first[0] = std::exchange(first[1], nullptr);
  }
}

BoundsSystem::Edges::View::iterator BoundsSystem::Edges::begin() const { return view().begin(); }

BoundsSystem::Edges::View::iterator BoundsSystem::Edges::end() const { return view().end(); }

std::size_t BoundsSystem::Edges::size() const { return view().size(); }

BoundsSystem::Entry::Entry(const SceneTreeEntry &placement)
    : lifetime(placement.node), indexed(true), parents(placement.parent) {}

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
    while (!remaining.empty()) buildSubtree(remaining, ts, false, nextOrder);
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
void BoundsSystem::buildSubtree(std::span<const SceneTreeEntry> &remaining, const TransformSystem &ts,
                                bool fieldsReadAbove, std::size_t &nextOrder) {
  const auto &placement = remaining.front();
  remaining = remaining.subspan(1);
  const auto *n = placement.node.get();
  Entry &entry = local_.try_emplace(n, placement).first->second;
  classify(*n, entry);
  entry.fieldsReadAbove = fieldsReadAbove;
  const bool readChildren = fieldsReadAbove || entry.kind.geometry || entry.geoFrame;
  while (!remaining.empty() && remaining.front().parent == n) {
    entry.children.append(remaining.front().node.get());
    buildSubtree(remaining, ts, readChildren, nextOrder);
  }
  entry.order = {nextOrder++, kLast};
  entry.baseLeaf = entry.kind.baseChildrenOnly && entry.children.size() == 0;
  // A fresh leaf with no override or particle source has only its own extent.
  if (entry.baseLeaf && !entry.kind.author && !entry.kind.particles) {
    if (entry.kind.geometry) entry.box = entry.geometry = geometryBounds(*n, ts);
    return;
  }
  refresh(n, entry, ts, true);
}

void BoundsSystem::indexTree(std::span<const SceneTreeEntry> tree) {
  independent_.clear();
  for (const auto &[node, parent, mount] : tree) {
    Entry &entry = local_[node.get()];
    entry.lifetime = node;
    entry.indexed = true;
    if (parent) {
      entry.parents.append(parent);
      local_.at(parent).children.append(node.get());
    }
  }
}

void BoundsSystem::refreshAncestors(const X3DNode *node, const TransformSystem &ts) {
  while (node) {
    auto &entry = local_.at(node);
    refresh(node, entry, ts, false);
    node = entry.parents.size() ? *entry.parents.begin() : nullptr;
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
      node = entry.parents.size() ? *entry.parents.begin() : nullptr;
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
    if (it == before.end() || !equalish(it->second.box, entry.box)) {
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

  std::vector<std::shared_ptr<X3DNode>> now;
  std::unordered_set<const X3DNode *> current;
  forEachSceneChild(inlineScenes_, *n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
    if (!reportsOnly(f) && current.insert(c.get()).second) now.push_back(c);
  });
  const std::vector<const X3DNode *> before(entry.children.begin(), entry.children.end());
  std::unordered_set<const X3DNode *> kept;
  for (const auto *c : before) {
    // A new node can reuse a destroyed child's address.
    if (current.contains(c) && !local_.at(c).lifetime.expired()) kept.insert(c);
    else dropEdge(n, c);
  }

  entry.children = {};
  for (const auto &c : now) entry.children.append(c.get());
  entry.baseLeaf = entry.kind.baseChildrenOnly && now.empty();
  const auto size = local_.size();
  std::vector<const X3DNode *> arrivals;
  for (const auto &c : now) {
    if (kept.contains(c.get())) continue;
    if (const auto it = local_.find(c.get()); it != local_.end()) {
      // A USE of a node that now sorts after this parent needs a new order.
      if (it->second.lifetime.expired() || it->second.order >= entry.order) return false;
    } else {
      arrivals.push_back(c.get());
    }
    local_[c.get()].parents.append(n);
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
    for (const auto *child : arrival.children) {
      const Entry &used = local_.at(child);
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
    for (const auto *c : it->second.children) edges.emplace_back(to, c);
    local_.erase(it);
  }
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
  std::unordered_set<const X3DNode *> now;
  bool expired = false;
  forEachSceneChild(inlineScenes_, n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
    if (reportsOnly(f)) return;
    auto it = local_.find(c.get());
    if (it == local_.end() || it->second.lifetime.expired()) expired = true;
    if (now.empty() && next != end && *next == c.get()) {
      ++next;
      return;
    }
    if (now.empty()) now.insert(entry.children.begin(), next);
    now.insert(c.get());
  });
  if (expired) return true;
  if (now.empty()) return next != end;
  if (entry.children.size() != now.size()) return true;
  for (const X3DNode *c : entry.children)
    if (!now.count(c)) return true;
  return false;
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
    for (const auto *c : entry.children) local_.at(c).fieldsReadAbove = true;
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
    entry.children.append(c.get());
    local_[c.get()].parents.append(n);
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
  for (const X3DNode *c : entry.children) buildLocal(c, ts, mountOrder);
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
  for (const X3DNode *c : entry.children) {
    const Entry &child = local_.at(c);
    // A DFS back edge contributed an empty box during the initial build.
    if (child.order >= entry.order || child.box.empty || c == proxyOnly) continue;
    if (entry.kind.names && std::find(placed.begin(), placed.end(), c) == placed.end()) continue;
    Aabb cb = child.box;
    if (child.transform) cb = cb.transformed(TransformSystem::localMatrix(c, ts.geoProjection()));
    childUnion.unionWith(cb);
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
