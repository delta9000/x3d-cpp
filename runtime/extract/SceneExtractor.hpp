// Render placements use full path identity; geometry and material content may be
// shared across USE placements. World matrices are accumulated along each path.
// Producer and consumer share one thread; mutable caches are not thread-safe.
#ifndef X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_HPP
#define X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_HPP

#include "FieldRead.hpp"
#include "FontLibrary.hpp"
#include "Aabb.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "GeometryBounds.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "LightSystem.hpp"
#include "LocalFogSystem.hpp"
#include "Mat4.hpp"
#include "MaterialSystem.hpp"
#include "NavigationSystem.hpp"
#include "MeshBuilder.hpp"
#include "HAnimSkin.hpp"
#include "PackedMesh.hpp"
#include "PackedMeshView.hpp"
#include "RecursionLimits.hpp"
#include "RenderItem.hpp"
#include "RenderedTextureScope.hpp"
#include "RenderedTextureSystem.hpp"
#include "ShaderExtract.hpp"
#include "TextExtract.hpp"
#include "TextureExtract.hpp"
#include "TextureOutputs.hpp"
#include "TextureResolver.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "ViewDependentSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/Contour2D.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "Volume.hpp"
#include "Particles.hpp"
#include "ParticleSystemSim.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/NurbsCurve.hpp"
#include "x3d/nodes/NurbsSet.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TextureBackground.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <any>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes { class GeoMetadata; }
namespace x3d::runtime { class RuntimeSession; }

namespace x3d::runtime::extract {


/// The SDK view of an authored GeoMetadata node (§25.3.5).
/// Node references are borrowed from the current scene.
struct GeoMetadataDesc {
  const nodes::GeoMetadata *node = nullptr;
  std::string description;
  std::vector<const X3DNode *> data;
  std::vector<std::pair<std::string, std::string>> summary;
  std::vector<std::string> urls;
  std::string baseUrl;
  bool load = true;

  bool appliesToScene() const { return data.empty(); }
};

// RenderItem — the per-path stored record. identity is the PathKey; geometry and
// material are content/node-keyed and legitimately shared across placements.
// (Kept here, not in RenderItem.hpp, because RenderItem.hpp is a pure-POD leaf
// that must not pull in node/transform headers; this is the engine-side record.)
struct RenderItem {
  PathKey path;                       // full root..leaf node chain (identity).
  Mat4 worldTransform = Mat4::identity(); // per-PATH world matrix (re-accumulated).
  GeomId geometry;                    // content identity of the mesh.
  MaterialDesc material;
  std::optional<ShaderProgramDesc> shaderProgram;  // absent = fixed-function path
  // Local-frame AoS mesh, shared by GeomId (ADR-0045). Always non-null.
  // Use geometry_ext.is_packed() to select the payload: packed items use
  // geometry_ext.packed and carry emptyMeshRef() here.
  MeshRef mesh = emptyMeshRef();
  struct SkinDesc {
    std::shared_ptr<const hanim::SkinBinding> binding;
    std::uint64_t poseVersion = 0;
    bool operator==(const SkinDesc &) const = default;
  };
  std::optional<SkinDesc> skin;
  // §41 volume rendering (Volume.hpp): present only on the placement of a
  // VolumeData, IsoSurfaceVolumeData or SegmentedVolumeData node, whose mesh
  // is the box of the node's dimensions. Its textures are resolved.
  std::shared_ptr<const VolumeDesc> volume;
  // §40 particles (Particles.hpp): present only on a ParticleSystem placement.
  // Its mesh is the GEOMETRY template (empty for the other types); the live
  // particles come from SceneExtractor::particleFrame / particleMesh.
  std::optional<ParticleDesc> particles;

  // is_packed() selects the owned packed slabs; otherwise use mesh above.
  Geometry geometry_ext;

  // indices into the SceneExtractor::lights_ vector for lights that
  // illuminate this placement. Global lights (LightDesc::global==true) appear
  // for every item; scoped lights (global==false) appear only when their
  // scopeRoot is an ancestor-or-equal of this item's PathKey.
  std::vector<std::size_t> lights;

