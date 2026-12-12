// Incremental world-transform propagation with structural re-indexing of changed
// grouping nodes. Cached transforms use the first path to a shared node; per-path
// walkers accumulate their own matrices. Billboard rotation is view-dependent.
#ifndef X3D_RUNTIME_TRANSFORM_SYSTEM_HPP
#define X3D_RUNTIME_TRANSFORM_SYSTEM_HPP

#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "DirtyTracker.hpp"
#include "Mat4.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <any>
#include <atomic>
#include <cfenv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

// Verified preorder, when containment is a forest and every edge is spatial.
struct SceneTreeEntry {
  SFNode node;
  const X3DNode *parent;
  const X3DNode *mount;
};

class TransformSystem {
  // A transform and its canonical parent always enter and leave the index
  // together. Keep the matrices with that edge for the propagation walk.
  struct Placement {
    const X3DNode *parent;
    std::weak_ptr<X3DNode> lifetime;
    Mat4 local;
    Mat4 world;
  };

public:
  explicit TransformSystem(std::shared_ptr<const geo::GeoProjection> projection = {})
      : geoProjection_(projection ? std::move(projection) : geo::builtinProjectionOwner()) {}

  /// Fixed for this index's lifetime, including dirty and live transform reads.
  const geo::GeoProjection &geoProjection() const { return *geoProjection_; }

  /// Process-wide diagnostic count of localMatrix() recompositions.
  /// Independent owner-thread worlds may contribute concurrently. Relaxed
  /// ordering counts work without synchronizing scene state.
  static inline std::atomic<std::uint64_t> localMatrixCalls_{0};
  static std::uint64_t localMatrixCallCount() {
    return localMatrixCalls_.load(std::memory_order_relaxed);
  }

  /// Build the Transform hierarchy index + initial world transforms from a Scene.
  void buildIndex(const Scene &scene) {
    buildInitialIndex(scene, nullptr);
  }
  /// First-path world matrix. A Transform node gets its own; any other indexed
  /// node inherits its nearest Transform ancestor's (a sensor, LOD or Shape
  /// under a scaled Transform is scaled with it). Identity if not indexed.
  Mat4 worldTransform(const X3DNode *n) const {
    auto it = world_.find(n);
    if (it != world_.end()) return it->second.world;
    auto nt = nearestTransform_.find(n);
    if (nt == nearestTransform_.end() || !nt->second) return Mat4::identity();
    auto wt = world_.find(nt->second);
    return wt == world_.end() ? Mat4::identity() : wt->second.world;
  }

  /// Unindexed nodes return identity; others inherit their nearest Transform ancestor.
  /// Read live local matrices along the parent index so mid-tick writes are visible.
  /// This avoids selecting a non-Transform reference path for TransformSensor targets.
  /// With `dirty`, a non-geo Transform that `dirty` does not mark as written
  /// since the last propagate() reuses its cached local matrix (TRS writes
  /// always mark DirtyLocalTransform); geo frames also read a GeoOrigin and
  /// always recompute.
  Mat4 worldTransformAny(const X3DNode *n, const DirtyTracker *dirty = nullptr) const {
    if (!n) return Mat4::identity();
    const auto local = [&](const X3DNode *a) {
      if (dirty && !(dirty->flags(a) & (DirtyLocalTransform | DirtyField)) &&
          !hasNodeKind(a, kKindGeoLocation | kKindGeoTransform))
        if (const Mat4 *cached = cachedLocal(a)) return *cached;
      return localMatrix(a, geoProjection());
    };
    // Only non-Transform nodes have a nearestTransform_ entry. Every
    // indexed Transform has a world_ entry, including roots with no parent.
    if (auto it = nearestTransform_.find(n); it != nearestTransform_.end()) n = it->second;
    auto parent = world_.find(n);
    if (parent == world_.end()) return Mat4::identity();
    Mat4 m = local(n);
    for (const X3DNode *a = parent->second.parent; a; a = parentOf(a)) m = local(a) * m;
    return m;
  }

