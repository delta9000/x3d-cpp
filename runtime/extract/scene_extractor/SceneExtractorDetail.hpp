// Walk state and caches owned by a single SceneExtractor.
#ifndef X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_DETAIL_HPP
#define X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_DETAIL_HPP

#include "SceneExtractor.hpp"
#include "GeometryFields.hpp"
#include "LightSystem.hpp"
#include "LODSelection.hpp"
#include "RecursionLimits.hpp"
#include "RenderedTextureScope.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/Contour2D.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/NurbsCurve.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>

namespace x3d::nodes { class Transform; }

namespace x3d::runtime::extract {

struct TextureCoordinateBake;
class LocalFogSystem;

struct Frustum;

struct SceneExtractor::Impl {
  Impl(const X3DExecutionContext &ctx, const Scene &scene, MeshBuildOptions &&meshOptions,
       TextureResolver &&textureResolver, TextureResolverWithBase &&textureResolverWithBase,
       std::string &&baseUrl, ResourceResolver &&resourceResolver);

  RenderDelta fullSnapshot();
  bool budgetExceeded() const;
  std::shared_ptr<const LightFrame> lightFrame();
  std::vector<LightDesc> lights(const X3DNode *renderedTexture) const;
  std::vector<ProjectorDesc> projectors();
  std::vector<EnvironmentLightDesc> environmentLights();
  std::vector<RenderedTextureDesc> renderedTextures() const;
  std::vector<GeneratedCubeMapDesc> generatedCubeMaps();
  CameraDesc renderedCamera(const X3DNode *texture) const;
  std::vector<BoundingBoxDisplayDesc> boundingBoxDisplays() const;

  using ExternalGeometryStatus = ExternalGeometryResult::Status;
  struct ExternalGeometryAnswer {
    ExternalGeometryStatus status = ExternalGeometryStatus::Pending;
    RenderItemId firstItem = 0; // Used for Ready answers.
  };
  using ExternalGeometryAnswers = std::unordered_map<const X3DNode *, ExternalGeometryAnswer>;

  // Selection-only walks keep path identities and immutable mesh payloads.
  RenderDelta snapshot(bool retainPaths);

  // `truncated` for the walk that produced `d`; checks the caller budget first.
  RenderDelta finished(RenderDelta d);

  RenderDelta deltaWalk(std::optional<std::size_t> view);

  // Dirty lists from successive animation ticks often contain the same nodes
  // in the same positions. A slot hit avoids looking up that node in every
  // reverse index. Keys are checked even when only the dirty order changes.
  struct DeltaSource {
    const X3DNode *node = nullptr;
    const nodes::Transform *plain = nullptr;
    unsigned replacementFlags = 0;
    unsigned transformFlags = 0;
    RenderItemId singlePlacement = kInvalidRenderItemId;
    bool geometry = false, material = false, localFrame = false, geoOrigin = false;
  };
  std::vector<DeltaSource> deltaSources_;
  std::vector<unsigned> dirtyFlags_;
  void classifyDeltaSources(const std::vector<const X3DNode *> &nodes);

  // Indexed by RenderItemId. Null entries use the stored placement path.
  std::vector<const X3DNode *> worldSources_;
  std::optional<std::uint64_t> worldSourcesRevision_;
  void indexWorldSources();

  // Recompute the navigation layer's Background value and advance
  // backgroundRevision_ when it differs from the last published one. Returns the
  // current revision.
  std::uint64_t refreshBackground() const;

  BackgroundDesc computeBackground(const X3DNode *layer) const;

  // The value of Background/TextureBackground `b` (null: none) whose world
  // transform is `world`.
  BackgroundDesc backgroundOf(const X3DNode *b, Mat4 world) const;