  // §24.4.4: index into SceneExtractor::snapshotLocalFogs() for the nearest
  // enabled LocalFog whose scopePath is a prefix of this item's PathKey, or
  // -1 when no LocalFog applies (global Fog governs). A LocalFog is
  // bound-independent and applies only within its enclosing grouping node.
  int localFog = -1;
  // (§11.4.1): the enabled ClipPlanes in scope for this placement,
  // resolved to world space (fixed capacity — see ClipPlaneList). A ClipPlane
  // affects the following siblings (and their subtrees) within its parent
  // grouping node; this carries those accumulated down the walk. Empty when no
  // enabled plane applies.
  ClipPlaneList clipPlanes;

  // (§23.4.4): set when this item's origin is beyond the effective far
  // distance (Viewpoint.farDistance, else NavigationInfo.visibilityLimit). A
  // far-cull hint — the item is still emitted; a consumer may skip drawing it.
  bool beyondVisibilityLimit = false;

  // §35 layer membership: the ordinal of the layer this placement belongs to
  // (0 = content outside any LayerSet layer; k = the k-th LayerSet.layers entry).
  // A renderer draws it with the matching LayerDesc from layers().
  int layer = 0;
  // §35.4.3 render-surface region, composed from the layer's viewport and any
  // Viewport grouping node or LayoutGroup.viewport on the path (ADR-0035).
  // Full surface when none applies; viewportRegion() maps it to pixels.
  ViewportFractions viewport;
  // §36.4.3: the rectangle of the LayoutLayer the item belongs to, which clips
  // the layer's content, in surface fractions. A scissor only: the item is still
  // projected into `viewport` and drawn where both regions overlap
  // (clipRegion() maps it to pixels). Full surface outside a LayoutLayer with a
  // Layout. A change replaces the delta() baseline.
  ViewportFractions clip;

  // X3DShapeNode.castShadow (X3D default TRUE): whether this shape occludes
  // light for shadow generation. The renderer's shadow-visibility query only
  // considers shapes with castShadow == true (§17; technique is consumer-defined
  // — see ADR-0028). Carried, not interpreted, by the SDK.
  bool castShadow = true;

  // §18.4.7 (X3D 4.1): the RenderedTexture whose scene (its `children`) holds
  // this placement, or null for the main scene. The main pass and layers skip
  // these; the consumer draws them into that texture (renderedTextures()).
  // Paths of such placements start with the RenderedTexture node.
  const X3DNode *renderedTexture = nullptr;

