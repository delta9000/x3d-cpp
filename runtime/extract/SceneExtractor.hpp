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
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime::extract {

using namespace x3d::core;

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
inline bool projectorApplies(const ProjectorDesc &p, const RenderItem &item) {
  // §18.4.7: a projector lights only the scene (main or RenderedTexture) it is in.
  if (p.renderedScene != item.renderedTexture) return false;
  if (p.global || !p.scopeRoot) return true;
  return p.scopePath.size() <= item.path.size() &&
      std::equal(p.scopePath.begin(), p.scopePath.end(), item.path.begin());
}

/// A global EnvironmentLight lights every placement of its scene; a scoped one
/// only placements whose path passes through its enclosing grouping placement.
inline bool environmentLightApplies(const EnvironmentLightDesc &L, const RenderItem &item) {
  if (L.renderedScene != item.renderedTexture) return false;
  if (L.global || !L.scopeRoot) return true;
  return L.scopePath.size() <= item.path.size() &&
         std::equal(L.scopePath.begin(), L.scopePath.end(), item.path.begin());
}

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
                 std::string baseUrl = {}, ResourceResolver resourceResolver = {})
      : ctx_(ctx), scene_(scene), meshOptions_(std::move(meshOptions)),
        textureResolver_(std::move(textureResolver)),
        textureResolverWithBase_(std::move(textureResolverWithBase)),
        baseUrl_(std::move(baseUrl)),
        resourceResolver_(resourceResolver
                              ? std::make_shared<ResourceResolver>(std::move(resourceResolver))
                              : nullptr) {}

  // fullSnapshot — one full walk; (re)builds the PathIndex + per-item records +
  // the dependency indices + the entry-matrix cache and returns every item in
  // `added` (so frame 0 and frame N share one upload path).
  // A set MeshBuildOptions::budget cancel flag or a passed deadline throws
  // OperationCancelled; call fullSnapshot() again afterwards to re-baseline.
  RenderDelta fullSnapshot() { return finished(snapshot(false)); }

  // Publish a change to a host atlas after its new glyph data is available.
  // Call on the extractor thread. The next delta refreshes affected Text
  // meshes, even within the same scene tick; multiple bumps coalesce.
  void invalidateGlyphs(GlyphAtlasId atlas) {
    ++glyphAtlasRevisions_[atlas];
    invalidatedGlyphAtlases_.insert(atlas);
  }

private:
  using ExternalGeometryStatus = ExternalGeometryResult::Status;
  struct ExternalGeometryAnswer {
    ExternalGeometryStatus status = ExternalGeometryStatus::Pending;
    RenderItemId firstItem = 0; // Used for Ready answers.
  };
  using ExternalGeometryAnswers = std::unordered_map<const X3DNode *, ExternalGeometryAnswer>;

  // Selection-only walks keep path identities and immutable mesh payloads.
  RenderDelta snapshot(bool retainPaths) {
    const ViewScope view(*this);
    syncSkinChanges();
    visibility_ = currentVisibilityInputs();
    if (!retainPaths) { items_.clear(); index_.clear(); }
    transformDeps_.clear();
    viewDependentItems_.clear();
    selectionPlacements_.clear();
    lightDeps_.clear();
    geomDeps_.clear();
    skinPoseDeps_.clear();
    skinBindingDeps_.clear();
    skinBindFrames_.clear();
    skinDisplacerInputs_.clear();
    materialDeps_.clear();
    itemStateDeps_.clear();
    scopedStateDeps_.clear();
    viewScopedFrames_.clear();
    geomOwners_.clear();
    if (!retainPaths) { geomVersions_.clear(); meshContentVersions_.clear(); }
    unplacedGeometry_.clear();
    unplacedPaths_.clear();
    entryMatrix_.clear();
    skippedGeometry_.clear(); // Recount unsupported drops for this full walk.
    failedGeometry_.clear();
    geometryDiagnostics_.clear();
    // ADR-0045: a full walk is authoritative — it must re-read current field
    // state, so no mesh survives from a previous snapshot. Within this walk the
    // caches then collapse N placements onto one build/one allocation.
    if (!retainPaths) {
      rawMeshCache_.clear();
      displacedMeshCache_.clear();
      bakedMeshCache_.clear();
      glyphAtlasDeps_.clear();
      invalidatedGlyphAtlases_.clear();
      dormantGeometry_.clear();
      dormantOwners_.clear();
      textureMemo_.clear();
      // Node-keyed state that outlives a walk must not survive its node: a new
      // node allocated at a freed address would inherit it (ABA). zeroScaled_
      // is refilled by this walk; skin bindings (which hold raw joint pointers)
      // and hand-out state keep only entries for nodes still in the scene. A
      // live humanoid's binding is dropped by syncSkinChanges when its joints
      // change.
      zeroScaled_.clear();
      pruneDeadNodeKeys();
    } else if (textInvalidated_) {
      std::vector<const X3DNode *> texts;
      for (const auto &cached : rawMeshCache_)
        if (dynamic_cast<const x3d::nodes::Text *>(cached.first)) texts.push_back(cached.first);
      for (const auto &cached : displacedMeshCache_)
        if (dynamic_cast<const x3d::nodes::Text *>(cached.first.first))
          texts.push_back(cached.first.first);
      for (const X3DNode *text : texts) {
        evictMeshCache(text);
        advanceGeometryVersion(text);
      }
    }
    textInvalidated_ = false; // every Text is laid out on this walk
    pendingMaterials_.clear();
    pendingGeometry_.clear();
    shaderMemo_.clear();
    ++shaderEpoch_; // re-select every Appearance's shader on this walk.

    // one node-visit budget shared across this snapshot's light collection
    // and geometry walk, bounding an acyclic "doubling DAG" fan-out.
    // Lights, LocalFogs and geometry each walk the scene with their own
    // budget, so a wide flat scene cannot spend the geometry walk's visits.
    meshOptions_.budget.check("fullSnapshot");
    walkBudget_ = WalkBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
    sizeDropped_.clear();
    WalkBudget lightBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
    WalkBudget fogBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);

    // collect all active lights once per snapshot. emit() uses this to
    // tag each RenderItem with the lights whose scope covers its PathKey.
    LightSystem ls = lightSystem();
    lights_ = ls.collect(scene_, ctx_.geoProjection(), lightBudget,
                         eyeWorld(), &lightDeps_,
                         upWorld());

    // §24.4.4: collect all enabled LocalFogs once per snapshot. emit() tags each
    // RenderItem with the nearest one whose scopePath prefixes its PathKey.
    LocalFogSystem lfs;
    lfs.renderedEye = [this](const X3DNode *texture) { return eyeWorld(texture); };
    localFogs_ = lfs.collect(scene_, ctx_.geoProjection(), fogBudget,
                             eyeWorld(),
                             &scopedStateDeps_);
    collectTruncated_ = lightBudget.tripped || fogBudget.tripped;

    const auto fogDeps = scopedStateDeps_;
    for (const X3DNode *node : fogDeps)
      if (auto origin = geombounds::getNode(*node, "geoOrigin"))
        scopedStateDeps_.insert(origin.get());

    RenderDelta delta;
    // root-level ClipPlanes are walked in document order too, so a
    // root plane affects the following root nodes. activeClips_ is reset here and
    // scoped per grouping node inside walk().
    activeClips_.clear();
    const PathKey rootPath;
    // §35.4.2: with a LayerSet, the content outside it is layer 0, rendered only
    // when LayerSet.order lists ordinal 0.
    const X3DNode *layerSet = rootLayerSet();
    const bool layerZeroRendered = !layerSet || layerSetOrderLists(*layerSet, 0);
    ExternalGeometryAnswers externalAnswers;
    for (const auto &root : scene_.rootNodes) {
      if (!root) continue;
      if (maybeClipPlane(root.get(), Mat4::identity(), rootPath)) continue;
      if (root.get() != layerSet && !layerZeroRendered) continue;
      PathKey path;
      walk(root.get(), Mat4::identity(), path, delta, externalAnswers);
    }
    // §18.4.7: each RenderedTexture's scene, on paths starting at the texture
    // node (the origin of its children); ClipPlanes there scope as at a root.
    renderedTextureNodes_ = rendered::collect(scene_);
    fontLibraryNodes_ = collectFontLibraries(scene_);
    for (const X3DNode *texture : renderedTextureNodes_) {
      activeClips_.clear();
      PathKey path{texture};
      for (const auto &child : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
               *texture, "children", {})) {
        if (!child || maybeClipPlane(child.get(), Mat4::identity(), path)) continue;
        walk(child.get(), Mat4::identity(), path, delta, externalAnswers);
      }
    }
    liveIds_.clear();
    liveIds_.insert(delta.added.begin(), delta.added.end());
    dropCoveredLightSelections();
    if (!retainPaths) publishedLights_ = lights_;
    delta.cameraChanged = true;
    deltaCamera_ = ctx_.cameraOf(ctx_.activeLayer());
    delta.backgroundChanged = true;
    deltaBackgroundRevision_ = refreshBackground();
    delta.fogChanged = true;
    deltaFog_ = currentFog(ctx_.activeLayer());
    delta.lightsChanged = true;
    lightFrameDirty_ = true;
    snapped_ = true;
    topologyRevision_ = ctx_.sceneTopologyRevision();
    lastDeltaGen_ = ctx_.tickGeneration(); // seed the one-delta-per-tick guard.
    return delta;
  }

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
  //       re-accumulate each dependent item's worldTransform along its stored
  //       PathKey (O(path) per item) — never ctx.worldTransform() (first-path).
  //   * DirtyField & n in geomDeps_  =>  bump GeomId.contentVersion + re-extract
  //       the local mesh => updatedGeometry. Gated on the DirtyField bit, not the
  //       bare DirtyBounds bit (ancestor-scale animation sets DirtyBounds on the
  //       Transform/ancestors via BoundsSystem.recomputeUp, never DirtyField on
  //       the geometry leaf — so a parent scale does not pollute updatedGeometry).
  //   * DirtyField & n in materialDeps_  =>  re-read the MaterialDesc from the
  //       owning Shape's Appearance => updatedMaterial.
  //   * Switch/LOD selection => active-path walk retaining IDs and mesh caches.
  //   * Shape/scoped-descriptor dependencies or any DirtyChildren => one full
  //       replacement snapshot (bounded scene walk),
  //       before reading stale paths. All old live ids removed, current ids added.
  RenderDelta delta() { return finished(deltaWalk()); }

