// Ray picking: world-space AABB broad phase and local-space geometry tests.
// Accumulate transforms per path so shared nodes retain each placement.
#ifndef X3D_RUNTIME_PICK_SYSTEM_HPP
#define X3D_RUNTIME_PICK_SYSTEM_HPP

#include "Aabb.hpp"
#include "AvatarSweep.hpp"
#include "BoxTree.hpp"
#include "CollisionIndex.hpp"
#include "CoreTypes.hpp"
#include "DrawnRegion.hpp"
#include "LODSelection.hpp"
#include "FontMetrics.hpp"
#include "LayoutFrames.hpp"
#include "Mat4.hpp"
#include "MeshBudget.hpp"
#include "NurbsEval.hpp"
#include "PickMesh.hpp"
#include "RecursionLimits.hpp"
#include "RenderItemRefs.hpp"
#include "X3DScene.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

class BoundsSystem;
class DirtyTracker;
class TransformSystem;
namespace geo { class GeoProjection; }
namespace extract { struct MeshBuildOptions; }

// §35 layer selection for one pick. By default a pick tests every layer that is
// listed in LayerSet.order and pickable, visible or not (§35.4.2). `restrict` limits
// it to `layer` (null = layer 0): a layered host tests each layer with that
// layer's own camera ray, topmost first.
struct PickLayer {
  bool restrict = false;
  const X3DNode *layer = nullptr;
  const ForcedLodLevels *levels = nullptr; // indexed view, otherwise the canonical table
  // The picture the ray points into, if it is not that of the frames' camera
  // and surface, and the layer whose camera that is.
  const extract::Picture *picture = nullptr;
  const X3DNode *pictured = nullptr;
};

// Where the avatar looks from: an LOD collides with the level shown there.
struct CollisionViewer {
  SFVec3f position{0, 0, 0};
  SFVec3f up{0, 1, 0};
  const layout::FrameSource *frames = nullptr;
};

// The part of a ray that the ClipPlanes above a placement leave visible, as
// distances in units of its direction.
struct VisibleSpan {
  float from = 0, to = std::numeric_limits<float>::infinity();
};

struct PickResult {
  bool hit = false;
  // The layer the hit belongs to (null = layer 0).
  const X3DNode *layer = nullptr;
  X3DNode *node = nullptr;
  SFVec3f point{0,0,0};
  // From the ray's origin. Content with a projection of its own (DrawnRegion.hpp)
  // is hit along another ray: this is then where the given ray is as deep.
  float distance = 0.0f;
  // Root-to-hit path, world-space normal and texture coordinate at the hit.
  // Analytic primitives use §13 parameterization; meshes use barycentric interpolation.
  extract::PathKey path;
  SFVec3f normal{0,0,0};
  SFVec2f texCoord{0,0};
  // True if the pick walk hit maxVisits and stopped early — the result is a
  // partial best-so-far over a pathologically wide (acyclic "doubling DAG") scene.
  bool budgetExceeded = false;
  X3DNode *geometry = nullptr;
  // Triangle ordinal and weights in index-buffer order. Analytic and proxy
  // surfaces have no triangle.
  std::uint32_t triangleIndex = UINT32_MAX;
  SFVec3f barycentric{0,0,0};
};

class PickSystem {
public:
  using NurbsWeightMode = extract::nurbs::NurbsWeightMode;
  explicit PickSystem(std::shared_ptr<const geo::GeoProjection> projection = {},
                      NurbsWeightMode mode = NurbsWeightMode::Premultiplied);
  NurbsWeightMode nurbsWeightMode() const;
  void setForcedLodLevels(const ForcedLodLevels *levels);
  const geo::GeoProjection &geoProjection() const;
  void build(const Scene &scene);
  void setRoots(const Scene &scene); ///< keeps the meshes
  void refreshInlineScenes(const Scene &scene);

  // ≤ (cached) graph walks: reflective node visits during the last index
  // (re)enumeration. On an unchanged scene with a live TransformSystem this is
  // zero — the whole-graph walk has amortized away. Test hook.
  std::uint64_t lastIndexVisits() const;
  // Placements narrow-phase tested during the last pick: those whose box the
  // ray met no farther away than the closest hit.
  std::uint64_t lastCandidateTests() const;
  // Placements whose frame the last pick worked out: under a Billboard or a §36
  // layout, and particle systems.
  std::uint64_t lastLiveFrames() const;
  // Parts of the surface that something pickable is drawn in, and ClipPlanes in scope of it.
  std::size_t indexedRegions() const { return regions_.size(); }
  std::size_t indexedClipPlanes() const { return clips_.size(); }