  // What the placement is for. §37 collision geometry reached through a
  // RigidBodyCollection or a CollisionSensor's collider is not part of the
  // visual scene: it is emitted only with MeshBuildOptions::emitCollisionProxies,
  // as CollisionProxy. A CollidableShape placed in the transformation
  // hierarchy draws as Visual (§37.4.3).
  enum class Role { Visual, CollisionProxy };
  Role role = Role::Visual;
};

// §42 texture projector scope (ADR-0061): a global projector lights every
// placement; a scoped one only placements whose path passes through its
// enclosing grouping placement (a root-level projector lights the whole scene).
bool projectorApplies(const ProjectorDesc &p, const RenderItem &item);

// §10.3.1 bboxDisplay: one placement of a bounded node (X3DBoundedObject or
// Shape) whose bboxDisplay is TRUE. The box is in the node's own coordinate
// system (inside a Transform's transform); `world` maps it to world space.
// `authored` is TRUE when bboxSize gives the box, FALSE when it is computed
// from the associated geometry below the placement, including hidden geometry.
struct BoundingBoxDisplayDesc {
  const X3DNode *node = nullptr;
  PathKey path;                      // root..node placement
  Mat4 world = Mat4::identity();
  SFVec3f center{0.0f, 0.0f, 0.0f};
  SFVec3f size{0.0f, 0.0f, 0.0f};
  bool authored = false;
  int layer = 0;                           // as RenderItem::layer
  const X3DNode *renderedTexture = nullptr; // as RenderItem::renderedTexture
};

// §28.4.4-28.4.6: a displayed placement of a ReceiverPdu, SignalPdu or
// TransmitterPdu whose whichGeometry is not -1. Non-zero geoCoords place it
// on the globe in its geoSystem (the east/up/south tangent frame there, as an
// EspduTransform), inside the path's frame. These nodes have no geometry
// field: the host draws the visualization whichGeometry selects (0 a text
// trace, 1 the default geometry, higher values host-defined states) at
// `world`, inside the node's bounding box (bboxCenter, bboxSize; size -1 is
// unspecified).
struct DisPduVisualDesc {
  const X3DNode *node = nullptr;
  PathKey path;                      // root..node placement
  Mat4 world = Mat4::identity();
  int whichGeometry = 1;
  SFVec3f bboxCenter{0.0f, 0.0f, 0.0f};
  SFVec3f bboxSize{-1.0f, -1.0f, -1.0f};
};

/// A global EnvironmentLight lights every placement of its scene; a scoped one
/// only placements whose path passes through its enclosing grouping placement.
bool environmentLightApplies(const EnvironmentLightDesc &L, const RenderItem &item);

/// ISO/IEC 19775-1 §17.2.1.2 light scope, the rule behind
/// SceneExtractor::lightsOf(): whether light `L` reaches the placement. A
/// global light lights every placement of its layer and scene (main or one
/// RenderedTexture's); a light with global FALSE only placements whose path
/// passes through its enclosing grouping placement; one at the scene root is
/// scene-wide. For a host that holds LightDescs without their snapshot
/// indices.
bool lightApplies(const LightDesc &L, const RenderItem &item);
bool lightApplies(const LightDesc &L, const PathKey &path);

class SceneExtractor {
public:
  // Holds the ctx (camera/dirty pull surface) and the scene (root traversal).
  // X3DExecutionContext intentionally does not expose its roots, so the scene is
  // passed alongside it — the PoC main owns both. Both must outlive the extractor.
  // The embedder may supply MeshBuildOptions once for tessellation density and
  // resource callbacks; geographic geometry uses the shared GeoProjection backend.
  // The embedder may also supply a TextureResolver: the SDK never decodes
  // image bytes — it threads the embedder's decoded pixels onto each emitted
  // TextureRef.resolvedPixels (Source::Url only; Inline/Movie are skipped). The
  // default is makeNullTextureResolver() (always Failed => the PoC white-fallback),
  // so existing callers are source-compatible.
  SceneExtractor(const X3DExecutionContext &ctx, const Scene &scene,
                 MeshBuildOptions meshOptions = {},
                 TextureResolver textureResolver = makeNullTextureResolver(),
                 TextureResolverWithBase textureResolverWithBase = {},
                 std::string baseUrl = {}, ResourceResolver resourceResolver = {});

  // fullSnapshot — one full walk; (re)builds the PathIndex + per-item records +
  // the dependency indices + the entry-matrix cache and returns every item in
  // `added` (so frame 0 and frame N share one upload path).
  // A set MeshBuildOptions::budget cancel flag or a passed deadline throws
  // OperationCancelled; call fullSnapshot() again afterwards to re-baseline.
  RenderDelta fullSnapshot() { return finished(snapshot(false)); }

  // Publish a change to a host atlas after its new glyph data is available.
  // Call on the extractor thread. The next delta refreshes affected Text
  // meshes, even within the same scene tick; multiple bumps coalesce.
  void invalidateGlyphs(GlyphAtlasId atlas);

private:
  using ExternalGeometryStatus = ExternalGeometryResult::Status;
  struct ExternalGeometryAnswer {
    ExternalGeometryStatus status = ExternalGeometryStatus::Pending;
    RenderItemId firstItem = 0; // Used for Ready answers.
  };
  using ExternalGeometryAnswers = std::unordered_map<const X3DNode *, ExternalGeometryAnswer>;

