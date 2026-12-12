// BoundsSystem.hpp — local-frame AABB per node + bottom-up bounds propagation.
// World bounds are a lazy query composing TransformSystem::worldTransform.
// Side table keyed by const X3DNode*. namespace x3d::runtime.
#ifndef X3D_RUNTIME_BOUNDS_SYSTEM_HPP
#define X3D_RUNTIME_BOUNDS_SYSTEM_HPP

#include "FieldRead.hpp"
#include "Aabb.hpp"
#include "DirtyTracker.hpp"
#include "GeometryBounds.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/Collision.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <span>
#include <string>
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
    std::map<std::size_t, bool> pending;
    auto scheduleParents = [&](const X3DNode *n, bool fieldsChanged) {
      auto it = parents_.find(n);
      if (it == parents_.end()) return;
      for (const X3DNode *p : it->second)
        pending[local_.at(p).order] |= fieldsChanged;
    };
    std::unordered_set<const X3DNode *> checkedParents;
    for (const X3DNode *n : dirty.changedNodes()) {
      const unsigned flags = dirty.flags(n);
      if (!(flags & (DirtyChildren | DirtyBounds | DirtyField | DirtyLocalTransform))) continue;
      auto it = local_.find(n);
      if (it == local_.end()) continue;
      const Entry &entry = it->second;
      if (flags & (DirtyChildren | DirtyBounds | DirtyField)) {
        // Unclassified field writes can replace node references too. Validate
        // all such seeds before recomputing through any cached child pointer.
        if (childrenChanged(entry)) {
          rebuildDirty(dirty, ts);
          return;
        }
        if (entry.kind.author || entry.kind.geometry || entry.kind.particles)
          pending[entry.order] = true;
        // A Coordinate or FontStyle can change the geometry that reads it
        // even though its own box stays empty.
        if (entry.fieldsReadAbove) scheduleParents(n, true);
      } else if (auto it = parents_.find(n); it != parents_.end()) {
        // Validate each containing node once: a field setter may have
        // detached another child before the transform write.
        for (const auto *p : it->second) {
          if (checkedParents.insert(p).second && childrenChanged(local_.at(p))) {
            rebuildDirty(dirty, ts);
            return;
          }
        }
      }
      // A matrix write moves a nonempty contribution in every parent's frame.
      // A simultaneous local-box change will also reach these parents below.
      if (entry.transform && !entry.box.empty) scheduleParents(n, false);
    }

    bool changed = false;
    while (!pending.empty()) {
      const auto [order, fieldsChanged] = *pending.begin();
      pending.erase(pending.begin());
      const X3DNode *n = postorder_[order];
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
        scheduleParents(n, forwardFields);
    }
    if (changed) ++revision_;
  }