  // The bound viewer pose threaded in by the caller (X3DExecutionContext::
  // pick) so Billboard nodes orient view-facing during the pick-path world
  // accumulation, matching the extractor's per-path billboard rotation. The
  // default camera is inert for non-billboard scenes; a scene with a Billboard
  // must pass the live viewer pose for the ray to resolve against the rotated
  // geometry.
  //
  // The pick runs over a PickSystem-owned, lazily maintained index of
  // geometry-bearing placements (one per path — DEF/USE instances each keep their
  // own entry + world AABB). It is rebuilt only when `ts`'s revision changes (a
  // structural re-index or a transform re-accumulation) or `maxVisits` changes;
  // world AABBs are refit only where the TransformSystem or BoundsSystem logs a
  // change. A BoxTree over them finds the ones the ray meets. What a Billboard
  // turns has a box there that holds it for every viewer, and particles have
  // the box of their system; the frame and exact box of either is resolved from
  // the path only when the ray meets that box. The frames of §36 layouts are
  // kept with the camera and surface they were worked out for. Lines and points
  // have a tree of their own, searched for what comes within a few pixels of
  // the ray (PickWidth); a pixel is measured with the camera and surface of
  // `frames`, at the distance from the ray's origin. Content that a ClipPlane cuts
  // away or that is drawn outside its region of the surface is not hit, and the
  // content of a Viewport node is met where it is drawn (DrawnRegion.hpp). Pass `ts` to enable the cache;
  // with `ts == nullptr` the index is rebuilt every call, with no lifetime coupling.
  // `unsettled` lists the transform writes `ts` has not propagated: they already
  // move what a Billboard turns and particles, and nothing else.
  PickResult pickClosest(const Ray &worldRay, const BoundsSystem &bounds,
                         const SFVec3f &cameraPos = {0, 0, 0},
                         const SFVec3f &cameraUp = {0, 1, 0},
                         std::size_t maxVisits = kMaxGraphWalkVisits,
                         const TransformSystem *ts = nullptr,
                         PickLayer layerSelect = {},
                         const layout::FrameSource *frames = nullptr,
                         std::span<const DirtyTracker *const> unsettled = {}) const;

  // Visit the nearest surface of each candidate placement. The visitor returns
  // the remaining distance limit (infinity to count every hit). Borrow the
  // indexed path separately so rejected hits and sizing calls need no copy.
  // Returns true if the placement walk ran out of visits.
  template<class Visit>
  bool visitHits(const Ray &worldRay, const BoundsSystem &bounds,
                 const SFVec3f &cameraPos, const SFVec3f &cameraUp, std::size_t maxVisits,
                 const TransformSystem *ts, PickLayer layerSelect,
                 const layout::FrameSource *frames, Visit visit,
                 std::span<const DirtyTracker *const> unsettled = {}) const {
    return visitHitsImpl(worldRay, bounds, cameraPos, cameraUp, maxVisits, ts,
                         layerSelect, frames, std::ref(visit), unsettled);
  }

  /// The world frame of a path's last node as the pick sees it: ancestor
  /// transforms, Billboard rotations and §36 layout frames for this viewer.
  Mat4 liveWorld(const extract::PathKey &path, const SFVec3f &cameraPos,
                 const SFVec3f &cameraUp, const layout::FrameSource *frames) const;

  /// Forget the tessellated pick meshes that read the `written` node (a
  /// geometry, its Coordinate/Normal/...), or all of them without one. A
  /// GeoOrigin, and a node that is no geometry source, also forget all. The
  /// context calls this from its field-write path, from markBoundsChanged and
  /// on node removal. A bounds change alone keeps them: moving one object must
  /// not re-tessellate the others.
  void invalidateMeshes(const X3DNode *written = nullptr) const;

  /// A field of `written` was written: forget what depends on it.
  void fieldWritten(const X3DNode *written) const;