  // Selection-only walks keep path identities and immutable mesh payloads.
  RenderDelta snapshot(bool retainPaths);

public:
  // delta — incremental change channel. Reads ctx.dirtyTracker() once for the
  // current tick and partitions the changed nodes into RenderDelta buckets,
  // Geometry/material/TRS-only ticks stay incremental unless a changed frame
  // also owns scoped descriptors (ClipPlane/LocalFog); those need replacement.
  //
  // Before the first snapshot, delta() returns a full snapshot. Repeated calls
  // within one tick return glyph atlas invalidations only. Between-tick field
  // writes are published after the next tick propagates transforms and bounds.
  // The guard uses tickGeneration(), because a paused or replaying clock may
  // repeat ctx_.now().
  //
  // Per changed node n: texture-coordinate and transform nodes may affect both
  // geometry UVs and material coordinate-generation descriptors.
  //   * DirtyLocalTransform|DirtyWorldTransform & n in transformDeps_  =>
  //       use the propagated frame for a unique Transform chain, or compose
  //       along the placement path for shared and view-dependent frames.
  //   * DirtyField & n in geomDeps_  =>  bump GeomId.contentVersion + re-extract
  //       the local mesh => updatedGeometry. Gated on the DirtyField bit, not the
  //       bare DirtyBounds bit (ancestor-scale animation sets DirtyBounds on the
  //       Transform/ancestors via BoundsSystem.recomputeUp, never DirtyField on
  //       the geometry leaf — so a parent scale does not pollute updatedGeometry).
  //   * DirtyField & n in materialDeps_  =>  re-read the MaterialDesc from the
  //       owning Shape's Appearance => updatedMaterial.
  //   * Switch/LOD selection => active-path walk retaining IDs and mesh caches.
  //   * A verified Inline edit or addChildren => scoped placement refresh.
  //   * Shape/scoped-descriptor dependencies or other DirtyChildren => one full
  //       replacement snapshot (bounded scene walk),
  //       before reading stale paths. All old live ids removed, current ids added.
  RenderDelta delta() { return finished(deltaWalk()); }

private:
  // `truncated` for the walk that produced `d`; checks the caller budget first.
  RenderDelta finished(RenderDelta d) const;

  RenderDelta deltaWalk();

  // Dirty lists from successive animation ticks often contain the same nodes
  // in the same positions. A slot hit avoids looking up that node in every
  // reverse index. Keys are checked even when only the dirty order changes.
  struct DeltaSource {
    const X3DNode *node = nullptr;
    const nodes::Transform *plain = nullptr;
    unsigned replacementFlags = 0;
    unsigned transformFlags = 0;
    bool geometry = false, material = false, localFrame = false, geoOrigin = false;
  };
  std::vector<DeltaSource> deltaSources_;
  std::vector<unsigned> dirtyFlags_;
  void classifyDeltaSources(const std::vector<const X3DNode *> &nodes);

  // Indexed by RenderItemId. Null entries use the stored placement path.
  std::vector<const X3DNode *> worldSources_;
  std::optional<std::uint64_t> worldSourcesRevision_;
  void indexWorldSources();

public:

  // Dense-id accessors (the consumer keys arrays on RenderItemId).
  const RenderItem &item(RenderItemId id) const;
  // Allocated dense slots, including dormant removed items; consume deltas to
  // track the live set. Initially empty placements allocate no slot.
  std::size_t itemCount() const { return items_.size(); }

  // The tessellation options every buildLocalMesh() call uses, so a caller
  // re-tessellating a geometry (glTF morph targets) matches the items' meshes.
  const MeshBuildOptions &meshOptions() const { return meshOptions_; }

  // X3D 4.1: the ImageTexture surfaces resolved since the last call (by the
  // walk or by projectors()), for reportTextureLoads() (TextureOutputs.hpp).
  // The extractor never writes the scene; RuntimeSession forwards these after
  // each fullSnapshot()/delta(), and a host driving the extractor directly does
  // the same.
  std::vector<TextureLoad> takeTextureLoads();

  // §40: the live particles of a particle item (null for any other item, or
  // when no ParticleSystemSim is installed on the context).
  const ParticleFrame *particleFrame(RenderItemId id) const;

  // §40: a particle item's particles as a mesh in its local frame
  // (particleMesh). Sprites face the camera whose world right and up axes are
  // given; GEOMETRY particles copy the item's mesh. Ramp colours are dropped
  // when the appearance has a Material.
  MeshData particleMesh(RenderItemId id, const SFVec3f &cameraRight = {1, 0, 0},
                        const SFVec3f &cameraUp = {0, 1, 0}) const;

  // CPU fallback for a skin item. The returned mesh owns its expanded corners.
  MeshData deformedMesh(RenderItemId id) const;

  // Reverse indices used by delta().
  // Each returns the RenderItemIds affected by a change on the given node; an
  // unknown node yields a stable empty vector (no allocation churn for misses).
  const std::vector<RenderItemId> &transformDepsOf(const X3DNode *n) const {
    return depsOf(transformDeps_, n);
  }
  const std::vector<RenderItemId> &geomDepsOf(const X3DNode *n) const {
    return depsOf(geomDeps_, n);
  }
  const std::vector<RenderItemId> &materialDepsOf(const X3DNode *n) const {
    return depsOf(materialDeps_, n);
  }

