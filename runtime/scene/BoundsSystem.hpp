// BoundsSystem.hpp — local-frame AABB per node + bottom-up bounds propagation.
// World bounds are a lazy query composing TransformSystem::worldTransform.
// Side table keyed by const X3DNode*. namespace x3d::runtime.
#ifndef X3D_RUNTIME_BOUNDS_SYSTEM_HPP
#define X3D_RUNTIME_BOUNDS_SYSTEM_HPP

#include "FieldRead.hpp"
#include "Aabb.hpp"
#include "DirtyTracker.hpp"
#include "FontMetrics.hpp"
#include "GeometryBounds.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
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
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <memory_resource>
#include <span>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

class BoundsSystem {
public:
  // Optional FontMetrics seam for the advance-cell bounds of the Text layout.
  // With the seam unset, Text uses its heuristic bounds.
  void setFontMetrics(extract::FontMetrics fm, extract::FontShaper shaper = {}) {
    fontMetrics_ = std::move(fm);
    fontShaper_ = std::move(shaper);
  }

  /// §40: the local extent of a ParticleSystem's live particles. Its emitter,
  /// physics and template geometry are not part of it; without a source (no
  /// simulation, so no particles) the extent is empty.
  using ParticleSource = std::function<Aabb(const X3DNode *)>;
  void setParticleSource(ParticleSource source) { particleSource_ = std::move(source); }

  void buildBounds(const Scene &scene, const TransformSystem &ts) {
    buildInitialBounds(scene, ts, nullptr);
  }
  /// Monotonic revision — bumps whenever any node's local bound is (re)computed
  /// to a different value (buildBounds, or a propagate that actually changed a
  /// bound). A no-op tick leaves it unchanged. Cheap cache key for bound-derived
  /// consumer state (e.g. a pick index's world AABBs).
  std::uint64_t revision() const { return revision_; }

  const Aabb &localBounds(const X3DNode *n) const {
    static const Aabb kEmpty{};
    auto it = local_.find(n);
    return it == local_.end() ? kEmpty : it->second.box;
  }

  Aabb worldBounds(const X3DNode *n, const TransformSystem &ts) const {
    return localBounds(n).transformed(ts.worldTransform(n));
  }

  void propagate(DirtyTracker &dirty, const TransformSystem &ts) {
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
          rebuildDirty(dirty, ts);
          return;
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
          if (checkedParents.insert(p).second && childrenChanged(local_.at(p))) {
            rebuildDirty(dirty, ts);
            return;
          }
        }
      }
      // A matrix write moves a nonempty contribution in every parent's frame.
      // A simultaneous local-box change will also reach these parents below.
      if (entry.transform && !entry.box.empty) scheduleParents(entry, false);
    }

    bool changed = false;
    while (!pending.empty()) {
      const auto [n, fieldsChanged] = pending.begin()->second;
      pending.erase(pending.begin());
      Entry &entry = local_.at(n);
      const Aabb before = entry.box;
      refresh(n, entry, ts, fieldsChanged);
      // A sub-epsilon change can grow under an ancestor's scale. Only the
      // public revision uses the tolerance; propagation compares float bits.
      const bool boxChanged = !identical(before, entry.box);
      if (boxChanged) {
        dirty.markDirty(n, DirtyBounds);
        changed |= !equalish(before, entry.box);
      }
      const bool forwardFields = fieldsChanged && entry.fieldsReadAbove;
      if (boxChanged || forwardFields || (fieldsChanged && entry.geoFrame && !entry.box.empty))
        scheduleParents(entry, forwardFields);
    }
    if (changed) ++revision_;
  }

