// Incremental world-transform propagation with structural re-indexing of changed
// grouping nodes. Cached transforms use the first path to a shared node; per-path
// walkers accumulate their own matrices. Billboard rotation is view-dependent.
#ifndef X3D_RUNTIME_TRANSFORM_SYSTEM_HPP
#define X3D_RUNTIME_TRANSFORM_SYSTEM_HPP

#include "ChangeLog.hpp"
#include "CoreTypes.hpp"
#include "Mat4.hpp"
#include "X3DScene.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

class DirtyTracker;
namespace geo { class GeoProjection; }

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
    std::uint64_t lastPropagation = 0;
  };

public:
  explicit TransformSystem(std::shared_ptr<const geo::GeoProjection> projection = {});

  /// Fixed for this index's lifetime, including dirty and live transform reads.
  const geo::GeoProjection &geoProjection() const { return *geoProjection_; }

  /// Process-wide diagnostic count of localMatrix() recompositions.
  /// Independent owner-thread worlds may contribute concurrently. Relaxed
  /// ordering counts work without synchronizing scene state.
  static std::atomic<std::uint64_t> localMatrixCalls_;
  static std::uint64_t localMatrixCallCount();

  /// Build the Transform hierarchy index + initial world transforms from a Scene.
  void buildIndex(const Scene &scene);

  /// Follow a change of the scene's root nodes: `arrived` and `departed` are
  /// the new and the former ones, and `added` holds every node new to the scene.
  /// False when only buildIndex() can: a node below one of those roots also has
  /// another place.
  bool editRoots(const Scene &scene, std::span<const SFNode> arrived,
                 const std::unordered_set<const X3DNode *> &departed, std::span<const SFNode> added);
  bool indexes(const X3DNode *n) const;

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

  /// The rotations of `n`'s ancestors (and `n`'s own, for a Transform) along
  /// the same path, without their translations and scales: the orientation a
  /// background takes (§24.2.1). Not the rotation left in worldTransformAny(),
  /// which a non-uniform scale above a rotation skews.
  Mat4 worldRotationAny(const X3DNode *n) const;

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

  /// The nodes propagate() saw a local transform written on, by the revision
  /// that write is part of.
  const ChangeLog &movedNodes() const { return moved_; }

  /// The local matrix propagate() last computed for an indexed transform-
  /// bearing node, or nullptr. Cheaper than localMatrix(): no field reflection.
  const Mat4 *cachedLocal(const X3DNode *n) const;

  /// The indexed geographic frames relative to this GeoOrigin (§25.2.3). A
  /// write to it changes their local matrices.
  std::vector<const X3DNode *> framesOf(const X3DNode *geoOrigin) const;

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
  static Mat4 localMatrix(const X3DNode *n, const geo::GeoProjection &projection);

  // The same for a node whose scale has a zero component, with each zero taken
  // as 1. nullopt when no component is zero, and for a geographic frame.
  static std::optional<Mat4> grownMatrix(const X3DNode *n);

  // The rotation a transform-bearing node applies: its rotation field, within
  // its geographic frame if it has one. Scale and translation are left out.
  static Mat4 localRotation(const X3DNode *n, const geo::GeoProjection &projection);

  // Returns true for any node type that carries a full TRS frame
  // (translation/rotation/scale/center/scaleOrientation) and participates in
  // the transform hierarchy. Public so callers can share a single definition.
  // Billboard rotation is applied by the view-dependent path walkers.
  static bool isTransform(const X3DNode *n);

private:
  friend class X3DExecutionContext;

  void buildInitialIndex(const Scene &scene, const std::vector<SceneTreeEntry> *tree,
                         DirtyTracker *rebuilt = nullptr);
  const X3DNode *parentOf(const X3DNode *n) const;
  const X3DNode *servingTransformOf(const X3DNode *p) const;
  void indexTree(std::span<const SceneTreeEntry> tree);
  void removeMount(const X3DNode *mount);
  void expandInitialEdges();
  void registerEdge(const SFNode &owner, const X3DNode *parentTransform, bool unique = false);
  template<class F>
  void forEachSpatialChild(const X3DNode &node, F &&visit) const;
  void walk(const std::shared_ptr<X3DNode> &node, const X3DNode *parentNode,
            const X3DNode *parentTransform, std::size_t depth = 0,
            DirtyTracker *rebuilt = nullptr, bool named = false);
  void walkNamed(DirtyTracker *rebuilt);
  void recompute(const X3DNode *n, Placement &placement,
                 const Mat4 &parentWorld, DirtyTracker &dirty, bool localDirty = false);
  void removeEdgeChild(const X3DNode *serving, const X3DNode *c);
  void dropEdge(const X3DNode *g, const X3DNode *c);
  void eraseSubtree(const X3DNode *c, const X3DNode *parentServing);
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
  // The children in field order, for a node whose child list was edited once:
  // its next edit compares lists instead of looking up every child.
  struct ListedChild {
    const X3DNode *node;
    std::weak_ptr<X3DNode> lifetime;
  };
  std::unordered_map<const X3DNode *, std::vector<ListedChild>> listedChildren_;
  // Edges a walk met that only name their node, walked last; and the nodes no
  // other edge has reached.
  struct NamedEdge {
    std::shared_ptr<X3DNode> node;
    const X3DNode *parent, *transform;
    std::size_t depth;
  };
  std::vector<NamedEdge> namedEdges_;
  std::unordered_set<const X3DNode *> namedOnly_;
  Scene::InlineScenes inlineScenes_;
  // Scene roots in authored order — anchors a deterministic shared-edge rebuild.
  std::vector<const X3DNode *> roots_;
  // A shared subtree lost an edge; its descendants may need new ancestor frames.
  // The second list holds nodes that did so while a subtree was erased: they
  // matter only if one is still indexed when all removals are done.
  bool sharedEdgeRemoved_ = false;
  std::vector<const X3DNode *> keptBySharing_;
  std::uint64_t propagation_ = 0;
  std::uint64_t revision_ = 0;
  std::uint64_t structureRevision_ = 0;
  ChangeLog moved_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TRANSFORM_SYSTEM_HPP