  // entryMatrixOf — the accumulated worldM in effect above an interior path-node
  // (keyed by that node). Used by a DirtyChildren subtree re-walk to resume from
  // the correct entry matrix in O(subtree) without reading TransformSystem.world_.
  // Returns identity for an unknown node.
  Mat4 entryMatrixOf(const X3DNode *n) const;

  // lightsOf — indices into snapshotLights() (not lights()) for the lights
  // that illuminate this placement. Global lights appear for every item; scoped
  // (global=false) lights appear only when their scopeRoot is an ancestor-or-equal
  // of the item's path. Returns a stable ref until the next full snapshot or
  // selection refresh.
  const std::vector<std::size_t> &lightsOf(RenderItemId id) const {
    return items_.at(id).lights;
  }

  // ISO/IEC 19775-1 §17.3.1: snapshotLights is the light list the lightsOf()
  // indices reference. It is refreshed by fullSnapshot(), a selection refresh,
  // and advancing delta() calls in scenes with lights; a selection refresh
  // publishes index changes as remove-before-add records.
  const std::vector<LightDesc> &snapshotLights() const { return lights_; }

  /// Visit current presentation placements without building meshes or advancing
  /// extraction. Return false if the configured traversal budget was exhausted.
  using VisiblePlacementVisitor =
      std::function<bool(const PathKey &, const Mat4 &, const X3DNode *, bool)>;
  bool visitVisiblePlacements(const VisiblePlacementVisitor &visit) const;

  // lightFrame — the lights and per-placement light sets as one immutable,
  // revisioned value (see LightFrame). Built on demand after fullSnapshot()
  // or delta(); a call that finds nothing changed returns the same object.
  // Its sets equal lightsOf() for every live id, and its lights equal
  // snapshotLights(), at the time of the call.
  std::shared_ptr<const LightFrame> lightFrame();

  // §24.4.4: the LocalFog list the RenderItem::localFog indices reference,
  // captured by the last fullSnapshot() or selection refresh. Resolve an item's
  // localFog index here; -1 means no LocalFog applies (global Fog governs).
  const std::vector<LocalFogDesc> &snapshotLocalFogs() const { return localFogs_; }

  // The context and scene this extractor reads, for helpers that need more
  // than the render feed (GltfWriter collects every Viewpoint through them).
  const X3DExecutionContext &context() const { return ctx_; }
  const Scene &scene() const { return scene_; }

  // camera — the bound Viewpoint resolved for the frame. viewMatrix from the ctx
  // (first-path-resolved, documented). fieldOfView read reflection-generic; an
  // OrthoViewpoint is surfaced ortho=true with its MFFloat {l,b,r,t} fieldOfView.
  CameraDesc camera() const { return camera(ctx_.activeLayer()); }
  // §35: the camera of `layer` (null = layer 0): its own bound Viewpoint. Only
  // the navigation layer follows navigation, head tracking and the host pose.
  // OrthoViewpoint.fieldOfView is an MFFloat {l,b,r,t}, surfaced verbatim;
  // perspective viewpoints carry an SFFloat min-dimension fieldOfView. A
  // LayoutLayer without a Viewpoint has the default OrthoViewpoint (§36.4.3).
  CameraDesc camera(const X3DNode *layer) const {
    return handOut(ctx_.cameraOf(layer), handedCameras_[layer]);
  }

  // lights — world-resolved active lights (recomputed full each call for the PoC;
  // few, cheap). Delegates to LightSystem's per-path accumulation (the worldOfRec
  // idiom), so a USE'd light under two Transforms is not first-path-collapsed.
  // For per-RenderItem light indices use snapshotLights() (the cached snapshot the
  // lightsOf() indices are positions in); this fresh collect is for standalone use.
  std::vector<LightDesc> lights() const { return lights(nullptr); }
  // §18.4.7: the lights of RenderedTexture `renderedTexture`'s scene (null:
  // the main scene, as lights()). Each scene's lights light only that scene.
  std::vector<LightDesc> lights(const X3DNode *renderedTexture) const;