  /**
   * @brief Source of the current particle surface of a §40 ParticleSystem in
   *        its local frame (null when none is pickable). Without a source,
   *        particle systems do not pick. After the particles change, call
   *        invalidateMeshes() with the system.
   */
  using ParticleSource = std::function<std::shared_ptr<const extract::MeshData>(const X3DNode *)>;
  void setParticleSource(ParticleSource source);
  /// Lay out Text with these glyphs, as the renderer and BoundsSystem do.
  void setFontMetrics(extract::FontMetrics metrics, extract::FontShaper shaper = {});
  /// Positions of all kept meshes (MeshBuildOptions::maxSceneVertices). Geometry
  /// that does not fit is hit on its box, and a pick that meets it sets
  /// budgetExceeded.
  void setMeshLimit(std::size_t positions);
  /// The current pickable particle surface of `system` (null when none).
  std::shared_ptr<const extract::MeshData> particleMesh(const X3DNode *system) const;

  /// The order of a node's children was written. Placement order breaks
  /// distance ties, and TransformSystem reports only which children there are.
  void invalidateOrder() const;

  // Accumulated world transform at `target` (product of ancestor Transform local
  // matrices). Identity if not found. Used for camera pose in viewMatrix.
  Mat4 worldOf(const X3DNode *target,
               std::vector<const X3DNode *> *ancestors = nullptr) const;
  /// worldOf for many nodes in one walk. A node that is not found is missing.
  /// `paths`, if given, holds every node that leads to a target.
  std::unordered_map<const X3DNode *, Mat4>
  worldsOf(std::span<X3DNode *const> targets, const std::unordered_set<const X3DNode *> *paths) const;

  /// Avatar collision query (ISO 19775-1 §23.4.2): the closest hit of a world
  /// ray within `maxDist` against the geometry the avatar collides with. Unlike
  /// picking it follows the Collision rules: a Collision with enabled FALSE
  /// removes its whole subtree (nested Collision nodes included); a Collision
  /// with a proxy collides through the proxy only, never its children; a Switch
  /// contributes only its chosen child, and an LOD the level displayed to
  /// `viewer`. Billboards are treated as plain groups. When `groups` is
  /// given it receives the enabled Collision nodes enclosing the hit, outermost
  /// first, so the caller can fire their isActive/collideTime. A supplied
  /// layer restricts traversal, with nullptr selecting the implicit layer.
  /// With `ts` the query searches an index of the collidable geometry;
  /// `unsettled` lists the field writes `ts` has not propagated. Without it, or
  /// while the hierarchy is being edited, the query walks the scene.
  PickResult castCollidable(const Ray &worldRay, float maxDist, const CollisionViewer &viewer,
                            std::vector<X3DNode *> *groups = nullptr,
                            std::size_t maxVisits = kMaxGraphWalkVisits,
                            std::optional<const X3DNode *> layer = std::nullopt,
                            const AvatarSweep *sweep = nullptr,
                            const TransformSystem *ts = nullptr,
                            std::span<const DirtyTracker *const> unsettled = {}) const;

  /// Local-frame narrow phase for one geometry node, as picking uses it: the
  /// entry parameter along `local` (which keeps the world ray's parameter when
  /// the direction is transformed without renormalizing), or nullopt. Lines and
  /// points are their bounding box here: how near counts as a hit depends on
  /// the camera.
  static std::optional<float> intersectGeometry(const X3DNode *geom,
                                                const geo::GeoProjection &projection,
                                                const Ray &local,
                                                NurbsWeightMode mode = NurbsWeightMode::Premultiplied);

  /// The same narrow phase, with the local-frame surface normal and the
  /// surface texture coordinate at the hit (see NarrowHit).
  static std::optional<NarrowHit> intersectGeometryHit(const X3DNode *geom,
                                                       const geo::GeoProjection &projection,
                                                       const Ray &local,
                                                       NurbsWeightMode mode = NurbsWeightMode::Premultiplied);

private:
  friend class X3DExecutionContext;
  using HitVisitor = std::function<float(PickResult &&, const extract::PathKey &, std::size_t)>;
  bool visitHitsImpl(const Ray &worldRay, const BoundsSystem &bounds,
                     const SFVec3f &cameraPos, const SFVec3f &cameraUp, std::size_t maxVisits,
                     const TransformSystem *ts, PickLayer layerSelect,
                     const layout::FrameSource *frames, const HitVisitor &visit,
                     std::span<const DirtyTracker *const> unsettled) const;

  static bool isSplats(const X3DNode *n);
  static bool isParticles(const X3DNode *n);
  static bool isVolume(const X3DNode *n);
  static bool isSelfPlaced(const X3DNode *n);

