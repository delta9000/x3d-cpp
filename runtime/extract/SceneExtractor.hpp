// Turns the running scene into a flat list of placements to draw, and reports
// what changed after each tick.
// Render placements use full path identity; geometry and material content may be
// shared across USE placements. World matrices are accumulated along each path.
// Producer and consumer share one thread; mutable caches are not thread-safe.
#ifndef X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_HPP
#define X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_HPP

#include "AssetResolver.hpp"
#include "FontLibrary.hpp"
#include "HAnimSkin.hpp" // Renderers read the binding and evaluate the pose.
#include "Layering.hpp" // Renderers use layerOfPath and the context's LayerIndex.
#include "LayoutFrames.hpp" // Session picks use FrameSource and renderers set Surface.
#include "NormalFrameStream.hpp"
#include "MeshBuilder.hpp"
#include "RenderPlacement.hpp"
#include "TextureOutputs.hpp"
#include "TextureResolver.hpp"
#include "VisiblePlacements.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::nodes { class GeoMetadata; }
namespace x3d::runtime {
class RuntimeSession;
class Scene;
}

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

  bool appliesToScene() const;
};

/// A MovieTexture (§18.4.2) for the host's decoder. Borrows the node.
struct MovieDesc {
  nodes::MovieTexture *node = nullptr;
  std::vector<std::string> urls; ///< In preference order; empty while load is FALSE.
  std::string baseUrl;
  std::uint64_t refreshGeneration = 0; ///< Changes when autoRefresh asks for the url again.
  std::uint64_t refresh = 0;           ///< As TextureRef::refresh.
  double time = 0.0;                   ///< MediaTimeSystem::movieFrameTime().
};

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

class SceneExtractor {
public:
  // `ctx` and `scene` are borrowed and must outlive the extractor; `ctx` must
  // have been built from `scene`. `meshOptions` sets tessellation density, fonts,
  // shaders and walk limits. The SDK never decodes image bytes: textureResolver
  // returns the pixels of each url texture, which arrive on
  // TextureRef::resolvedPixels. The default always answers Failed.
  // textureResolverWithBase, when set, is used instead and also gets the source
  // directory of the node, or `baseUrl`. resourceResolver loads the bytes of
  // external geometry and GeoMetadata documents.
  SceneExtractor(const X3DExecutionContext &ctx, const Scene &scene,
                 MeshBuildOptions meshOptions = {},
                 TextureResolver textureResolver = makeNullTextureResolver(),
                 TextureResolverWithBase textureResolverWithBase = {},
                 std::string baseUrl = {}, ResourceResolver resourceResolver = {});
  SceneExtractor(const SceneExtractor &);
  SceneExtractor(SceneExtractor &&) noexcept;
  ~SceneExtractor();

  // fullSnapshot — one full walk rebuilds the path index, per-item records,
  // dependency indices and entry matrices, and returns every item in
  // `added` (so frame 0 and frame N share one upload path).
  // A set MeshBuildOptions::budget cancel flag or a passed deadline throws
  // OperationCancelled; call fullSnapshot() again afterwards to re-baseline.
  // An optional zero-based view selects the navigation layer's LOD and
  // Billboard eye. A missing/unusable view throws std::out_of_range.
  RenderDelta fullSnapshot(std::optional<std::size_t> view = std::nullopt);

  // Publish a change to a host atlas after its new glyph data is available.
  // Call on the extractor thread. The next delta refreshes affected Text
  // meshes, even within the same scene tick; multiple bumps coalesce.
  void invalidateGlyphs(GlyphAtlasId atlas);

  // delta — incremental change channel. Reads ctx.dirtyTracker() once for the
  // current tick and partitions the changed nodes into RenderDelta buckets.
  // Geometry/material/TRS-only ticks stay incremental unless a changed frame
  // also owns scoped descriptors (ClipPlane/LocalFog); those need replacement.
  //
  // Before the first snapshot, delta() returns a full snapshot. Repeated calls
  // within one tick return glyph atlas invalidations only. Between-tick field
  // writes are published after the next tick propagates transforms and bounds.
  // The guard uses tickGeneration(), because a paused or replaying clock may
  // repeat context().now().
  //
  // A changed frame updates the transforms of its placements. Geometry and
  // material inputs update the corresponding buckets independently. Texture
  // coordinates can affect both. Switch and LOD changes retain placement IDs
  // and meshes. Verified Inline batches and addChildren can refresh just
  // the affected subtrees.
  // A replacement removes all old live IDs and adds the new live set.
  // One baseline per extractor. Changing the view replaces that baseline.
  RenderDelta delta(std::optional<std::size_t> view = std::nullopt);