  // projectors — the active §42 texture projectors, world-resolved like
  // lights() and recollected on each call. Each texture is resolved through
  // the TextureResolver (sharing the material texture memo), and aspectRatio
  // and the projection follow the resolved image's width / height. Scope with
  // projectorApplies(). Not tagged per RenderItem.
  std::vector<ProjectorDesc> projectors();

  // environmentLights — the active X3D 4.1 EnvironmentLights, world-resolved
  // like lights() and recollected on each call. diffuseTexture and
  // specularTexture are resolved through the TextureResolver (sharing the
  // material texture memo). Scope with environmentLightApplies(); light with
  // irradianceCoefficients() / evalIrradiance() and environmentDirection()
  // (EnvironmentLight.hpp). Not tagged per RenderItem.
  std::vector<EnvironmentLightDesc> environmentLights();

  // background — the bound Background value of the navigation layer: identity,
  // world orientation, sky/ground gradient, transparency and panorama faces
  // resolved through the TextureResolver (sharing the material texture memo), as
  // projectors() are. `revision` advances only when that value changes;
  // `backgroundChanged` says whether it differs from the previous background()
  // call's.
  BackgroundDesc background() const;
  // Read the active layer's background without consuming its change flag.
  BackgroundDesc currentBackground() const;
  // §35: the Background bound in `layer` (null = layer 0). The navigation
  // layer's carries the revision; another layer's is recomputed per call.
  BackgroundDesc background(const X3DNode *layer) const;

private:
  // Recompute the navigation layer's Background value and advance
  // backgroundRevision_ when it differs from the last published one. Returns the
  // current revision.
  std::uint64_t refreshBackground() const;

  BackgroundDesc computeBackground(const X3DNode *layer) const;

  // The value of Background/TextureBackground `b` (null: none) whose world
  // transform is `world`.
  BackgroundDesc backgroundOf(const X3DNode *b, Mat4 world) const;

public:

  // fog — the bound Fog's colour/type/range (§24.4.2), read reflection-generic.
  // visibilityRange is spec'd in the Fog node's local frame; it is surfaced here
  // scaled by the Fog's world scale (uniform exact; non-uniform -> mean column
  // norm, a documented approximation). fogChanged is surfaced for a caching
  // consumer. visibilityRange 0 disables fog (consumer-side).
  FogDesc fog() const { return fog(ctx_.activeLayer()); }
  // §35: the Fog bound in `layer` (null = layer 0).
  FogDesc fog(const X3DNode *layer) const { return handOut(currentFog(layer), handedFogs_[layer]); }

  // renderedTextures — every RenderedTexture in the scene (including those
  // used inside another one's scene) as of the last fullSnapshot()/delta(),
  // with this tick's draw/output decision (see RenderedTextureDesc). Draw
  // nested textures before the ones whose scenes use them. Without a
  // RenderedTextureSystem attached, an enabled texture draws every frame and
  // offers no output.
  std::vector<RenderedTextureDesc> renderedTextures() const;

  // generatedCubeMaps — every GeneratedCubeMapTexture sampled by a live
  // placement (material, back material or shader field) or by an active
  // EnvironmentLight, as of the last fullSnapshot()/delta(), with where to draw
  // it from, which placements to leave out and whether to draw it this frame
  // (GeneratedCubeMapDesc). Ordered by first use: EnvironmentLights, then
  // placements by RenderItemId.
  std::vector<GeneratedCubeMapDesc> generatedCubeMaps();

  // fontLibraries — every FontLibrary in the scene whose `load` is TRUE, as of
  // the last fullSnapshot()/delta(), in discovery order (FontLibrary.hpp). The
  // consumer's font backend loads them; call invalidateText() when the fonts it
  // serves change.
  std::vector<FontLibraryDesc> fontLibraries() const;

  /// Discover GeoMetadata independently of the rendered placements.
  std::vector<GeoMetadataDesc> geoMetadata() const;

  /// Resolve a hypertext link on request. Pending holds its place in URL order.
  /// The host resolver decides whether the external document is interpretable.
  AssetResult resolveGeoMetadata(const nodes::GeoMetadata &metadata,
                                 std::size_t *chosen = nullptr) const;