  // ISO/IEC 19775-1 §13 texture coordinates at the analytic primitive's local hit point.
  static constexpr float kPi = 3.14159265358979323846f;

  static float lonToS(float x, float z);
  static SFVec2f sphereTexCoord(const SFVec3f &p, float r);
  static SFVec2f boxTexCoord(const SFVec3f &p, const SFVec3f &half, SFVec3f &n);

  extract::MeshBuildOptions meshOptions() const;
  // The cached mesh of a geometry node, tessellated on first use. With `owner`
  // (see displacedCoordOwner), the surface its displacers give it.
  const PickMesh &meshOf(const X3DNode &geom, const X3DNode *owner = nullptr) const;
  const PickMesh &displacedMeshOf(const X3DNode &geom, const X3DNode &owner) const;
  // With `cache`, through its meshes and Text glyphs.
  static std::optional<NarrowHit> narrowPhase(const X3DNode *geom,
                                             const geo::GeoProjection &projection,
                                             const Ray &local, NurbsWeightMode mode,
                                             const PickSystem *cache = nullptr,
                                             const X3DNode *owner = nullptr);

  void trackSources(const X3DNode &geom, const X3DNode &read) const;
  // Whether to scan an IndexedFaceSet of `triangles` triangles for this pick,
  // rather than index it.
  bool scanInstead(const X3DNode &geom, std::size_t triangles) const;
  void forgetMesh(const X3DNode *geometry) const;

  // What decides where a placement is, besides the transforms above it.
  enum class Frame : unsigned char {
    Still,   // nothing
    Turning, // the viewer, through a Billboard, or the simulation of its particles
    Surface, // the camera and surface, through a §36 layout frame
  };

  static constexpr std::uint32_t kNone = UINT32_MAX;

  // Lazily-maintained index entry: one per geometry-bearing placement (per path).
  struct Placement {
    extract::PathKey path; // root→geometry-bearing node chain
    X3DNode *node = nullptr;
    const X3DNode *owner = nullptr; // whose displacers offset the geometry's points
    Mat4 worldM;           // cached, except for Turning
    Frame frame = Frame::Still;
    std::uint32_t surface = kNone; // Frame::Surface: in surfaces_
    std::uint32_t clip = kNone;    // the innermost ClipPlane in scope: in clips_
    std::uint32_t region = 0;      // in regions_, and its number in one of the trees there
    std::uint32_t slot = 0;
    bool thin = false;             // lines or points
  };

  // A ClipPlane in scope (§11.4.1): it cuts the siblings after it.
  struct ClipScope {
    std::shared_ptr<const extract::PathKey> parents; // root→the node it is a child of
    const X3DNode *plane = nullptr;
    std::uint32_t outer = kNone;
    std::size_t before = 0; // placements the walk found first
    Frame frame = Frame::Still;
  };
  struct ClipCuts;

  // The placements of one layer in §36 layout frames, and what the frames were
  // worked out for.
  struct SurfacePlacements {
    const X3DNode *layer = nullptr;
    std::vector<std::size_t> placements;
    bool turning = false; // a Billboard is on some path
    bool valid = false;
    extract::CameraDesc camera;
    layout::Surface surface;
    SFVec3f viewer, up;
  };

  // The boxes of some placements, numbered in DFS order.
  struct BoxSet {
    BoxTree tree;
    std::vector<Aabb> boxes; // until the walk is done
    std::vector<std::uint32_t> placements;
  };
  // The placements that share a part of the surface: those of a layer, or below
  // a node that can give its content another part. The pointer has one ray there.
  struct Region {
    std::uint32_t outer = kNone;
    const X3DNode *layer = nullptr;
    const X3DNode *node = nullptr; // it begins below this one
    bool isLayer = false;          // which is an entry of LayerSet.layers
    std::uint32_t end = 0;         // past the regions inside it, which follow it
    DrawnRegion drawn;             // while regionsValid_
    BoxSet solid, thin;            // thin: lines and points
    std::vector<PickWidth> widths; // of `thin`
    float pixels = 0;              // the widest of them
    bool empty() const { return solid.placements.empty() && thin.placements.empty(); }
  };