  // Dense-id accessors (the consumer keys arrays on RenderItemId).
  const RenderItem &item(RenderItemId id) const;
  // Allocated dense slots, including dormant removed items; consume deltas to
  // track the live set. Initially empty placements allocate no slot.
  std::size_t itemCount() const;

  // What a zero scale on one of `transforms` keeps out of the snapshot (§10.4.4),
  // placed as if each zero component were 1, for an exporter that writes the
  // animation growing it. Walks the scene again, and may ask the resolvers and
  // fonts again; this extractor's items and next delta() stay as they are.
  // Geographic frames, and a zero scale on a node not listed, still hide.
  std::vector<RenderItem>
  zeroScaleItems(const std::unordered_set<const X3DNode *> &transforms) const;

  // The live ids in the order a full walk of the scene meets their placements,
  // as of the last fullSnapshot()/delta(). Draw in this order for the picture a
  // fresh snapshot gives: it decides coplanar surfaces and blended surfaces at
  // one distance. Ids follow it only until a delta adds a placement. A delta
  // without additions keeps the order of the remaining ids.
  const std::vector<RenderItemId> &placementOrder() const;

  // Dense ID -> bit i for each of up to 16 views, which need not be the
  // registered ones. Uses each view's matrix, depth range and pixel size; an
  // unknown size keeps points and lines, whose screen-space width is unknown.
  void visiblePlacements(std::span<const ViewVolume> views, std::span<std::uint16_t> masks) const;

  // The box of a live placement in its mesh's own frame, before
  // worldTransform: once per shared mesh, so repeated calls are cheap. A
  // skinned item gives its undeformed mesh, a particle system the particles of
  // the last tick. Empty when it has no vertices or a coordinate is not finite.
  Aabb localBounds(RenderItemId id) const;

  // The tessellation options every buildLocalMesh() call uses, so a caller
  // re-tessellating a geometry (glTF morph targets) matches the items' meshes.
  const MeshBuildOptions &meshOptions() const;

  // X3D 4.1: the ImageTexture surfaces resolved since the last call (by the
  // walk or by projectors()), for reportTextureLoads() (TextureOutputs.hpp).
  // The extractor never writes the scene; RuntimeSession forwards these after
  // each fullSnapshot()/delta(), and a host driving the extractor directly does
  // the same.
  std::vector<TextureLoad> takeTextureLoads();

  // Whether `url` of the ImageTexture, ImageCubeMapTexture or ImageTexture3D
  // `texture` decodes through this extractor's texture resolver, sharing its
  // decode memo. nullopt without a resolver (the null stub included): the
  // host then decodes outside the SDK. Used by LoadSensor (§9.4.3).
  std::optional<TextureResolveStatus> probeTextureDecode(
      const std::shared_ptr<X3DNode> &texture, const std::string &url);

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

  // One (a,b,orientation,0) per original indexed triangle. The tangent is
  // proportional to a*(P1-P0) + b*(P2-P0) with posed positions. Zero orientation
  // means singular UVs. A zero count indicates an unsupported mapping.
  NormalFrameStream normalFrameStream(RenderItemId id) const;
  // Cache probe only. A miss can still have a usable generated stream.
  std::shared_ptr<const std::vector<SFVec4f>> normalMapFrames(RenderItemId id) const {
    return normalFrameStream(id).cached;
  }

  // GPU skinning input for a skin item (ADR-0055): what deformedMesh computes,
  // split into the part fixed by the mesh and binding (skinStream) and the
  // part each pose changes (skinFrame). For corner i with source
  // s = cornerSource[i] != kKeepCorner, and q = binding.bindPositions[s] +
  // preOffset[s]:
  //   position = (s has influences ? sum w * palette[j] * q : q) + postOffset[s]
  //   normal   = s has influences ? unit(sum w * normalPalette[j] * cornerNormal[i])
  //                               : cornerNormal[i]
  // over the influences of s whose joint is below palette.size(). A unit of a
  // zero or non-finite sum is cornerNormal[i]. A corner with kKeepCorner, and
  // every normal when cornerNormal is empty, keeps the item's mesh value.
  // Tangents take palette[j] in the normal's place. Both are null/empty for an
  // item without a skin.
  static constexpr std::uint32_t kKeepCorner = 0xFFFFFFFFu;
  struct SkinStream {
    std::shared_ptr<const hanim::SkinBinding> binding;
    std::vector<std::uint32_t> cornerSource;  // per mesh vertex
    std::vector<SFVec3f> cornerNormal;        // per mesh vertex, or empty
  };
  SkinStream skinStream(RenderItemId id) const;
  struct SkinFrame {
    std::vector<Mat4> palette;        // D_j = C_j B_j^-1, humanoid-local
    std::vector<Mat4> normalPalette;  // (D_j^-1)^T
    // Per binding source, empty when the binding has no displacers:
    // humanoid displacers before skinning, joint displacers after it.
    std::vector<SFVec3f> preOffset, postOffset;
    std::vector<SFVec3f> posedPositions;  // per binding source, deformed
  };
  SkinFrame skinFrame(RenderItemId id) const;