  /// World matrix of Transform node `n` as reached through the parent edge
  /// `parent` (a transform-bearing node, or nullptr for a root placement). A
  /// DEF/USE node shared under two parents has a distinct world matrix per
  /// parent; this resolves the one for `parent` live as `worldTransform(parent)
  /// * localMatrix(n, geoProjection())`. Returns identity when
  /// `parent` is not an indexed parent edge of `n`. For `n`'s canonical (first)
  /// parent it equals `worldTransform(n)`.
  Mat4 worldTransformUnder(const X3DNode *parent, const X3DNode *n) const {
    if (!n || !isTransform(n)) return Mat4::identity();
    if (!parent) {
      auto pit = world_.find(n);
      return (pit != world_.end() && pit->second.parent == nullptr)
                 ? worldTransform(n)
                 : Mat4::identity();
    }
    auto it = children_.find(parent);
    if (it == children_.end()) return Mat4::identity();
    for (const X3DNode *c : it->second)
      if (c == n) return worldTransform(parent) * localMatrix(n, geoProjection());
    return Mat4::identity();
  }

  /// Monotonic revision counter — bumps whenever a world matrix or the
  /// hierarchy index changes (buildIndex, a transform re-accumulation, or a
  /// structural re-walk). A no-op tick leaves it unchanged. Cheap const
  /// accessor for caches keyed on the transform state (e.g. a pick index).
  std::uint64_t revision() const { return revision_; }
  /// Bumps only when the hierarchy index changes (buildIndex or a structural
  /// re-walk), not when a world matrix is re-accumulated. Caches holding
  /// paths (a pick index) stay valid across transform-only revisions.
  std::uint64_t structureRevision() const { return structureRevision_; }

  /// The local matrix propagate() last computed for an indexed transform-
  /// bearing node, or nullptr. Cheaper than localMatrix(): no field reflection.
  const Mat4 *cachedLocal(const X3DNode *n) const {
    auto it = world_.find(n);
    return it == world_.end() ? nullptr : &it->second.local;
  }

  /// Raw scene root pointers captured by buildIndex — used by view-dependent
  /// reachability (a node is in the active hierarchy iff some active root->node
  /// path reaches it). Borrowed; valid while the owning Scene lives.
  const std::vector<const X3DNode *> &sceneRoots() const { return roots_; }

  /// Recompute world transforms for every dirtied subtree (marking each
  /// recomputed node DirtyWorldTransform), then structurally re-index any
  /// grouping node whose child set changed (DirtyChildren). Only subtrees under
  /// a dirtied local transform, or whose direct-child membership changed, are
  /// revisited.
  void propagate(DirtyTracker &dirty) {
    // Collect the dirtied Transform roots: nodes flagged DirtyLocalTransform with
    // no ancestor also so flagged (the ancestor's subtree pass covers them).
    // Also collect the grouping nodes whose children changed. Snapshot both
    // before marking -- recompute/reindex append to changedNodes().
    std::vector<std::pair<const X3DNode *, Placement *>> roots;
    std::vector<const X3DNode *> structural;
    for (const X3DNode *n : dirty.changedNodes()) {
      const unsigned f = dirty.flags(n);
      if (f & DirtyChildren) structural.push_back(n);
      if (!(f & DirtyLocalTransform)) continue;
      auto placement = world_.find(n);
      if (placement == world_.end()) continue;
      bool ancestorDirty = false;
      for (const X3DNode *p = placement->second.parent; p; p = parentOf(p))
        if (dirty.flags(p) & DirtyLocalTransform) { ancestorDirty = true; break; }
      if (!ancestorDirty) roots.emplace_back(n, &placement->second);
    }
    std::unordered_set<const X3DNode *> visited;
    for (auto [r, placement] : roots) {
      const auto *parent = placement->parent;
      recompute(r, *placement, parent ? worldTransform(parent) : Mat4::identity(), dirty, visited, true);
    }

    bool changed = !roots.empty();
    sharedEdgeRemoved_ = false;
    for (const X3DNode *g : structural)
      if (reindexChildren(g, dirty)) {
        changed = true;
        ++structureRevision_;
      }
    // Removing an edge to a shared subtree can change the serving Transform of
    // its non-Transform nodes as well as the canonical parent of descendants.
    // Rebuild once from live roots in that case; patching just the direct child's
    // parent leaves stale flattened edges/ancestor pointers below a shared Group.
    if (sharedEdgeRemoved_) {
      Scene scene;
      for (const X3DNode *r : roots_) {
        auto it = lifetime_.find(r);
        if (it != lifetime_.end())
          if (auto live = it->second.lock()) scene.rootNodes.push_back(live);
      }
      scene.expandedInlineScenes = inlineScenes_;
      buildInitialIndex(scene, nullptr, &dirty);
      return;
    }
    if (changed) ++revision_;
  }

