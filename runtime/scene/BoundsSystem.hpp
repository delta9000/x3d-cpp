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

#include <any>
#include <functional>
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
    return it == local_.end() ? kEmpty : it->second;
  }

  Aabb worldBounds(const X3DNode *n, const TransformSystem &ts) const {
    return localBounds(n).transformed(ts.worldTransform(n));
  }

  // Recompute dirtied subtrees bottom-up; mark each recomputed node DirtyBounds.
  void propagate(DirtyTracker &dirty, const TransformSystem &ts) {
    // Snapshot the changed nodes (markDirty during the walk would mutate the list).
    // World-only changes leave local boxes and parent-local unions unchanged.
    // Keep generic field seeds: FontStyle and geometry fields also affect bounds.
    std::vector<const X3DNode *> seed;
    for (const X3DNode *n : dirty.changedNodes()) {
      const unsigned flags = dirty.flags(n);
      if (flags & (DirtyChildren | DirtyBounds | DirtyField)) seed.push_back(n);
      else if (flags & DirtyLocalTransform) {
        // Its own local box is unchanged; only its contribution to parents moves.
        auto it = parents_.find(n);
        if (it != parents_.end()) seed.insert(seed.end(), it->second.begin(), it->second.end());
      }
    }
    // A node-reference write can destroy the old child before this pass. Compare
    // identities without dereferencing cached pointers; rebuild only on an actual
    // edge change (including an expired old node at a reused address). Check
    // every seed, not only DirtyChildren ones: a node-reference field set
    // without a classified write (e.g. pickingGeometry) still frees the old child.
    bool topologyChanged = false;
    for (const X3DNode *n : seed) {
      auto it = lifetime_.find(n);
      if (it == lifetime_.end()) continue;
      auto live = it->second.lock();
      if (!live || childrenChanged(*live)) {
        topologyChanged = true;
        break;
      }
    }
    if (topologyChanged) {
      auto before = std::move(local_);
      rebuild(ts);
      bool changed = before.size() != local_.size();
      for (const auto &[n, now] : local_) {
        auto it = before.find(n);
        if (it == before.end() || !equalish(it->second, now)) {
          dirty.markDirty(n, DirtyBounds);
          changed = true;
        }
      }
      if (changed) ++revision_;
      return;
    }

    // Invalidate the complete ancestor closure before recomputing. A single
    // parent pointer misses USE placements; recursive recompute-up can process a
    // diamond's common ancestor before its second branch has refreshed. Memoized
    // post-order computation visits each affected node once, even on dense DAGs.
    // Include ancestors even when the seed's local box is unchanged: changing a
    // Transform's local matrix changes its contribution in its parent's frame.
    std::unordered_set<const X3DNode *> affected;
    std::vector<const X3DNode *> pending = seed;
    while (!pending.empty()) {
      const X3DNode *n = pending.back();
      pending.pop_back();
      if (!local_.count(n) || !affected.insert(n).second) continue;
      auto it = parents_.find(n);
      if (it != parents_.end())
        pending.insert(pending.end(), it->second.begin(), it->second.end());
    }
    std::unordered_map<const X3DNode *, Aabb> before;
    for (const X3DNode *n : affected) {
      before.emplace(n, local_.at(n));
      local_.erase(n);
    }
    bool changed = false;
    for (const X3DNode *n : affected) {
      Aabb now = compute(n, ts);
      dirty.markDirty(n, DirtyBounds);
      if (!equalish(before.at(n), now)) changed = true;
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

  void buildInitialBounds(const Scene &scene, const TransformSystem &ts,
                          const std::vector<SceneTreeEntry> *tree) {
    roots_.clear();
    boundsKinds_.clear();
    roots_.reserve(scene.rootNodes.size());
    for (const auto &root : scene.rootNodes)
      if (root) roots_.push_back(root);
    if (tree) {
      clearIndex();
      if (tree->size() > roots_.size()) parents_.reserve(tree->size() - roots_.size());
      local_.reserve(tree->size());
      lifetime_.reserve(tree->size());
      for (const auto &[node, parent] : *tree) {
        lifetime_.emplace(node.get(), node);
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

  bool childrenChanged(const X3DNode &n) const {
    std::unordered_set<const X3DNode *> now;
    bool expired = false;
    forEachChildNode(n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
      if (reportsOnly(f)) return;
      now.insert(c.get());
      auto it = lifetime_.find(c.get());
      if (it == lifetime_.end() || it->second.expired()) expired = true;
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
    parents_.clear(); children_.clear(); local_.clear();
    computing_.clear(); lifetime_.clear();
  }

  void rebuild(const TransformSystem &ts) {
    clearIndex();
    for (const auto &root : roots_)
      if (auto live = root.lock()) index(live);
    computeRoots(ts);
  }

  void computeRoots(const TransformSystem &ts) {
    for (const auto &root : roots_)
      if (auto live = root.lock()) compute(live.get(), ts);
  }

  // Record every distinct parent edge, but recurse each shared subtree once.
  // Weak identities keep the tables non-owning and let propagation recognize
  // nodes destroyed by a field replacement without reading the old object.
  // Descent stops at kMaxNestingDepth, as TransformSystem::walk does.
  void index(const std::shared_ptr<X3DNode> &node, std::size_t depth = 0) {
    const X3DNode *n = node.get();
    if (depth >= kMaxNestingDepth || !lifetime_.try_emplace(n, node).second) return;
    std::unordered_set<const X3DNode *> seenChildren;
    forEachChildNode(*n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
      if (reportsOnly(f) || !seenChildren.insert(c.get()).second) return;
      appendEdge(children_, n, c.get());
      appendEdge(parents_, c.get(), n);
      index(c, depth + 1);
    });
  }

  struct BoundsKind {
    bool author;
    bool geometry;
    bool particles;
  };

  static BoundsKind classifyBounds(const X3DNode &n) {
    const bool particles = dynamic_cast<const x3d::nodes::ParticleSystem *>(&n) != nullptr;
    // Only generated classes guarantee the same type name and reflected
    // fields for every instance. Extensions keep the full dispatch.
    const auto builtin = x3d::nodes::createX3DNode(n.nodeTypeName());
    if (!builtin)
      return {true, true, particles};
    const X3DNode &builtinNode = *builtin;
    if (typeid(builtinNode) != typeid(n))
      return {true, true, particles};

    // GeometryBounds also reads coordinate fields on nodes outside the
    // geometry hierarchy, for example HAnimSegment.
    const auto *controlPoint = findField(n, "controlPoint");
    return {findField(n, "bboxSize") != nullptr,
            dynamic_cast<const x3d::nodes::X3DGeometryNode *>(&n) ||
                dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&n) ||
                dynamic_cast<const x3d::nodes::GaussianSplats *>(&n) ||
                findField(n, "coord") ||
                (controlPoint && controlPoint->type == X3DFieldType::SFNode),
            particles};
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

  // Compute a node's local AABB in its own frame (post-order build). Every node
  // gets a local_ entry — including geometry leaves (Box/IFS/...), reached as graph
  // children via the Shape's "geometry" SFNode field — so a later change to a leaf
  // is found by propagate. A node's bounds = its own geometry (non-empty only if it
  // is a geometry node) unioned with its children (child-Transform frames mapped in
  // via their local matrix). An author bbox overrides (children still get computed
  // for their own entries, but are not unioned into this node).
  Aabb compute(const X3DNode *n, const TransformSystem &ts) {
    // Local bounds are path-independent; memoize shared nodes to avoid O(paths) work.
    if (auto it = local_.find(n); it != local_.end()) return it->second;
    // The memo contains only completed nodes. An in-progress node marks a cycle;
    // contribute no geometry on re-entry.
    if (!computing_.insert(n).second) return kCycleEmpty;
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
        Aabb cb = compute(c, ts); // post-order: child entry set first
        if (c == proxyOnly) continue;
        if (TransformSystem::isTransform(c)) cb = cb.transformed(TransformSystem::localMatrix(c, ts.geoProjection()));
        childUnion.unionWith(cb);
      }
    }
    Aabb a;
    const auto kind = boundsKind(*n);
    if (!kind.author || !authorBounds(n, a)) {
      if (kind.particles) {
        if (particleSource_) a = particleSource_(n); // the live particles only
      } else {
        if (kind.geometry)
          a = localGeometryBounds(n, ts.geoProjection(), fontMetrics_, fontShaper_);
        a.unionWith(childUnion);
      }
    }
    local_[n] = a;
    computing_.erase(n);   // finished: subsequent visits hit the local_ memo above
    return a;
  }

  static bool equalish(const Aabb &a, const Aabb &b) {
    if (a.empty != b.empty) return false;
    if (a.empty) return true;
    auto f = [](float x, float y) { return (x - y) * (x - y) < 1e-10f; };
    return f(a.min.x,b.min.x) && f(a.min.y,b.min.y) && f(a.min.z,b.min.z) &&
           f(a.max.x,b.max.x) && f(a.max.y,b.max.y) && f(a.max.z,b.max.z);
  }

  Adjacency parents_;
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> lifetime_;
  std::vector<std::weak_ptr<X3DNode>> roots_;
  Adjacency children_;
  std::unordered_map<const X3DNode *, Aabb> local_;
  std::unordered_map<const std::type_info *, BoundsKind> boundsKinds_;
  std::unordered_set<const X3DNode *> computing_; // nodes in-progress in compute() (cycle break)
  static inline const Aabb kCycleEmpty{};         // back-edge contribution on a cycle
  extract::FontMetrics fontMetrics_{};
  extract::FontShaper fontShaper_{};
  ParticleSource particleSource_;            // empty => heuristic Text bounds
  std::uint64_t revision_ = 0;                    // monotonic local-bound revision
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BOUNDS_SYSTEM_HPP