  // Where the walk that builds the index is.
  struct IndexWalk {
    WalkBudget budget;
    extract::PathKey path;
    struct Scope {
      std::uint32_t region = 0, clip = kNone;
    } scope;
  };
  void enumerate(const X3DNode *n, const Mat4 &worldM, Frame frame,
                 const BoundsSystem &bounds, IndexWalk &walk) const;
  // Put a ClipPlane that the walk has come to in scope.
  void enterClip(const X3DNode *n, Frame frame, IndexWalk &walk) const;
  std::uint32_t surfaceOf(const extract::PathKey &path) const;
  void setBox(std::size_t i, const Aabb &box) const;
  // The box of a placement that is no ParticleSystem, in its own frame.
  Aabb localBox(const Placement &p, const BoundsSystem &bounds) const;
  // Its world box, wherever its frame comes from.
  Aabb boxOf(const Placement &p, const BoundsSystem &bounds) const;
  Aabb surfaceBox(const Placement &p, const BoundsSystem &bounds) const;
  // Bring the layout frames of a layer up to date for this viewer.
  void refitSurface(SurfacePlacements &of, const BoundsSystem &bounds, const extract::CameraDesc &camera,
                    const layout::Surface &surface, const SFVec3f &cameraPos, const SFVec3f &cameraUp) const;
  void refitWidths() const;
  void refitRegions(int surfaceWidth, int surfaceHeight) const;
  PickWidth widthOf(const X3DNode &shape) const;
  Mat4 liveWorldM(const extract::PathKey &path, const SFVec3f &cameraPos,
                  const SFVec3f &cameraUp, const layout::FrameSource *frames = nullptr) const;
  Mat4 settledWorld(const extract::PathKey &path, const TransformSystem *ts) const;
  bool pathActive(const extract::PathKey &path, const SFVec3f &cameraPos,
                  const SFVec3f &cameraUp, const ForcedLodLevels *levels,
                  const layout::FrameSource *frames) const;
  void evaluate(const Ray &worldRay, const Placement &placement, const Mat4 &worldM,
                const SFVec3f &cameraPos, const SFVec3f &cameraUp,
                PickResult &hit, const ForcedLodLevels *levels,
                const layout::FrameSource *frames, const PickWidth *width,
                const RayReach &pixel, const VisibleSpan &visible) const;
  void rebuildIndex(const BoundsSystem &bounds, std::size_t maxVisits) const;
  // Refit placements_[first, last): all of them, or what the change logs name.
  void refitWorld(const BoundsSystem &bounds, bool boundsChanged,
                  const TransformSystem &ts, std::size_t first, std::size_t last) const;
  bool refitChanged(const BoundsSystem &bounds, const TransformSystem &ts) const;
  void refitAabbs(const BoundsSystem &bounds) const;
  // A world box around every place a Turning placement can take.
  Aabb reachBox(const Placement &p, const BoundsSystem &bounds) const;
  void refitUnsettled(const BoundsSystem &bounds,
                      std::span<const DirtyTracker *const> unsettled) const;
  static Mat4 transposeLinear(const Mat4 &inv);
  bool worldOfRec(const X3DNode *n, const Mat4 &worldM, const X3DNode *target, bool named,
                  Mat4 &out, std::unordered_set<const X3DNode *> &visited,
                  bool &incomplete, std::size_t depth = 0,
                  std::vector<const X3DNode *> *ancestors = nullptr) const;

  struct WorldSearch;
  bool worldsOfRec(const X3DNode *n, const Mat4 &worldM, WorldSearch &search, std::size_t depth) const;

  struct CollisionSurfaceHit {
    SFVec3f point;
    float distance;
    SFVec3f normal{};
    SFVec2f texCoord{};
  };

  std::optional<CollisionSurfaceHit> measureAvatarSurface(
      const extract::PathKey &path, const Mat4 &world, const Ray &ray, const AvatarSweep *sweep) const;
  std::optional<AvatarSurfaceHit> sweepGeometry(const AvatarSweep &sweep,
                                                const X3DNode &geometry,
                                                const X3DNode *owner,
                                                const Mat4 &world) const;
  /// Is the end of `path` in the levels its LODs display to the viewer?
  bool shownTo(const CollisionViewer &viewer, const extract::PathKey &path) const {
    return pathActive(path, viewer.position, viewer.up, forcedLodLevels_, viewer.frames);
  }
  PickResult castIndexed(const Ray &worldRay, float maxDist, const CollisionViewer &viewer,
                         std::vector<X3DNode *> &groups,
                         std::optional<const X3DNode *> layer, const AvatarSweep *sweep) const;
  void collideWalk(const X3DNode *n, const Mat4 &worldM, const Ray &worldRay,
                   float maxDist, const CollisionViewer &viewer,
                   std::vector<const X3DNode *> &path,
                   std::vector<X3DNode *> &enclosing, WalkBudget &budget,
                   PickResult &best, std::vector<X3DNode *> &bestGroups,
                   const AvatarSweep *sweep) const;