  // Read a transform-bearing node's local matrix from its TRS fields via
  // reflection. Public so BoundsSystem/PickSystem/LightSystem can reuse it.
  static Mat4 localMatrix(const X3DNode *n, const geo::GeoProjection &projection) {
    localMatrixCalls_.fetch_add(1, std::memory_order_relaxed);
    if (n && typeid(*n) == typeid(x3d::nodes::Transform)) {
      const auto &transform = x3d::core::nodeCast<const x3d::nodes::Transform>(*n);
      const auto &t = transform.getTranslation();
      const auto &r = transform.getRotation();
      const auto &s = transform.getScale();
      const auto &c = transform.getCenter();
      const auto &sr = transform.getScaleOrientation();
      // With the default center, scale and scale orientation, only T * R
      // contributes. Non-finite operands and directed rounding can make
      // even identity products observable (NaNs and signed zeros).
      if (c == SFVec3f{} && s == SFVec3f{1, 1, 1} && sr == SFRotation{0, 0, 1, 0} &&
          std::isfinite(t.x) && std::isfinite(t.y) && std::isfinite(t.z) &&
          std::isfinite(r.x) && std::isfinite(r.y) && std::isfinite(r.z) && std::isfinite(r.angle) &&
          std::fegetround() == FE_TONEAREST)
        return Mat4::translation(t) * Mat4::rotation(r);
      return transformMatrix(t, r, s, c, sr);
    }
    const std::uint32_t kind = nodeKind(n);
    if (kind & kKindGeoLocation) {
      Mat4 frame;
      return geo::tangentFrameOf(*n, geo::fieldOf<SFVec3d>(*n, "geoCoords", {0,0,0}), frame, projection)
                 ? frame : Mat4::identity(); // §25.3.3: east/up/south at geoCoords
    }
    if (kind & kKindGeoTransform) {
      Mat4 frame;
      if (!geo::tangentFrameOf(*n, geo::fieldOf<SFVec3d>(*n, "geoCenter", {0,0,0}), frame, projection))
        return Mat4::identity();
      // §25.3.10: ordinary Transform fields operate in the geoCenter tangent frame.
      return frame * transformMatrix(getVec(n, "translation"), getRot(n, "rotation"),
                                     getVec(n, "scale"), {0,0,0},
                                     getRot(n, "scaleOrientation")) * frame.inverse();
    }
    if (kind & kKindEspduTransform) {
      // §28.2.3: authored geoCoords place the entity's frame on the globe
      // (as GeoLocation); the Transform fields act within it.
      const SFVec3d coords = geo::fieldOf<SFVec3d>(*n, "geoCoords", {0, 0, 0});
      const Mat4 trs = transformMatrix(getVec(n, "translation"), getRot(n, "rotation"), getVec(n, "scale"),
                                       getVec(n, "center"), getRot(n, "scaleOrientation"));
      Mat4 frame;
      if ((coords.x != 0 || coords.y != 0 || coords.z != 0) && geo::tangentFrameOf(*n, coords, frame, projection))
        return frame * trs;
      return trs;
    }
    if (kind & kKindCollidable)
      // §37.3.1: translation and rotation place the collidable; no scale.
      return transformMatrix(getVec(n, "translation"), getRot(n, "rotation"), {1, 1, 1},
                             {0, 0, 0}, {0, 0, 1, 0});
    // HAnim joint limits are application hints (§26.3.3).
    return transformMatrix(getVec(n, "translation"), getRot(n, "rotation"),
                           getVec(n, "scale"), getVec(n, "center"),
                           getRot(n, "scaleOrientation"));
  }

