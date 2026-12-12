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
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <atomic>
#include <cfenv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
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
  void buildIndex(const Scene &scene);
  /// First-path world matrix. A Transform node gets its own; any other indexed
  /// node inherits its nearest Transform ancestor's (a sensor, LOD or Shape
  /// under a scaled Transform is scaled with it). Identity if not indexed.
  Mat4 worldTransform(const X3DNode *n) const;

  /// Unindexed nodes return identity; others inherit their nearest Transform ancestor.
  /// Read live local matrices along the parent index so mid-tick writes are visible.
  /// This avoids selecting a non-Transform reference path for TransformSensor targets.
  /// With `dirty`, a non-geo Transform that `dirty` does not mark as written
  /// since the last propagate() reuses its cached local matrix (TRS writes
  /// always mark DirtyLocalTransform); geo frames also read a GeoOrigin and
  /// always recompute.
  Mat4 worldTransformAny(const X3DNode *n, const DirtyTracker *dirty = nullptr) const;

  /// World matrix of Transform node `n` as reached through the parent edge
  /// `parent` (a transform-bearing node, or nullptr for a root placement). A
  /// DEF/USE node shared under two parents has a distinct world matrix per
  /// parent; this resolves the one for `parent` live as `worldTransform(parent)
  /// * localMatrix(n, geoProjection())`. Returns identity when
  /// `parent` is not an indexed parent edge of `n`. For `n`'s canonical (first)
  /// parent it equals `worldTransform(n)`.
  Mat4 worldTransformUnder(const X3DNode *parent, const X3DNode *n) const;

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
  const Mat4 *cachedLocal(const X3DNode *n) const;

  /// Raw scene root pointers captured by buildIndex — used by view-dependent
  /// reachability (a node is in the active hierarchy iff some active root->node
  /// path reaches it). Borrowed; valid while the owning Scene lives.
  const std::vector<const X3DNode *> &sceneRoots() const { return roots_; }

  /// Recompute world transforms for every dirtied subtree (marking each
  /// recomputed node DirtyWorldTransform), then structurally re-index any
  /// grouping node whose child set changed (DirtyChildren). Only subtrees under
  /// a dirtied local transform, or whose direct-child membership changed, are
  /// revisited.
  void propagate(DirtyTracker &dirty);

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
                         DirtyTracker *rebuilt = nullptr);

  const X3DNode *parentOf(const X3DNode *n) const;

  static SFVec3f getVec(const X3DNode *n, const char *name);
  static SFRotation getRot(const X3DNode *n, const char *name);

  // The transform-bearing node serving a containing node's children: the node
  // itself if Transform-bearing, else its nearest ancestor Transform (or null).
  const X3DNode *servingTransformOf(const X3DNode *p) const;

  void indexTree(std::span<const SceneTreeEntry> tree);

  // Each mounted forest owns its compact edge list. Only its top-level
  // transforms can occur in a surviving transform's children.
  void removeMount(const X3DNode *mount);

  // Only a child-set diff needs the mutable, all-node adjacency tables.
  // Recreate them from the original edges, never from the already edited
  // fields. Even an expired child must still be present on the old side.
  void expandInitialEdges();

  // Record a Transform node's edge to `parentTransform`: canonical parent/world
  // on the first edge seen, and a children_ entry on every edge so a USE-shared
  // node under two parents is reachable via both (worldTransformUnder()).
  void registerEdge(const SFNode &owner, const X3DNode *parentTransform, bool unique = false);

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
            DirtyTracker *rebuilt = nullptr);

  // Recompute world = parentWorld * local for `n`, then recurse its canonical
  // child Transforms. A USE-shared node reached via a NON-canonical parent edge
  // is left to worldTransformUnder()'s live resolution, so the canonical world
  // (first path) is never clobbered by another path.
  void recompute(const X3DNode *n, Placement &placement,
                 const Mat4 &parentWorld, DirtyTracker &dirty,
                 std::unordered_set<const X3DNode *> &visited, bool localDirty = false);

  // Remove one occurrence of `c` from children_[serving] (no-op if absent).
  void removeEdgeChild(const X3DNode *serving, const X3DNode *c);

  // Drop the parent edge g -> c. Erases c's whole subtree only when no other
  // indexed parent still reaches it (USE sharing).
  void dropEdge(const X3DNode *g, const X3DNode *c);

  // Erase `c` (already detached from its parent edge) and every descendant edge
  // that loses its last reference. `parentServing` is the transform serving c's
  // siblings (inherited by non-Transform children).
  void eraseSubtree(const X3DNode *c, const X3DNode *parentServing);

  // Re-walk only the direct children of grouping node `g` whose set changed: new
  // children are indexed (their whole subtree), removed children are dropped (if
  // no other parent still references them), and unchanged children are left
  // untouched. Returns true when the index changed.
  bool reindexChildren(const X3DNode *g, DirtyTracker &dirty);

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