private:
  // `truncated` for the walk that produced `d`; checks the caller budget first.
  RenderDelta finished(RenderDelta d) const {
    d.truncated = budgetExceeded() || !sizeDropped_.empty();
    return d;
  }

  RenderDelta deltaWalk() {
    meshOptions_.budget.check("delta");
    // The live fields and paths can already differ from the last completed
    // tick. Wait for derived state before reading them through the baseline.
    if (ctx_.hasPendingFieldChanges()) return {};
    const ViewScope view(*this);
    // No baseline yet — a full snapshot is the baseline (see contract above).
    if (!snapped_) return fullSnapshot();

    if (topologyRevision_ != ctx_.sceneTopologyRevision())
      return replacementSnapshot();

    const std::uint64_t gen = ctx_.tickGeneration();
    if (gen == lastDeltaGen_) {
      RenderDelta delta;
      if (invalidatedGlyphAtlases_.empty() && !textInvalidated_) return delta;
      std::unordered_map<const X3DNode *, GeometryChange> changes;
      appendAtlasInvalidations(changes);
      appendTextInvalidation(changes);
      LocalXfCache localXf;
      for (const auto &[geom, change] : changes)
        refreshGeometry(geom, change, delta, localXf);
      updateLiveGeometry(delta);
      return delta;
    }

    // A node-reference change can invalidate stored paths and
    // reverse dependencies, including pointers to already-destroyed nodes.
    // Inspect flags without dereferencing those nodes, before any incremental
    // traversal. One authoritative rebuild handles all structural edits this
    // tick, shared placements, same-path geometry replacement and reattachment.
    // Consumers apply removed before added: dense IDs may be reused.
    for (const X3DNode *n : ctx_.dirtyTracker().changedNodes())
      if (ctx_.dirtyTracker().flags(n) & DirtyChildren)
        return replacementSnapshot();
    // A scale that became or stopped being zero changes which subtree is
    // displayed (§10.4.4); the transform-only path cannot add or remove items.
    for (const X3DNode *n : ctx_.dirtyTracker().changedNodes())
      if ((ctx_.dirtyTracker().flags(n) & DirtyLocalTransform) &&
          zeroScale(n) != (zeroScaled_.count(n) != 0))
        return replacementSnapshot();

    // Selection is per placement; a node's level_changed announcement
    // cannot describe every USE path. Retain even empty selections and compare
    // their current per-path choice before consuming this tick's baseline.
    bool selectionChanged = false;
    LocalXfCache localXf;
    for (const auto &[path, previous] : selectionPlacements_) {
      auto selected = traversedChild(*path.back(), worldAlongPath(path, localXf),
                                     eyeWorld(path));
      if (selected.get() != previous) selectionChanged = true;
    }

    // Clip planes below a Billboard also depend on the tracked eye/up, which
    // need not dirty any scene node. Compare only those recorded scope paths;
    // per-item transform updates cannot publish a changed world-plane equation.
    for (const auto &[path, previous] : viewScopedFrames_)
      if (worldAlongPath(path, localXf).m != previous.m)
        return replacementSnapshot();

    // RenderDelta has no per-item castShadow/clip/local-fog-index channel.
    // Replace the baseline instead of silently changing descriptors under a
    // transform/material notification. Dependencies are recorded independently
    // of emitted geometry, including disabled state and empty placements.
    for (const X3DNode *n : ctx_.dirtyTracker().changedNodes()) {
      const unsigned flags = ctx_.dirtyTracker().flags(n);
      if (((flags & DirtyField) && (itemStateDeps_.count(n) ||
                                   dynamic_cast<const x3d::nodes::HAnimHumanoid *>(n) != nullptr)) ||
          ((flags & (DirtyField | DirtyLocalTransform | DirtyWorldTransform)) &&
           scopedStateDeps_.count(n)))
        return replacementSnapshot();
    }

    // This optional item descriptor has no narrow RenderDelta update channel.
    // Check current values before consuming the baseline: only an actual hint
    // change requires remove-before-add replacement (not every camera tick).
    const auto visibility = currentVisibilityInputs();
    LocalXfCache visibilityFrames;
    if (visibilityHintsChanged(visibility, visibilityFrames))
      return replacementSnapshot();
    visibility_ = visibility;

    lastDeltaGen_ = gen;
    ++shaderEpoch_; // a refreshed Appearance re-selects once per delta.
    const auto changedSkins = syncSkinChanges();

    // fresh node-visit budget for this tick's incremental re-walks (a dirty
    // subtree can also be a wide acyclic fan-out).
    walkBudget_ = WalkBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
    sizeDropped_.clear();

    RenderDelta delta;
    const DirtyTracker &dirty = ctx_.dirtyTracker();
    std::unordered_set<RenderItemId> transformSeen, materialSeen;
    // Shared across every reaccumulateWorld() in this delta() so a transform that
    // sits on the path of many dirty items is recomposed once, not once per item.

    // A dormant (deselected, still cached) geometry whose source changed must
    // not be reselected with its old bytes or GeomId.
    if (!dormantGeometry_.empty())
      for (const X3DNode *n : dirty.changedNodes()) {
        if (!(dirty.flags(n) & DirtyField)) continue;
        auto owners = dormantOwners_.find(n);
        if (owners == dormantOwners_.end()) continue;
        for (const X3DNode *geom : owners->second)
          if (dormantGeometry_.erase(geom)) {
            evictMeshCache(geom);
            advanceGeometryVersion(geom);
          }
      }

    // A source (Coordinate/Normal/Color/...) may feed several geometry nodes,
    // and several sources of one geometry may change in the same tick. Resolve
    // the complete owner set first: each owner's cache is evicted exactly once.
    std::unordered_map<const X3DNode *, GeometryChange> dirtyGeometry;
    for (const X3DNode *n : dirty.changedNodes()) {
      if (!(dirty.flags(n) & DirtyField)) continue;
      auto owners = geomOwners_.find(n);
      if (owners != geomOwners_.end())
        for (const auto *geom : owners->second) dirtyGeometry[geom].sources.insert(n);
      for (RenderItemId id : depsOf(geomDeps_, n))
        dirtyGeometry[items_[id].geometry.node].items.insert(id);
    }
    for (const auto *geom : pendingGeometry_) {
      auto &change = dirtyGeometry[geom];
      change.sources.insert(geom);
      const auto &ids = depsOf(geomDeps_, geom);
      change.items.insert(ids.begin(), ids.end());
    }
    appendAtlasInvalidations(dirtyGeometry);
    appendTextInvalidation(dirtyGeometry);
    for (const auto &[geom, change] : dirtyGeometry)
      refreshGeometry(geom, change, delta, localXf);

    for (const X3DNode *n : dirty.changedNodes()) {
      const unsigned f = dirty.flags(n);

      // transform: re-accumulate worldM along each dependent's PathKey
      if ((f & (DirtyLocalTransform | DirtyWorldTransform)) ||
          ((f & DirtyField) && (dynamic_cast<const x3d::nodes::Billboard *>(n) != nullptr ||
                                dynamic_cast<const x3d::nodes::GeoOrigin *>(n) != nullptr))) {
        for (RenderItemId id : depsOf(transformDeps_, n)) {
          // Dedup the re-accumulation itself: propagate() flags every node in a
          // dirtied subtree, so the same item is reached via several dirty
          // ancestors — but its full-path world matrix only needs computing once.
          if (transformSeen.insert(id).second) {
            reaccumulateWorld(id, localXf);
            delta.updatedTransform.push_back(id);
          }
        }
      }

      // appearance-subtree change => re-read MaterialDesc
      if (f & DirtyField) {
        const auto &dependentItems = depsOf(materialDeps_, n);
        for (RenderItemId id : dependentItems) {
          if (!materialSeen.insert(id).second) continue;
          refreshMaterial(id);
          delta.updatedMaterial.push_back(id);
        }
      }
    }

    const auto pendingMaterials = pendingMaterials_;
    for (RenderItemId id : pendingMaterials) {
      if (!liveIds_.count(id) || !materialSeen.insert(id).second) continue;
      refreshMaterial(id);
      delta.updatedMaterial.push_back(id);
    }

    // Geometry refresh can replace many records. Build membership indices once,
    // after those replacements, without changing publication order.
    const std::unordered_set<RenderItemId> geometryRemoved(
        delta.removed.begin(), delta.removed.end());
    const std::unordered_set<RenderItemId> geometryAdded(
        delta.added.begin(), delta.added.end());

    // Billboards depend on the tracked eye/up as well as scene fields. A camera
    // change does not dirty a scene node, so compare the affected placements
    // directly. Stable views retain both mesh payloads and transform uploads.
    for (RenderItemId id : viewDependentItems_) {
      if (!liveIds_.count(id) || transformSeen.count(id) ||
          geometryRemoved.count(id))
        continue;
      Mat4 world = worldAlongPath(items_[id].path, localXf);
      if (world.m != items_[id].worldTransform.m) {
        items_[id].worldTransform = world;
        transformSeen.insert(id);
        delta.updatedTransform.push_back(id);
      }
    }

    for (RenderItemId id = 0; id < items_.size(); ++id) {
      if (geometryRemoved.count(id) || geometryAdded.count(id))
        continue;
      if (!liveIds_.count(id)) continue;
      auto &rec = items_[id];
      if (!rec.skin || !rec.skin->binding) continue;
      const X3DNode *humanoid = rec.skin->binding->humanoid;
      if (changedSkins.count(humanoid)) {
        rec.skin->binding = skinBinding(humanoid);
        rec.skin->poseVersion = skinVersions_[humanoid];
        delta.updatedSkinPose.push_back(id);
      }
    }

    if (selectionChanged) refreshSelection(delta);

    // Compare the complete rendered light state, including disabled-to-enabled
    // transitions and world-space fields. Unrelated animation needs no light walk.
    // Dependencies come from the light collection itself, so lights in subtrees
    // the geometry walk skips (visible=FALSE, Collision.proxy, GeoLOD rootNode)
    // and viewer-driven LOD choices there are covered too.
    bool lightDirty = selectionChanged || (lightDeps_.viewDependent &&
        (lightDeps_.eye != eyeWorld() ||
         lightDeps_.up != upWorld()));
    // Bounds-only dirtiness (BoundsSystem flags every ancestor of anything
    // that moves) cannot move, enable or reselect a light; only field,
    // transform, child and selection changes on a dependency can.
    for (const X3DNode *n : dirty.changedNodes())
      if ((dirty.flags(n) & ~unsigned(DirtyBounds)) && lightDeps_.nodes.count(n)) {
        lightDirty = true;
        break;
      }
    for (std::size_t i = 0; !lightDirty && i < lightDeps_.lodSelections.size(); ++i) {
      const auto &sel = lightDeps_.lodSelections[i];
      lightDirty = traversedChild(*sel.path.back(), worldAlongPath(sel.path, localXf),
                                  eyeWorld()).get() != sel.selected;
    }
    if (lightDirty) {
      auto current = selectionChanged ? lights_ : collectTrackedLights();
      delta.lightsChanged = publishedLights_ != current;
      publishedLights_ = std::move(current);
    }
    // Exact: each flag says the navigation layer's value differs from the one
    // the previous delta() or fullSnapshot() saw.
    {
      const CameraDesc cam = ctx_.cameraOf(ctx_.activeLayer());
      delta.cameraChanged = !deltaCamera_ || !cam.sameValue(*deltaCamera_);
      deltaCamera_ = cam;
    }
    const std::uint64_t bgRevision = refreshBackground();
    delta.backgroundChanged = bgRevision != deltaBackgroundRevision_;
    deltaBackgroundRevision_ = bgRevision;
    {
      const FogDesc fog = currentFog(ctx_.activeLayer());
      delta.fogChanged = !deltaFog_ || !fog.sameValue(*deltaFog_);
      deltaFog_ = fog;
    }
    updateLiveGeometry(delta);
    // Re-tag scopes only when the published light state changed (lightDirty
    // above compared it against the light dependencies) or a light was
    // written. Re-collecting every tick re-tagged every live item, which
    // dominated idle ticks of any lit scene.
    bool refreshLights = delta.lightsChanged;
    for (const X3DNode *node : dirty.changedNodes()) {
      const auto type = node->nodeTypeName();
      if (type == "DirectionalLight" || type == "PointLight" || type == "SpotLight") {
        refreshLights = true;
        break;
      }
    }
    if (refreshLights) {
      WalkBudget lightBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
      lights_ = lightSystem().collect(scene_, ctx_.geoProjection(), lightBudget,
                                    eyeWorld(), nullptr,
                                    upWorld());
      collectTruncated_ = lightBudget.tripped;
      for (RenderItemId id : liveIds_) tagLights(items_[id], items_[id].path);
    }
    if (refreshLights || selectionChanged)
      lightFrameDirty_ = true;
    const std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
    for (auto *updates : {&delta.updatedTransform, &delta.updatedGeometry,
                         &delta.updatedMaterial, &delta.updatedSkinPose})
      updates->erase(std::remove_if(updates->begin(), updates->end(), [&](RenderItemId id) {
        return !liveIds_.count(id) || added.count(id);
      }), updates->end());
    return delta;
  }

public:

  // Dense-id accessors (the consumer keys arrays on RenderItemId).
  const RenderItem &item(RenderItemId id) const { return items_.at(id); }
  // Allocated dense slots, including dormant removed items; consume deltas to
  // track the live set. Initially empty placements allocate no slot.
  std::size_t itemCount() const { return items_.size(); }

  // The tessellation options every buildLocalMesh() call uses, so a caller
  // re-tessellating a geometry (glTF morph targets) matches the items' meshes.
  const MeshBuildOptions &meshOptions() const { return meshOptions_; }

  // X3D 4.1: the ImageTexture surfaces resolved since the last call, for
  // reportTextureLoads() (TextureOutputs.hpp). The extractor never writes the
  // scene; RuntimeSession forwards these after each fullSnapshot()/delta(), and
  // a host driving the extractor directly does the same.
  std::vector<TextureLoad> takeTextureLoads() {
    std::vector<TextureLoad> out;
    out.swap(textureLoads_);
    return out;
  }

  // §40: the live particles of a particle item (null for any other item, or
  // when no ParticleSystemSim is installed on the context).
  const ParticleFrame *particleFrame(RenderItemId id) const {
    const RenderItem &rec = item(id);
    const auto *sim = ctx_.findSystem<ParticleSystemSim>();
    return rec.particles && sim ? sim->frame(rec.particles->node) : nullptr;
  }

  // §40: a particle item's particles as a mesh in its local frame
  // (particleMesh). Sprites face the camera whose world right and up axes are
  // given; GEOMETRY particles copy the item's mesh. Ramp colours are dropped
  // when the appearance has a Material.
  MeshData particleMesh(RenderItemId id, const SFVec3f &cameraRight = {1, 0, 0},
                        const SFVec3f &cameraUp = {0, 1, 0}) const {
    const ParticleFrame *frame = particleFrame(id);
    if (!frame) return {};
    const RenderItem &rec = item(id);
    const Mat4 toLocal = rec.worldTransform.inverse();
    ParticleView view{toLocal.transformDirection(cameraRight), toLocal.transformDirection(cameraUp)};
    // §40.4.5: a Material in the appearance overrides the colour ramp.
    const auto appearance = geombounds::getNode(*rec.particles->node, "appearance");
    const bool rampColors = !(appearance && geombounds::getNode(*appearance, "material"));
    return extract::particleMesh(*frame, view,
                                 frame->type == ParticleGeometry::Geometry ? rec.mesh.get() : nullptr,
                                 rampColors);
  }

  // CPU fallback for a skin item. The returned mesh owns its expanded corners.
  MeshData deformedMesh(RenderItemId id) const {
    const RenderItem &rec = item(id);
    MeshData out = *rec.mesh;
    if (!rec.skin) return out;
    const auto &skin = *rec.skin;
    auto pose = hanim::evaluatePose(*skin.binding, ctx_.geoProjection());
    std::vector<SFVec3f> positions;
    hanim::deform(*skin.binding, pose, positions, nullptr);
    if (positions.empty()) return out; // temporary core stub has no bind data.
    for (std::size_t i = 0; i < out.positions.size() && i < rec.mesh->sourceCoordIndex.size(); ++i)
      if (rec.mesh->sourceCoordIndex[i] < positions.size())
        out.positions[i] = positions[rec.mesh->sourceCoordIndex[i]];
    // Normals: each corner's bind normal (authored skinNormal /
    // skinBindingNormals via its normal index, else the normal the mesh
    // builder generated for the bind pose) skinned with the influences of the
    // corner's source coordinate, as the GPU path does (ADR-0055).
    const bool authored = !skin.binding->bindNormals.empty() &&
                          rec.mesh->sourceNormalIndex.size() == out.positions.size();
    if (rec.mesh->sourceCoordIndex.size() == out.positions.size() &&
        out.normals.size() == out.positions.size() && (authored || rec.mesh->hasNormals)) {
      std::vector<Mat4> inversePalette;
      inversePalette.reserve(pose.palette.size());
      for (const auto &matrix : pose.palette) inversePalette.push_back(matrix.inverse());
      for (std::size_t i = 0; i < out.normals.size(); ++i) {
        if (authored && rec.mesh->sourceNormalIndex[i] < skin.binding->bindNormals.size())
          out.normals[i] = hanim::detail::deformCornerNormal(
              *skin.binding, inversePalette, rec.mesh->sourceCoordIndex[i],
              rec.mesh->sourceNormalIndex[i]);
        else
          out.normals[i] = hanim::detail::deformNormalWithCoordinate(
              *skin.binding, inversePalette, rec.mesh->sourceCoordIndex[i], rec.mesh->normals[i]);
      }
    }
    // Tangents (X3D 4.1) follow the surface: skinned by the palette itself,
    // keeping the authored bitangent sign in w.
    if (out.hasTangents && rec.mesh->sourceCoordIndex.size() == out.tangents.size()) {
      for (std::size_t i = 0; i < out.tangents.size(); ++i) {
        const SFVec4f &t = rec.mesh->tangents[i];
        const SFVec3f d = hanim::detail::deformTangentWithCoordinate(
            *skin.binding, pose.palette, rec.mesh->sourceCoordIndex[i], SFVec3f{t.x, t.y, t.z});
        out.tangents[i] = SFVec4f{d.x, d.y, d.z, t.w};
      }
    }
    return out;
  }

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
  Mat4 entryMatrixOf(const X3DNode *n) const {
    auto it = entryMatrix_.find(n);
    return it == entryMatrix_.end() ? Mat4::identity() : it->second;
  }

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

  // lightFrame — the lights and per-placement light sets as one immutable,
  // revisioned value (see LightFrame). Built on demand after fullSnapshot()
  // or delta(); a call that finds nothing changed returns the same object.
  // Its sets equal lightsOf() for every live id, and its lights equal
  // snapshotLights(), at the time of the call.
  std::shared_ptr<const LightFrame> lightFrame() {
    if (lightFrame_ && !lightFrameDirty_) return lightFrame_;
    lightFrameDirty_ = false;
    auto frame = std::make_shared<LightFrame>();
    frame->lights = lights_;
    frame->setOf.assign(items_.size(), LightFrame::kNoSet);
    std::map<std::vector<std::uint32_t>, std::uint32_t> index;
    for (RenderItemId id = 0; id < items_.size(); ++id) {
      if (!liveIds_.count(id)) continue;
      std::vector<std::uint32_t> set;
      set.reserve(items_[id].lights.size());
      for (std::size_t li : items_[id].lights) set.push_back(static_cast<std::uint32_t>(li));
      auto [it, inserted] =
          index.try_emplace(std::move(set), static_cast<std::uint32_t>(frame->sets.size()));
      if (inserted) frame->sets.push_back(it->first);
      frame->setOf[id] = it->second;
    }
    if (lightFrame_ && lightFrame_->lights == frame->lights &&
        lightFrame_->sets == frame->sets && lightFrame_->setOf == frame->setOf)
      return lightFrame_;
    frame->revision = ++lightFrameRevision_;
    lightFrame_ = std::move(frame);
    return lightFrame_;
  }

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
  std::vector<LightDesc> lights(const X3DNode *renderedTexture) const {
    LightSystem ls = lightSystem();
    std::vector<LightDesc> out = ls.collect(scene_, ctx_.geoProjection(), eyeWorld(),
                                            upWorld());
    out.erase(std::remove_if(out.begin(), out.end(), [&](const LightDesc &light) {
      return rendered::sceneOfPath(light.path) != renderedTexture;
    }), out.end());
    return out;
  }

  // projectors — the active §42 texture projectors, world-resolved like
  // lights() and recollected on each call. Each texture is resolved through
  // the TextureResolver (sharing the material texture memo), and aspectRatio
  // and the projection follow the resolved image's width / height. Scope with
  // projectorApplies(). Not tagged per RenderItem.
  std::vector<ProjectorDesc> projectors() {
    LightSystem ls = lightSystem();
    WalkBudget budget(meshOptions_.maxWalkVisits);
    std::vector<ProjectorDesc> out = ls.collectProjectors(
        scene_, ctx_.geoProjection(), budget, eyeWorld(),
        upWorld());
    for (ProjectorDesc &p : out) {
      std::vector<TextureRef> refs{std::move(p.texture)};
      resolveTextures(refs);
      p.texture = std::move(refs.front());
      if (p.texture.resolvedPixels.ready()) {
        const TexturePixels &px = *p.texture.resolvedPixels.pixels;
        if (px.width > 0 && px.height > 0) {
          p.aspectRatio = static_cast<float>(px.width) / static_cast<float>(px.height);
          p.updateProjection();
        }
      }
    }
    return out;
  }

  // environmentLights — the active X3D 4.1 EnvironmentLights, world-resolved
  // like lights() and recollected on each call. diffuseTexture and
  // specularTexture are resolved through the TextureResolver (sharing the
  // material texture memo). Scope with environmentLightApplies(); light with
  // irradianceCoefficients() / evalIrradiance() and environmentDirection()
  // (EnvironmentLight.hpp). Not tagged per RenderItem.
  std::vector<EnvironmentLightDesc> environmentLights() {
    LightSystem ls = lightSystem();
    WalkBudget budget(meshOptions_.maxWalkVisits);
    std::vector<EnvironmentLightDesc> out = ls.collectEnvironmentLights(
        scene_, ctx_.geoProjection(), budget, eyeWorld(), upWorld());
    for (EnvironmentLightDesc &L : out) {
      std::vector<TextureRef> refs{std::move(L.diffuseTexture), std::move(L.specularTexture)};
      resolveTextures(refs);
      L.diffuseTexture = std::move(refs[0]);
      L.specularTexture = std::move(refs[1]);
    }
    return out;
  }

  // background — the bound Background value of the navigation layer: identity,
  // world orientation, sky/ground gradient, transparency and panorama faces
  // resolved through the TextureResolver (sharing the material texture memo), as
  // projectors() are. `revision` advances only when that value changes;
  // `backgroundChanged` says whether it differs from the previous background()
  // call's.
  BackgroundDesc background() const {
    BackgroundDesc out = currentBackground();
    handedBackgroundRevision_ = out.revision;
    return out;
  }
  // Read the active layer's background without consuming its change flag.
  BackgroundDesc currentBackground() const {
    const std::uint64_t revision = refreshBackground();
    BackgroundDesc out = publishedBackground_;
    out.revision = revision;
    out.backgroundChanged = revision != handedBackgroundRevision_;
    return out;
  }
  // §35: the Background bound in `layer` (null = layer 0). The navigation
  // layer's carries the revision; another layer's is recomputed per call.
  BackgroundDesc background(const X3DNode *layer) const {
    if (layer == ctx_.activeLayer()) return background();
    return handOut(computeBackground(layer), handedBackgrounds_[layer]);
  }