  // Reverse indices used by delta().
  // Each returns the RenderItemIds affected by a change on the given node; an
  // unknown node yields a stable empty vector (no allocation churn for misses).
  const std::vector<RenderItemId> &transformDepsOf(const X3DNode *n) const;
  const std::vector<RenderItemId> &geomDepsOf(const X3DNode *n) const;
  const std::vector<RenderItemId> &materialDepsOf(const X3DNode *n) const;

  // entryMatrixOf — the accumulated worldM in effect above an interior path-node
  // (keyed by that node). Used by a DirtyChildren subtree re-walk to resume from
  // the correct entry matrix in O(subtree) without reading TransformSystem.world_.
  // Returns identity for an unknown node.
  Mat4 entryMatrixOf(const X3DNode *n) const;

  // lightsOf — indices into snapshotLights() (not lights()) for the lights
  // that illuminate this placement. Global lights appear for every item; scoped
  // (global=false) lights appear only when their scopeRoot is an ancestor-or-equal
  // of the item's path. Read it again after a delta() with lightsChanged: a
  // light that arrives or leaves can shift the indices of every placement.
  const std::vector<std::size_t> &lightsOf(RenderItemId id) const;

  // ISO/IEC 19775-1 §17.3.1: snapshotLights is the light list the lightsOf()
  // indices reference. fullSnapshot() refreshes it, and so does a delta() that
  // sets lightsChanged, which also refreshes the indices of every live item.
  const std::vector<LightDesc> &snapshotLights() const;

  /// Visit current presentation placements without building meshes or advancing
  /// extraction. Return false if the configured traversal budget was exhausted.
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
  const std::vector<LocalFogDesc> &snapshotLocalFogs() const;

  // The context and scene this extractor reads, for helpers that need more
  // than the render feed (GltfWriter collects every Viewpoint through them).
  const X3DExecutionContext &context() const;
  const Scene &scene() const;

  // camera — the navigation layer's camera for this frame: the bound viewpoint
  // with navigation, head tracking or the host's viewer pose applied. A USE'd
  // Viewpoint resolves through its first placement. An OrthoViewpoint sets
  // ortho and orthoFieldOfView {l, b, r, t}.
  CameraDesc camera() const;
  // §35: the camera of `layer` (null = layer 0): its own bound Viewpoint. Only
  // the navigation layer follows navigation, head tracking and the host pose.
  // A LayoutLayer without a Viewpoint has the default OrthoViewpoint (§36.4.3).
  CameraDesc camera(const X3DNode *layer) const;

  // lights — the active lights in world space, collected again on each call. A
  // USE'd light gives one entry per placement. lightsOf() indices do not refer
  // to this list; use snapshotLights() or lightFrame() with them.
  std::vector<LightDesc> lights() const;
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

  // projectedLightRevisions — what changed in projectors() and
  // environmentLights() since the last call. No delta() flag covers them, and
  // this compares the lists without handing out their pixels.
  struct ProjectedLightRevisions {
    // Any value, then the changes that need more than new values: the number
    // of lights, their textures, scopes, layers or whether an EnvironmentLight
    // has diffuseCoefficients.
    std::uint64_t projectors = 1, projectorBindings = 1;
    std::uint64_t environmentLights = 1, environmentLightBindings = 1;
  };
  ProjectedLightRevisions projectedLightRevisions();