  // invalidateText — lay out every Text again on the next delta(), even
  // within the same scene tick, for a consumer whose set of fonts changed
  // (FontLibrary fonts arrived or were replaced): family resolution can change,
  // and Text that drew no glyph may now draw. invalidateGlyphs() covers only
  // Text bound to one atlas. Placed Text is reported in updatedGeometry.
  // Both also have an attached TextSystem lay Text out again and send the
  // §15.4.2 outputs that changed.
  void invalidateText();

  // §18.4.7 replaceImage FALSE: `url` with `frame` inserted before the file
  // extension ("shot.png", 3 -> "shot3.png"; no extension: appended).
  static std::string numberedUrl(const std::string &url, int frame);

  // The camera of RenderedTexture `texture`: its scene's first
  // X3DViewpointNode, else the navigation layer's bound Viewpoint.
  CameraDesc renderedCamera(const X3DNode *texture) const;

private:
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

  // The value of Fog `n` (null: none) whose world transform is `world`.
  FogDesc fogOf(const X3DNode *n, const Mat4 &world) const;

  FogDesc currentFog(const X3DNode *layer) const;

  // Flag `value` changed against the last value handed out from `last`
  // (CameraDesc / FogDesc), and remember it.
  static CameraDesc handOut(CameraDesc value, std::optional<CameraDesc> &last);
  static FogDesc handOut(FogDesc value, std::optional<FogDesc> &last);
  static BackgroundDesc handOut(BackgroundDesc value, std::optional<BackgroundDesc> &last);

public:

  // sceneWorldBounds — union over every emitted item of (its local mesh AABB
  // transformed by that item's per-path world matrix). Per-path-correct: it does
  // not use ctx.worldBounds(root), which is first-path and undercounts a second
  // USE placement.
  Aabb sceneWorldBounds() const;

  // Bounds of live visual placements for viewAll, before clipping to the
  // current camera. Works before the first extraction and after same-tick edits.
  static Aabb visibleGeometryBounds(const X3DExecutionContext &ctx);
  static X3DExecutionContext::SoundPlacements visibleSoundPlacements(const X3DExecutionContext &ctx);
  static std::vector<X3DExecutionContext::SoundInstance> visibleSoundInstances(const X3DExecutionContext &ctx);

  // §10.3.1: authored or computed boxes for selected placements with
  // bboxDisplay TRUE, in scene walk order, including hidden content.
  std::vector<BoundingBoxDisplayDesc> boundingBoxDisplays() const;

  // §28.4.4-28.4.6: the displayed radio PDU placements to visualize, in walk
  // order (see DisPduVisualDesc). Values are read at call time.
  std::vector<DisPduVisualDesc> disPduVisuals() const;

  // Counts Shapes with unsupported geometry by node type, accumulating since
  // the last fullSnapshot(). Recognized geometry that emits no mesh is excluded.
  // An externalGeometryResolver's Unsupported answers count here too.
  const std::map<std::string, int> &skippedGeometryCounts() const {
    return skippedGeometry_;
  }

  // Counts Shapes whose geometry an externalGeometryResolver answered Failed,
  // by node type, accumulating since the last fullSnapshot().
  const std::map<std::string, int> &failedGeometryCounts() const {
    return failedGeometry_;
  }

  // Latest refusal per geometry node in the current walk, updated on retry.
  // A new walk rebuilds the map. Keys are borrowed scene node identities.
  const std::unordered_map<const X3DNode *, ResourceDiagnostic> &geometryDiagnostics() const {
    return geometryDiagnostics_;
  }

  // true if the last fullSnapshot()/delta() walk (geometry OR light
  // collection) hit maxWalkVisits and stopped early — i.e. the returned
  // RenderDelta is a PARTIAL view of a pathologically wide (acyclic "doubling
  // DAG") scene. A graceful, non-throwing signal; reset at the start of each walk.
  bool budgetExceeded() const { return walkBudget_.tripped || collectTruncated_; }

  // Geometry nodes the last walk dropped for MeshBuildOptions::maxMeshVertices.
  std::size_t droppedForSize() const { return sizeDropped_.size(); }