private:
  // Recompute the navigation layer's Background value and advance
  // backgroundRevision_ when it differs from the last published one. Returns the
  // current revision.
  std::uint64_t refreshBackground() const {
    BackgroundDesc bg = computeBackground(ctx_.activeLayer());
    if (backgroundRevision_ == 0 || !bg.sameValue(publishedBackground_)) {
      publishedBackground_ = std::move(bg);
      ++backgroundRevision_;
    }
    return backgroundRevision_;
  }

  BackgroundDesc computeBackground(const X3DNode *layer) const {
    const X3DNode *b = ctx_.boundBackground(layer);
    return backgroundOf(b, b ? ctx_.worldTransformAny(b) : Mat4::identity());
  }

  // The value of Background/TextureBackground `b` (null: none) whose world
  // transform is `world`.
  BackgroundDesc backgroundOf(const X3DNode *b, Mat4 world) const {
    BackgroundDesc bg;
    if (b) {
      bg.node = b;
      if (orthonormalizeRotation(world)) {
        world.m[3] = world.m[7] = world.m[11] = 0.0f;
        world.m[12] = world.m[13] = world.m[14] = 0.0f;
        world.m[15] = 1.0f;
        bg.orientation = world;
      }
      bg.skyColor = geombounds::getField<std::vector<SFColor>>(*b, "skyColor", {});
      bg.skyAngle = geombounds::getField<std::vector<float>>(*b, "skyAngle", {});
      bg.groundColor =
          geombounds::getField<std::vector<SFColor>>(*b, "groundColor", {});
      bg.groundAngle =
          geombounds::getField<std::vector<float>>(*b, "groundAngle", {});
      bg.transparency = geombounds::getField<float>(*b, "transparency", 0.0f);
      // Panorama faces (§24.4.1 *Url lists, §24.4.5 *Texture nodes).
      const bool textured = dynamic_cast<const x3d::nodes::TextureBackground *>(b) != nullptr;
      TextureRef *faces[] = {&bg.front, &bg.back, &bg.left, &bg.right, &bg.top, &bg.bottom};
      const char *names[] = {"front", "back", "left", "right", "top", "bottom"};
      const std::string backgroundBase = textured ? baseUrl_ : baseUrlOf(b);
      for (int i = 0; i < 6; ++i) {
        if (textured) {
          *faces[i] = matsys::refOf(geombounds::getNode(*b, (std::string(names[i]) + "Texture").c_str()),
                            TextureRef::Slot::BaseColor);
        } else {
          faces[i]->source = TextureRef::Source::Url;
          faces[i]->url = geombounds::getField<MFString>(*b, (std::string(names[i]) + "Url").c_str(), {});
        }
        setTextureBase(*faces[i]);
        if (!textured) faces[i]->baseUrl = backgroundBase;
      }
      std::vector<TextureRef> refs;
      refs.reserve(6);
      for (TextureRef *face : faces) refs.push_back(std::move(*face));
      // Faces already carry their base: a Background's own provenance, or a
      // TextureBackground child's. Skip resolveTextures(), which would
      // overwrite the Background base with its face nodes' (none).
      resolveTextureRefs(refs, textureResolver_, &textureMemo_, textureResolverWithBase_);
      recordTextureLoads(refs);
      for (int i = 0; i < 6; ++i) *faces[i] = std::move(refs[i]);
    }
    return bg;
  }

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
  std::vector<RenderedTextureDesc> renderedTextures() const {
    std::vector<RenderedTextureDesc> out;
    const auto *schedule = ctx_.findSystem<RenderedTextureSystem>();
    for (auto it = renderedTextureNodes_.rbegin(); it != renderedTextureNodes_.rend(); ++it) {
      const X3DNode *t = *it;
      RenderedTextureDesc d;
      d.node = t;
      d.width = std::max(1, geombounds::getField<int>(*t, "width", 128));
      d.height = std::max(1, geombounds::getField<int>(*t, "height", 128));
      d.colorDepth = std::clamp(geombounds::getField<int>(*t, "colorDepth", 4), 1, 4);
      d.depthMap = geombounds::getField<bool>(*t, "depthMap", false);
      d.camera = renderedCamera(t);
      if (auto bg = findInRenderedScene(t, [](const X3DNode &n) {
            return x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                &n, x3d::nodes::InterfaceId::X3DBackgroundNode);
          }))
        d.background = backgroundOf(bg->back(), frameAlong(*bg));
      d.background = handOut(std::move(d.background), handedBackgrounds_[t]);
      if (auto f = findInRenderedScene(t, [](const X3DNode &n) { return n.nodeTypeName() == "Fog"; }))
        d.fog = fogOf(f->back(), frameAlong(*f));
      d.fog = handOut(d.fog, handedFogs_[t]);
      if (auto nav = findInRenderedScene(
              t, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; }))
        d.headlight = geombounds::getField<bool>(*nav->back(), "headlight", true);
      RenderedTextureSystem::Capture capture;
      if (schedule) capture = schedule->capture(t);
      else capture.render = geombounds::getField<bool>(*t, "enabled", true);
      d.render = capture.render;
      if (capture.write) {
        d.output.write = true;
        d.output.frame = capture.frame;
        d.output.baseUrl = baseUrlOf(t);
        const bool numbered = !geombounds::getField<bool>(*t, "replaceImage", true);
        for (const std::string &url : geombounds::getField<MFString>(*t, "url", {}))
          d.output.urls.push_back(numbered ? numberedUrl(url, capture.frame) : url);
      }
      out.push_back(std::move(d));
    }
    return out;
  }

  // fontLibraries — every FontLibrary in the scene whose `load` is TRUE, as of
  // the last fullSnapshot()/delta(), in discovery order (FontLibrary.hpp). The
  // consumer's font backend loads them; call invalidateText() when the fonts it
  // serves change.
  std::vector<FontLibraryDesc> fontLibraries() const {
    std::vector<FontLibraryDesc> out;
    for (const X3DNode *n : fontLibraryNodes_) {
      if (!geombounds::getField<bool>(*n, "load", true)) continue;
      FontLibraryDesc d;
      d.node = n;
      d.family = geombounds::getField<std::string>(*n, "family", {});
      d.urls = geombounds::getField<MFString>(*n, "url", {});
      d.baseUrl = baseUrlOf(n);
      out.push_back(std::move(d));
    }
    return out;
  }

  // invalidateText — lay out every Text again on the next delta(), even
  // within the same scene tick, for a consumer whose set of fonts changed
  // (FontLibrary fonts arrived or were replaced): family resolution can change,
  // and Text that drew no glyph may now draw. invalidateGlyphs() covers only
  // Text bound to one atlas. Placed Text is reported in updatedGeometry.
  void invalidateText() { textInvalidated_ = true; }

  // §18.4.7 replaceImage FALSE: `url` with `frame` inserted before the file
  // extension ("shot.png", 3 -> "shot3.png"; no extension: appended).
  static std::string numberedUrl(const std::string &url, int frame) {
    const std::size_t slash = url.find_last_of('/');
    const std::size_t dot = url.find_last_of('.');
    const std::size_t cut =
        dot != std::string::npos && (slash == std::string::npos || dot > slash) ? dot : url.size();
    return url.substr(0, cut) + std::to_string(frame) + url.substr(cut);
  }

  // The camera of RenderedTexture `texture`: its scene's first
  // X3DViewpointNode, else the navigation layer's bound Viewpoint.
  CameraDesc renderedCamera(const X3DNode *texture) const {
    auto found = findInRenderedScene(texture, [](const X3DNode &n) {
      return x3d::nodes::X3DInterfaceRegistry::nodeImplements(
          &n, x3d::nodes::InterfaceId::X3DViewpointNode);
    });
    if (!found) return handOut(ctx_.cameraOf(ctx_.activeLayer()), handedCameras_[texture]);
    const X3DNode *vp = found->back();
    const auto nav = findInRenderedScene(
        texture, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; });
    CameraDesc cam;
    cam.viewMatrix = (frameAlong(*found) * ctx_.viewpointLocalPose(*vp)).inverse();
    X3DExecutionContext::applyViewpointProjection(cam, vp, nav ? nav->back() : nullptr);
    return handOut(cam, handedCameras_[texture]);
  }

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
  Mat4 frameAlong(const PathKey &path) const {
    Mat4 world = Mat4::identity();
    for (const X3DNode *n : path)
      if (TransformSystem::isTransform(n))
        world = world * TransformSystem::localMatrix(n, ctx_.geoProjection());
    return world;
  }

  // A LightSystem whose RenderedTexture scenes are seen by their own cameras.
  LightSystem lightSystem() const {
    LightSystem ls;
    ls.renderedView = [this](const X3DNode *texture) {
      return std::make_pair(eyeWorld(texture), upWorld(texture));
    };
    return ls;
  }

  // The value of Fog `n` (null: none) whose world transform is `world`.
  FogDesc fogOf(const X3DNode *n, const Mat4 &world) const {
    FogDesc f;
    if (n) {
      f.color = geombounds::getField<SFColor>(*n, "color", SFColor{1.0f, 1.0f, 1.0f});
      // fogType is an SFEnum; read its token to stay decoupled from the
      // generated enum-class type (enumToken in FieldRead.hpp).
      const std::string tok = enumToken(*n, "fogType", "LINEAR");
      f.fogType = (tok == "EXPONENTIAL") ? FogDesc::Type::Exponential
                                         : FogDesc::Type::Linear;
      f.visibilityRange =
          geombounds::getField<float>(*n, "visibilityRange", 0.0f);
      f.visibilityRange *= LocalFogSystem::worldScale(world);
    }
    return f;
  }

  FogDesc currentFog(const X3DNode *layer) const {
    const X3DNode *n = ctx_.boundFog(layer);
    return fogOf(n, n ? ctx_.worldTransformAny(n) : Mat4::identity());
  }

  // Flag `value` changed against the last value handed out from `last`
  // (CameraDesc / FogDesc), and remember it.
  static CameraDesc handOut(CameraDesc value, std::optional<CameraDesc> &last) {
    value.cameraChanged = !last || !value.sameValue(*last);
    last = value;
    return value;
  }
  static FogDesc handOut(FogDesc value, std::optional<FogDesc> &last) {
    value.fogChanged = !last || !value.sameValue(*last);
    last = value;
    return value;
  }
  static BackgroundDesc handOut(BackgroundDesc value, std::optional<BackgroundDesc> &last) {
    value.backgroundChanged = !last || !value.sameValue(*last);
    last = value;
    return value;
  }

public:

  // sceneWorldBounds — union over every emitted item of (its local mesh AABB
  // transformed by that item's per-path world matrix). Per-path-correct: it does
  // not use ctx.worldBounds(root), which is first-path and undercounts a second
  // USE placement.
  Aabb sceneWorldBounds() const {
    Aabb out; // empty == union identity.
    for (RenderItemId id : liveIds_) {
      const RenderItem &it = items_[id];
      if (it.renderedTexture) continue; // drawn into a texture, not the world
      Aabb local;
      if (it.geometry_ext.is_packed()) {
        // A resolver may fill PackedMesh::bounds; otherwise read the slab.
        const PackedMesh &packed = *it.geometry_ext.packed;
        local = packed.bounds.empty ? PackedMeshView(packed).computeBounds() : packed.bounds;
      } else {
        for (const SFVec3f &p : it.mesh->positions) local.expand(p);
      }
      if (!local.empty) out.unionWith(local.transformed(it.worldTransform));
    }
    return out;
  }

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
  std::vector<LayerDesc> layers() const {
    std::vector<LayerDesc> out;
    const X3DNode *set = rootLayerSet();
    const X3DNode *active = ctx_.activeLayer();
    auto describe = [&](const X3DNode *layer, int ordinal) {
      LayerDesc d;
      d.node = layer;
      d.ordinal = ordinal;
      d.active = layer == active;
      d.pickable = layering::pickable(layer);
      if (layer)
        if (auto vp = geombounds::getNode(*layer, "viewport")) d.viewport = viewportFractionsOf(*vp);
      d.camera = camera(layer);
      d.background = background(layer);
      d.fog = fog(layer);
      d.navigationInfo = ctx_.boundNavigationInfo(layer);
      d.headlight = !d.navigationInfo ||
                    geombounds::getField<bool>(*d.navigationInfo, "headlight", true);
      return d;
    };
    if (!set) {
      out.push_back(describe(nullptr, 0));
      return out;
    }
    for (int ordinal : geombounds::getField<std::vector<int>>(*set, "order", {0})) {
      const X3DNode *layer = layering::layerAt(set, ordinal);
      if (ordinal != 0 && !layer) continue; // out of range, negative or empty slot
      if (layer && !layering::read<bool>(*layer, "visible", true)) continue;
      out.push_back(describe(layer, ordinal));
    }
    return out;
  }