  // background — the bound Background value of the navigation layer: identity,
  // world orientation, sky/ground gradient, transparency and panorama faces
  // resolved through the TextureResolver (sharing the material texture memo), as
  // projectors() are. `revision` advances only when that value changes;
  // `backgroundChanged` says whether it differs from the previous background()
  // call's.
  BackgroundDesc background() const;
  // NavigationInfo headlight on the active layer.
  bool headlight() const;
  // Read the active layer's background without consuming its change flag.
  BackgroundDesc currentBackground() const;
  // §35: the Background bound in `layer` (null = layer 0). The navigation
  // layer's carries the revision; another layer's is recomputed per call.
  BackgroundDesc background(const X3DNode *layer) const;

  // fog — the bound Fog's colour, type and range (§24.4.2). visibilityRange is
  // in world units: the authored range times the Fog's world scale (the mean
  // axis scale when it is not uniform). 0 means no fog. fogChanged compares with
  // the previous call for the same layer.
  FogDesc fog() const;
  // §35: the Fog bound in `layer` (null = layer 0).
  FogDesc fog(const X3DNode *layer) const;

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
  // placements in placementOrder(). Reads the sampling placements and the paths to
  // EnvironmentLights only, so it is cheap to call every frame.
  std::vector<GeneratedCubeMapDesc> generatedCubeMaps();

  // fontLibraries — every FontLibrary in the scene whose `load` is TRUE, as of
  // the last fullSnapshot()/delta(), in discovery order (FontLibrary.hpp). The
  // consumer's font backend loads them; call invalidateText() when the fonts it
  // serves change.
  std::vector<FontLibraryDesc> fontLibraries() const;

  /// Every MovieTexture in the scene, drawn or not, as of the last tick, in the
  /// order they joined it. Empty without a MediaTimeSystem.
  std::vector<MovieDesc> movies() const;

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

  // sceneWorldBounds — union over every emitted item of (its local mesh AABB
  // transformed by that item's per-path world matrix). Per-path-correct: it does
  // not use ctx.worldBounds(root), which is first-path and undercounts a second
  // USE placement.
  // A particle system counts its GEOMETRY template, not its live particles, so
  // a camera fitted to the box does not follow them; localBounds has their box.
  Aabb sceneWorldBounds() const;

  // §10.3.1: authored or computed boxes for selected placements with
  // bboxDisplay TRUE, in scene walk order, including hidden content.
  std::vector<BoundingBoxDisplayDesc> boundingBoxDisplays() const;

  // §28.4.4-28.4.6: the displayed radio PDU placements to visualize, in walk
  // order (see DisPduVisualDesc). Values are read at call time.
  std::vector<DisPduVisualDesc> disPduVisuals() const;

  // Counts Shapes with unsupported geometry by node type, accumulating since
  // the last fullSnapshot(). Recognized geometry that emits no mesh is excluded.
  // An externalGeometryResolver's Unsupported answers count here too.
  const std::map<std::string, int> &skippedGeometryCounts() const;

  // Counts Shapes whose geometry an externalGeometryResolver answered Failed,
  // by node type, accumulating since the last fullSnapshot().
  const std::map<std::string, int> &failedGeometryCounts() const;

  // Latest refusal per geometry node in the current walk, updated on retry.
  // A new walk rebuilds the map. Keys are borrowed scene node identities.
  const std::unordered_map<const X3DNode *, ResourceDiagnostic> &geometryDiagnostics() const;

  // true if the last fullSnapshot()/delta() walk (geometry OR light
  // collection) hit maxWalkVisits and stopped early — i.e. the returned
  // RenderDelta is a PARTIAL view of a pathologically wide (acyclic "doubling
  // DAG") scene. A graceful, non-throwing signal; reset at the start of each walk.
  bool budgetExceeded() const;

  // Geometry nodes the last walk dropped for MeshBuildOptions::maxMeshVertices.
  std::size_t droppedForSize() const;

  // §35 layer render list, in LayerSet.order (see LayerDesc). Read live, so a
  // host can call it every frame; a LayerSet.order edit also replaces the
  // RenderItem baseline through delta(). Without a LayerSet: one entry, layer 0.
  std::vector<LayerDesc> layers() const;
  // The part of the surface a layer's viewport takes: all of it for layer 0.
  static ViewportFractions viewportOf(const X3DNode *layer);

  // The live item drawn for a placement path, such as a pick's.
  std::optional<RenderItemId> placement(const PathKey &path) const;

  // Hand this extractor's texture resolver to the context's autoRefresh. The
  // constructor and each texture load do so. Call it after adding the system.
  void configureTextureRefresh() const;

private:
  struct Impl;
  explicit SceneExtractor(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;

  struct SkinNormals;
  SkinNormals skinNormalsOf(const RenderItem &rec) const;
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_HPP