  // Returns true for any node type that carries a full TRS frame
  // (translation/rotation/scale/center/scaleOrientation) and participates in
  // the transform hierarchy. Public so callers can share a single definition.
  // Billboard rotation is applied by the view-dependent path walkers.
  static bool isTransform(const X3DNode *n) { return hasNodeKind(n, kKindTransform); }

private:
  friend class X3DExecutionContext;

  void buildInitialIndex(const Scene &scene, const std::vector<SceneTreeEntry> *tree,
                         DirtyTracker *rebuilt = nullptr) {
    inlineScenes_ = scene.expandedInlineScenes;
    world_.clear(); children_.clear(); walked_.clear();
    nearestTransform_.clear(); directChildren_.clear(); refCount_.clear();
    roots_.clear(); lifetime_.clear();
    initialEdges_.clear();
    mountedEdges_.clear();
    ++structureRevision_;
    roots_.reserve(scene.rootNodes.size());
    if (tree) {
      initialEdges_.reserve(tree->size());
      nearestTransform_.reserve(tree->size());
      indexTree(*tree);
    } else {
      for (const auto &root : scene.rootNodes)
        if (root) {
          roots_.push_back(root.get());
          walk(root, /*parentNode=*/nullptr, /*parentTransform=*/nullptr, 0, rebuilt);
        }
    }
    ++revision_;
  }

  const X3DNode *parentOf(const X3DNode *n) const {
    auto it = world_.find(n);
    return it == world_.end() ? nullptr : it->second.parent;
  }

  static SFVec3f getVec(const X3DNode *n, const char *name) {
    for (const auto &f : n->fields())
      if (f.x3dName == name) {
        FieldRef<SFVec3f> v(*n, f);
        return v ? *v : SFVec3f{0, 0, 0};
      }
    return SFVec3f{0, 0, 0};
  }
  static SFRotation getRot(const X3DNode *n, const char *name) {
    for (const auto &f : n->fields())
      if (f.x3dName == name) {
        FieldRef<SFRotation> v(*n, f);
        return v ? *v : SFRotation{0, 0, 1, 0};
      }
    return SFRotation{0, 0, 1, 0};
  }

  // The transform-bearing node serving a containing node's children: the node
  // itself if Transform-bearing, else its nearest ancestor Transform (or null).
  const X3DNode *servingTransformOf(const X3DNode *p) const {
    if (!p) return nullptr;
    if (world_.count(p)) return p;
    auto it = nearestTransform_.find(p);
    return it == nearestTransform_.end() ? nullptr : it->second;
  }

  void indexTree(std::span<const SceneTreeEntry> tree) {
    // The captured preorder lets descendants inherit their frame directly.
    struct Frame { const X3DNode *node, *transform; };
    std::vector<Frame> path;
    const X3DNode *source = nullptr;
    auto *edges = &initialEdges_;
    for (const auto &[owner, parent, mount] : tree) {
      const auto *node = owner.get();
      if (source != mount) {
        source = mount;
        edges = mount ? &mountedEdges_[mount] : &initialEdges_;
      }
      edges->push_back({node, parent, owner});
      if (!parent) roots_.push_back(node);
      while (!path.empty() && path.back().node != parent) path.pop_back();
      const auto *ancestor = path.empty() ? servingTransformOf(parent) : path.back().transform;
      if (isTransform(node)) {
        registerEdge(owner, ancestor, /*unique=*/true);
        ancestor = node;
      } else if (ancestor) {
        nearestTransform_.emplace(node, ancestor);
      }
      path.push_back({node, ancestor});
    }
  }