private:
  friend class X3DExecutionContext;

  // Most indexed nodes have one parent, and many have one child. Keep that
  // edge in the map entry and allocate a vector only for a longer list.
  class Edges {
    using Node = const X3DNode *;
    using View = std::span<const Node>;
    std::variant<Node, std::vector<Node>> nodes_;
    View view() const {
      if (const auto *one = std::get_if<Node>(&nodes_)) return {one, 1};
      return std::get<std::vector<Node>>(nodes_);
    }

  public:
    explicit Edges(Node first) : nodes_(first) {}
    void append(Node next) {
      if (const auto *one = std::get_if<Node>(&nodes_)) nodes_ = std::vector<Node>{*one, next};
      else std::get<std::vector<Node>>(nodes_).push_back(next);
    }
    View::iterator begin() const { return view().begin(); }
    View::iterator end() const { return view().end(); }
    std::size_t size() const { return view().size(); }
  };
  using Adjacency = std::unordered_map<const X3DNode *, Edges>;

  static void appendEdge(Adjacency &index, const X3DNode *node, const X3DNode *other) {
    auto [it, first] = index.try_emplace(node, other);
    if (!first) it->second.append(other);
  }

  struct BoundsKind {
    bool author;
    bool geometry;
    bool particles;
    bool baseChildrenOnly;
  };

  static constexpr auto kUnvisited = std::numeric_limits<std::size_t>::max();
  static constexpr auto kInProgress = kUnvisited - 1;
  struct Entry {
    std::weak_ptr<X3DNode> lifetime;
    Aabb box;
    Aabb geometry;
    BoundsKind kind{};
    std::size_t order = kUnvisited;
    bool indexed = false;
    bool baseLeaf = false;
    bool transform = false;
    bool geoFrame = false;
    bool fieldsReadAbove = false;
  };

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
      if (tree->size() > roots_.size()) parents_.reserve(tree->size() - roots_.size());
      local_.reserve(tree->size());
      postorder_.reserve(tree->size());
      for (const auto &[node, parent] : *tree) {
        Entry &entry = local_[node.get()];
        entry.lifetime = node;
        entry.indexed = true;
        if (parent) {
          parents_.try_emplace(node.get(), parent);
          appendEdge(children_, parent, node.get());
        }
      }
      computeRoots(ts);
    } else {
      rebuild(ts);
    }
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
    if (changed) ++revision_;
  }

  bool childrenChanged(const Entry &entry) const {
    auto live = entry.lifetime.lock();
    if (!live) return true;
    if (entry.baseLeaf && !live->getIS() && !live->getMetadata()) return false;
    const auto &n = *live;
    std::unordered_set<const X3DNode *> now;
    bool expired = false;
    forEachSceneChild(inlineScenes_, n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
      if (reportsOnly(f)) return;
      now.insert(c.get());
      auto it = local_.find(c.get());
      if (it == local_.end() || it->second.lifetime.expired()) expired = true;
    });
    auto it = children_.find(&n);
    if (expired) return true;
    if (it == children_.end()) return !now.empty();
    if (it->second.size() != now.size()) return true;
    for (const X3DNode *c : it->second)
      if (!now.count(c)) return true;
    return false;
  }

  void clearIndex() {
    hasCycle_ = false;
    parents_.clear(); children_.clear(); local_.clear(); postorder_.clear();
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
    // Geometry and geographic frames can read fields several references away
    // (e.g. trajectoryCurve.controlPoint.point and geoOrigin.geoCoords).
    for (auto it = postorder_.rbegin(); it != postorder_.rend(); ++it) {
      const Entry &entry = local_.at(*it);
      if (!(entry.kind.geometry || entry.geoFrame || entry.fieldsReadAbove)) continue;
      if (auto kids = children_.find(*it); kids != children_.end())
        for (const auto *c : kids->second)
          local_.at(c).fieldsReadAbove = true;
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
      appendEdge(children_, n, c.get());
      appendEdge(parents_, c.get(), n);
      index(c, depth + 1);
    });
  }

  static BoundsKind classifyBounds(const X3DNode &n) {
    const bool particles = dynamic_cast<const x3d::nodes::ParticleSystem *>(&n) != nullptr;
    // Only generated classes guarantee the same type name and reflected
    // fields for every instance. Extensions keep the full dispatch.
    const auto builtin = x3d::nodes::createX3DNode(n.nodeTypeName());
    if (!builtin)
      return {true, true, particles, false};
    const X3DNode &builtinNode = *builtin;
    if (typeid(builtinNode) != typeid(n))
      return {true, true, particles, false};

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
    return {findField(n, "bboxSize") != nullptr,
            dynamic_cast<const x3d::nodes::X3DGeometryNode *>(&n) ||
                dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&n) ||
                dynamic_cast<const x3d::nodes::GaussianSplats *>(&n) ||
                findField(n, "coord") ||
                (controlPoint && controlPoint->type == X3DFieldType::SFNode),
            particles, std::all_of(n.fields().begin(), n.fields().end(), baseField)};
  }

  BoundsKind boundsKind(const X3DNode &n) {
    const auto *type = &typeid(n);
    if (auto it = boundsKinds_.find(type); it != boundsKinds_.end())
      return it->second;
    return boundsKinds_.emplace(type, classifyBounds(n)).first->second;
  }

  // Author bbox override iff every component of bboxSize >= 0.
  bool authorBounds(const X3DNode *n, Aabb &out) const {
    SFVec3f sz = geombounds::getField<SFVec3f>(*n, "bboxSize", {-1,-1,-1});
    if (sz.x < 0 || sz.y < 0 || sz.z < 0) return false;
    SFVec3f c = geombounds::getField<SFVec3f>(*n, "bboxCenter", {0,0,0});
    out = Aabb::fromCenterSize(c, sz);
    return true;
  }

  void buildLocal(const X3DNode *n, const TransformSystem &ts) {
    Entry &entry = local_.at(n);
    if (entry.order != kUnvisited) {
      if (entry.order == kInProgress) hasCycle_ = true;
      return;
    }
    entry.order = kInProgress;
    if (auto kids = children_.find(n); kids != children_.end())
      for (const X3DNode *c : kids->second) buildLocal(c, ts);
    entry.order = postorder_.size();
    postorder_.push_back(n);
    entry.kind = boundsKind(*n);
    entry.baseLeaf = entry.kind.baseChildrenOnly && !children_.contains(n);
    const auto kind = nodeKind(n);
    entry.transform = kind & kKindTransform;
    entry.geoFrame = kind & (kKindGeoLocation | kKindGeoTransform | kKindEspduTransform);
    refresh(n, entry, ts, true);
  }

  void refresh(const X3DNode *n, Entry &entry, const TransformSystem &ts, bool fieldsChanged) {
    if (entry.kind.author && authorBounds(n, entry.box)) return;
    if (entry.kind.particles) {
      entry.box = particleSource_ ? particleSource_(n) : Aabb{};
      return;
    }
    if (entry.kind.geometry && fieldsChanged)
      entry.geometry = localGeometryBounds(n, ts.geoProjection(), fontMetrics_, fontShaper_);

    Aabb childUnion;
    auto it = children_.find(n);
    if (it != children_.end()) {
      const X3DNode *proxyOnly = nullptr;
      if (const auto *collision = dynamic_cast<const x3d::nodes::Collision *>(n)) {
        const auto &children = collision->getChildren();
        const auto &proxy = collision->getProxy();
        // §23.4.2: the box encloses the children. A separately placed USE
        // of the proxy is also a child and contributes to the box.
        if (proxy && std::find(children.begin(), children.end(), proxy) == children.end())
          proxyOnly = proxy.get();
      }
      for (const X3DNode *c : it->second) {
        const Entry &child = local_.at(c);
        // A DFS back edge contributed an empty box during the initial build.
        if (child.order >= entry.order || child.box.empty || c == proxyOnly) continue;
        Aabb cb = child.box;
        if (child.transform) cb = cb.transformed(TransformSystem::localMatrix(c, ts.geoProjection()));
        childUnion.unionWith(cb);
      }
    }
    entry.box = entry.geometry;
    entry.box.unionWith(childUnion);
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

  Adjacency parents_;
  std::vector<std::weak_ptr<X3DNode>> roots_;
  Scene::InlineScenes inlineScenes_;
  Adjacency children_;
  std::unordered_map<const X3DNode *, Entry> local_;
  std::vector<const X3DNode *> postorder_;
  bool hasCycle_ = false;
  std::unordered_map<const std::type_info *, BoundsKind> boundsKinds_;
  extract::FontMetrics fontMetrics_{};
  extract::FontShaper fontShaper_{};
  ParticleSource particleSource_;            // empty => heuristic Text bounds
  std::uint64_t revision_ = 0;                    // monotonic local-bound revision
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BOUNDS_SYSTEM_HPP