private:
  friend class X3DExecutionContext;

  // A typical Shape has an appearance and a geometry. Keep both edges
  // inline and move the whole list to a vector on the third edge.
  class Edges {
    using Node = const X3DNode *;
    using View = std::span<const Node>;
    using Small = std::array<Node, 2>;
    std::variant<Small, std::vector<Node>> nodes_{Small{}};

    View view() const {
      if (const auto *many = std::get_if<std::vector<Node>>(&nodes_)) return *many;
      const auto &first = std::get<Small>(nodes_);
      return {first.data(), first[1] ? 2u : first[0] ? 1u : 0u};
    }

  public:
    Edges() = default;
    explicit Edges(Node first) : nodes_(Small{first}) {}
    void append(Node next) {
      if (auto *many = std::get_if<std::vector<Node>>(&nodes_)) {
        many->push_back(next);
      } else {
        auto &first = std::get<Small>(nodes_);
        if (!first[0]) first[0] = next;
        else if (!first[1]) first[1] = next;
        else nodes_ = std::vector<Node>{first[0], first[1], next};
      }
    }
    void remove(const std::unordered_set<const X3DNode *> &nodes) {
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
    View::iterator begin() const { return view().begin(); }
    View::iterator end() const { return view().end(); }
    std::size_t size() const { return view().size(); }
  };

  struct BoundsKind {
    bool author;
    bool geometry;
    bool particles;
    bool baseChildrenOnly;
    bool collision;
    const FieldInfo *bboxSize = nullptr;
  };

  struct NodeTraits {
    BoundsKind bounds;
    std::uint64_t flags;
  };

  // A late forest sorts just before its Inline, after the Inline's reflected
  // children. No existing postorder positions move on a mount or unload.
  using Order = std::pair<std::size_t, std::size_t>;
  static constexpr auto kLast = std::numeric_limits<std::size_t>::max();
  static constexpr Order kUnvisited{kLast, kLast};
  static constexpr Order kInProgress{kLast, 0};
  struct Entry {
    Entry() = default;
    explicit Entry(const SceneTreeEntry &placement)
        : lifetime(placement.node), indexed(true), parents(placement.parent) {}

    std::weak_ptr<X3DNode> lifetime;
    Order order = kUnvisited;
    BoundsKind kind{};
    bool indexed = false;
    bool baseLeaf = false;
    bool transform = false;
    bool geoFrame = false;
    bool fieldsReadAbove = false;
    Edges parents, children;
    Aabb box;
    Aabb geometry;
  };

  // Repeated animation writes often arrive in the same order. A root matrix
  // has no parent union to update. An otherwise inert leaf can only gain a
  // child through the two base fields, which must still be checked live.
  struct Independent {
    const X3DNode *node = nullptr;
    bool matrixOnly = false;
    std::weak_ptr<X3DNode> leaf;

    bool matches(const X3DNode *n, bool matrix) const {
      if (n != node || matrix != matrixOnly) return false;
      if (matrix) return true;
      // These two base field reads cannot call back into the owner. Check
      // the indexed lifetime without acquiring a shared owner per sample.
      return !leaf.expired() && !n->getIS() && !n->getMetadata();
    }
  };
  std::vector<Independent> independent_;

  void buildInitialBounds(const Scene &scene, const TransformSystem &ts,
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
    } else {
      rebuild(ts);
    }
    postorder_.clear();
    ++revision_;
  }

  // The membership walk already verified a depth-bounded forest. Each
  // subtree occupies a contiguous slice of the captured preorder.
  // Pass field dependencies down and finish boxes in original child order.
  void buildSubtree(std::span<const SceneTreeEntry> &remaining, const TransformSystem &ts,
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

  void indexTree(std::span<const SceneTreeEntry> tree) {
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

  void refreshAncestors(const X3DNode *node, const TransformSystem &ts) {
    while (node) {
      auto &entry = local_.at(node);
      refresh(node, entry, ts, false);
      node = entry.parents.size() ? *entry.parents.begin() : nullptr;
    }
  }

  void addMount(const X3DNode *mount, std::span<const SceneTreeEntry> tree,
                const TransformSystem &ts) {
    indexTree(tree);
    const auto position = local_.at(mount).order.first;
    for (const auto &entry : tree)
      if (entry.parent == mount) buildLocal(entry.node.get(), ts, position);
    markFieldDependencies();
    postorder_.clear();
  }

  // Several sites can share a wide parent. Refit it once after every
  // contributing Inline and in the original bottom-up order.
  void finishMounts(const Scene::InlineScenes &scenes, const TransformSystem &ts) {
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
    ++revision_;
  }

  void removeMount(const X3DNode *mount, const std::unordered_set<const X3DNode *> &nodes,
                   const TransformSystem &ts) {
    independent_.clear();
    local_.at(mount).children.remove(nodes);
    for (const auto *node : nodes) local_.erase(node);
    inlineScenes_.erase(inlineScenes_.find(mount));
    refreshAncestors(mount, ts);
    ++revision_;
  }

  void rebuildDirty(DirtyTracker &dirty, const TransformSystem &ts) {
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
    if (changed) ++revision_;
  }

  bool childrenChanged(const Entry &entry) const {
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

  void clearIndex() {
    independent_.clear();
    hasCycle_ = false;
    local_.clear(); postorder_.clear();
  }

  void rebuild(const TransformSystem &ts) {
    clearIndex();
    for (const auto &root : roots_)
      if (auto live = root.lock()) index(live);
    computeRoots(ts);
  }

  void computeRoots(const TransformSystem &ts) {
    for (const auto &root : roots_)
      if (auto live = root.lock()) buildLocal(live.get(), ts);
    markFieldDependencies();
  }

  void markFieldDependencies() {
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
  void index(const std::shared_ptr<X3DNode> &node, std::size_t depth = 0) {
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

  static BoundsKind classifyBounds(const X3DNode &n) {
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
    return {bboxSize != nullptr,
            dynamic_cast<const x3d::nodes::X3DGeometryNode *>(&n) ||
                dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&n) ||
                dynamic_cast<const x3d::nodes::GaussianSplats *>(&n) ||
                findField(n, "coord") ||
                (controlPoint && controlPoint->type == X3DFieldType::SFNode),
            particles, std::all_of(n.fields().begin(), n.fields().end(), baseField),
            collision, bboxSize};
  }

  void classify(const X3DNode &n, Entry &entry) {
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
  bool authorBounds(const X3DNode *n, const BoundsKind &kind, Aabb &out) const {
    // Generated field tables are static. Only borrow the current value.
    const auto *size = kind.bboxSize ? fieldPtr<SFVec3f>(*n, *kind.bboxSize) : nullptr;
    const SFVec3f sz = size ? *size : geombounds::getField<SFVec3f>(*n, "bboxSize", {-1,-1,-1});
    if (sz.x < 0 || sz.y < 0 || sz.z < 0) return false;
    SFVec3f c = geombounds::getField<SFVec3f>(*n, "bboxCenter", {0,0,0});
    out = Aabb::fromCenterSize(c, sz);
    return true;
  }

  void buildLocal(const X3DNode *n, const TransformSystem &ts, std::size_t mountOrder = kLast) {
    Entry &entry = local_.at(n);
    if (entry.order != kUnvisited) {
      if (entry.order == kInProgress) hasCycle_ = true;
      return;
    }
    entry.order = kInProgress;
    for (const X3DNode *c : entry.children) buildLocal(c, ts, mountOrder);
    entry.order = mountOrder == kLast ? Order{postorder_.size(), kLast}
                                      : Order{mountOrder, postorder_.size()};
    postorder_.push_back(n);
    classify(*n, entry);
    entry.baseLeaf = entry.kind.baseChildrenOnly && entry.children.size() == 0;
    refresh(n, entry, ts, true);
  }

  // Exact generated primitives expose the same scalars as their field views.
  // An extension can override those views even when it keeps the type name.
  Aabb geometryBounds(const X3DNode &n, const TransformSystem &ts) const {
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

  void refresh(const X3DNode *n, Entry &entry, const TransformSystem &ts, bool fieldsChanged) {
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

  static bool identical(const Aabb &a, const Aabb &b) {
    return a.empty == b.empty && std::memcmp(&a.min, &b.min, sizeof(a.min)) == 0 &&
           std::memcmp(&a.max, &b.max, sizeof(a.max)) == 0;
  }

  static bool equalish(const Aabb &a, const Aabb &b) {
    if (a.empty != b.empty) return false;
    if (a.empty) return true;
    auto f = [](float x, float y) { return (x - y) * (x - y) < 1e-10f; };
    return f(a.min.x,b.min.x) && f(a.min.y,b.min.y) && f(a.min.z,b.min.z) &&
           f(a.max.x,b.max.x) && f(a.max.y,b.max.y) && f(a.max.z,b.max.z);
  }

  std::vector<std::weak_ptr<X3DNode>> roots_;
  Scene::InlineScenes inlineScenes_;
  // Pool table nodes per index so retired Inline entries can be reused.
  std::pmr::unsynchronized_pool_resource entries_;
  std::pmr::unordered_map<const X3DNode *, Entry> local_{&entries_};
  std::vector<const X3DNode *> postorder_;
  bool hasCycle_ = false;
  std::unordered_map<const std::type_info *, NodeTraits> boundsKinds_;
  extract::FontMetrics fontMetrics_{};
  extract::FontShaper fontShaper_{};
  ParticleSource particleSource_;            // empty => heuristic Text bounds
  std::uint64_t revision_ = 0;                    // monotonic local-bound revision
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BOUNDS_SYSTEM_HPP