  // Each mounted forest owns its compact edge list. Only its top-level
  // transforms can occur in a surviving transform's children.
  void removeMount(const X3DNode *mount) {
    const auto *ancestor = servingTransformOf(mount);
    if (auto edges = mountedEdges_.find(mount); edges != mountedEdges_.end()) {
      for (const auto &edge : edges->second) {
        if (world_.erase(edge.node)) children_.erase(edge.node);
        else nearestTransform_.erase(edge.node);
      }
      mountedEdges_.erase(edges);
      if (ancestor) {
        auto kids = children_.find(ancestor);
        if (kids != children_.end())
          std::erase_if(kids->second, [&](const auto *n) { return !world_.contains(n); });
      }
    }
    inlineScenes_.erase(inlineScenes_.find(mount));
    ++structureRevision_;
    ++revision_;
  }

  // Only a child-set diff needs the mutable, all-node adjacency tables.
  // Recreate them from the original edges, never from the already edited
  // fields. Even an expired child must still be present on the old side.
  void expandInitialEdges() {
    const auto expand = [&](const auto &edges) {
      for (const auto &[node, parent, owner] : edges) {
        walked_.insert(node);
        lifetime_.emplace(node, owner);
        if (parent) directChildren_.try_emplace(parent, 2).first->second.insert(node);
      }
    };
    std::size_t count = initialEdges_.size();
    for (const auto &[_, edges] : mountedEdges_) count += edges.size();
    lifetime_.reserve(count);
    walked_.reserve(count);
    expand(initialEdges_);
    for (const auto &[_, edges] : mountedEdges_) expand(edges);
    mountedEdges_.clear();
    std::vector<InitialEdge>().swap(initialEdges_);
  }

  // Record a Transform node's edge to `parentTransform`: canonical parent/world
  // on the first edge seen, and a children_ entry on every edge so a USE-shared
  // node under two parents is reachable via both (worldTransformUnder()).
  void registerEdge(const SFNode &owner, const X3DNode *parentTransform, bool unique = false) {
    const auto *n = owner.get();
    auto &placement = world_.try_emplace(n, parentTransform).first->second;
    placement.lifetime = owner;
    placement.local = localMatrix(n, geoProjection());
    if (placement.parent == parentTransform)
      placement.world = (parentTransform ? worldTransform(parentTransform) : Mat4::identity()) * placement.local;
    if (parentTransform) {
      auto &kids = children_[parentTransform];
      if (unique || std::find(kids.begin(), kids.end(), n) == kids.end()) kids.push_back(n);
    }
  }

  // Section 26.3.2 indexes these objects for lookup. Only their skeleton
  // placement supplies a spatial parent (including after field replacement).
  // reportsOnly fields (a pick sensor's pickedGeometry) name nodes placed
  // elsewhere; they never contain them.
  template<class F>
  void forEachSpatialChild(const X3DNode &node, F &&visit) const {
    const bool humanoid = node.nodeTypeName() == "HAnimHumanoid";
    forEachSceneChild(inlineScenes_, node, [&](const FieldInfo &field, const auto &child) {
      if (reportsOnly(field)) return;
      if (humanoid && (field.x3dName == "joints" || field.x3dName == "segments" ||
                       field.x3dName == "sites" || field.x3dName == "viewpoints")) return;
      visit(child);
    });
  }