  // §35 layer render list, in LayerSet.order (see LayerDesc). Read live, so a
  // host can call it every frame; a LayerSet.order edit also replaces the
  // RenderItem baseline through delta(). Without a LayerSet: one entry, layer 0.
  std::vector<LayerDesc> layers() const;

private:
  friend class x3d::runtime::RuntimeSession;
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
  // A structural edit supplies the children to visit under its one verified
  // root. A selection change takes the current choice at each changed path.
  bool refreshSelectionScoped(RenderDelta &delta, std::vector<PathKey> changed,
                              std::optional<std::span<const SFNode>> children = {});
  bool refreshStructureScoped(RenderDelta &delta);
  void forgetInlineNodes();

  // The base URL recorded for `n` (Scene::nodeBaseUrls), else the configured
  // base. nodeBaseUrls is keyed by ownership, so a raw pointer needs a scan;
  // memoize the last answer until the scene topology changes (which is how
  // nodes and their base entries come and go) so background() stays O(1).
  const std::string &baseUrlOf(const X3DNode *n) const;

  // Re-collect the rendered light list and the dependencies that decide when
  // to collect it again; snapshotLights() indices are left as they are.
  std::vector<LightDesc> collectTrackedLights();
  // Retake census_ when forced or when the scene topology revision moved.
  void refreshCensus(bool force);

  // An LOD the geometry walk also selects is compared by selectionPlacements_.
  void dropCoveredLightSelections();

  RenderDelta replacementSnapshot();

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
    const SceneExtractor &self;
    explicit ViewScope(const SceneExtractor &s) : self(s) {
      if (self.viewScopes_++ == 0) self.viewMemo_.clear();
    }
    ~ViewScope() {
      if (--self.viewScopes_ == 0) self.viewMemo_.clear();
    }
    ViewScope(const ViewScope &) = delete;
    ViewScope &operator=(const ViewScope &) = delete;
  };
  // §35: each layer is seen by its own viewer. One pass reads each layer's
  // eye/up once (memoized per layer while a ViewScope is open).
  const std::pair<SFVec3f, SFVec3f> &passView(const X3DNode *layer) const;
  // The viewer of a layer (null = layer 0) or of a RenderedTexture's scene.
  std::pair<SFVec3f, SFVec3f> viewOf(const X3DNode *scope) const;
  // The navigation layer's viewer (lights, projectors and other scene-wide reads).
  SFVec3f eyeWorld() const { return eyeWorld(ctx_.activeLayer()); }
  SFVec3f upWorld() const { return upWorld(ctx_.activeLayer()); }
  SFVec3f eyeWorld(const X3DNode *layer) const {
    return viewScopes_ ? passView(layer).first : viewOf(layer).first;
  }
  SFVec3f upWorld(const X3DNode *layer) const {
    return viewScopes_ ? passView(layer).second : viewOf(layer).second;
  }
  // The viewer of the RenderedTexture scene or layer a root..node path is in.
  static const X3DNode *viewScopeOf(const PathKey &path);
  SFVec3f eyeWorld(const PathKey &path) const { return eyeWorld(viewScopeOf(path)); }
  SFVec3f upWorld(const PathKey &path) const { return upWorld(viewScopeOf(path)); }
  mutable int viewScopes_ = 0;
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

  const LocalXf &localXfOf(const X3DNode *n, LocalXfCache &cache) const;

  Mat4 worldAlongPath(const PathKey &path, LocalXfCache &cache) const;

  void reaccumulateWorld(RenderItemId id, LocalXfCache &cache) {
    items_[id].worldTransform = worldAlongPath(items_[id].path, cache);
  }

  bool hasExternalGeometryResolver() const;

  ExternalGeometryResult resolveExternalGeometry(const X3DNode *geom);

  // Counts remain per placement and include refusals during refresh.
  void countGeometryRefusal(const X3DNode *geom, ExternalGeometryStatus status);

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
                                     WalkBudget budget = WalkBudget(kMaxGraphWalkVisits));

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
    // All USEs share the first copy or normal pass for this geometry.
    std::shared_ptr<MeshPublication> publication{};
    // Generated bind normals by source coordinate, or empty for a split mesh.
    mutable std::shared_ptr<const std::vector<SFVec3f>> skinNormals{};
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
    bool canEditStructure() const;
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
  using PathIndex = std::unordered_multimap<std::size_t, RenderItemId>;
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
  std::unordered_map<PathKey, const X3DNode *, PathKeyHash, PathKeyEqual> selectionPlacements_;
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

#endif // X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_HPP