private:
  void updateLiveGeometry(const RenderDelta &delta) {
    for (RenderItemId id : delta.removed) liveIds_.erase(id);
    liveIds_.insert(delta.added.begin(), delta.added.end());
    if (!delta.added.empty() || !delta.removed.empty()) lightFrameDirty_ = true;
  }

  // The scene's LayerSet (§35.4.2: a root node), or null.
  const X3DNode *rootLayerSet() const {
    for (const auto &root : scene_.rootNodes)
      if (layering::isLayerSet(root.get())) return root.get();
    return nullptr;
  }

  static bool layerSetOrderLists(const X3DNode &set, int ordinal) {
    const auto order = geombounds::getField<std::vector<int>>(set, "order", {0});
    return std::find(order.begin(), order.end(), ordinal) != order.end();
  }

  // A Viewport node's clipBoundary as fractions of its enclosing region.
  static ViewportFractions viewportFractionsOf(const X3DNode &viewport) {
    if (!x3d::nodes::X3DInterfaceRegistry::nodeImplements(&viewport, x3d::nodes::InterfaceId::X3DViewportNode))
      return {};
    return ViewportFractions::fromClipBoundary(
        geombounds::getField<std::vector<float>>(viewport, "clipBoundary", {0, 1, 0, 1}));
  }

  // Layer ordinal and composed viewport of a placement, read from its path:
  // a LayerSet followed by one of its `layers` sets the ordinal; each `viewport`
  // slot (X3DLayerNode, LayoutGroup) and each Viewport grouping node on the
  // path nests its clipBoundary inside the region so far. The viewport nodes
  // become item-state dependencies: a clipBoundary edit replaces the baseline.
  void assignLayerScope(RenderItem &rec, const PathKey &path) {
    rec.renderedTexture = rendered::sceneOfPath(path);
    rec.layer = 0;
    rec.viewport = ViewportFractions{};
    for (std::size_t i = 0; i < path.size(); ++i) {
      const X3DNode *n = path[i];
      if (i + 1 < path.size() && n->nodeTypeName() == "LayerSet") {
        const auto layerNodes = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
            *n, "layers", {});
        for (std::size_t k = 0; k < layerNodes.size(); ++k)
          if (layerNodes[k].get() == path[i + 1]) {
            rec.layer = static_cast<int>(k + 1);
            break;
          }
      }
      if (i + 1 < path.size() &&
          x3d::nodes::X3DInterfaceRegistry::nodeImplements(n, x3d::nodes::InterfaceId::X3DViewportNode)) {
        rec.viewport = rec.viewport.nested(viewportFractionsOf(*n));
        itemStateDeps_.insert(n);
      }
      if (auto vp = geombounds::getNode(*n, "viewport")) {
        if (!x3d::nodes::X3DInterfaceRegistry::nodeImplements(vp.get(), x3d::nodes::InterfaceId::X3DViewportNode))
          continue;
        rec.viewport = rec.viewport.nested(viewportFractionsOf(*vp));
        itemStateDeps_.insert(vp.get());
      }
    }
  }

  void refreshSelection(RenderDelta &delta) {
    // Keep the post-incremental records: concurrent scalar edits have already
    // refreshed their payloads. Rebuild active dependencies, including empty
    // selections, using the same scoped traversal as a full snapshot.
    const auto oldLive = liveIds_;
    struct ItemScopes {
      int localFog;
      std::vector<std::size_t> lights;
      ClipPlaneList clipPlanes;
      GeomId geometry;
      // The walk re-emits every live record's appearance-derived payload. A
      // texture can finish resolving, or a shader or skin binding be re-selected,
      // without any dirty dependency; compare to publish those as updates.
      MaterialDesc material;
      std::optional<ShaderProgramDesc> shaderProgram;
      std::optional<RenderItem::SkinDesc> skin;
    };
    std::unordered_map<RenderItemId, ItemScopes> before;
    for (auto id : oldLive) {
      auto &item = items_[id];
      // Moved, not copied: a surviving record is overwritten by the walk below,
      // and a record leaving the selection gets its payload moved back.
      before.emplace(id, ItemScopes{item.localFog, item.lights, item.clipPlanes, item.geometry,
                                    std::move(item.material), std::move(item.shaderProgram),
                                    std::move(item.skin)});
    }
    auto walked = snapshot(true);
    std::unordered_set<RenderItemId> next(walked.added.begin(), walked.added.end());
    delta.added.clear(); delta.removed.clear();
    for (RenderItemId id : oldLive)
      if (!next.count(id)) {
        delta.removed.push_back(id);
        auto &old = before.at(id); auto &rec = items_[id];
        rec.material = std::move(old.material);
        rec.shaderProgram = std::move(old.shaderProgram);
        rec.skin = std::move(old.skin);
      }
    // Scalar refresh may already have published updates. Preserve that prefix
    // and append each newly discovered update once, in the existing walk order.
    std::unordered_set<RenderItemId> materialPublished(
        delta.updatedMaterial.begin(), delta.updatedMaterial.end());
    std::unordered_set<RenderItemId> skinPublished(
        delta.updatedSkinPose.begin(), delta.updatedSkinPose.end());
    std::unordered_set<RenderItemId> geometryPublished(
        delta.updatedGeometry.begin(), delta.updatedGeometry.end());
    auto publish = [](std::vector<RenderItemId> &ids,
                      std::unordered_set<RenderItemId> &published,
                      RenderItemId id) {
      if (published.insert(id).second) ids.push_back(id);
    };
    for (RenderItemId id : next) {
      if (!oldLive.count(id)) { delta.added.push_back(id); continue; }
      const auto &old = before.at(id); const auto &now = items_[id];
      if (!(old.material == now.material) || old.shaderProgram != now.shaderProgram)
        publish(delta.updatedMaterial, materialPublished, id);
      if (old.skin != now.skin) publish(delta.updatedSkinPose, skinPublished, id);
      // These descriptors have no narrow update channel. Only records whose
      // descriptors changed need remove-before-add publication.
      bool stateChanged = old.localFog != now.localFog || old.lights != now.lights ||
                          old.clipPlanes.size != now.clipPlanes.size;
      for (std::size_t i = 0; !stateChanged && i < old.clipPlanes.size; ++i) {
        const auto &a = old.clipPlanes.items[i]; const auto &b = now.clipPlanes.items[i];
        stateChanged = a.node != b.node || a.planeWorld != b.planeWorld;
      }
      if (stateChanged) { delta.removed.push_back(id); delta.added.push_back(id); }
      // External packed payloads are re-resolved by the walk, with no immutable
      // mesh cache to prove content equality.
      if (now.geometry_ext.is_packed() || old.geometry != now.geometry)
        publish(delta.updatedGeometry, geometryPublished, id);
    }
    // No cached payload may outlive its source dependencies. A field in an
    // inactive level does not reach the active reverse index, so a deselected
    // geometry's raw mesh stays cached only as DORMANT, with its own source
    // index (dormantOwners_): a DirtyField on any source evicts it in delta()
    // before it can be reselected. A viewer on an LOD range boundary then gets
    // the same mesh and GeomId back on every crossing instead of a rebuild.
    dormantGeometry_.clear();
    dormantOwners_.clear();
    std::unordered_set<const X3DNode *> inactive;
    for (const auto &cached : rawMeshCache_) // not bound: clang 14 lambda capture
      if (const X3DNode *geom = cached.first; !geomOwners_.count(geom)) {
        dormantGeometry_.insert(geom);
        forEachGeometrySource(geom, PathKey{}, [&](const X3DNode *source) {
          dormantOwners_[source].insert(geom);
        });
      }
    // A geometry can remain active under one Segment or Site while another
    // variant loses its displacer dependencies. Evict the owner's variants together.
    std::set<std::pair<const X3DNode *, const X3DNode *>> activeOwners;
    for (auto id : next) {
      const auto &item = items_[id];
      if (const auto *segment = displacingCoordOwner(item.geometry.node, item.path))
        activeOwners.emplace(item.geometry.node, segment);
    }
    for (const auto &[geom, placements] : unplacedGeometry_)
      for (const auto &placement : placements)
        if (const auto *segment = displacingCoordOwner(geom, placement.path))
          activeOwners.emplace(geom, segment);
    // Displaced (HAnimSegment/HAnimSite) variants depend on path-scoped displacers that
    // the dormant index does not cover: evict them, and their owner, as before.
    for (const auto &[key, entry] : displacedMeshCache_)
      if (!activeOwners.count(key)) inactive.insert(key.first);
    for (const auto *geom : inactive) {
      evictMeshCache(geom);
      advanceGeometryVersion(geom);
      dormantGeometry_.erase(geom);
    }
    for (auto *ids : {&delta.added, &delta.removed}) std::sort(ids->begin(), ids->end());
  }

  // The base URL recorded for `n` (Scene::nodeBaseUrls), else the configured
  // base. nodeBaseUrls is keyed by ownership, so a raw pointer needs a scan;
  // memoize the last answer until the scene topology changes (which is how
  // nodes and their base entries come and go) so background() stays O(1).
  const std::string &baseUrlOf(const X3DNode *n) const {
    const auto revision = ctx_.sceneTopologyRevision();
    if (baseLookup_.node != n || baseLookup_.revision != revision) {
      baseLookup_ = {n, revision, baseUrl_};
      for (const auto &[weak, base] : scene_.nodeBaseUrls)
        if (weak.lock().get() == n) { baseLookup_.base = base; break; }
    }
    return baseLookup_.base;
  }

  // Re-collect the rendered light list and the dependencies that decide when
  // to collect it again; snapshotLights() indices are left as they are.
  std::vector<LightDesc> collectTrackedLights() {
    LightSystem ls = lightSystem();
    WalkBudget budget(kMaxGraphWalkVisits);
    lightDeps_.clear();
    auto out = ls.collect(scene_, ctx_.geoProjection(), budget,
                          eyeWorld(), &lightDeps_,
                         upWorld());
    dropCoveredLightSelections();
    return out;
  }

  // An LOD the geometry walk also selects is compared by selectionPlacements_.
  void dropCoveredLightSelections() {
    auto &sels = lightDeps_.lodSelections;
    sels.erase(std::remove_if(sels.begin(), sels.end(), [&](const auto &sel) {
      return selectionPlacements_.count(sel.path) > 0;
    }), sels.end());
  }

  RenderDelta replacementSnapshot() {
    const auto oldIds = liveIds_;
    const auto oldLights = publishedLights_;
    RenderDelta changed = fullSnapshot();
    changed.lightsChanged = oldLights != publishedLights_;
    changed.removed.assign(oldIds.begin(), oldIds.end());
    std::sort(changed.removed.begin(), changed.removed.end());
    return changed;
  }

  using DepMap = std::unordered_map<const X3DNode *, std::vector<RenderItemId>>;
  struct GeometryChange {
    std::unordered_set<RenderItemId> items;
    std::unordered_set<const X3DNode *> sources;
  };

  void appendAtlasInvalidations(
      std::unordered_map<const X3DNode *, GeometryChange> &changes) {
    if (invalidatedGlyphAtlases_.empty()) return;
    for (const auto &[geom, atlases] : glyphAtlasDeps_) {
      if (std::none_of(atlases.begin(), atlases.end(), [&](GlyphAtlasId id) {
            return invalidatedGlyphAtlases_.count(id) != 0;
          }))
        continue;
      auto &change = changes[geom];
      if (dormantGeometry_.erase(geom)) continue; // Only evict deselected meshes.
      change.sources.insert(geom);
      const auto &ids = depsOf(geomDeps_, geom);
      change.items.insert(ids.begin(), ids.end());
    }
    invalidatedGlyphAtlases_.clear();
  }

  // invalidateText(): every placed Text, and every Text that drew no glyph.
  void appendTextInvalidation(std::unordered_map<const X3DNode *, GeometryChange> &changes) {
    if (!textInvalidated_) return;
    textInvalidated_ = false;
    std::unordered_set<const X3DNode *> texts;
    for (RenderItemId id : liveIds_)
      if (dynamic_cast<const x3d::nodes::Text *>(items_[id].geometry.node))
        texts.insert(items_[id].geometry.node);
    for (const auto &unplaced : unplacedGeometry_)
      if (dynamic_cast<const x3d::nodes::Text *>(unplaced.first)) texts.insert(unplaced.first);
    // A deselected Text keeps no stale layout for its reselection.
    for (auto it = dormantGeometry_.begin(); it != dormantGeometry_.end();)
      if (dynamic_cast<const x3d::nodes::Text *>(*it) && !texts.count(*it)) {
        evictMeshCache(*it);
        advanceGeometryVersion(*it);
        it = dormantGeometry_.erase(it);
      } else {
        ++it;
      }
    for (const X3DNode *geom : texts) {
      auto &change = changes[geom];
      change.sources.insert(geom);
      const auto &ids = depsOf(geomDeps_, geom);
      change.items.insert(ids.begin(), ids.end());
    }
  }

  // Drop skin bindings and per-node hand-out state whose key left the scene;
  // the next hand-out for that key reports changed. A null key (the root
  // layer) is always kept. skinVersions_ stays: a counter carried over to a
  // reused address only moves forward, which still reads as a change.
  void pruneDeadNodeKeys() {
    const auto &live = ctx_.sceneNodes();
    auto prune = [&](auto &map) {
      for (auto it = map.begin(); it != map.end();)
        it = it->first && !live.count(it->first) ? map.erase(it) : std::next(it);
    };
    prune(skinBindings_);
    prune(handedCameras_);
    prune(handedFogs_);
    prune(handedBackgrounds_);
  }

  std::shared_ptr<const hanim::SkinBinding> skinBinding(const X3DNode *humanoid) {
    auto &binding = skinBindings_[humanoid];
    if (!binding) binding = std::make_shared<const hanim::SkinBinding>(
        hanim::compileBinding(*humanoid, ctx_.geoProjection()));
    return binding;
  }

  void registerSkinDeps(const X3DNode *humanoid) {
    auto add = [&](auto &deps, const X3DNode *node) {
      if (!node) return;
      auto &owners = deps[node];
      if (std::find(owners.begin(), owners.end(), humanoid) == owners.end())
        owners.push_back(humanoid);
    };
    // ISO/IEC 19775-1 §26.3.1: displacer payload edits change the binding;
    // weight is evaluated as live pose state.
    auto addSkinDisplacer = [&](const X3DNode *d) {
      add(skinPoseDeps_, d);
      add(skinBindingDeps_, d);
      skinDisplacerInputs_[d] = {geombounds::getField<MFInt32>(*d, "coordIndex", {}),
                                 geombounds::getField<MFVec3f>(*d, "displacements", {})};
    };
    add(skinBindingDeps_, humanoid);
    for (const char *field : {"skinCoord", "skinNormal", "skinBindingCoords", "skinBindingNormals"})
      add(skinBindingDeps_, geombounds::getNode(*humanoid, field).get());
    std::unordered_set<const X3DNode *> visited;
    auto visit = [&](auto &&self, const X3DNode *node) -> void {
      if (!node || !visited.insert(node).second) return;
      if (TransformSystem::isTransform(node)) add(skinPoseDeps_, node);
      if (dynamic_cast<const x3d::nodes::HAnimJoint *>(node) != nullptr) {
        add(skinBindingDeps_, node);
        skinBindFrames_[node] = {
            geombounds::getField<SFVec3f>(*node, "center", {}),
            geombounds::getField<SFRotation>(*node, "scaleOrientation", {0,0,1,0})};
      }
      forEachChildNode(*node, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
        if (field.x3dName == "displacers" && dynamic_cast<const x3d::nodes::HAnimJoint *>(node) != nullptr)
          addSkinDisplacer(child.get());
        if (field.x3dName == "children" || field.x3dName == "displacers" ||
            field.x3dName == "skeleton") self(self, child.get());
      });
    };
    for (const char *field : {"skeleton", "joints"}) {
      auto nodes = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(*humanoid, field, {});
      for (const auto &node : nodes) visit(visit, node.get());
    }
    // X3D 4.1 HAnimHumanoid.displacers deform skinCoord like Joint displacers.
    for (const auto &d : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
             *humanoid, "displacers", {}))
      if (d) addSkinDisplacer(d.get());
  }

  std::unordered_set<const X3DNode *> syncSkinChanges() {
    std::unordered_set<const X3DNode *> changed;
    const auto gen = ctx_.tickGeneration();
    if (skinSyncGen_ == gen) return changed;
    skinSyncGen_ = gen;
    const auto &dirty = ctx_.dirtyTracker();
    for (const X3DNode *node : dirty.changedNodes()) {
      const unsigned flags = dirty.flags(node);
      if (flags & (DirtyLocalTransform | DirtyField | DirtyChildren))
        if (auto it = skinPoseDeps_.find(node); it != skinPoseDeps_.end())
          changed.insert(it->second.begin(), it->second.end());
      bool bindingChanged = flags & (DirtyField | DirtyChildren);
      if (auto frame = skinBindFrames_.find(node);
          frame != skinBindFrames_.end() && (flags & DirtyLocalTransform)) {
        auto current = std::pair{
            geombounds::getField<SFVec3f>(*node, "center", {}),
            geombounds::getField<SFRotation>(*node, "scaleOrientation", {0,0,1,0})};
        bindingChanged = bindingChanged || current != frame->second;
        frame->second = current;
      }
      if (auto payload = skinDisplacerInputs_.find(node);
          payload != skinDisplacerInputs_.end() && bindingChanged) {
        auto current = std::pair{
            geombounds::getField<MFInt32>(*node, "coordIndex", {}),
            geombounds::getField<MFVec3f>(*node, "displacements", {})};
        bindingChanged = current != payload->second;
        payload->second = std::move(current);
      }
      if (bindingChanged)
        if (auto it = skinBindingDeps_.find(node); it != skinBindingDeps_.end())
          for (const X3DNode *humanoid : it->second) {
            skinBindings_.erase(humanoid);
            changed.insert(humanoid);
          }
    }
    for (const X3DNode *humanoid : changed) ++skinVersions_[humanoid];
    return changed;
  }

  static const std::vector<RenderItemId> &depsOf(const DepMap &m,
                                                 const X3DNode *n) {
    static const std::vector<RenderItemId> kEmpty;
    auto it = m.find(n);
    return it == m.end() ? kEmpty : it->second;
  }

  // re-accumulate an item's world matrix along its stored PathKey by re-reading
  // each Transform ancestor's current local matrix (O(path)). This is the
  // incremental, per-path-correct staleness fix: it never reads
  // ctx.worldTransform()/TransformSystem.world_ (the first-path table), so
  // a USE-shared placement under two Transforms updates each placement correctly.
  // Per-node memo for one delta(): TransformSystem::isTransform() allocates a type-name string and
  // localMatrix() does five reflective field scans + a quaternion compose, so a
  // dirty ancestor shared by every dependent item would otherwise be recomposed
  // O(items * depth) times. Field values are stable between the end of tick()'s
  // cascade and the next tick(), so caching per delta() is safe; localMatrix is a
  // function of the node's own fields (path-independent), so the cache stays
  // correct under DEF/USE instancing — only the accumulated product differs by
  // path, and that product is still formed fresh per PathKey below.
  struct LocalXf {
    bool isXform;
    bool isBillboard;
    SFVec3f billboardAxis;
    Mat4 local;
  };
  using LocalXfCache = std::unordered_map<const X3DNode *, LocalXf>;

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
  const std::pair<SFVec3f, SFVec3f> &passView(const X3DNode *layer) const {
    auto it = viewMemo_.find(layer);
    if (it == viewMemo_.end()) it = viewMemo_.emplace(layer, viewOf(layer)).first;
    return it->second;
  }
  // The viewer of a layer (null = layer 0) or of a RenderedTexture's scene.
  std::pair<SFVec3f, SFVec3f> viewOf(const X3DNode *scope) const {
    if (rendered::isRenderedTexture(scope)) {
      const Mat4 toWorld = renderedCamera(scope).viewMatrix.inverse();
      return {toWorld.transformPoint(SFVec3f{0, 0, 0}),
              toWorld.transformDirection(SFVec3f{0, 1, 0})};
    }
    return {ctx_.cameraWorldPosition(scope), ctx_.cameraWorldUp(scope)};
  }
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
  static const X3DNode *viewScopeOf(const PathKey &path) {
    if (const X3DNode *texture = rendered::sceneOfPath(path)) return texture;
    return layering::layerOfPath(path);
  }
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
    const View &of(const X3DNode *layer) const {
      static const View kNone{};
      for (const auto &[l, v] : layers)
        if (l == layer) return v;
      return kNone;
    }
    bool anyLimit() const {
      for (const auto &entry : layers)
        if (entry.second.limit > 0) return true;
      return false;
    }
    bool operator==(const VisibilityInputs &) const = default;
  };

  VisibilityInputs currentVisibilityInputs() const {
    VisibilityInputs inputs;
    for (const X3DNode *layer : ctx_.layerIndex().layers()) {
      VisibilityInputs::View v;
      if (const X3DNode *vp = ctx_.boundViewpoint(layer))
        v.limit = geombounds::getField<float>(*vp, "farDistance", -1.0f);
      if (!(v.limit > 0))
        if (const X3DNode *ni = ctx_.boundNavigationInfo(layer))
          v.limit = geombounds::getField<float>(*ni, "visibilityLimit", 0.0f);
      if (!(v.limit > 0)) v.limit = 0;
      v.eye = eyeWorld(layer);
      v.up = upWorld(layer);
      inputs.layers.emplace_back(layer, v);
    }
    return inputs;
  }

  static bool isBeyondVisibilityLimit(const Mat4 &world, const VisibilityInputs &inputs,
                                      const PathKey &path) {
    // §23.4.4 visibilityLimit belongs to a layer's NavigationInfo; it does not
    // reach a RenderedTexture's scene.
    if (rendered::sceneOfPath(path)) return false;
    const auto &view = inputs.of(layering::layerOfPath(path));
    if (!(view.limit > 0)) return false;
    const SFVec3f origin = world.transformPoint(SFVec3f{0, 0, 0});
    // An origin-distance hint only: this does not test bounds or a frustum.
    return vec3::length(vec3::sub(origin, view.eye)) > view.limit;
  }

  bool visibilityHintsChanged(const VisibilityInputs &inputs, LocalXfCache &cache) {
    // No per-item work for the common unlimited case, even during head motion.
    // A finite -> unlimited transition clears out-of-range hints.
    if (!inputs.anyLimit() && !visibility_.anyLimit()) return false;
    std::unordered_set<RenderItemId> moved;
    bool billboardEdited = false;
    for (const X3DNode *node : ctx_.dirtyTracker().changedNodes()) {
      const auto flags = ctx_.dirtyTracker().flags(node);
      if ((flags & (DirtyLocalTransform | DirtyWorldTransform)) ||
          ((flags & DirtyField) && dynamic_cast<const x3d::nodes::GeoOrigin *>(node) != nullptr)) {
        const auto &ids = depsOf(transformDeps_, node);
        moved.insert(ids.begin(), ids.end());
      }
      billboardEdited = billboardEdited ||
          ((flags & DirtyField) && dynamic_cast<const x3d::nodes::Billboard *>(node) != nullptr);
    }
    // Billboard edits can move child origins without ordinary TRS dirtiness.
    if (billboardEdited) moved.insert(viewDependentItems_.begin(), viewDependentItems_.end());
    auto changed = [&](RenderItemId id) {
      if (!liveIds_.count(id)) return false;
      const auto &rec = items_[id];
      // Static placements reuse their published world matrix on camera-only
      // ticks. Only changed frames / Billboard paths need recomposition.
      const Mat4 world = moved.count(id) || viewDependentItems_.count(id)
          ? worldAlongPath(rec.path, cache) : rec.worldTransform;
      return isBeyondVisibilityLimit(world, inputs, rec.path) != rec.beyondVisibilityLimit;
    };
    if (!(inputs == visibility_)) {
      for (RenderItemId id : liveIds_)
        if (changed(id)) return true;
    } else {
      for (RenderItemId id : moved)
        if (changed(id)) return true;
    }
    return false;
  }

  const LocalXf &localXfOf(const X3DNode *n, LocalXfCache &cache) {
    auto it = cache.find(n);
    if (it != cache.end()) return it->second;
    LocalXf v;
    v.isXform = TransformSystem::isTransform(n);
    v.isBillboard = dynamic_cast<const x3d::nodes::Billboard *>(n) != nullptr;
    v.billboardAxis = v.isBillboard
        ? geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0})
        : SFVec3f{0, 1, 0};
    v.local = v.isXform ? TransformSystem::localMatrix(n, ctx_.geoProjection())
                       : Mat4::identity();
    return cache.emplace(n, v).first->second;
  }

  Mat4 worldAlongPath(const PathKey &path, LocalXfCache &cache) {
    Mat4 world = Mat4::identity();
    std::optional<std::pair<SFVec3f, SFVec3f>> view;
    // §36 layout frames are formed in the eye space of the path's layer.
    std::optional<layout::FrameWalker> walker;
    if (std::any_of(path.begin(), path.end(), [](const X3DNode *n) { return layout::isLayoutFrame(n); }))
      walker.emplace(ctx_.cameraOf(layering::layerOfPath(path)), ctx_.surface());
    for (std::size_t i = 0; i < path.size(); ++i) {
      const X3DNode *node = path[i];
      const LocalXf &local = localXfOf(node, cache);
      if (local.isXform) world = world * local.local;
      if (local.isBillboard) {
        if (!view) view = std::make_pair(eyeWorld(path), upWorld(path));
        world = world * billboardLocalMatrix(world, view->first, view->second,
                                             local.billboardAxis);
      }
      if (walker) world = walker->enter(*node, world, i + 1 < path.size() ? path[i + 1] : nullptr);
    }
    return world;
  }

  void reaccumulateWorld(RenderItemId id, LocalXfCache &cache) {
    items_[id].worldTransform = worldAlongPath(items_[id].path, cache);
  }

  bool hasExternalGeometryResolver() const {
    return meshOptions_.externalGeometryResolverWithContext ||
           meshOptions_.externalGeometryResolver;
  }

  ExternalGeometryResult resolveExternalGeometry(const X3DNode *geom) {
    ExternalGeometryRequest request{geom, baseUrlOf(geom), {}};
    if (resourceResolver_)
      request.resourceResolver = [resolver = resourceResolver_](const ResourceRequest &r) {
        return (*resolver)(r);
      };
    ExternalGeometryResult result;
    if (meshOptions_.externalGeometryResolverWithContext) {
      result = meshOptions_.externalGeometryResolverWithContext(request);
    } else {
      AssetResolver legacy;
      if (request.resourceResolver)
        legacy = [resolver = request.resourceResolver, base = request.baseUrl](
                     const std::string &url, AssetKind kind) {
          return resolver(ResourceRequest{url, base, kind, nullptr, {}});
        };
      result = meshOptions_.externalGeometryResolver(geom, std::move(legacy));
    }

    using Reason = ResourceDiagnostic::Reason;
    if (result.ready()) {
      if (result.mesh.empty()) {
        result = ExternalGeometryResult::pending();
      } else if (!PackedMeshView(result.mesh).valid()) {
        ResourceDiagnostic diagnostic = std::move(result.diagnostic);
        diagnostic.reason = Reason::Malformed;
        result = ExternalGeometryResult::failed(std::move(diagnostic));
      }
    }
    if (result.status == ExternalGeometryStatus::Pending)
      pendingGeometry_.insert(geom);
    else
      pendingGeometry_.erase(geom);

    if (result.status == ExternalGeometryStatus::Unsupported ||
        result.status == ExternalGeometryStatus::Failed) {
      ResourceDiagnostic &d = result.diagnostic;
      if (!d.present())
        d.reason = result.status == ExternalGeometryStatus::Unsupported
                       ? Reason::Unsupported : Reason::Unresolved;
      if (d.nodeType.empty()) d.nodeType = geom->nodeTypeName();
      if (d.nodeDEF.empty()) d.nodeDEF = geom->getDEF();
      if (d.sourceUrl.empty()) d.sourceUrl = request.baseUrl;
      if (d.field.empty() && geombounds::hasField(*geom, "url")) d.field = "url";
      if (d.url.empty() && d.field == "url") {
        const auto *field = findField(*geom, d.field);
        if (field && field->type == X3DFieldType::MFString) {
          const FieldRef<MFString> urls(*geom, *field);
          if (urls) {
            const auto nonempty = [](const std::string &url) { return !url.empty(); };
            const auto first = std::find_if(urls->begin(), urls->end(), nonempty);
            if (first != urls->end() && std::none_of(first + 1, urls->end(), nonempty))
              d.url = *first;
          }
        }
      }
      geometryDiagnostics_.insert_or_assign(geom, d);
    } else {
      geometryDiagnostics_.erase(geom);
    }
    if (!result.ready()) result.mesh = {};
    return result;
  }

  // Counts remain per placement and include refusals during refresh.
  void countGeometryRefusal(const X3DNode *geom, ExternalGeometryStatus status) {
    if (status == ExternalGeometryStatus::Unsupported)
      ++skippedGeometry_[geom->nodeTypeName()];
    else if (status == ExternalGeometryStatus::Failed)
      ++failedGeometry_[geom->nodeTypeName()];
  }

  void refreshGeometry(const X3DNode *geom, const GeometryChange &change,
                       RenderDelta &delta, LocalXfCache &localXf) {
    evictMeshCache(geom);
    const auto version = advanceGeometryVersion(geom);
    // Resolved once per refresh and shared by every placement; null when the
    // resolver answered with no usable mesh.
    std::optional<ExternalGeometryResult> external;
    PackedMeshRef shared;
    auto packedMesh = [&]() -> const PackedMeshRef & {
      if (!external) {
        external = resolveExternalGeometry(geom);
        if (!external->mesh.empty())
          shared = std::make_shared<const PackedMesh>(std::move(external->mesh));
      }
      return shared;
    };
    // Keep the source's placement scope. A Coordinate affects every use, but
    // an HAnimSegment or HAnimSite displacer only affects uses inside it.
    for (RenderItemId id : change.items) {
      RenderItem &rec = items_[id];
      rec.geometry.contentVersion = version;
      if (rec.geometry_ext.is_packed()) {
        rec.geometry_ext.packed = packedMesh();
        if (!rec.geometry_ext.packed) {
          rec.geometry_ext.packed = std::make_shared<const PackedMesh>(); // stays non-null
          countGeometryRefusal(geom, external->status);
          if (liveIds_.count(id)) delta.removed.push_back(id);
        } else if (liveIds_.count(id)) {
          delta.updatedGeometry.push_back(id);
        } else {
          rec.worldTransform = worldAlongPath(rec.path, localXf);
          rec.beyondVisibilityLimit = isBeyondVisibilityLimit(rec.worldTransform, visibility_, rec.path);
          delta.added.push_back(id);
        }
        continue;
      }
      MeshRef mesh = cachedRawMesh(geom, nullptr, displacingCoordOwner(geom, rec.path));
      rec.mesh = bakedMesh(geom, mesh, ttParamsOfItem(id));
      rec.geometry.contentVersion = meshContentVersion(geom, rec.mesh);
      if (rec.skin) {
        const auto *humanoid = rec.skin->binding->humanoid;
        rec.skin->binding = skinBinding(humanoid);
        rec.skin->poseVersion = skinVersions_[humanoid];
      }
      // §40: a ParticleSystem placement draws its particle frame; its own mesh
      // is empty unless it is the GEOMETRY template, and that never removes it.
      if (mesh->indices.empty() && !rec.particles) {
        if (liveIds_.count(id)) delta.removed.push_back(id);
      } else if (liveIds_.count(id)) {
        delta.updatedGeometry.push_back(id);
      } else {
        // Activation advertises the complete record. Its frame and light
        // indices may have changed while the placement was absent.
        rec.worldTransform = worldAlongPath(rec.path, localXf);
        rec.beyondVisibilityLimit = isBeyondVisibilityLimit(rec.worldTransform, visibility_, rec.path);
        tagLights(rec, rec.path);
        delta.added.push_back(id);
      }
    }
    auto pending = unplacedGeometry_.find(geom);
    if (pending == unplacedGeometry_.end()) return;
    auto &placements = pending->second;
    auto retained = std::remove_if(placements.begin(), placements.end(), [&](const auto &placement) {
      bool affected = false;
      forEachGeometrySource(geom, placement.path, [&](const X3DNode *source) {
        affected = affected || change.sources.count(source) != 0;
      });
      if (!affected) return false;
      bool recognized = false;
      MeshRef mesh = cachedRawMesh(geom, &recognized, displacingCoordOwner(geom, placement.path));
      const bool packed = !recognized && hasExternalGeometryResolver();
      if (packed ? !packedMesh() : mesh->indices.empty()) {
        if (packed) countGeometryRefusal(geom, external->status);
        return false;
      }
      auto savedClips = std::move(activeClips_);
      const auto savedSkin = activeSkinHumanoid_;
      activeClips_ = placement.clips;
      activeSkinHumanoid_ = placement.skinHumanoid;
      if (packed)
        emitPacked(*placement.path.back(), placement.path, worldAlongPath(placement.path, localXf),
                   geom, packedMesh(), delta);
      else
        emit(*placement.path.back(), placement.path, worldAlongPath(placement.path, localXf), geom,
             std::move(mesh), delta);
      activeClips_ = std::move(savedClips);
      activeSkinHumanoid_ = savedSkin;
      unplacedPaths_.erase(placement.path);
      return true;
    });
    placements.erase(retained, placements.end());
    if (placements.empty()) unplacedGeometry_.erase(pending);
  }

  // §31.2.2.3: the Appearance's selected shader program, or nullopt for the
  // fixed-function path. Memoized per Appearance for one walk/delta: a shared
  // Appearance is selected (and validated) once, not once per placement.
  std::optional<ShaderProgramDesc> shaderFor(const X3DNode *appearance) {
    if (!appearance) return std::nullopt;
    auto &memo = shaderMemo_[appearance];
    if (memo.epoch != shaderEpoch_) {
      memo.epoch = shaderEpoch_;
      memo.program =
          selectShader(appearance, scene_.authorFields.get(), meshOptions_.shaders).program;
    }
    // Texture fields resolve like material textures (memoized per url), on
    // every call so a texture still loading arrives on a later refresh.
    std::optional<ShaderProgramDesc> program = memo.program;
    if (program)
      for (auto &f : program->fields)
        if (!f.textures.empty())
          resolveTextures(f.textures);
    return program;
  }

  void rememberPendingMaterial(RenderItemId id) {
    const auto &rec = items_[id];
    auto pending = [](auto &&self, const std::vector<TextureRef> &textures) -> bool {
      return std::any_of(textures.begin(), textures.end(), [&](const TextureRef &texture) {
        return texture.resolvedPixels.pending() || self(self, texture.multiStages) ||
               self(self, texture.cubeFaces);
      });
    };
    bool unresolved = pending(pending, rec.material.textures);
    if (rec.volume)
      for (const TextureRef &t : rec.volume->textures)
        unresolved = unresolved || t.resolvedPixels.pending() ||
                     pending(pending, t.tex3dSlices);
    if (rec.shaderProgram)
      for (const auto &field : rec.shaderProgram->fields)
        unresolved = unresolved || pending(pending, field.textures);
    if (unresolved) pendingMaterials_.insert(id);
    else pendingMaterials_.erase(id);
  }

  // Re-read the MaterialDesc for an item from its Shape's Appearance. The Shape
  // is the LAST node on the stored PathKey (emission is anchored on the Shape).
  void refreshMaterial(RenderItemId id) {
    RenderItem &rec = items_[id];
    if (rec.path.empty()) return;
    const X3DNode *shape = rec.path.back();
    auto appearance = geombounds::getNode(*shape, "appearance");
    rec.material = materialOf(appearance ? appearance.get() : nullptr);
    // §31: shader parts, urls and author-field uniforms are appearance-subtree
    // fields, so a change to any of them re-selects and re-assembles here.
    rec.shaderProgram = shaderFor(appearance.get());
    // SFNode/MFNode edits take the replacementSnapshot path before this scalar
    // refresh. The appearance-subtree edges cannot change here, so preserve the
    // reverse index instead of erasing/re-adding this id across every dependency.
    // For one material shared by N placements that old teardown scanned an
    // N-element vector N times, even when only diffuseColor changed.
    // re-enrich + re-resolve the textures of the refreshed material so an
    // appearance-subtree change (a new ImageTexture url, a TextureProperties edit)
    // re-runs the resolver and re-derives the §18.4.8/9 descriptor surface. The
    // Authored UV transforms update the mesh; generated UV transforms update
    // the material descriptor. Both dependency channels are registered below.
    enrichTextureRefs(rec.material.textures, rec.geometry.node,
                      appearance.get());
    // Shared appearances resolve once per URL; a changed URL is a cache miss.
    // Same-URL external edits do not dirty nodes. See ADR-0045.
    resolveTextures(rec.material.textures);
    if (rec.volume) rec.volume = volumeFor(*shape);
    rememberPendingMaterial(id);
  }

  // map an authored local plane through a world frame as a plane
  // (x3d::runtime::transformPlane). Uses the parent grouping node's world frame
  // (the ClipPlane's local frame).
  // If `n` is a ClipPlane, push its (enabled) world-space plane onto activeClips_
  // and return true so the caller skips walking it as geometry. `worldM` is the
  // parent grouping node's world frame (the ClipPlane's local frame). A disabled
  // plane (enabled=false) is ignored; a plane beyond the kMaxClipPlanes cap is
  // dropped (ClipPlaneList::push).
  bool maybeClipPlane(const X3DNode *n, const Mat4 &worldM, const PathKey &path) {
    if (!n || n->nodeTypeName() != "ClipPlane") return false;
    // Record even disabled planes and scopes without any renderable geometry.
    // Every USE path contributes its ancestor frames, never a first-path cache.
    scopedStateDeps_.insert(n);
    bool viewDependent = false;
    for (const X3DNode *ancestor : path) {
      const bool billboard = dynamic_cast<const x3d::nodes::Billboard *>(ancestor) != nullptr ||
                             layout::isLayoutFrame(ancestor);
      if (TransformSystem::isTransform(ancestor) || billboard) {
        scopedStateDeps_.insert(ancestor);
        if (auto origin = geombounds::getNode(*ancestor, "geoOrigin"))
          scopedStateDeps_.insert(origin.get());
      }
      viewDependent = viewDependent || billboard;
    }
    if (viewDependent) viewScopedFrames_.emplace(path, worldM);
    if (geombounds::getField<bool>(*n, "enabled", true)) {
      const SFVec4f local =
          geombounds::getField<SFVec4f>(*n, "plane", {0, 1, 0, 0});
      // A ClipPlane under a singular (zero-scale) frame clips nothing.
      if (const auto world = tryTransformPlane(worldM, local))
        activeClips_.push_back(ClipPlaneDesc{*world, n});
    }
    return true;
  }

  void walkExternalGeometry(const X3DNode &shape, const X3DNode *geom,
                            const PathKey &path, const Mat4 &world,
                            RenderDelta &delta, ExternalGeometryAnswers &answers) {
    if (!hasExternalGeometryResolver()) {
      countGeometryRefusal(geom, ExternalGeometryStatus::Unsupported);
      return;
    }

    // Resolve and validate once per node. Each placement uses the same answer.
    auto [it, first] = answers.try_emplace(geom);
    ExternalGeometryAnswer &answer = it->second;
    if (first) {
      auto result = resolveExternalGeometry(geom);
      answer.status = result.status;
      if (result.ready()) {
        answer.firstItem = emitPacked(shape, path, world, geom,
                                      std::make_shared<const PackedMesh>(std::move(result.mesh)),
                                      delta);
        return;
      }
    } else if (answer.status == ExternalGeometryStatus::Ready) {
      emitPacked(shape, path, world, geom, items_[answer.firstItem].geometry_ext.packed, delta);
      return;
    }
    rememberUnplacedGeometry(geom, path);
    countGeometryRefusal(geom, answer.status);
  }

  // Transforms whose subtree the last walk skipped for a zero scale.
  std::unordered_set<const X3DNode *> zeroScaled_;

  // §10.4.4 Transform (and the nodes sharing its scale field): "A value of zero
  // indicates that any child geometry shall not be displayed."
  static bool zeroScale(const X3DNode *n) {
    if (!TransformSystem::isTransform(n) || !geombounds::hasField(*n, "scale")) return false;
    const SFVec3f s = geombounds::getField<SFVec3f>(*n, "scale", SFVec3f{1.0f, 1.0f, 1.0f});
    return s.x == 0.0f || s.y == 0.0f || s.z == 0.0f;
  }

  // visibility-aware recursion. worldM is the matrix accumulated above `n`;
  // `here` folds in n's own local matrix when n is a Transform. The entry matrix
  // (= worldM, the matrix in effect above n) is cached per interior path-node so
  // a later DirtyChildren subtree re-walk can resume correctly.
  void walk(const X3DNode *n, const Mat4 &worldM, PathKey &path,
            RenderDelta &delta, ExternalGeometryAnswers &externalAnswers) {
    if (!n) return;
    // bound total node-visits so an acyclic fan-out ("doubling DAG") that
    // escapes the cycle/depth guards cannot emit per-path without limit.
    // On exhaustion spend() latches; the partial result is surfaced by
    // budgetExceeded().
    if (!walkBudget_.spend()) return;
    // Bound depth and reject ancestor back-edges to prevent stack exhaustion
    // even when the caller bypasses buildSceneGraph(). See ADR-0037.
    if (path.size() >= kMaxNestingDepth) return;
    for (const X3DNode *ancestor : path)
      if (ancestor == n) return; // n is its own ancestor: containment cycle.
    // X3D 4.0 visibility: a node with visible=FALSE (and its subtree) is not displayed.
    if (geombounds::hasField(*n, "visible") &&
        !geombounds::getField<bool>(*n, "visible", true))
      return;
    // §10.4.4: a zero scale component means child geometry is not displayed.
    if (zeroScale(n)) {
      zeroScaled_.insert(n);
      return;
    }
    zeroScaled_.erase(n);
    Mat4 here = TransformSystem::isTransform(n)
        ? worldM * TransformSystem::localMatrix(n, ctx_.geoProjection()) : worldM;
    if (dynamic_cast<const x3d::nodes::Billboard *>(n) != nullptr) {
      const SFVec3f axis = geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0});
      here = worldM * billboardLocalMatrix(worldM, eyeWorld(path),
                                           upWorld(path), axis);
    }
    // §36 layout frames depend on everything above them on the path (enclosing
    // layouts and viewports), so compose this one from the root.
    if (layout::isLayoutFrame(n)) {
      PathKey through = path;
      through.push_back(n);
      LocalXfCache cache;
      here = worldAlongPath(through, cache);
    }
    path.push_back(n);

    // Cache the entry matrix (the world frame above this node) for O(subtree)
    // incremental re-walks. Keyed by node; the last-writer wins for a USE'd
    // interior node (a documented narrowing — incremental re-walk of a USE'd
    // grouping node resolves to its most-recently-walked placement; per-path
    // entry-matrix keying is the BACKLOG follow-up if a USE'd group ever animates
    // its children topology under two frames).
    entryMatrix_[n] = worldM;

    // RenderItem emission is anchored strictly on hasField("geometry") at a Shape
    // — exactly PickSystem::pickNode, not on DFS leafness.
    const bool underShape = std::any_of(path.begin(), path.end() - 1,
        [](const X3DNode *ancestor) { return dynamic_cast<const x3d::nodes::Shape *>(ancestor) != nullptr; });
    if (activeSkinHumanoid_ && !underShape && recognizedGeometryType(n->nodeTypeName())) {
      // X3D §26.3.2 also permits geometry nodes directly in Humanoid.skin.
      MeshRef mesh = cachedRawMesh(n, nullptr);
      if (!mesh->indices.empty()) emit(*n, path, here, n, std::move(mesh), delta);
      else rememberUnplacedGeometry(n, path);
    } else if (dynamic_cast<const x3d::nodes::GaussianSplats *>(n) != nullptr) {
      // X3D 4.1: a GaussianSplats node is its own placement, with no Shape or
      // Appearance; its splats are a point mesh carrying MeshData::splats.
      itemStateDeps_.insert(n);
      MeshRef mesh = cachedRawMesh(n, nullptr);
      if (!mesh->indices.empty()) emit(*n, path, here, n, std::move(mesh), delta);
      else rememberUnplacedGeometry(n, path);
    } else if (isVolumeData(n)) {
      // §41: a volume data node is its own placement; its mesh is the box of
      // its dimensions and RenderItem::volume carries the data and styles.
      itemStateDeps_.insert(n);
      MeshRef mesh = cachedRawMesh(n, nullptr);
      if (!mesh->indices.empty()) emit(*n, path, here, n, std::move(mesh), delta);
      else rememberUnplacedGeometry(n, path);
    }
    const bool particleSystem = dynamic_cast<const x3d::nodes::ParticleSystem *>(n) != nullptr;
    if (particleSystem) {
      // §40: one placement per ParticleSystem. Its `geometry` is the template
      // each GEOMETRY particle copies, not a shape at the system's origin.
      itemStateDeps_.insert(n);
      const auto type = particleGeometryOf(geombounds::getField<std::string>(*n, "geometryType", "QUAD"));
      auto geometry = type == ParticleGeometry::Geometry ? geombounds::getNode(*n, "geometry") : nullptr;
      if (geometry) emit(*n, path, here, geometry.get(), cachedRawMesh(geometry.get(), nullptr), delta);
      else emit(*n, path, here, n, emptyMeshRef(), delta);
      // Emitters, physics models and ramps are parameters, not placements.
      path.pop_back();
      return;
    }
    if (!particleSystem && geombounds::hasField(*n, "geometry")) {
      // Includes recognized-empty geometry: later revival must read current state.
      itemStateDeps_.insert(n);
      // A shape's geometry is an SFNode. RigidBody.geometry is an MFNode of
      // collidables, which are walked as children, not meshed here.
      std::shared_ptr<X3DNode> geom;
      if (geombounds::readField(*n, "geometry", geom) ==
              geombounds::FieldRead::Ok && geom) {
        bool recognized = false;
        // ADR-0045: build-once per distinct geometry node, not per placement.
        // §26.3.1: the nearest enclosing Segment's or Site's displacers
        // deform this geometry's points (when it uses that node's coord).
        MeshRef mesh = cachedRawMesh(geom.get(), &recognized,
                                     displacingCoordOwner(geom.get(), path));
        if (!mesh->indices.empty()) {
          emit(*n, path, here, geom.get(), std::move(mesh), delta);
        } else if (recognized) {
          rememberUnplacedGeometry(geom.get(), path);
        } else {
          walkExternalGeometry(*n, geom.get(), path, here, delta, externalAnswers);
        }
      }
    }

    // visibility special-cases by nodeTypeName, before the generic child loop.
    const std::string t = n->nodeTypeName();
    if (t == "Switch" || t == "LOD") {
      auto child = traversedChild(*n, here, eyeWorld(path));
      selectionPlacements_[path] = child.get();
      if (child) walk(child.get(), here, path, delta, externalAnswers);
      path.pop_back();
      return;
    }

    if (t == "GeoLOD") {
      // children is the currently displayed tile set, populated by the view
      // system or the URL tile loader. The authored rootNode is not a second path.
      auto displayed = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
          *n, "children", {});
      if (displayed.empty()) displayed = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
          *n, "rootNode", {});
      for (const auto &c : displayed)
        if (c) walk(c.get(), here, path, delta, externalAnswers);
      path.pop_back();
      return;
    }

    if (t == "LayerSet") {
      const auto layers = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
          *n, "layers", {});
      // §35.4.2: ordinal k >= 1 is the k-th entry of `layers` (0 is the content
      // outside the LayerSet). Entries absent from `order` are not rendered and
      // out-of-range ordinals are ignored. A repeated ordinal draws the layer
      // again: that is a second layers() entry, not a second set of placements.
      std::vector<const X3DNode *> walked;
      for (int ordinal : geombounds::getField<std::vector<int>>(*n, "order", {0})) {
        if (ordinal < 1 || static_cast<std::size_t>(ordinal) > layers.size()) continue;
        const X3DNode *layer = layers[static_cast<std::size_t>(ordinal - 1)].get();
        if (!layer || std::find(walked.begin(), walked.end(), layer) != walked.end()) continue;
        walked.push_back(layer);
        walk(layer, here, path, delta, externalAnswers);
      }
      path.pop_back();
      return;
    }

    if (t == "HAnimHumanoid") {
      // X3D §26.3.2: reference lists are not visual placements.
      const auto skeleton = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(*n, "skeleton", {});
      for (const auto &child : skeleton) if (child) walk(child.get(), here, path, delta, externalAnswers);
      const auto skin = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(*n, "skin", {});
      const X3DNode *previous = activeSkinHumanoid_;
      activeSkinHumanoid_ = n;
      for (const auto &child : skin) if (child) walk(child.get(), here, path, delta, externalAnswers);
      activeSkinHumanoid_ = previous;
      path.pop_back();
      return;
    }

    // Generic pass-through grouping recursion (Group/Transform/Anchor/Billboard/
    // Collision/StaticGroup/...): every SFNode + MFNode field slot. Gated to node
    // slots only (never metadata scalars); inputOnly slots have no getter.
    // a ClipPlane child affects the FOLLOWING siblings (and their
    // subtrees) within this grouping node only, so mark the clip stack here and
    // restore it after the loop — a plane pushed for this group never leaks to a
    // following sibling of the group.
    const std::size_t clipMark = activeClips_.size();
    forEachChildNode(*n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
      // §18.4.7: a RenderedTexture's scene is walked on its own (snapshot()).
      if (rendered::isSceneField(*n, f)) return;
      // Metadata references describe scene content; they are not placements.
      if (f.x3dName == "metadata" ||
          (t == "GeoMetadata" && f.x3dName == "data") ||
          (t == "MetadataSet" && f.x3dName == "value")) return;
      // §23.4.2: Collision.proxy is collision-only geometry — never rendered.
      if (t == "Collision" && f.x3dName == "proxy") return;
      // §37.4.11: a RigidBodyCollection and its children are not renderable,
      // nor is a CollisionSensor's collision space; a collidable is drawn
      // where the transformation hierarchy places it. With
      // emitCollisionProxies the collision geometry is emitted as proxies.
      if (t == "RigidBodyCollection" || t == "CollisionCollection" ||
          (t == "CollisionSensor" && f.x3dName == "collider")) {
        if (!meshOptions_.emitCollisionProxies) return;
      }
      // An outputOnly node field (a pick sensor's pickedGeometry) reports
      // nodes placed elsewhere.
      if (f.access == x3d::core::AccessType::OutputOnly) return;
      // §38.3.2: a pick sensor's pickTarget names what it tests, which is drawn
      // where the scene places it, not under the sensor.
      if (f.x3dName == "pickTarget" && t.ends_with("PickSensor")) return;
      // §35.4.3/§36.4.2: an X3DLayerNode or LayoutGroup `viewport` is the region
      // its content is drawn into, not content. emit() reads it from the path.
      if (f.x3dName == "viewport" && f.type == X3DFieldType::SFNode) return;
      // §32.4.2: CADFace.shape accepts only Shape|LOD|Transform; a
      // non-conforming node in that slot is not part of the visual scene.
      if (t == "CADFace" && f.x3dName == "shape") {
        const std::string ct = c->nodeTypeName();
        if (ct != "Shape" && ct != "LOD" && ct != "Transform") return;
      }
      if (maybeClipPlane(c.get(), here, path)) return; // scoped state, not geometry.
      walk(c.get(), here, path, delta, externalAnswers);
    });
    activeClips_.resize(clipMark);
    path.pop_back();
  }

  // Intern this path into a dense RenderItemId; store the per-path record and
  // populate the three reverse indices for it.
  void emit(const X3DNode &shape, const PathKey &path, const Mat4 &worldM,
            const X3DNode *geom, MeshRef mesh, RenderDelta &delta) {
    // Resolve the real material from the Shape's Appearance. A Shape with no
    // appearance => Unlit white (MaterialSystem's always-draws debug fallback).
    auto appearance = geombounds::getNode(shape, "appearance");
    MaterialDesc material = materialOf(appearance ? appearance.get() : nullptr);
    // X3DShapeNode.castShadow (default TRUE) — carried for the shadow seam.
    const bool castShadow = geombounds::getField<bool>(shape, "castShadow", true);

    // textures end-to-end. (1) BAKE the authored
    // TextureTransform (§18.4.10) into the mesh's texcoords — authored or default,
    // both are in UV space. (2) Attach the geometry-borne TextureCoordinateGenerator
    // descriptor (§18.4.8) to each material texture ref. (3) Thread the embedder's
    // TextureResolver onto each Url ref's resolvedPixels (Inline/Movie skipped).
    // (1) is per-appearance, not per-placement: the bake is a pure function of
    // (geometry content, TextureTransform params), so it is cached on that pair
    // and shared by every placement that agrees on both (ADR-0045). One geometry
    // USE'd under two different TextureTransforms legitimately yields two meshes.
    mesh = bakedMesh(geom, std::move(mesh),
                     textureTransformsForGeometry(appearance.get(), geom));
    enrichTextureRefs(material.textures, geom,
                      appearance.get());
    // Decode once per URL across shared placements; see ADR-0045.
    resolveTextures(material.textures);

    const bool beyond = isBeyondVisibilityLimit(worldM, visibility_, path);

    auto it = index_.find(path);
    RenderItemId id;
    if (it == index_.end()) {
      id = static_cast<RenderItemId>(items_.size());
      index_.emplace(path, id);
      items_.emplace_back();
      items_.back().path = path;
    } else {
      id = it->second;
    }
    RenderItem &rec = items_[id];
    rec.worldTransform = worldM;
    rec.geometry = GeomId{geom, meshContentVersion(geom, mesh)};
    rec.material = std::move(material);
    rec.shaderProgram = shaderFor(appearance.get());
    rec.mesh = std::move(mesh);
    rec.geometry_ext = Geometry{}; // A reused id may have held a packed payload.
    rec.volume = volumeFor(shape);
    rec.particles.reset();
    if (dynamic_cast<const x3d::nodes::ParticleSystem *>(&shape))
      rec.particles = ParticleDesc{&shape, particleGeometryOf(geombounds::getField<std::string>(
                                               shape, "geometryType", "QUAD"))};
    rec.beyondVisibilityLimit = beyond;
    rec.castShadow = castShadow;
    rec.role = roleAlong(path);
    assignLayerScope(rec, path);

    // attach the enabled ClipPlanes in scope at this placement.
    items_[id].clipPlanes = ClipPlaneList{};
    for (const ClipPlaneDesc &cp : activeClips_) items_[id].clipPlanes.push(cp);

    // tag this item with every light whose scope covers its PathKey.
    // Global lights always apply; scoped lights apply when their scopeRoot is
    // an ancestor (appears anywhere) on the item's path.
    tagLights(items_[id], path);
    tagLocalFog(items_[id], path);
    if (activeSkinHumanoid_) {
      rec.skin = RenderItem::SkinDesc{skinBinding(activeSkinHumanoid_),
                                      skinVersions_[activeSkinHumanoid_]};
      registerSkinDeps(activeSkinHumanoid_);
    } else {
      items_[id].skin.reset();
    }

    // A volume's styles and textures sit below the volume node: they are its
    // material subtree.
    buildReverseIndices(id, path, geom, rec.volume ? &shape : appearance.get());
    rememberPendingMaterial(id);
    delta.added.push_back(id);
  }

  // The resolved VolumeDesc of a volume data placement, else null.
  std::shared_ptr<const VolumeDesc> volumeFor(const X3DNode &n) {
    auto desc = volumeDescOf(n);
    if (!desc) return nullptr;
    resolveTextures(desc->textures);
    return std::make_shared<const VolumeDesc>(std::move(*desc));
  }

  // §37: a placement under a RigidBodyCollection or CollisionCollection is
  // collision geometry (walked only with emitCollisionProxies).
  static RenderItem::Role roleAlong(const PathKey &path) {
    for (const X3DNode *n : path)
      if (n && (dynamic_cast<const x3d::nodes::RigidBodyCollection *>(n) ||
                dynamic_cast<const x3d::nodes::CollisionCollection *>(n)))
        return RenderItem::Role::CollisionProxy;
    return RenderItem::Role::Visual;
  }

  // Publish a validated packed payload with the same placement state as emit().
  RenderItemId emitPacked(const X3DNode &shape, const PathKey &path, const Mat4 &worldM,
                          const X3DNode *geom, PackedMeshRef packed, RenderDelta &delta) {
    auto appearance = geombounds::getNode(shape, "appearance");
    MaterialDesc material = materialOf(appearance ? appearance.get() : nullptr);
    const bool castShadow = geombounds::getField<bool>(shape, "castShadow", true);
    enrichTextureRefs(material.textures, geom,
                      appearance.get());
    // Decode once per URL across shared placements; see ADR-0045.
    resolveTextures(material.textures);

    auto it = index_.find(path);
    RenderItemId id;
    if (it == index_.end()) {
      id = static_cast<RenderItemId>(items_.size());
      index_.emplace(path, id);
      items_.emplace_back();
      items_.back().path = path;
    } else {
      id = it->second;
    }
    RenderItem &rec = items_[id];
    rec.worldTransform = worldM;
    rec.geometry = GeomId{geom, geomVersions_[geom]};
    rec.material = std::move(material);
    rec.shaderProgram = shaderFor(appearance.get());
    rec.mesh = emptyMeshRef(); // Packed items retain the never-null AoS channel.
    rec.geometry_ext.kind = Geometry::Kind::Packed;
    rec.geometry_ext.packed = std::move(packed);
    // A reused id may have held an AoS placement's volume / particle / skin state.
    rec.volume.reset();
    rec.particles.reset();
    rec.skin.reset();
    rec.beyondVisibilityLimit = isBeyondVisibilityLimit(worldM, visibility_, path);
    rec.castShadow = castShadow;
    rec.role = roleAlong(path);
    assignLayerScope(rec, path);
    // attach the enabled ClipPlanes in scope at this placement.
    items_[id].clipPlanes = ClipPlaneList{};
    for (const ClipPlaneDesc &cp : activeClips_) items_[id].clipPlanes.push(cp);
    tagLights(items_[id], path);
    tagLocalFog(items_[id], path);
    buildReverseIndices(id, path, geom, appearance.get());
    rememberPendingMaterial(id);
    delta.added.push_back(id);
    return id;
  }

  // compute the light index list for one RenderItem. Called by emit()
  // after the RenderItem record is in items_[id]. lights_ must be populated
  // before emit() is first called (fullSnapshot() does this).
  void tagLights(RenderItem &rec, const PathKey &path) {
    rec.lights.clear();
    // §35: a light illuminates only its own layer, global or not.
    const X3DNode *layer = layering::layerOfPath(path);
    const X3DNode *renderScene = rendered::sceneOfPath(path);
    for (std::size_t i = 0; i < lights_.size(); ++i) {
      const LightDesc &L = lights_[i];
      // §18.4.7: lights in a RenderedTexture's scene light only that scene.
      if (rendered::sceneOfPath(L.path) != renderScene) continue;
      if (L.node && layering::layerOfPath(L.path.empty() ? PathKey{L.node} : L.path) != layer)
        continue;
      if (L.global) {
        // Global light: illuminates every placement.
        rec.lights.push_back(i);
      } else {
        // Match the complete enclosing placement, not only its node identity:
        // USE instances of one group can have differently transformed lights.
        if (L.scopeRoot) {
          if (L.scopePath.size() <= path.size() &&
              std::equal(L.scopePath.begin(), L.scopePath.end(), path.begin()))
            rec.lights.push_back(i);
        }
        // scopeRoot == nullptr means the light had no enclosing grouping node
        // (it is a root-level node). By X3D spec a root-level non-global light
        // illuminates the whole scene, so treat it as scene-wide.
        else {
          rec.lights.push_back(i);
        }
      }
    }
  }

  // §24.4.4: the nearest enabled LocalFog whose scopePath is a prefix of the
  // item's path wins (nested LocalFogs: the innermost grouping node's fog). A
  // root-level LocalFog (empty scopePath, collected as scene-wide) applies
  // to every item but any deeper scoped LocalFog overrides it.
  void tagLocalFog(RenderItem &rec, const PathKey &path) {
    rec.localFog = -1;
    std::size_t bestDepth = 0; // length of the winning scopePath.
    for (std::size_t i = 0; i < localFogs_.size(); ++i) {
      const LocalFogDesc &F = localFogs_[i];
      if (!F.scopePath.empty()) {
        const std::size_t depth = F.scopePath.size();
        if (depth <= path.size() && depth >= bestDepth &&
            std::equal(F.scopePath.begin(), F.scopePath.end(), path.begin())) {
          bestDepth = depth;
          rec.localFog = static_cast<int>(i);
        }
      } else if (rec.localFog < 0 && !rec.renderedTexture) {
        // Scene-wide root LocalFog: applies unless a scoped one overrides.
        bestDepth = 0;
        rec.localFog = static_cast<int>(i);
      }
    }
  }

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

  void registerGeometryOwners(const X3DNode *geom, const PathKey &path) {
    forEachGeometrySource(geom, path, [&](const X3DNode *source) {
      geomOwners_[source].insert(geom);
    });
  }

  void rememberUnplacedGeometry(const X3DNode *geom, const PathKey &path) {
    registerGeometryOwners(geom, path);
    if (unplacedPaths_.insert(path).second)
      unplacedGeometry_[geom].push_back({path, activeClips_, activeSkinHumanoid_});
  }

  // Populate transformDeps/geomDeps/materialDeps for one emitted RenderItem.
  void buildReverseIndices(RenderItemId id, const PathKey &path,
                           const X3DNode *geom, const X3DNode *appearance) {
    // transformDeps: every Transform ANCESTOR on this item's path. A change on any
    // of them re-accumulates this item's worldTransform.
    for (const X3DNode *anc : path) {
      const bool billboard = dynamic_cast<const x3d::nodes::Billboard *>(anc) != nullptr;
      if (TransformSystem::isTransform(anc) || billboard) {
        appendDep(transformDeps_, anc, id);
        if (auto origin = geombounds::getNode(*anc, "geoOrigin"))
          appendDep(transformDeps_, origin.get(), id);
      }
      if (billboard || layout::isLayoutFrame(anc)) viewDependentItems_.insert(id);
    }

    // geomDeps: the geometry node itself and its direct content child-nodes
    // (Coordinate/Normal/Color/TextureCoordinate/...). classifyDirty marks a
    // content change on the node that OWNS the field — e.g. Coordinate.point
    // lands DirtyField on the Coordinate, not the parent IndexedFaceSet — so
    // without the child registration a `point` animation would never reach this
    // RenderItem. Owner resolution is many-to-many: one Coordinate may feed,
    // for example, both a TriangleSet and an IndexedLineSet.
    if (geom) {
      registerGeometryOwners(geom, path);
      forEachGeometrySource(geom, path, [&](const X3DNode *source) {
        appendDep(geomDeps_, source, id);
      });
      // Geometry-owned coordinate generators/mappings are consumed by
      // materials.
      if (auto tc = geombounds::getNode(*geom, "texCoord")) {
        std::unordered_set<const X3DNode *> seen;
        collectMaterialSubtree(tc.get(), id, seen);
      }
    }

    // materialDeps: every appearance-subtree node reachable from the Shape
    // (appearance, material, textures, textureProperties). classifyDirty marks
    // a Material/Appearance field change only on the owning node — which sits
    // BELOW the Shape and is neither a path ancestor nor the renderable leaf —
    // so the material channel is dead without this subtree-keyed index.
    if (appearance) {
      std::unordered_set<const X3DNode *> seen;
      collectMaterialSubtree(appearance, id, seen);
    }
  }

  static void appendDep(DepMap &m, const X3DNode *n, RenderItemId id) {
    auto &v = m[n];
    // Avoid duplicate ids for the same node (e.g. a Transform appearing twice
    // on a path is impossible, but a defensive de-dup keeps deltas clean).
    if (v.empty() || v.back() != id)
      v.push_back(id);
  }

  // Recurse the appearance subtree via SFNode/MFNode slots, recording each node
  // -> id in materialDeps_. Bounded by `seen` against a USE cycle.
  void collectMaterialSubtree(const X3DNode *n, RenderItemId id,
                              std::unordered_set<const X3DNode *> &seen) {
    if (!n || !seen.insert(n).second)
      return;
    appendDep(materialDeps_, n, id);
    const auto type = n->nodeTypeName();
    if (!items_[id].mesh->isGlyphMesh &&
        (type == "TextureTransform" || type == "MultiTextureTransform" ||
         type == "TextureTransform2D" || type == "TextureTransformMatrix3D"))
      appendDep(geomDeps_, n, id);
    forEachChildNode(*n,
                     [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
                       collectMaterialSubtree(c.get(), id, seen);
                     });
    // §31 shader author fields hold nodes too (texture uniforms), so an edit
    // inside one refreshes the program like any appearance-subtree edit.
    if (const auto *store = scene_.authorFields.get())
      for (const FieldInfo &f : store->authorFields(*n)) {
        const std::any v = store->getValue(*n, f.x3dName);
        if (const auto *c = std::any_cast<SFNode>(&v))
          collectMaterialSubtree(c->get(), id, seen);
        else if (const auto *m = std::any_cast<MFNode>(&v))
          for (const auto &c : *m) collectMaterialSubtree(c.get(), id, seen);
      }
  }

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
  struct RawMeshEntry {
    MeshRef mesh = emptyMeshRef();
    bool recognized = false; // Cached alongside the mesh.
    bool pendingGlyphs = false;
  };
  // Ready-only texture resolves, keyed by URL (plus base for contextual
  // callbacks). Pending/Failed are deliberately not memoized so a
  // not-yet-decoded texture keeps retrying (see
  // resolveTextureRefs). Cleared by fullSnapshot() alongside the mesh caches.
  // mutable: a decode cache, filled by the const background() as well.
  mutable std::unordered_map<std::string, TexturePixelResult> textureMemo_;
  // ImageTexture surfaces resolved since the last takeTextureLoads(), and the
  // surface last queued per node (so a re-resolve of the same surface is not
  // queued again). Raw pointers are identity keys only; TextureLoad holds the
  // node weakly and the surface strongly.
  mutable std::vector<TextureLoad> textureLoads_;
  // §18.4.7: the RenderedTextures found by the last walk (rendered::collect).
  std::vector<const X3DNode *> renderedTextureNodes_;
  std::vector<const X3DNode *> fontLibraryNodes_;
  bool textInvalidated_ = false;
  struct ReportedLoad {
    std::weak_ptr<X3DNode> node;
    const TexturePixels *pixels = nullptr;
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
  static const X3DNode *displacingCoordOwner(const X3DNode *geom, const PathKey &path) {
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
      const std::string type = (*it)->nodeTypeName();
      if (type != "HAnimSegment" && type != "HAnimSite") continue;
      auto coord = geombounds::getNode(**it, "coord");
      return coord && coord == geombounds::getNode(*geom, "coord") ? *it : nullptr;
    }
    return nullptr;
  }
  // TextureTransform baking depends on the raw payload as well as parameters:
  // one geometry can have different HAnimSegment/HAnimSite displacement variants. Keep
  // each raw variant's bake namespace distinct and evict them together by owner.
  using BakedVariants = std::unordered_map<const MeshData *, std::map<std::string, MeshRef>>;
  std::unordered_map<const X3DNode *, BakedVariants> bakedMeshCache_;

  // Serialize a params list into a cache key. Field-by-field (not a memcpy of the
  // struct) — TextureTransform2DParams has padding after `hasMatrix`, and hashing
  // indeterminate padding bytes would make cache hits nondeterministic.
  static std::string ttParamsKey(const std::vector<TextureTransform2DParams> &ps) {
    std::string k;
    k.reserve(ps.size() * (7 * sizeof(float) + 1));
    auto put = [&k](float v) {
      char b[sizeof(float)];
      std::memcpy(b, &v, sizeof(float));
      k.append(b, sizeof(float));
    };
    for (const auto &p : ps) {
      for (float v : {p.centerS, p.centerT, p.rotation, p.scaleS, p.scaleT,
                      p.translationS, p.translationT})
        put(v);
      k.push_back(p.hasMatrix ? '\1' : '\0');
      if (p.hasMatrix)
        for (float v : p.matrix) put(v);
    }
    return k;
  }

  // The one place buildLocalMesh() is called. `recognized` may be null.
  // `segment` is the HAnimSegment or HAnimSite whose displacers deform this
  // geometry (see displacingCoordOwner), or null. Displaced builds are cached
  // per (geometry, owner), so one geometry under two owners gets each one's result;
  // every other build stays shared per geometry (ADR-0045).
  MeshRef cachedRawMesh(const X3DNode *geom, bool *recognized,
                        const X3DNode *segment = nullptr) {
    auto build = [&](const X3DNode *owner) -> RawMeshEntry {
      if (dynamic_cast<const x3d::nodes::Text *>(geom)) {
        TextLayoutResult layout;
        text_detail::GlyphDependencies glyphs;
        MeshData built = buildTextMesh(*geom, meshOptions_.fontMetrics, &layout, &glyphs);
        // ISO/IEC 19775-1 §15.4.2: redraws publish the current layout outputs.
        extract::setTextOutputs(*const_cast<X3DNode *>(geom), layout);
        if (!glyphs.atlases.empty())
          glyphAtlasDeps_.emplace(geom, std::move(glyphs.atlases));
        if (built.atlas) {
          auto revision = glyphAtlasRevisions_.find(*built.atlas);
          if (revision != glyphAtlasRevisions_.end()) built.atlasRevision = revision->second;
        }
        return {std::make_shared<const MeshData>(std::move(built)), true, glyphs.pending};
      }

      MeshBuildOptions options = meshOptions_;
      options.hanimCoordOwner = owner;
      bool recognized = false;
      MeshData built = buildLocalMesh(geom, ctx_.geoProjection(), options, &recognized);
      return {std::make_shared<const MeshData>(std::move(built)), recognized};
    };
    if (segment) {
      auto key = std::make_pair(geom, segment);
      auto sit = displacedMeshCache_.find(key);
      if (sit == displacedMeshCache_.end())
        sit = displacedMeshCache_.emplace(key, build(segment)).first;
      if (sit->second.mesh && sit->second.mesh->droppedForSize) sizeDropped_.insert(geom);
      if (recognized) *recognized = sit->second.recognized;
      return sit->second.mesh;
    }
    auto it = rawMeshCache_.find(geom);
    if (it == rawMeshCache_.end())
      it = rawMeshCache_.emplace(geom, build(nullptr)).first;
    if (it->second.pendingGlyphs) pendingGeometry_.insert(geom);
    if (it->second.mesh && it->second.mesh->droppedForSize) sizeDropped_.insert(geom);
    if (recognized) *recognized = it->second.recognized;
    return it->second.mesh;
  }

  // Bake `params` into `raw`, sharing the result across every caller that agrees
  // on (geom, raw payload, params). An empty params list means no TextureTransform is authored
  // and applyTextureTransformsToMesh() is a documented no-op — return the raw
  // mesh untouched so the common case costs nothing.
  MeshRef bakedMesh(const X3DNode *geom, MeshRef raw,
                    const std::vector<TextureTransform2DParams> &params) {
    if (raw->isGlyphMesh || params.empty()) return raw;
    auto &variants = bakedMeshCache_[geom][raw.get()];
    auto key = ttParamsKey(params);
    auto it = variants.find(key);
    if (it == variants.end()) {
      MeshData baked = *raw; // the one deliberate copy: one per distinct bake.
      applyTextureTransformsToMesh(baked, params);
      it = variants.emplace(std::move(key),
                            std::make_shared<const MeshData>(std::move(baked))).first;
    }
    return it->second;
  }

  // Drop every cached mesh derived from `geom` (the raw build + all its baked
  // variants) so the next lookup rebuilds from current field state.
  void evictMeshCache(const X3DNode *geom) {
    rawMeshCache_.erase(geom);
    glyphAtlasDeps_.erase(geom);
    pendingGeometry_.erase(geom);
    {
      auto lo = displacedMeshCache_.lower_bound({geom, nullptr});
      auto hi = lo;
      while (hi != displacedMeshCache_.end() && hi->first.first == geom) ++hi;
      displacedMeshCache_.erase(lo, hi);
    }
    bakedMeshCache_.erase(geom);
    meshContentVersions_.erase(geom);
  }

  // contentVersion is an opaque content identity, not a count of field writes.
  // Same-node baked/deformed variants must not alias in a GeomId-keyed host
  // cache. Caches retain the payloads for these pointer keys; owner eviction
  // drops the pointer index but never reuses a version within this baseline.
  std::uint32_t advanceGeometryVersion(const X3DNode *geom) {
    auto &version = geomVersions_[geom];
    if (version == std::numeric_limits<std::uint32_t>::max())
      throw std::overflow_error("geometry content identity exhausted; take a full snapshot");
    return ++version;
  }

  std::uint32_t meshContentVersion(const X3DNode *geom, const MeshRef &mesh) {
    auto &versions = meshContentVersions_[geom];
    auto found = versions.find(mesh.get());
    if (found != versions.end()) return found->second;
    const auto version = versions.empty() ? geomVersions_[geom]
                                          : advanceGeometryVersion(geom);
    versions.emplace(mesh.get(), version);
    return version;
  }

  // The TextureTransform params governing an already-emitted item, read back from
  // the Shape at the leaf of its stored path (delta()'s geometry-rebuild arm has
  // the item, not the appearance).
  std::vector<TextureTransform2DParams> ttParamsOfItem(RenderItemId id) const {
    const RenderItem &rec = items_[id];
    if (rec.path.empty() || !rec.path.back()) return {};
    auto appearance = geombounds::getNode(*rec.path.back(), "appearance");
    return textureTransformsForGeometry(appearance.get(), rec.geometry.node);
  }

  const X3DExecutionContext &ctx_;
  const Scene &scene_;

  // Embedder-supplied build options (tessellation density +  geo-projection
  // seam), set once at construction and forwarded to every buildLocalMesh call.
  MeshBuildOptions meshOptions_;

  // Embedder-supplied texture decode seam, set once at construction.
  // Default = makeNullTextureResolver() (always Failed => PoC white-fallback).
  // Read provenance live: runtime Inline expansion can add entries after build.
  void setTextureBase(TextureRef &ref) const {
    const auto origin = scene_.nodeBaseUrls.find(ref.sourceNode);
    ref.baseUrl = origin == scene_.nodeBaseUrls.end() ? baseUrl_ : origin->second;
    for (auto &stage : ref.multiStages) setTextureBase(stage);
    for (auto &face : ref.cubeFaces) setTextureBase(face);
    for (auto &slice : ref.tex3dSlices) setTextureBase(slice);
  }

  void resolveTextures(std::vector<TextureRef> &refs) {
    for (auto &ref : refs) setTextureBase(ref);
    resolveTextureRefs(refs, textureResolver_, &textureMemo_, textureResolverWithBase_);
    recordTextureLoads(refs);
  }

  // Queue each Ready ImageTexture or ImageTexture3D surface not yet handed out
  // for this node (X3D 4.1 width/height/depth/colorDepth outputs; see
  // takeTextureLoads()).
  void recordTextureLoads(const std::vector<TextureRef> &refs) const {
    for (const TextureRef &ref : refs) {
      recordTextureLoads(ref.multiStages);
      recordTextureLoads(ref.cubeFaces);
      recordTextureLoads(ref.tex3dSlices);
      if (!ref.resolvedPixels.ready()) continue;
      auto node = ref.sourceNode.lock();
      if (!node || (!dynamic_cast<const x3d::nodes::ImageTexture *>(node.get()) &&
                    !dynamic_cast<const x3d::nodes::ImageTexture3D *>(node.get())))
        continue;
      ReportedLoad &last = reportedLoads_[node.get()];
      // An expired owner means the address now names a different node.
      if (!last.node.expired() && last.node.lock() == node &&
          last.pixels == ref.resolvedPixels.pixels.get())
        continue;
      last = {node, ref.resolvedPixels.pixels.get()};
      textureLoads_.push_back({node, ref.resolvedPixels.pixels});
    }
  }

  TextureResolver textureResolver_;
  TextureResolverWithBase textureResolverWithBase_;
  std::string baseUrl_;
  std::shared_ptr<ResourceResolver> resourceResolver_;

  std::vector<RenderItem> items_; // dense, indexed by RenderItemId.
  std::unordered_set<RenderItemId> liveIds_;
  std::unordered_map<PathKey, RenderItemId, PathKeyHash, PathKeyEqual> index_;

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
  std::unordered_map<const X3DNode *, std::uint32_t> geomVersions_;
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