  // The first node in RenderedTexture `texture`'s scene (depth first, document
  // order, not entering nested RenderedTexture scenes) that `match` accepts,
  // as the path texture..node; nullopt when none does.
  template <class Match>
  std::optional<PathKey> findInRenderedScene(const X3DNode *texture, Match match) const {
    PathKey path{texture};
    std::size_t visits = 0;
    auto visit = [&](auto &&self, const X3DNode *n) -> bool {
      if (!n || path.size() >= kMaxNestingDepth || ++visits > kMaxGraphWalkVisits) return false;
      if (std::find(path.begin(), path.end(), n) != path.end()) return false;
      path.push_back(n);
      if (match(*n)) return true;
      bool found = false;
      forEachChildNode(*n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
        if (!found && !rendered::isSceneField(*n, f)) found = self(self, c.get());
      });
      if (!found) path.pop_back();
      return found;
    };
    for (const auto &child : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
             *texture, "children", {}))
      if (visit(visit, child.get())) return path;
    return std::nullopt;
  }

  // The frame a node on `path` sits in: its ancestors' Transform matrices.
  Mat4 frameAlong(const PathKey &path) const;

  // A LightSystem whose RenderedTexture scenes are seen by their own cameras.
  LightSystem lightSystem() const;
  LocalFogSystem localFogSystem() const;

  // The value of Fog `n` (null: none) whose world transform is `world`.
  FogDesc fogOf(const X3DNode *n, const Mat4 &world) const;

  FogDesc currentFog(const X3DNode *layer) const;

  // Flag `value` changed against the last value handed out from `last`
  // (CameraDesc / FogDesc), and remember it.
  static CameraDesc handOut(CameraDesc value, std::optional<CameraDesc> &last);
  static FogDesc handOut(FogDesc value, std::optional<FogDesc> &last);
  static BackgroundDesc handOut(BackgroundDesc value, std::optional<BackgroundDesc> &last);

  void configureTextureRefresh() const;
  void updateLiveGeometry(const RenderDelta &delta);

  // The scene's LayerSet (§35.4.2: a root node), or null.
  const X3DNode *rootLayerSet() const;

  static bool layerSetOrderLists(const X3DNode &set, int ordinal);

  // A Viewport node's clipBoundary as fractions of its enclosing region.
  static ViewportFractions viewportFractionsOf(const X3DNode &viewport);
  // The surface fractions a LayoutLayer's Layout clips its content to inside
  // `region` (§36.4.3); the full surface when it has no Layout.
  ViewportFractions layoutLayerClip(const X3DNode &layer, const ViewportFractions &region) const;

  // Layer ordinal and composed viewport of a placement, read from its path:
  // a LayerSet followed by one of its `layers` sets the ordinal; each `viewport`
  // slot (X3DLayerNode, LayoutGroup) and each Viewport grouping node on the
  // path nests its clipBoundary inside the region so far. The viewport nodes
  // become item-state dependencies: a clipBoundary edit replaces the baseline.
  static int layerOrdinalOf(const PathKey &path);
  void assignLayerScope(RenderItem &rec, const PathKey &path);

  void refreshSelection(RenderDelta &delta);
  // Structural edits supply one child range per verified path (empty on
  // unload). A selection change takes the current choice at each path.
  using ChildRange = std::span<const SFNode>;
  bool refreshSelectionScoped(RenderDelta &delta, std::vector<PathKey> changed,
                              std::span<const ChildRange> children = {});
  std::optional<ChildRange> structuralChildren(const PathKey &path) const;
  bool refreshStructureScoped(RenderDelta &delta);
  void forgetInlineNodes();

  // The base URL recorded for `n` (Scene::nodeBaseUrls), else the configured
  // base. nodeBaseUrls is keyed by ownership, so a raw pointer needs a scan;
  // memoize the last answer until the scene topology changes (which is how
  // nodes and their base entries come and go) so background() stays O(1).
  const std::string &baseUrlOf(const X3DNode *n) const;

  // Re-collect the rendered light list and the dependencies that decide when
  // to collect it again; snapshotLights() indices are left as they are.
  // `visits` receives how many nodes the walk entered.
  std::vector<LightDesc> collectTrackedLights(std::size_t &visits);
  // Retake census_ when forced or when the scene topology revision moved.
  void refreshCensus(bool force);

  // An LOD the geometry walk also selects is compared by selectionPlacements_.
  void dropCoveredLightSelections();

  RenderDelta replacementSnapshot(ReplacementReason reason);

  using DepMap = std::unordered_map<const X3DNode *, std::vector<RenderItemId>>;
  struct GeometryChange {
    std::unordered_set<RenderItemId> items;
    std::unordered_set<const X3DNode *> sources;
  };

  void appendAtlasInvalidations(
      std::unordered_map<const X3DNode *, GeometryChange> &changes);

  // invalidateText(): every placed Text, and every Text that drew no glyph.
  void appendTextInvalidation(std::unordered_map<const X3DNode *, GeometryChange> &changes);

  // Drop skin bindings and per-node hand-out state whose key left the scene;
  // the next hand-out for that key reports changed. A null key (the root
  // layer) is always kept. skinVersions_ stays: a counter carried over to a
  // reused address only moves forward, which still reads as a change.
  void pruneDeadNodeKeys();

  std::shared_ptr<const hanim::SkinBinding> skinBinding(const X3DNode *humanoid);

  void registerSkinDeps(const X3DNode *humanoid);

  std::unordered_set<const X3DNode *> syncSkinChanges();

  static const std::vector<RenderItemId> &depsOf(const DepMap &m,
                                                 const X3DNode *n);

  // Per-path composition shares local frames even when the same node has
  // several world matrices under USE. A Billboard also needs the tracked view.
  struct LocalXf {
    bool isXform;
    bool isBillboard;
    bool valid = false;
    SFVec3f billboardAxis;
    Mat4 local;
  };
  using LocalXfCache = std::unordered_map<const X3DNode *, LocalXf>;
  // Keep the storage for edited local frames and refill them on first use.
  // Every snapshot clears the cache because node addresses can be reused.
  LocalXfCache deltaLocalXf_;

  // The eye and up vectors are fixed for one extraction pass, but every
  // context query recomputes the bound viewpoint's world pose with a scene
  // walk. Hold them for the pass: per-Switch/LOD/Billboard queries otherwise
  // make a static tick O(selections x scene nodes). Outside a pass (camera(),
  // lights()) the context is read directly.
  struct ViewScope {
    const Impl &self;
    explicit ViewScope(const Impl &s);
    ~ViewScope();
    ViewScope(const ViewScope &) = delete;
    ViewScope &operator=(const ViewScope &) = delete;
  };
  // §35: each layer is seen by its own viewer. One pass reads each layer's
  // eye/up once (memoized per layer while a ViewScope is open).
  const std::pair<SFVec3f, SFVec3f> &passView(const X3DNode *layer) const;
  // The viewer of a layer (null = layer 0) or of a RenderedTexture's scene.
  std::pair<SFVec3f, SFVec3f> viewOf(const X3DNode *scope) const;
  // The navigation layer's viewer (lights, projectors and other scene-wide reads).
  SFVec3f eyeWorld() const;
  SFVec3f upWorld() const;
  SFVec3f eyeWorld(const X3DNode *layer) const;
  SFVec3f upWorld(const X3DNode *layer) const;
  // The viewer of the RenderedTexture scene or layer a root..node path is in.
  static const X3DNode *viewScopeOf(const PathKey &path);
  SFVec3f eyeWorld(const PathKey &path) const;
  SFVec3f upWorld(const PathKey &path) const;
  mutable int viewScopes_ = 0;
  // Keep the last feed's eye for associated light and placement queries.
  std::optional<std::size_t> viewIndex_;
  std::optional<ViewEye> selectedEye_;
  layout::Surface selectedSurface_;
  bool selectView(std::optional<std::size_t> index);
  mutable std::unordered_map<const X3DNode *, std::pair<SFVec3f, SFVec3f>> viewMemo_;

  // Per-layer visibility-limit inputs (§23.4.4 with §35 per-layer viewers).
  struct VisibilityInputs {
    struct View {
      float limit = 0; // nonpositive => unlimited
      SFVec3f eye{}, up{};
      bool operator==(const View &) const = default;
    };
    std::vector<std::pair<const X3DNode *, View>> layers;
    const View &of(const X3DNode *layer) const;
    bool anyLimit() const;
    bool operator==(const VisibilityInputs &) const = default;
  };

  VisibilityInputs currentVisibilityInputs() const;

  static bool isBeyondVisibilityLimit(const Mat4 &world, const VisibilityInputs &inputs,
                                      const PathKey &path);

  bool visibilityHintsChanged(const VisibilityInputs &inputs, LocalXfCache &cache);

  // A hint flips only when the eye has travelled at least the item's distance
  // from the limit sphere, so head motion retests only the items it could
  // have carried across. One min-heap of (travel at which to retest, item)
  // per layer; view-dependent placements are retested on every eye change.
  struct VisibilityWatch {
    struct Layer {
      const X3DNode *node = nullptr;
      float limit = 0;
      SFVec3f eye{};
      double travel = 0;
      std::vector<std::pair<double, RenderItemId>> due;
    };
    bool valid = false;
    std::uint64_t liveEpoch = 0;
    std::vector<Layer> layers;

    bool covers(const VisibilityInputs &inputs, std::uint64_t epoch) const;
    void restart(const VisibilityInputs &inputs, std::uint64_t epoch);
    void watch(const PathKey &path, const Mat4 &world, RenderItemId id);
  };

  const LocalXf &localXfOf(const X3DNode *n, LocalXfCache &cache) const;

  Mat4 worldAlongPath(const PathKey &path, LocalXfCache &cache) const;

  void reaccumulateWorld(RenderItemId id, LocalXfCache &cache);

  bool hasExternalGeometryResolver() const;

  ExternalGeometryResult resolveExternalGeometry(const X3DNode *geom);

  // Counts remain per placement and include refusals during refresh.
  void countGeometryRefusal(const X3DNode *geom, ExternalGeometryStatus status);

  void refreshGeometries(const std::unordered_map<const X3DNode *, GeometryChange> &changes,
                         RenderDelta &delta, LocalXfCache &localXf);
  void refreshGeometry(const X3DNode *geom, const GeometryChange &change,
                       RenderDelta &delta, LocalXfCache &localXf);

  // §31.2.2.3: the Appearance's selected shader program, or nullopt for the
  // fixed-function path. Memoized per Appearance for one walk/delta: a shared
  // Appearance is selected (and validated) once, not once per placement.
  std::optional<ShaderProgramDesc> shaderFor(const X3DNode *appearance);

  void rememberPendingMaterial(RenderItemId id);

  // Re-read the MaterialDesc for an item from its Shape's Appearance. The Shape
  // is the LAST node on the stored PathKey (emission is anchored on the Shape).
  void refreshMaterial(RenderItemId id, RenderDelta &delta,
                       std::unordered_set<RenderItemId> &geometrySeen);

  // map an authored local plane through a world frame as a plane
  // (x3d::runtime::transformPlane). Uses the parent grouping node's world frame
  // (the ClipPlane's local frame).
  // If `n` is a ClipPlane, push its (enabled) world-space plane onto activeClips_
  // and return true so the caller skips walking it as geometry. `worldM` is the
  // parent grouping node's world frame (the ClipPlane's local frame). A disabled
  // plane (enabled=false) is ignored; a plane beyond the kMaxClipPlanes cap is
  // dropped (ClipPlaneList::push).
  bool maybeClipPlane(const X3DNode *n, const Mat4 &worldM, const PathKey &path);

  void walkExternalGeometry(const X3DNode &shape, const X3DNode *geom,
                            const PathKey &path, const Mat4 &world,
                            RenderDelta &delta, ExternalGeometryAnswers &answers);

  static const nodes::Transform *plainTransform(const X3DNode *n);
  static bool hasZeroScale(const nodes::Transform &t);

  // Transforms whose subtree the last walk skipped for a zero scale.
  std::unordered_set<const X3DNode *> zeroScaled_;

  // §10.4.4 Transform (and the nodes sharing its scale field): "A value of zero
  // indicates that any child geometry shall not be displayed."
  static bool zeroScale(const X3DNode *n);

  Mat4 placementFrame(const X3DNode *n, const Mat4 &world, const PathKey &path,
                      Mat4 &local) const;

  static bool visitVisiblePlacements(const X3DExecutionContext &ctx,
                                     const VisiblePlacementVisitor &visit,
                                     const Scene *scene = nullptr,
                                     WalkBudget budget = WalkBudget(kMaxGraphWalkVisits),
                                     const Impl *feed = nullptr);

  enum class PlacementBranch { Child, Ordered, Selection, Skin };
  using PlacementVisitor = std::function<void(const X3DNode *, PlacementBranch)>;
  void visitPlacementChildren(
      const X3DNode &n, const Mat4 &world, const PathKey &path,
      const PlacementVisitor &visit) const;
  static void visitPlacementChildren(const X3DNode &n, const Mat4 &world, const PathKey &path,
                                     const SFVec3f &eye, const ForcedLodLevels &levels,
                                     bool emitCollisionProxies, const Scene::InlineScenes &inlines,
                                     const PlacementVisitor &visit);

  // visibility-aware recursion. worldM is the matrix accumulated above `n`;
  // `here` folds in n's own local matrix when n is a Transform. The entry matrix
  // (= worldM, the matrix in effect above n) is cached per interior path-node so
  // a later DirtyChildren subtree re-walk can resume correctly.
  struct SnapshotMemo;
  struct PrimitiveShape;
  void walk(const X3DNode *n, const Mat4 &worldM, PathKey &path,
            RenderDelta &delta, ExternalGeometryAnswers &externalAnswers,
            SnapshotMemo *memo = nullptr);

  // Intern this path into a dense RenderItemId; store the per-path record and
  // populate the three reverse indices for it.
  RenderItemId internPath(const PathKey &path);
  void emit(const X3DNode &shape, const PathKey &path, const Mat4 &worldM,
            const X3DNode *geom, MeshRef mesh, RenderDelta &delta,
            SnapshotMemo *memo = nullptr, const PrimitiveShape *primitive = nullptr);

  // The resolved VolumeDesc of a volume data placement, else null.
  std::shared_ptr<const VolumeDesc> volumeFor(const X3DNode &n);

  // §37: a placement under a RigidBodyCollection or CollisionCollection is
  // collision geometry (walked only with emitCollisionProxies).
  static RenderItem::Role roleAlong(const PathKey &path);

  // Publish a validated packed payload with the same placement state as emit().
  RenderItemId emitPacked(const X3DNode &shape, const PathKey &path, const Mat4 &worldM,
                          const X3DNode *geom, PackedMeshRef packed, RenderDelta &delta);

  // compute the light index list for one RenderItem. Called by emit()
  // after the RenderItem record is in items_[id]. lights_ must be populated
  // before emit() is first called (fullSnapshot() does this).
  void tagLights(RenderItem &rec, const PathKey &path);
  void lightsAlong(const PathKey &path, std::vector<std::size_t> &indices) const;

  // §24.4.4: the nearest enabled LocalFog whose scopePath is a prefix of the
  // item's path wins (nested LocalFogs: the innermost grouping node's fog). A
  // root-level LocalFog (empty scopePath, collected as scene-wide) applies
  // to every item but any deeper scoped LocalFog overrides it.
  void tagLocalFog(RenderItem &rec, const PathKey &path);
  int localFogAlong(const PathKey &path, bool inRenderedScene) const;

  struct SelectionTags {
    std::vector<std::size_t> lights;
    int localFog = -1;
  };
  const SelectionTags *selectionTags_ = nullptr;

  template <typename Visit>
  void forEachGeometrySource(const X3DNode *geom, const PathKey &path,
                             Visit visit) {
    visit(geom);
    if (auto origin = geombounds::getNode(*geom, "geoOrigin")) visit(origin.get());
    forEachChildNode(*geom, [&](const FieldInfo &,
                                const std::shared_ptr<X3DNode> &c) {
      visit(c.get());
      if (auto origin = geombounds::getNode(*c, "geoOrigin")) visit(origin.get());
      if (dynamic_cast<const x3d::nodes::NurbsCurve *>(c.get()) != nullptr)
        if (auto coord = geombounds::getNode(*c, "controlPoint")) {
          visit(coord.get());
          if (auto origin = geombounds::getNode(*coord, "geoOrigin")) visit(origin.get());
        }
      if (dynamic_cast<const x3d::nodes::MultiTextureCoordinate *>(c.get()) != nullptr)
        forEachChildNode(*c, [&](const FieldInfo &field,
                                 const std::shared_ptr<X3DNode> &coordinate) {
          if (field.x3dName == "texCoord")
            visit(coordinate.get());
        });
      if (dynamic_cast<const x3d::nodes::Contour2D *>(c.get()) != nullptr)
        forEachChildNode(*c, [&](const FieldInfo &field,
                                 const std::shared_ptr<X3DNode> &segment) {
          if (field.x3dName == "children")
            visit(segment.get());
        });
    });
    // Only the owner whose displacers deform this geometry (its coord) is a source.
    if (const X3DNode *ancestor = displacingCoordOwner(geom, path)) {
      forEachChildNode(*ancestor, [&](const FieldInfo &field,
                                      const std::shared_ptr<X3DNode> &c) {
        if (field.x3dName == "displacers")
          visit(c.get());
      });
    }
  }

  void registerGeometryOwners(const X3DNode *geom, const PathKey &path);

  void rememberUnplacedGeometry(const X3DNode *geom, const PathKey &path);

  // Populate transformDeps/geomDeps/materialDeps for one emitted RenderItem.
  void buildReverseIndices(RenderItemId id, const PathKey &path,
                           const X3DNode *geom, const X3DNode *appearance);

  static void appendDep(DepMap &m, const X3DNode *n, RenderItemId id);
  // appendDep, or, while depRetire_ is set, queue the entry for removal.
  void recordDep(DepMap &m, const X3DNode *n, RenderItemId id);
  // Remove one item's transform/geometry/material entries, found by
  // repeating buildReverseIndices for its stored path. Queued in depRetire_
  // and applied by applyDepRetire(), one pass per dependency list.
  void retireReverseIndices(RenderItemId id);
  void applyDepRetire();

  // Recurse the appearance subtree via SFNode/MFNode slots, recording each node
  // -> id in materialDeps_. Bounded by `seen` against a USE cycle.
  void collectMaterialSubtree(const X3DNode *n, RenderItemId id,
                              std::unordered_set<const X3DNode *> &seen);

  // ADR-0045: content-keyed mesh cache — the SDK side of
  // upload-once/instance-N.
  //
  // GeomId already told the consumer which placements share content; the walk
  // ignored its own key and re-tessellated per placement, retaining N copies.
  // These two caches make the identity structural: one build and one allocation
  // per distinct (geometry content [, TextureTransform params]).
  //
  // LIFETIME: both are cleared by fullSnapshot() — a fresh full walk must
  // re-read current field state, which is what makes a rebuild authoritative.
  // Within one snapshot, and across the delta()s that follow it, an entry is
  // only evicted when that geometry's content actually changes
  // (evictMeshCache).
  struct MeshPublication;
  struct RawMeshEntry {
    MeshRef mesh = emptyMeshRef();
    bool recognized = false; // Cached alongside the mesh.
    bool pendingGlyphs = false;
    // All USEs share the first copy or generation of normals and default UVs.
    std::shared_ptr<MeshPublication> publication{};
    // Generated bind normals by source coordinate, or empty for a split mesh.
    mutable std::shared_ptr<const std::vector<SFVec3f>> skinNormals{};
  };

  struct SnapshotMemo {
    // Only these exact generated types have all their mesh inputs in the key.
    // The snapshot uses the same tessellation options and vertex cap throughout.
    // Use float bits so signed zeros keep their original mesh representation.
    using Key = std::array<std::uint32_t, 5>;
    static constexpr std::size_t maxEntries = 256;
    std::map<Key, RawMeshEntry> primitives;
    // Meshes by geometry content (GeometryContent.hpp). `node` is the first
    // geometry built with that content, compared field by field on a hash hit.
    struct Built {
      const X3DNode *node;
      RawMeshEntry entry;
    };
    std::unordered_multimap<std::size_t, Built> contents;
    std::map<std::pair<const X3DNode *, const X3DNode *>, MaterialDesc> materials;

    static std::optional<Key> keyOf(const X3DNode &node);
    MaterialDesc baseMaterial(const X3DNode *appearance, const X3DNode *geometry);
  };

  // Ready-only texture resolves, keyed by URL (plus base for contextual
  // callbacks). Pending/Failed are deliberately not memoized so a
  // not-yet-decoded texture keeps retrying (see
  // resolveTextureRefs). Cleared by fullSnapshot() alongside the mesh caches.
  // mutable: a decode cache, filled by the const background() as well.
  mutable std::unordered_map<std::string, TexturePixelResult> textureMemo_;
  // Surfaces an autoRefresh retired from textureMemo_, shown until the
  // refreshed url answers Ready; and the refresh generation each refreshed
  // texture node's memo entries were last retired at.
  mutable std::unordered_map<std::string, TexturePixelResult> staleTextures_;
  mutable std::unordered_map<const X3DNode *, std::uint64_t> textureRefreshSeen_;
  // ImageTexture surfaces resolved since the last takeTextureLoads(), and the
  // surface last queued per node (so a re-resolve of the same surface is not
  // queued again). Raw node pointers are identity keys only; TextureLoad holds
  // the node weakly and the surface strongly. ReportedLoad holds the surface
  // weakly, so a new surface allocated at a freed one's address is not
  // mistaken for it.
  mutable std::vector<TextureLoad> textureLoads_;
  // §18.4.7: the RenderedTextures found by the last walk (rendered::collect).
  std::vector<const X3DNode *> renderedTextureNodes_;
  std::vector<const X3DNode *> fontLibraryNodes_;
  // §27.4.8: each NURBS surface held by a NurbsSet -> that set (the first in
  // scene order when several hold it). Rebuilt by every snapshot.
  std::unordered_map<const X3DNode *, const X3DNode *> nurbsSetOf_;
  // Which whole-scene collections can find anything (one node pass per
  // topology revision): a scene without lights, LocalFogs, RenderedTextures
  // or FontLibraries skips those walks on every snapshot and selection refresh.
  struct Census {
    void include(const X3DNode *node);
    bool canEditStructure(ChildRange lightRoots = {}) const;
    bool valid = false;
    std::uint64_t revision = 0;
    std::size_t geometries = 0;
    bool lights = false, localFogs = false, renderedTextures = false, fontLibraries = false;
    // Some node keeps per-path state a subtree re-walk cannot rebuild alone
    // (ClipPlane scopes, layout frames and clips, HAnim skin and displacers,
    // DIS PDU visuals in walk order): selection changes re-walk the scene.
    bool scopedSelectionBlocked = false;
    bool structuralScope = false;
    // Includes inactive choices and all USE placements' ancestors.
    std::unordered_set<const X3DNode *> lightOrFogSubtrees;
    bool selectionCanChangeLightOrFog = false;
    std::vector<const X3DNode *> nurbsSets; // forEachNode order
  };
  Census census_;
  // Dependency entries queued by retireReverseIndices.
  using DepRetire = std::unordered_map<DepMap *,
      std::unordered_map<const X3DNode *, std::unordered_set<RenderItemId>>>;
  std::optional<DepRetire> depRetire_;
  // Paths of the ReceiverPdu/SignalPdu/TransmitterPdu placements walked by
  // the last snapshot (disPduVisuals).
  std::vector<PathKey> disPduPaths_;
  std::unordered_set<PathKey, PathKeyHash, PathKeyEqual> disPduPathSet_;
  bool textInvalidated_ = false;
  struct ReportedLoad {
    std::weak_ptr<X3DNode> node;
    std::weak_ptr<const TexturePixels> pixels;
  };
  mutable std::unordered_map<const X3DNode *, ReportedLoad> reportedLoads_;
  std::unordered_set<RenderItemId> pendingMaterials_;
  std::unordered_set<const X3DNode *> pendingGeometry_;

  // Record each Text's Ready atlas dependencies, including empty meshes
  // suppressed by conflicting atlas IDs.
  std::unordered_map<const X3DNode *, std::unordered_set<GlyphAtlasId>> glyphAtlasDeps_;
  std::unordered_map<GlyphAtlasId, std::uint64_t> glyphAtlasRevisions_;
  std::unordered_set<GlyphAtlasId> invalidatedGlyphAtlases_;

  // Raw (pre-TextureTransform) build, keyed by geometry node.
  std::unordered_map<const X3DNode *, RawMeshEntry> rawMeshCache_;
  // Displaced Segment and Site meshes, keyed by (geometry, Segment or Site).
  std::map<std::pair<const X3DNode *, const X3DNode *>, RawMeshEntry> displacedMeshCache_;
  // The nearest HAnimSegment or HAnimSite on `path` when `geom`'s coord is
  // that node's coord (the only case its displacers apply, §26.3.1), else null.
  static const X3DNode *displacingCoordOwner(const X3DNode *geom, const PathKey &path);
  // TextureTransform baking depends on the raw payload as well as parameters:
  // one geometry can have different HAnimSegment/HAnimSite displacement variants. Keep
  // each raw variant's bake namespace distinct and evict them together by owner.
  using BakedVariants = std::unordered_map<const MeshData *, std::map<std::string, MeshRef>>;
  std::unordered_map<const X3DNode *, BakedVariants> bakedMeshCache_;

  // Serialize a params list into a cache key. Field-by-field (not a memcpy of the
  // struct) — TextureTransform2DParams has padding after `hasMatrix`, and hashing
  // indeterminate padding bytes would make cache hits nondeterministic.
  static std::string textureBakeKey(const std::vector<TextureCoordinateBake> &plan);

  // The one place buildLocalMesh() is called. `recognized` may be null.
  // `segment` is the HAnimSegment or HAnimSite whose displacers deform this
  // geometry (see displacingCoordOwner), or null. Displaced builds are cached
  // per (geometry, owner), so one geometry under two owners gets each one's result;
  // every other build stays shared per geometry (ADR-0045).
  MeshRef cachedRawMesh(const X3DNode *geom, bool *recognized,
                        const X3DNode *segment = nullptr, SnapshotMemo *memo = nullptr);

  // Share baked streams for placements with the same raw mesh and bake plan.
  MeshRef bakedMesh(const X3DNode *geom, MeshRef raw,
                    const std::vector<TextureCoordinateBake> &plan);

  // Drop every cached mesh derived from `geom` (the raw build + all its baked
  // variants) so the next lookup rebuilds from current field state.
  void evictMeshCache(const X3DNode *geom);

  // contentVersion is an opaque content identity, not a count of field writes.
  // Same-node baked/deformed variants must not alias in a GeomId-keyed host
  // cache. Caches retain the payloads for these pointer keys; owner eviction
  // drops the pointer index and never reuses a version for the extractor's
  // lifetime (full walks advance it; see geomVersions_).
  std::uint32_t advanceGeometryVersion(const X3DNode *geom);
  // The current version, creating the entry at geomVersionFloor_.
  std::uint32_t geometryVersion(const X3DNode *geom);

  std::uint32_t meshContentVersion(const X3DNode *geom, const MeshRef &mesh);

  const X3DExecutionContext &ctx_;
  const Scene &scene_;

  // Embedder-supplied build options (tessellation density +  geo-projection
  // seam), set once at construction and forwarded to every buildLocalMesh call.
  MeshBuildOptions meshOptions_;

  // Embedder-supplied texture decode seam, set once at construction.
  // Default = makeNullTextureResolver() (always Failed => PoC white-fallback).
  // Read provenance live: runtime Inline expansion can add entries after build.
  void setTextureBase(TextureRef &ref) const;

  void prepareMaterialTextures(MaterialDesc &material, const X3DNode *geom,
                               const X3DNode *appearance);
  void resolveTextures(std::vector<TextureRef> &refs);

  // §9.3.2 autoRefresh: stamp each ref's refreshGeneration from the
  // UrlRefreshSystem and, for a node refreshed since its surface was
  // memoized, move that surface from textureMemo_ to staleTextures_ so the
  // url is resolved again (baseUrl must already be set).
  void applyTextureRefresh(std::vector<TextureRef> &refs) const;

  // Queue each Ready ImageTexture or ImageTexture3D surface not yet handed out
  // for this node (X3D 4.1 width/height/depth/colorDepth outputs; see
  // takeTextureLoads()).
  void recordTextureLoads(const std::vector<TextureRef> &refs) const;

  TextureResolver textureResolver_;
  TextureResolverWithBase textureResolverWithBase_;
  std::string baseUrl_;
  std::shared_ptr<ResourceResolver> resourceResolver_;

  // Local boxes of immutable shared meshes, for localBounds. A weak owner
  // tells a reused address from the mesh it was computed for.
  struct MeshBox {
    std::weak_ptr<const void> owner;
    Aabb box;
  };
  std::unordered_map<const void *, MeshBox> meshBoxes_;
  std::size_t meshBoxSweep_ = 256; // drop expired boxes at this size
  template <class Mesh>
  const Aabb &boxOf(const std::shared_ptr<const Mesh> &mesh);

  // Populated only by visibility queries. Weak owners distinguish address
  // reuse without retaining retired vertex buffers across extractions.
  struct VisibilityMesh {
    std::weak_ptr<const MeshData> owner;
    Aabb local;
    double radius = 0;
    std::size_t users = 0;
  };
  // Bind-pose boxes of one skinned mesh, so visibility can bound a pose
  // without skinning every vertex.
  struct SkinBounds {
    std::weak_ptr<const hanim::SkinBinding> binding;
    std::weak_ptr<const MeshData> mesh;
    std::vector<Aabb> joints; // the source vertices each joint influences
    Aabb unweighted;          // source vertices no joint moves
    Aabb unskinned;           // corners that keep the mesh position
    std::vector<Aabb> displacements; // per binding displacer, over its offsets
    bool usable = false;
  };
  struct VisibilityPlacement {
    Aabb world;
    double pixels = 0;
    std::optional<double> splatRadius;
  };
  struct VisibilityBlock {
    static constexpr unsigned size = 16;
    using Axis = std::array<double, size>;
    std::array<Axis, 3> low{}, high{}, extent{};
    std::array<const MeshData *, size> meshes{};
    // Keep ordinary bounds contiguous for animated placements. Compare
    // ownership as well as address in case a retired mesh was replaced.
    std::array<std::weak_ptr<const MeshData>, size> owners{};
    std::array<Aabb, size> local{};
    unsigned active = 0, dirty = 0;
    Aabb bounds;
    void refit();
    void query(const Frustum &frustum, unsigned bit, std::uint16_t *masks) const;
  };
  struct VisibilityCache {
    std::unordered_map<const MeshData *, VisibilityMesh> meshes;
    std::vector<VisibilityBlock> blocks;
    std::unordered_map<RenderItemId, VisibilityPlacement> special;
    std::unordered_set<RenderItemId> particles, skins;
    std::unordered_map<RenderItemId, SkinBounds> skinBounds;
    std::vector<std::size_t> dirtyBlocks;
    void invalidate(RenderItemId id);
    std::uint64_t generation = 0;
  };
  std::optional<VisibilityCache> visibilityCache_;
  VisibilityPlacement visibilityPlacement(const SceneExtractor &extractor, RenderItemId id,
                                          const RenderItem &item);
  // A local box holding every position deformedMesh() can produce for the
  // current pose; nullopt when only skinning the mesh can bound it.
  std::optional<Aabb> posedBounds(RenderItemId id, const RenderItem &item);
  void prepareVisibility(const SceneExtractor &extractor);

  struct StoredItem : RenderItem {
    std::shared_ptr<MeshPublication> publication;
  };
  // item() can finish a pending mesh without touching paths or versions.
  // Keep dense IDs without moving the existing records when a mount grows
  // the table past its initial size.
  mutable std::deque<StoredItem> items_;
  std::vector<RenderItemId> freeIds_; // detached Inline paths only
  bool setItemMesh(RenderItemId id, const X3DNode *geom, MeshRef mesh);
  std::unordered_set<RenderItemId> liveIds_;
  // Hash buckets only. A candidate's full path lives in items_[id] and
  // must compare equal, including for different USEs of the same node.
  PathIndex index_;
  // Interned paths below each Inline, Switch and LOD, including dormant
  // choices. A node lookup still needs the full prefix check for USE.
  DepMap scopedPaths_;
  PathIndex::const_iterator findPath(const PathKey &path, std::size_t hash) const;

  // ISO/IEC 19775-1 §17.3.1: world-resolved active lights indexed by items.
  // Populated before each snapshot or selection walk and refreshed by
  // advancing delta() calls.
  std::vector<LightDesc> lights_;
  std::vector<LocalFogDesc> localFogs_;

  // enabled ClipPlanes currently in scope during the DFS walk — an
  // ordered stack, pushed as the walk passes a ClipPlane sibling and restored at
  // the end of its parent grouping node. Cleared before a fullSnapshot(). This is
  // the scoped-state twin of lights_ (but per-walk-scoped, not snapshot-global).
  std::vector<ClipPlaneDesc> activeClips_;

  // The three reverse indices + the interior-node entry-matrix cache.
  DepMap transformDeps_;
  std::vector<std::uint64_t> transformGeneration_;
  std::unordered_set<RenderItemId> viewDependentItems_;
  struct SelectionPlacement {
    const X3DNode *child;
    std::uint64_t order;
  };
  std::uint64_t nextDiscoveryOrder_ = 0;
  std::unordered_map<PathKey, SelectionPlacement, PathKeyHash, PathKeyEqual> selectionPlacements_;
  // Same order as selectionPlacements_. Entries borrow the map's stable
  // records so scoped updates to the selected child are immediately visible.
  // A null lod marks a placement that needs the general walk.
  struct LodFrame {
    const decltype(selectionPlacements_)::value_type *placement;
    const nodes::LOD *lod;
    Mat4 inverse;
  };
  std::vector<LodFrame> lodFrames_;
  bool lodFramesPlain_ = false; // every entry has a cached frame
  void prepareLodFrames(LocalXfCache &cache);
  LightDependencies lightDeps_;
  struct BaseLookup {
    const X3DNode *node = nullptr;
    std::uint64_t revision = 0;
    std::string base;
  };
  mutable BaseLookup baseLookup_;
  // background(): the last published value, its revision, and the revisions
  // last handed to background() callers and to delta().
  mutable BackgroundDesc publishedBackground_;
  mutable std::uint64_t backgroundRevision_ = 0;
  mutable std::uint64_t handedBackgroundRevision_ = 0;
  std::uint64_t deltaBackgroundRevision_ = 0;
  // The last camera / fog handed out per layer (or RenderedTexture), for the
  // cameraChanged / fogChanged flags of camera(layer) / fog(layer).
  mutable std::unordered_map<const X3DNode *, std::optional<CameraDesc>> handedCameras_;
  mutable std::unordered_map<const X3DNode *, std::optional<FogDesc>> handedFogs_;
  // Backgrounds of layers other than the navigation layer, and of
  // RenderedTexture scenes (the navigation layer's uses the revision).
  mutable std::unordered_map<const X3DNode *, std::optional<BackgroundDesc>> handedBackgrounds_;
  // The navigation layer's camera / fog as of the last delta() or fullSnapshot().
  std::optional<CameraDesc> deltaCamera_;
  std::optional<FogDesc> deltaFog_;
  std::vector<LightDesc> publishedLights_;
  // lightFrame(): the last published frame, its revision counter, and whether
  // lights_ or any live placement's tagging may have changed since.
  std::shared_ptr<const LightFrame> lightFrame_;
  std::uint64_t lightFrameRevision_ = 0;
  bool lightFrameDirty_ = true;
  DepMap geomDeps_;
  DepMap materialDeps_;
  struct ShaderMemo {
    std::uint64_t epoch = 0;
    std::optional<ShaderProgramDesc> program;
  };
  std::unordered_map<const X3DNode *, ShaderMemo> shaderMemo_;
  std::uint64_t shaderEpoch_ = 0;
  // Shape-level descriptors and scoped ClipPlane/LocalFog sources + frames.
  // These cannot be delivered by the existing narrow incremental channels.
  // Scoped dependencies are collected before checking enabled/mesh emission so
  // inactive descriptors and empty branches can become active correctly.
  std::unordered_set<const X3DNode *> itemStateDeps_;
  std::unordered_set<const X3DNode *> scopedStateDeps_;
  // Per-path parent frames of ClipPlanes below Billboards, including disabled
  // planes and scopes without items. Only these paths need a tracked-view check.
  std::unordered_map<PathKey, Mat4, PathKeyHash, PathKeyEqual> viewScopedFrames_;
  // Each LayoutLayer placement's region and the clip rectangle published for it
  // (§36.4.3), compared on every delta().
  struct LayoutClip {
    ViewportFractions region, clip;
  };
  std::unordered_map<PathKey, LayoutClip, PathKeyHash, PathKeyEqual> layoutClips_;
  std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> skinPoseDeps_;
  std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> skinBindingDeps_;
  std::unordered_map<const X3DNode *, std::pair<SFVec3f, SFRotation>> skinBindFrames_;
  std::unordered_map<const X3DNode *, std::pair<MFInt32, MFVec3f>> skinDisplacerInputs_;
  std::unordered_map<const X3DNode *, std::shared_ptr<const hanim::SkinBinding>> skinBindings_;
  std::unordered_map<const X3DNode *, std::uint64_t> skinVersions_;
  std::uint64_t skinSyncGen_ = UINT64_MAX;
  const X3DNode *activeSkinHumanoid_ = nullptr;
  // Content source -> all geometry owners (not a last-writer-wins owner).
  std::unordered_map<const X3DNode *, std::unordered_set<const X3DNode *>> geomOwners_;
  // Deselected geometry whose raw mesh stays cached, and its source index
  // (source -> dormant geometry). Rebuilt on each selection refresh; cleared
  // by a full snapshot, which also clears the mesh caches.
  std::unordered_set<const X3DNode *> dormantGeometry_;
  std::unordered_map<const X3DNode *, std::unordered_set<const X3DNode *>> dormantOwners_;
  // Current GeomId::contentVersion per geometry node. Never reset: a full walk
  // advances live entries; geomVersionFloor_ is the first version a new entry
  // may take (above every version a pruned node held).
  std::unordered_map<const X3DNode *, std::uint32_t> geomVersions_;
  std::uint32_t geomVersionFloor_ = 0;
  std::unordered_map<const X3DNode *,
                     std::unordered_map<const MeshData *, std::uint32_t>> meshContentVersions_;
  struct UnplacedGeometry {
    std::uint64_t order;
    PathKey path;
    std::vector<ClipPlaneDesc> clips;
    const X3DNode *skinHumanoid = nullptr;
  };
  // Recognized-empty geometry still owns dependencies. These paths do not get
  // a RenderItemId until they first produce content; previously emitted empty
  // items retain their existing id/dependencies and are absent from liveIds_.
  std::unordered_map<const X3DNode *, std::vector<UnplacedGeometry>> unplacedGeometry_;
  std::unordered_set<PathKey, PathKeyHash, PathKeyEqual> unplacedPaths_;
  std::unordered_map<const X3DNode *, Mat4> entryMatrix_;

  // unsupported-geometry signal: nodeTypeName -> count of dropped Shapes whose
  // geometry was an unrecognized type. Ordered map (std::map) so skippedGeometry
  // Counts() iterates deterministically (a coverage report is reproducible).
  std::map<std::string, int> skippedGeometry_;
  std::map<std::string, int> failedGeometry_;
  std::unordered_map<const X3DNode *, ResourceDiagnostic> geometryDiagnostics_;

  // per-walk node-visit budget (set from meshOptions_.maxWalkVisits at the
  // start of fullSnapshot()/delta()). Latches `tripped` when exhausted; surfaced
  // by budgetExceeded().
  WalkBudget walkBudget_;
  std::size_t remainingVisits_ = 0; // conservative headroom since the last snapshot
  bool collectTruncated_ = false; // the light or LocalFog walk hit its cap
  std::unordered_set<const X3DNode *> sizeDropped_; // see droppedForSize()

  VisibilityInputs visibility_; // inputs consumed by the last snapshot/delta
  VisibilityWatch visibilityWatch_;
  std::uint64_t liveEpoch_ = 0; // moves whenever liveIds_ does

  // One-delta-per-tick contract state. snapped_ says a baseline exists (an
  // un-snapshotted delta() promotes itself to fullSnapshot()); lastDeltaGen_ is
  // the tick generation the last full/delta read consumed, so a second delta()
  // with no intervening advance only consumes queued atlas invalidations.
  // Generation, not clock: ctx_.now() may legitimately repeat (paused /
  // fixed-timestep / replay), tickGeneration() cannot.
  bool snapped_ = false;
  std::uint64_t topologyRevision_ = 0;
  std::uint64_t lastDeltaGen_ = 0;
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_DETAIL_HPP