  // DFS the scene graph over node-typed fields; index Transforms + seed worlds.
  // Descent stops at kMaxNestingDepth, like the extractor's walk, so a deep
  // graph (Inline chains, embedder-built scenes) cannot exhaust the stack.
  void walk(const std::shared_ptr<X3DNode> &node, const X3DNode *parentNode,
            const X3DNode *parentTransform, std::size_t depth = 0,
            DirtyTracker *rebuilt = nullptr) {
    const X3DNode *n = node.get();
    const bool first = lifetime_.insert_or_assign(n, node).second;
    const X3DNode *nextParent = parentTransform;
    if (isTransform(n)) {
      registerEdge(node, parentTransform);
      if (first && rebuilt) rebuilt->markDirty(n, DirtyWorldTransform);
      nextParent = n;
    } else if (parentTransform) {
      // Non-Transform node inherits the nearest ancestor Transform; used by
      // worldTransformAny() to compute the world matrix of any node without
      // needing to walk down from roots (which can find a non-Transform path).
      nearestTransform_.try_emplace(n, parentTransform); // first path wins, as world_ does
    }
    // Record the direct-parent edge (all node types) for structural diffing; a
    // USE-shared node reached via several parents counts each distinct edge.
    if ((!parentNode || directChildren_[parentNode].insert(n).second) && !first)
      ++refCount_.try_emplace(n, 1).first->second; // the first reference is implicit
    // Recurse each subtree once: a USE-shared node reachable by many paths must not
    // re-walk its subtree per path (multiplicative explosion / hang). world_ stays the
    // documented per-node (first-path) approximation; the extractor re-accumulates
    // per-path itself, so the render path is unaffected.
    if (depth >= kMaxNestingDepth || !walked_.insert(n).second) return;
    forEachSpatialChild(*n, [&](const std::shared_ptr<X3DNode> &c) {
      walk(c, n, nextParent, depth + 1, rebuilt);
    });
  }

  // Recompute world = parentWorld * local for `n`, then recurse its canonical
  // child Transforms. A USE-shared node reached via a NON-canonical parent edge
  // is left to worldTransformUnder()'s live resolution, so the canonical world
  // (first path) is never clobbered by another path.
  void recompute(const X3DNode *n, Placement &placement,
                 const Mat4 &parentWorld, DirtyTracker &dirty,
                 std::unordered_set<const X3DNode *> &visited, bool localDirty = false) {
    // In a flat index every root is distinct and there is no recursion.
    if (!children_.empty() && !visited.insert(n).second) return;
    auto live = placement.lifetime.lock();
    if (!live) return; // a dirty ancestor may precede the removing parent's diff
    // DirtyField too: a non-TRS field can still feed the local matrix (a geo
    // node's geoSystem) when the writer's classification did not say so.
    if (localDirty || (dirty.flags(n) & (DirtyLocalTransform | DirtyField)))
      placement.local = localMatrix(n, geoProjection());
    placement.world = parentWorld * placement.local;
    dirty.markDirty(n, DirtyWorldTransform);
    auto it = children_.find(n);
    if (it == children_.end()) return;
    for (const X3DNode *c : it->second) {
      auto child = world_.find(c);
      if (child != world_.end() && child->second.parent == n)
        recompute(c, child->second, placement.world, dirty, visited);
    }
  }

  // Remove one occurrence of `c` from children_[serving] (no-op if absent).
  void removeEdgeChild(const X3DNode *serving, const X3DNode *c) {
    auto it = children_.find(serving);
    if (it == children_.end()) return;
    auto &v = it->second;
    auto p = std::find(v.begin(), v.end(), c);
    if (p != v.end()) v.erase(p);
  }

  // Drop the parent edge g -> c. Erases c's whole subtree only when no other
  // indexed parent still reaches it (USE sharing).
  void dropEdge(const X3DNode *g, const X3DNode *c) {
    auto it = directChildren_.find(g);
    if (it == directChildren_.end() || !it->second.erase(c)) return;
    const X3DNode *serving = servingTransformOf(g);
    if (world_.count(c) && serving) removeEdgeChild(serving, c);
    auto rc = refCount_.find(c);
    if (rc != refCount_.end() && rc->second > 1) {
      --rc->second;
      sharedEdgeRemoved_ = true;
      return;
    }
    if (rc != refCount_.end()) refCount_.erase(rc);
    eraseSubtree(c, serving);
  }