  template <class F>
  void forEachChild(const X3DNode *n, F &&f) const;

  const std::shared_ptr<const geo::GeoProjection> geoProjection_;
  const NurbsWeightMode nurbsWeightMode_;
  const ForcedLodLevels *forcedLodLevels_ = nullptr;
  Scene::InlineScenes inlineScenes_;
  std::vector<X3DNode *> roots_;

  // Lazily-maintained pick index (see pickClosest). Mutable so the const pick can
  // refresh it on demand. placements_ is in DFS order, which breaks distance
  // ties. Keyed on the TransformSystem + BoundsSystem revisions.
  mutable std::vector<Placement> placements_;
  mutable std::vector<Region> regions_; // an outer one comes first
  mutable std::vector<ClipScope> clips_;
  mutable bool regionsValid_ = false; // for this surface
  mutable int regionsWidth_ = 0, regionsHeight_ = 0;
  mutable bool widthsValid_ = false;
  mutable std::vector<SurfacePlacements> surfaces_;
  mutable std::vector<std::size_t> surfaceMoved_; // to work out again
  mutable std::vector<std::size_t> particles_;
  mutable std::vector<std::size_t> displaced_; // the placements with an owner
  mutable std::vector<std::size_t> unsettledBoxes_; // hold writes not yet propagated
  mutable bool displacedMoved_ = false;
  mutable bool particlesMoved_ = true, hasLive_ = false; // some frame is not Still
  // The placements under one placement of a transform node are a contiguous
  // range; a DEF/USE node has several.
  mutable std::unordered_map<const X3DNode *, std::vector<std::pair<std::size_t, std::size_t>>>
      movedBy_;
  mutable std::unordered_map<const X3DNode *, std::vector<std::size_t>> placementsOf_;
  mutable bool indexValid_ = false;
  mutable std::uint64_t cachedTransformRev_ = 0;
  mutable std::uint64_t cachedStructureRev_ = 0;
  void clearMeshes() const;
  // See meshOf() and invalidateMeshes(). meshReaders_ names the geometry nodes
  // by what they read, those of dropped meshes included.
  // Geometry nodes with equal content (PROTO instances, Inline copies) share a
  // mesh. `content` is a copy of the first one outside the scene, so writes and removals
  // never reach it; null when the geometry cannot share.
  struct SharedMesh {
    PickMesh mesh;
    std::shared_ptr<X3DNode> content;
    std::size_t hash = 0;
    extract::MeshBudget::Charge charge;
  };
  mutable extract::MeshBudget meshBudget_; // outlives the meshes below
  std::size_t meshLimit_ = extract::MeshBuildOptions{}.maxSceneVertices;
  mutable bool meshDropped_ = false; // the pick in progress met one left out
  mutable std::unordered_map<const X3DNode *, std::shared_ptr<const SharedMesh>> meshCache_;
  // The displaced meshes of a geometry, by owner.
  mutable std::unordered_map<const X3DNode *,
                             std::unordered_map<const X3DNode *, std::shared_ptr<const SharedMesh>>>
      displacedMeshes_;
  // The meshes above that can be shared, by content hash.
  mutable std::unordered_multimap<std::size_t, std::weak_ptr<const SharedMesh>> meshesByContent_;
  mutable std::unordered_map<const X3DNode *, std::unordered_set<const X3DNode *>> meshReaders_;
  mutable std::unordered_set<const X3DNode *> scanned_; // triangle lists picked once unindexed
  mutable std::unordered_set<const X3DNode *> untrackedMeshes_; // they read too many nodes
  extract::FontMetrics fontMetrics_;
  extract::FontShaper fontShaper_;
  ParticleSource particleSource_;
  mutable std::uint64_t cachedBoundsRev_ = 0;
  mutable std::size_t cachedMaxVisits_ = 0;
  mutable bool budgetTripped_ = false;
  mutable CollisionIndex collidables_;
  mutable std::uint64_t lastIndexVisits_ = 0;
  mutable std::uint64_t lastCandidateTests_ = 0;
  mutable std::uint64_t lastLiveFrames_ = 0;
};

} // namespace x3d::runtime
#endif