  // Erase `c` (already detached from its parent edge) and every descendant edge
  // that loses its last reference. `parentServing` is the transform serving c's
  // siblings (inherited by non-Transform children).
  void eraseSubtree(const X3DNode *c, const X3DNode *parentServing) {
    // Removed children may already be destroyed. Classification comes from the
    // index, never from a virtual call through a cached raw pointer.
    const X3DNode *serving = world_.count(c) ? c : parentServing;
    auto it = directChildren_.find(c);
    if (it != directChildren_.end()) {
      std::vector<const X3DNode *> kids(it->second.begin(), it->second.end());
      directChildren_.erase(it);
      for (const X3DNode *k : kids) {
        auto rc = refCount_.find(k);
        if (rc != refCount_.end() && rc->second > 1) {
          --rc->second;
          sharedEdgeRemoved_ = true;
          continue;
        }
        if (rc != refCount_.end()) refCount_.erase(rc);
        if (world_.count(k) && serving) removeEdgeChild(serving, k);
        eraseSubtree(k, serving);
      }
    }
    world_.erase(c); children_.erase(c); lifetime_.erase(c);
    nearestTransform_.erase(c); walked_.erase(c); refCount_.erase(c);
  }

  // Re-walk only the direct children of grouping node `g` whose set changed: new
  // children are indexed (their whole subtree), removed children are dropped (if
  // no other parent still references them), and unchanged children are left
  // untouched. Returns true when the index changed.
  bool reindexChildren(const X3DNode *g, DirtyTracker &dirty) {
    if (!initialEdges_.empty()) expandInitialEdges();
    if (!walked_.count(g)) return false; // g is not part of the indexed graph
    auto live = lifetime_.at(g).lock();
    if (!live) return false; // removed earlier in the same batch of field writes
    std::unordered_set<const X3DNode *> now;
    auto oldIt = directChildren_.find(g);
    std::vector<const X3DNode *> removed;
    std::vector<SFNode> added;
    forEachSpatialChild(*g, [&](const SFNode &c) {
      if (now.insert(c.get()).second &&
          (oldIt == directChildren_.end() || !oldIt->second.contains(c.get()) ||
           lifetime_.at(c.get()).expired()))
        added.push_back(c);
    });
    if (oldIt != directChildren_.end())
      for (const X3DNode *c : oldIt->second)
        if (!now.count(c) || lifetime_.at(c).expired()) removed.push_back(c);
    if (removed.empty() && added.empty()) return false;

    const X3DNode *serving = servingTransformOf(g);
    for (const X3DNode *c : removed) dropEdge(g, c);
    for (const auto &c : added) {
      walk(c, g, serving);
      dirty.markDirty(c.get(), DirtyWorldTransform);
    }
    directChildren_[g] = std::move(now);
    return true;
  }

  const std::shared_ptr<const geo::GeoProjection> geoProjection_;

  struct InitialEdge {
    const X3DNode *node, *parent;
    std::weak_ptr<X3DNode> owner;
  };
  std::vector<InitialEdge> initialEdges_;
  std::unordered_map<const X3DNode *, std::vector<InitialEdge>> mountedEdges_;

  // Non-owning lifetime tokens: field replacement can destroy indexed nodes
  // before propagate gets a chance to remove their cached edges.
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> lifetime_;
  std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> children_;
  std::unordered_map<const X3DNode *, Placement> world_;
  std::unordered_set<const X3DNode *> walked_;   // subtrees already recursed (cycle/sharing guard)
  // For non-Transform nodes visited during walk: the nearest ancestor Transform
  // (NULL = no ancestor). Powers worldTransformAny() so non-Transform targets
  // (TransformSensor.targetObject, navigation pick results) resolve via the
  // Transform ancestor rather than the first reachable root-path.
  std::unordered_map<const X3DNode *, const X3DNode *> nearestTransform_;
  // Structural index for DirtyChildren re-walking: each containing node's direct
  // node children (any type) as last walked, plus a per-node count of the
  // distinct edges reaching it, including roots. A single reference is implicit.
  std::unordered_map<const X3DNode *, std::unordered_set<const X3DNode *>> directChildren_;
  std::unordered_map<const X3DNode *, std::size_t> refCount_;
  Scene::InlineScenes inlineScenes_;
  // Scene roots in authored order — anchors a deterministic shared-edge rebuild.
  std::vector<const X3DNode *> roots_;
  // A shared subtree lost an edge; its descendants may need new ancestor frames.
  bool sharedEdgeRemoved_ = false;
  std::uint64_t revision_ = 0;
  std::uint64_t structureRevision_ = 0;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TRANSFORM_SYSTEM_HPP
