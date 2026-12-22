#include "extract/scene_extractor/SceneExtractorDetail.hpp"
#include "MaterialSystem.hpp"
#include "NodeKind.hpp"
#include "TextSystem.hpp"
#include "TextureExtract.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <span>
#include <stdexcept>

namespace x3d::runtime::extract {

const char *replacementReasonName(ReplacementReason reason) {
  switch (reason) {
  case ReplacementReason::ViewChange: return "view_change";
  case ReplacementReason::MissedTick: return "missed_tick";
  case ReplacementReason::NodeEdit: return "node_edit";
  case ReplacementReason::StructureEdit: return "structure_edit";
  case ReplacementReason::DescriptorSource: return "descriptor_source";
  case ReplacementReason::ZeroScale: return "zero_scale";
  case ReplacementReason::SelectionWithEdit: return "selection_with_edit";
  case ReplacementReason::ViewScopedFrame: return "view_scoped_frame";
  case ReplacementReason::LayoutClip: return "layout_clip";
  case ReplacementReason::VisibilityHint: return "visibility_hint";
  }
  return "unknown";
}

void SceneExtractor::invalidateGlyphs(GlyphAtlasId atlas) {
  ++impl_->glyphAtlasRevisions_[atlas];
  impl_->invalidatedGlyphAtlases_.insert(atlas);
  if (auto *text = context().findSystem<TextSystem>()) text->invalidate();
}

void SceneExtractor::invalidateText() {
  impl_->textInvalidated_ = true;
  if (auto *text = context().findSystem<TextSystem>()) text->invalidate();
}

void SceneExtractor::Impl::reaccumulateWorld(RenderItemId id, LocalXfCache &cache) {
  items_[id].worldTransform = worldAlongPath(items_[id].path, cache);
}

void SceneExtractor::Impl::classifyDeltaSources(const std::vector<const X3DNode *> &nodes) {
  deltaSources_.resize(nodes.size());
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto *n = nodes[i];
    auto &source = deltaSources_[i];
    if (source.node == n) continue;
    if (!(dirtyFlags_[i] & (DirtyField | DirtyLocalTransform | DirtyWorldTransform))) continue;
    const auto kind = nodeKind(n);
    // A loose event endpoint can disappear without changing scene topology.
    // Only retain identity across ticks for a node owned by the scene.
    source.node = ctx_.sceneNodes().contains(n) ? n : nullptr;
    source.plain = plainTransform(n);
    source.geoOrigin = kind & kKindGeoOrigin;
    source.localFrame = kind & (kKindTransform | kKindBillboard);
    source.geometry = geomOwners_.contains(n) || geomDeps_.contains(n);
    source.material = materialDeps_.contains(n);
    // These descriptors have no independent RenderDelta update channel.
    source.replacementFlags = scopedStateDeps_.contains(n)
        ? DirtyLocalTransform | DirtyWorldTransform | DirtyField : DirtyNone;
    if (itemStateDeps_.contains(n) || (kind & (kKindHAnimHumanoid | kKindNurbsSet)))
      source.replacementFlags |= DirtyField;
    source.transformFlags = DirtyNone;
    if (auto it = transformDeps_.find(n); it != transformDeps_.end()) {
      const auto &ids = it->second;
      source.singlePlacement = ids.size() == 1 ? ids.front() : kInvalidRenderItemId;
      source.transformFlags = DirtyLocalTransform | DirtyWorldTransform;
      if (kind & (kKindBillboard | kKindGeoOrigin)) source.transformFlags |= DirtyField;
    }
  }
}

void SceneExtractor::Impl::indexWorldSources() {
  worldSources_.clear();
  worldSourcesRevision_ = ctx_.transformStructureRevision();
  const auto &roots = ctx_.sceneRoots();
  if (ctx_.sceneNodes().size() > meshOptions_.maxWalkVisits ||
      !scene_.protoPeerNodes.empty() || scene_.expandedInlineScenes != ctx_.inlineScenes() ||
      !std::equal(roots.begin(), roots.end(), scene_.rootNodes.begin(), scene_.rootNodes.end(),
                  [](const auto *a, const auto &b) { return a == b.get(); }))
    return;

  // The context stores only the first world frame for each transform. Count
  // *all* incoming references, including inactive, invisible and non-visual
  // paths which the geometry walk never entered. Only a chain of unique
  // plain Transform/Group/Inline placements can borrow its last Transform's frame.
  std::unordered_set<const X3DNode *> seen, shared;
  seen.insert(roots.begin(), roots.end());
  if (seen.size() != roots.size()) return;
  for (const auto *parent : ctx_.sceneNodes()) {
    bool complete = true;
    meshOptions_.budget.check("delta");
    // Mounted roots are implicit edges, including when two mounts share a root.
    forEachSceneChild(ctx_.inlineScenes(), *parent, [&](const FieldInfo &, const SFNode &child) {
      // The membership walk can stop at the nesting limit. A partial
      // census cannot rule out a second edge from outside the index.
      if (!ctx_.sceneNodes().contains(child.get())) complete = false;
      else if (!seen.insert(child.get()).second) shared.insert(child.get());
    });
    if (!complete) return;
  }

  worldSources_.resize(items_.size());
  for (RenderItemId id : liveIds_) {
    const auto &path = items_[id].path;
    if (viewDependentItems_.contains(id) || path.empty() || path.size() > kMaxNestingDepth) continue;
    const auto *leaf = path.back();
    if (typeid(*leaf) != typeid(nodes::Shape)) continue;
    const X3DNode *frame = nullptr;
    for (const auto *ancestor : std::span(path).first(path.size() - 1)) {
      const auto &type = typeid(*ancestor);
      if (!ctx_.sceneNodes().contains(ancestor) || shared.contains(ancestor) ||
          (type != typeid(nodes::Transform) && type != typeid(nodes::Group) &&
           type != typeid(nodes::Inline))) {
        frame = nullptr;
        break;
      }
      if (type == typeid(nodes::Transform)) frame = ancestor;
    }
    worldSources_[id] = frame;
  }
}

// An LOD under plain grouping nodes has no per-view transform or layer
// override, so its inverse frame is cached across head motion. Switches,
// nested selectors and Billboard/Layout frames use the general walk.
void SceneExtractor::Impl::prepareLodFrames(LocalXfCache &cache) {
  if (lodFrames_.size() == selectionPlacements_.size()) return;
  lodFrames_.clear();
  lodFramesPlain_ = true;
  lodFrames_.reserve(selectionPlacements_.size());
  for (const auto &entry : selectionPlacements_) {
    const auto &path = entry.first;
    const auto plain = [&] {
      const auto &leaf = *path.back();
      if (typeid(leaf) != typeid(nodes::LOD)) return false;
      for (const auto &step : std::span(path).first(path.size() - 1)) {
        const auto &ancestor = *step;
        if (typeid(ancestor) != typeid(nodes::Transform) && typeid(ancestor) != typeid(nodes::Group))
          return false;
      }
      return true;
    };
    if (plain()) {
      lodFrames_.push_back({&entry, &core::nodeCast<const nodes::LOD>(*path.back()),
                            worldAlongPath(path, cache).inverse()});
    } else {
      lodFrames_.push_back({&entry, nullptr, Mat4::identity()});
      lodFramesPlain_ = false;
    }
  }
}

RenderDelta SceneExtractor::Impl::deltaWalk(std::optional<std::size_t> index) {
  meshOptions_.budget.check("delta");
  // The live fields and paths can already differ from the last completed
  // tick. Wait for derived state before reading them through the baseline.
  if (ctx_.hasPendingFieldChanges()) {
    if (index && !ctx_.drawViewEye(*index)) throw std::out_of_range("view has no eye");
    return {};
  }
  const bool replaceView = selectView(index);
  const ViewScope view(*this);
  // No baseline yet — a full snapshot is the baseline (see contract above).
  if (!snapped_) return fullSnapshot();
  if (replaceView) return replacementSnapshot(ReplacementReason::ViewChange);

  const auto revision = ctx_.sceneTopologyRevision();
  const bool structural = topologyRevision_ != revision;
  const std::uint64_t gen = ctx_.tickGeneration();
  if (gen == lastDeltaGen_) {
    if (structural) return replacementSnapshot(ReplacementReason::StructureEdit);
    RenderDelta delta;
    if (invalidatedGlyphAtlases_.empty() && !textInvalidated_) return delta;
    std::unordered_map<const X3DNode *, GeometryChange> changes;
    appendAtlasInvalidations(changes);
    appendTextInvalidation(changes);
    LocalXfCache localXf;
    refreshGeometries(changes, delta, localXf);
    updateLiveGeometry(delta);
    return delta;
  }

  // The dirty set covers only the latest tick. When a tick this extractor
  // never read had changes, they are gone: replace the baseline so the
  // published state and the extractor's own records are current again.
  if (ctx_.droppedDirtyGeneration() > lastDeltaGen_) return replacementSnapshot(ReplacementReason::MissedTick);

  // A node-reference change can invalidate stored paths and
  // reverse dependencies, including pointers to already-destroyed nodes.
  // Inspect flags without dereferencing those nodes, before any incremental
  // traversal. Only a verified append can consume a DirtyChildren mark.
  const auto &dirty = ctx_.dirtyTracker();
  const auto &nodes = dirty.changedNodes();
  dirtyFlags_.clear();
  for (const auto [n, f] : dirty.changes()) {
    if ((f & DirtyChildren) &&
        (!structural || !ctx_.placementEdit().firstChild ||
         n != ctx_.placementEdit().parents.front() || (f & DirtyField)))
      return replacementSnapshot(ReplacementReason::NodeEdit);
    dirtyFlags_.push_back(f);
  }
  RenderDelta delta;
  if (structural && !refreshStructureScoped(delta)) return replacementSnapshot(ReplacementReason::StructureEdit);
  // Check descriptor changes and zero-scale transitions (§10.4.4) before
  // consuming the baseline. These require a replacement snapshot.
  LocalXfCache &localXf = deltaLocalXf_;
  classifyDeltaSources(nodes);
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto &source = deltaSources_[i];
    const auto *n = nodes[i];
    const unsigned f = dirtyFlags_[i];
    if (f & source.replacementFlags) return replacementSnapshot(ReplacementReason::DescriptorSource);
    if (f & DirtyLocalTransform) {
      const bool zero = source.plain ? hasZeroScale(*source.plain) : zeroScale(n);
      if (zero != zeroScaled_.contains(n)) return replacementSnapshot(ReplacementReason::ZeroScale);
    }
    if ((f & (DirtyLocalTransform | DirtyField)) && source.localFrame) lodFrames_.clear();
    if (!localXf.empty() && (f & (DirtyLocalTransform | DirtyField))) {
      if (source.geoOrigin) localXf.clear();
      else if (source.localFrame) {
        if (auto it = localXf.find(n); it != localXf.end()) it->second.valid = false;
      }
    }
  }

  // Selection is per placement; a node's level_changed announcement
  // cannot describe every USE path. Retain even empty selections and compare
  // their current per-path choice before consuming this tick's baseline.
  std::vector<PathKey> changedSelections;
  prepareLodFrames(localXf);
  const auto &levels = ctx_.forcedLodLevels(viewIndex_);
  const auto eye = eyeWorld(nullptr);
  for (const auto &frame : lodFrames_) {
    const auto &[path, previous] = *frame.placement;
    const X3DNode *selected = nullptr;
    if (!frame.lod) {
      selected = traversedChild(*path.back(), worldAlongPath(path, localXf),
                                eyeWorld(path), &levels, path).get();
    } else if (frame.lod->getForceTransitions()) {
      selected = traversedChild(*path.back(), worldAlongPath(path, localXf), eye, &levels, path).get();
    } else {
      const int choice = lodChildAtLocalEye(*frame.lod, frame.inverse.transformPoint(eye));
      if (choice >= 0) selected = frame.lod->getChildren()[choice].get();
    }
    if (selected != previous.child) changedSelections.push_back(path);
  }
  const bool selectionChanged = !changedSelections.empty();
  if (selectionChanged && structural) return replacementSnapshot(ReplacementReason::SelectionWithEdit);

  // Clip planes and local fog below a Billboard depend on the eye/up, which
  // need not dirty any scene node. Per-item transform updates cannot publish
  // changes to a world-plane equation or a fog distance frame.
  for (const auto &[path, previous] : viewScopedFrames_)
    if (worldAlongPath(path, localXf).m != previous.m)
      return replacementSnapshot(ReplacementReason::ViewScopedFrame);

  // A LayoutLayer's clip rectangle follows its Layout fields and, for PIXEL
  // units, the surface size; RenderItem.clip has no narrow update channel.
  for (const auto &[path, recorded] : layoutClips_)
    if (!(layoutLayerClip(*path.back(), recorded.region) == recorded.clip))
      return replacementSnapshot(ReplacementReason::LayoutClip);

  // This optional item descriptor has no narrow RenderDelta update channel.
  // Check current values before consuming the baseline: only an actual hint
  // change requires remove-before-add replacement (not every camera tick).
  const auto visibility = currentVisibilityInputs();
  LocalXfCache visibilityFrames;
  if (structural) visibilityWatch_.valid = false;
  if (visibilityHintsChanged(visibility, visibilityFrames))
    return replacementSnapshot(ReplacementReason::VisibilityHint);
  visibility_ = visibility;

  lastDeltaGen_ = gen;
  ++shaderEpoch_; // a refreshed Appearance re-selects once per delta.
  const auto changedSkins = syncSkinChanges();

  // fresh node-visit budget for this tick's incremental re-walks (a dirty
  // subtree can also be a wide acyclic fan-out).
  walkBudget_ = WalkBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  sizeDropped_.clear();

  std::unordered_set<RenderItemId> materialSeen;

  // A dormant (deselected, still cached) geometry whose source changed must
  // not be reselected with its old bytes or GeomId.
  if (!dormantGeometry_.empty())
    for (const auto [n, flags] : dirty.changes()) {
      if (!(flags & DirtyField)) continue;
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
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (!(dirtyFlags_[i] & DirtyField) || !deltaSources_[i].geometry) continue;
    const auto *n = nodes[i];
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
  refreshGeometries(dirtyGeometry, delta, localXf);
  std::unordered_set<RenderItemId> geometrySeen(delta.updatedGeometry.begin(),
                                                delta.updatedGeometry.end());

  // Geometry refresh can create new dense IDs. Each slot records the last
  // tick that published its transform, including for overlapping subtrees.
  transformGeneration_.resize(items_.size());
  // A previously empty geometry can have acquired its first placement and
  // reverse dependencies during refreshGeometry above.
  if (deltaSources_.size() != nodes.size()) classifyDeltaSources(nodes);
  // Dependent placements often share a prefix. Reuse its accumulated matrices
  // in publication order, comparing the full prefix so USE paths stay distinct.
  std::span<const X3DNode *const> previousPath;
  std::vector<Mat4> prefixWorld;
  const auto updateWorld = [&](RenderItemId id, const X3DNode *source, unsigned flags) {
    const auto *frame = id < worldSources_.size() ? worldSources_[id] : nullptr;
    if (frame && ((frame == source ? flags : dirty.flags(frame)) & DirtyWorldTransform)) {
      items_[id].worldTransform = ctx_.worldTransform(frame);
      return;
    }
    if (viewDependentItems_.contains(id)) {
      reaccumulateWorld(id, localXf);
      return;
    }
    auto &item = items_[id];
    std::span<const X3DNode *const> path = item.path;
    // A Shape contributes no local matrix. Sibling Shapes can reuse the
    // entire parent frame without adding their leaves to the local cache.
    if (!TransformSystem::isTransform(path.back()))
      path = path.first(path.size() - 1);
    const auto mismatch = std::mismatch(path.begin(), path.end(),
                                        previousPath.begin(), previousPath.end());
    const std::size_t shared = mismatch.first - path.begin();
    prefixWorld.resize(shared);
    Mat4 world = shared ? prefixWorld.back() : Mat4::identity();
    for (std::size_t i = shared; i < path.size(); ++i) {
      const auto &local = localXfOf(path[i], localXf);
      if (local.isXform) world = world * local.local;
      prefixWorld.push_back(world);
    }
    item.worldTransform = world;
    previousPath = path;
  };

  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto *n = nodes[i];
    const unsigned f = dirtyFlags_[i];

    // transform: re-accumulate worldM along each dependent's PathKey
    if ((f & deltaSources_[i].transformFlags) && delta.updatedTransform.size() < items_.size()) {
      if (delta.updatedTransform.empty()) {
        // Build the optional source array on the first substantial animation
        // batch. Static snapshots and sparse selection ticks need no index,
        // nor does an edit that flags only the few nodes it added.
        if (nodes.size() >= 8 && (!structural || nodes.size() >= ctx_.sceneNodes().size() / 8) &&
            worldSourcesRevision_ != ctx_.transformStructureRevision())
          indexWorldSources();
        if (worldSourcesRevision_ != ctx_.transformStructureRevision()) worldSources_.clear();
        delta.updatedTransform.reserve(std::min(nodes.size(), items_.size()));
      }
      // A single placement fits in the source record. Reverse index edits
      // already invalidate these records, including changes to sharing.
      const auto &single = deltaSources_[i].singlePlacement;
      const auto ids = single == kInvalidRenderItemId
          ? std::span(depsOf(transformDeps_, n)) : std::span(&single, 1);
      for (RenderItemId id : ids) {
        // Dedup the re-accumulation itself: propagate() flags every node in a
        // dirtied subtree, so the same item is reached via several dirty
        // ancestors — but its full-path world matrix only needs computing once.
        if (transformGeneration_[id] != gen) {
          transformGeneration_[id] = gen;
          updateWorld(id, n, f);
          delta.updatedTransform.push_back(id);
        }
      }
    }

    // appearance-subtree change => re-read MaterialDesc
    if ((f & DirtyField) && deltaSources_[i].material) {
      const auto &dependentItems = depsOf(materialDeps_, n);
      for (RenderItemId id : dependentItems) {
        if (!materialSeen.insert(id).second) continue;
        refreshMaterial(id, delta, geometrySeen);
        delta.updatedMaterial.push_back(id);
      }
    }
  }

  const auto pendingMaterials = pendingMaterials_;
  for (RenderItemId id : pendingMaterials) {
    if (!liveIds_.count(id) || !materialSeen.insert(id).second) continue;
    refreshMaterial(id, delta, geometrySeen);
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
    if (!liveIds_.count(id) || transformGeneration_[id] == gen ||
        geometryRemoved.count(id))
      continue;
    Mat4 world = worldAlongPath(items_[id].path, localXf);
    if (world.m != items_[id].worldTransform.m) {
      items_[id].worldTransform = world;
      delta.updatedTransform.push_back(id);
    }
  }

  if (!changedSkins.empty()) {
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
  }

  // The walk of the whole scene collects the lights and tags every record.
  const bool rewalked = selectionChanged && !refreshSelectionScoped(delta, std::move(changedSelections));
  if (rewalked) refreshSelection(delta);

  // Compare the complete rendered light state, including disabled-to-enabled
  // transitions and world-space fields. Unrelated animation needs no light walk.
  // Dependencies come from the light collection itself, so lights in subtrees
  // the geometry walk skips (visible=FALSE, Collision.proxy)
  // and viewer-driven LOD choices there are covered too.
  // A structural edit can add or drop lights, and lightDeps_ can name retired nodes.
  bool lightDirty = rewalked || structural || (selectionChanged && census_.lightPaths.belowSelection) || (lightDeps_.viewDependent &&
      (lightDeps_.eye != eyeWorld() ||
       lightDeps_.up != upWorld()));
  // Bounds-only dirtiness (BoundsSystem flags every ancestor of anything
  // that moves) cannot move, enable or reselect a light; only field,
  // transform, child and selection changes on a dependency can.
  if (!lightDirty && !lightDeps_.nodes.empty())
    for (const auto [n, flags] : dirty.changes())
      if ((flags & ~unsigned(DirtyBounds)) && lightDeps_.nodes.count(n)) {
        lightDirty = true;
        break;
      }
  for (std::size_t i = 0; !lightDirty && i < lightDeps_.lodSelections.size(); ++i) {
    const auto &sel = lightDeps_.lodSelections[i];
    lightDirty = traversedChild(*sel.path.back(), worldAlongPath(sel.path, localXf),
                                eyeWorld(sel.path), &ctx_.forcedLodLevels(viewIndex_), sel.path).get() != sel.selected;
  }
  std::optional<std::size_t> lightVisits;
  if (lightDirty) {
    auto current = rewalked ? lights_ : collectTrackedLights(lightVisits.emplace());
    delta.lightsChanged = publishedLights_ != current;
    publishedLights_ = std::move(current);
  }
  // Exact: each flag says the navigation layer's value differs from the one
  // the previous delta() or fullSnapshot() saw.
  {
    const CameraDesc cam = ctx_.cameraOf(ctx_.activeLayer(), viewIndex_.value_or(0));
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
  topologyRevision_ = revision;
  // Re-tag scopes only when the published light state changed (lightDirty
  // above compared it against the light dependencies) or a light was
  // written. Re-collecting every tick re-tagged every live item, which
  // dominated idle ticks of any lit scene.
  bool refreshLights = delta.lightsChanged && !rewalked;
  if (census_.lights && !refreshLights && !rewalked)
    refreshLights = std::any_of(dirty.changedNodes().begin(), dirty.changedNodes().end(),
                                [](const X3DNode *n) { return hasNodeKind(n, kKindLight); });
  if (refreshLights) {
    if (lightVisits && *lightVisits <= std::min(meshOptions_.maxWalkVisits, kMaxGraphWalkVisits)) {
      // The comparison above walked the same graph within this budget.
      lights_ = publishedLights_;
      collectTruncated_ = false;
    } else {
      WalkBudget lightBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
      lights_ = lightSystem().collect(scene_, ctx_.geoProjection(), lightBudget,
                                    eyeWorld(), nullptr,
                                    upWorld());
      collectTruncated_ = lightBudget.tripped;
    }
    for (RenderItemId id : liveIds_) tagLights(items_[id], items_[id].path);
  }
  if (refreshLights || selectionChanged)
    lightFrameDirty_ = true;
  if (liveIds_.size() == items_.size() && delta.added.empty()) return delta;
  const std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
  for (auto *updates : {&delta.updatedTransform, &delta.updatedGeometry,
                       &delta.updatedMaterial, &delta.updatedSkinPose})
    updates->erase(std::remove_if(updates->begin(), updates->end(), [&](RenderItemId id) {
      return !liveIds_.count(id) || added.count(id);
    }), updates->end());
  return delta;
}

void SceneExtractor::Impl::updateLiveGeometry(const RenderDelta &delta) {
  for (RenderItemId id : delta.removed) liveIds_.erase(id);
  liveIds_.insert(delta.added.begin(), delta.added.end());
  if (!delta.added.empty() || !delta.removed.empty()) {
    lightFrameDirty_ = true;
    ++liveEpoch_;
  }
}

RenderDelta SceneExtractor::Impl::replacementSnapshot(ReplacementReason reason) {
  const auto oldIds = liveIds_;
  const auto oldLights = publishedLights_;
  const auto oldCamera = deltaCamera_;
  const auto oldFog = deltaFog_;
  const auto oldLocalFogs = localFogs_;
  const auto oldBackgroundRevision = deltaBackgroundRevision_;
  RenderDelta changed = fullSnapshot();
  // Inside delta() every flag compares against the previous delta's values.
  // fogChanged also covers the LocalFog list (snapshotLocalFogs()), which only
  // a replacement can change.
  changed.lightsChanged = oldLights != publishedLights_;
  changed.cameraChanged = !oldCamera || !deltaCamera_->sameValue(*oldCamera);
  changed.fogChanged = !oldFog || !deltaFog_->sameValue(*oldFog) ||
      oldLocalFogs != localFogs_;
  changed.backgroundChanged = oldBackgroundRevision != deltaBackgroundRevision_;
  changed.removed.assign(oldIds.begin(), oldIds.end());
  std::sort(changed.removed.begin(), changed.removed.end());
  changed.replacement = reason;
  return changed;
}

void SceneExtractor::Impl::appendAtlasInvalidations(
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

void SceneExtractor::Impl::appendTextInvalidation(std::unordered_map<const X3DNode *, GeometryChange> &changes) {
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

std::shared_ptr<const hanim::SkinBinding> SceneExtractor::Impl::skinBinding(const X3DNode *humanoid) {
  auto &binding = skinBindings_[humanoid];
  if (!binding) binding = std::make_shared<const hanim::SkinBinding>(
      hanim::compileBinding(*humanoid, ctx_.geoProjection()));
  return binding;
}

// Every animated joint reports DirtyLocalTransform. Only these two transform
// fields affect its bind frame, and generated joints expose them directly.
static std::pair<SFVec3f, SFRotation> skinBindFrame(const X3DNode &node) {
  if (typeid(node) == typeid(nodes::HAnimJoint)) {
    const auto &joint = x3d::core::nodeCast<const nodes::HAnimJoint>(node);
    return {joint.getCenter(), joint.getScaleOrientation()};
  }
  return {geombounds::getField<SFVec3f>(node, "center", {}),
          geombounds::getField<SFRotation>(node, "scaleOrientation", {0,0,1,0})};
}

void SceneExtractor::Impl::registerSkinDeps(const X3DNode *humanoid) {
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
      skinBindFrames_[node] = skinBindFrame(*node);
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

std::unordered_set<const X3DNode *> SceneExtractor::Impl::syncSkinChanges() {
  std::unordered_set<const X3DNode *> changed;
  const auto gen = ctx_.tickGeneration();
  if (skinSyncGen_ == gen) return changed;
  skinSyncGen_ = gen;
  if (skinBindingDeps_.empty()) return changed; // registerSkinDeps indexes every humanoid.
  const auto &dirty = ctx_.dirtyTracker();
  for (const X3DNode *node : dirty.changedNodes()) {
    const unsigned flags = dirty.flags(node);
    if (flags & (DirtyLocalTransform | DirtyField | DirtyChildren))
      if (auto it = skinPoseDeps_.find(node); it != skinPoseDeps_.end())
        changed.insert(it->second.begin(), it->second.end());
    bool bindingChanged = flags & (DirtyField | DirtyChildren);
    if (auto frame = skinBindFrames_.find(node);
        frame != skinBindFrames_.end() && (flags & DirtyLocalTransform)) {
      const auto current = skinBindFrame(*node);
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

const std::vector<RenderItemId> & SceneExtractor::Impl::depsOf(const DepMap &m,
                                                         const X3DNode *n) {
  static const std::vector<RenderItemId> kEmpty;
  auto it = m.find(n);
  return it == m.end() ? kEmpty : it->second;
}

bool SceneExtractor::Impl::VisibilityWatch::covers(const VisibilityInputs &inputs,
                                                   std::uint64_t epoch) const {
  if (!valid || liveEpoch != epoch || layers.size() != inputs.layers.size()) return false;
  for (std::size_t i = 0; i < layers.size(); ++i)
    if (layers[i].node != inputs.layers[i].first ||
        layers[i].limit != inputs.layers[i].second.limit)
      return false;
  return true;
}

void SceneExtractor::Impl::VisibilityWatch::restart(const VisibilityInputs &inputs,
                                                    std::uint64_t epoch) {
  valid = true;
  liveEpoch = epoch;
  layers.clear();
  for (const auto &[node, view] : inputs.layers)
    layers.push_back({node, view.limit, view.eye, 0, {}});
}

void SceneExtractor::Impl::VisibilityWatch::watch(const PathKey &path, const Mat4 &world,
                                                  RenderItemId id) {
  if (rendered::sceneOfPath(path)) return; // never beyond a limit
  const X3DNode *node = layering::layerOfPath(path);
  for (Layer &layer : layers) {
    if (layer.node != node) continue;
    if (!(layer.limit > 0)) return;
    const SFVec3f origin = world.transformPoint(SFVec3f{0, 0, 0});
    const auto offset = vec3::sub(origin, layer.eye);
    const double distance = std::hypot(offset.x, offset.y, offset.z);
    const auto largest = [](const SFVec3f &v) {
      return std::max({std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)});
    };
    // Leave room for the float rounding of the distance itself.
    double slack = std::fabs(distance - layer.limit) - 1e-6 -
                   4e-6 * (double(layer.limit) + largest(origin) + largest(layer.eye));
    if (!(slack > 0)) slack = 0; // also NaN: retest on any motion
    layer.due.emplace_back(layer.travel + slack, id);
    std::push_heap(layer.due.begin(), layer.due.end(), std::greater<>{});
    return;
  }
}

bool SceneExtractor::Impl::visibilityHintsChanged(const VisibilityInputs &inputs, LocalXfCache &cache) {
  // No per-item work for the common unlimited case, even during head motion.
  // A finite -> unlimited transition clears out-of-range hints.
  if (!inputs.anyLimit() && !visibility_.anyLimit()) {
    visibilityWatch_.valid = false; // moves are not tracked while unlimited
    return false;
  }
  std::unordered_set<RenderItemId> moved;
  bool billboardEdited = false;
  for (const auto [node, flags] : ctx_.dirtyTracker().changes()) {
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
  const bool inputsChanged = !(inputs == visibility_);
  auto &watch = visibilityWatch_;
  const auto worldOfLive = [&](RenderItemId id) {
    return moved.count(id) ? worldAlongPath(items_[id].path, cache) : items_[id].worldTransform;
  };
  // Stale entries accumulate under animation; start over before they dominate.
  std::size_t watched = 0;
  for (const auto &layer : watch.layers) watched += layer.due.size();
  if (watched > 2 * liveIds_.size() + 64) watch.valid = false;

  if (!watch.covers(inputs, liveEpoch_)) {
    watch.valid = false;
    if (inputsChanged) {
      watch.restart(inputs, liveEpoch_);
      for (RenderItemId id : liveIds_) {
        if (changed(id)) {
          watch.valid = false;
          return true;
        }
        if (!viewDependentItems_.count(id))
          watch.watch(items_[id].path, worldOfLive(id), id);
      }
    } else {
      for (RenderItemId id : moved)
        if (changed(id)) return true;
    }
    return false;
  }

  for (std::size_t i = 0; i < watch.layers.size(); ++i) {
    auto &layer = watch.layers[i];
    const SFVec3f eye = inputs.layers[i].second.eye;
    const auto step = vec3::sub(eye, layer.eye);
    layer.travel += std::hypot(double(step.x), double(step.y), double(step.z));
    if (!std::isfinite(layer.travel)) watch.valid = false;
    layer.eye = eye;
  }
  const auto stale = [&] {
    watch.valid = false;
    return true;
  };
  for (RenderItemId id : moved) {
    if (changed(id)) return stale();
    if (liveIds_.count(id) && !viewDependentItems_.count(id))
      watch.watch(items_[id].path, worldOfLive(id), id);
  }
  if (!inputsChanged) return false;
  for (RenderItemId id : viewDependentItems_)
    if (changed(id)) return stale();
  std::vector<RenderItemId> expired;
  for (auto &layer : watch.layers)
    while (!layer.due.empty() && layer.due.front().first < layer.travel) {
      std::pop_heap(layer.due.begin(), layer.due.end(), std::greater<>{});
      expired.push_back(layer.due.back().second);
      layer.due.pop_back();
    }
  for (RenderItemId id : expired) {
    if (changed(id)) return stale();
    if (liveIds_.count(id)) watch.watch(items_[id].path, worldOfLive(id), id);
  }
  return false;
}

void SceneExtractor::Impl::refreshGeometries(
    const std::unordered_map<const X3DNode *, GeometryChange> &changes,
    RenderDelta &delta, LocalXfCache &localXf) {
  // Only previously empty paths can allocate IDs. Group their first emissions
  // in reverse discovery order to preserve the feed order of routed chains
  // (Geometry2D/repeated-events-traverse-a-chain). Within a group the walk
  // already stored USE placements in traversal order.
  std::vector<std::pair<std::uint64_t, const X3DNode *>> pending;
  for (const auto &[geom, change] : changes) {
    if (auto it = unplacedGeometry_.find(geom); it != unplacedGeometry_.end())
      pending.emplace_back(it->second.front().order, geom);
    else
      refreshGeometry(geom, change, delta, localXf);
  }
  std::sort(pending.begin(), pending.end(),
            [](const auto &a, const auto &b) { return a.first > b.first; });
  for (const auto &[order, geom] : pending)
    refreshGeometry(geom, changes.at(geom), delta, localXf);

  // Existing owners may still have been visited in hash order.
  if (changes.size() > 1)
    for (auto *ids : {&delta.added, &delta.removed, &delta.updatedGeometry})
      std::sort(ids->begin(), ids->end());
}

void SceneExtractor::Impl::refreshGeometry(const X3DNode *geom, const GeometryChange &change,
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
    auto appearance = geombounds::getNode(*rec.path.back(), "appearance");
    if (appearance && geombounds::getNode(*appearance, "textureTransform")) {
      // Recompute the plan from the authored stage and mapping fields. The
      // published material's channels already address the previous bake.
      auto material = materialOf(appearance.get(), geom);
      for (auto *side = &material; side; side = side->backMaterial.get())
        enrichTextureRefs(side->textures, geom, appearance.get(), material.point.sprite);
      mesh = bakedMesh(geom, mesh, planTextureCoordinateBake(*mesh, material, appearance.get()));
    }
    setItemMesh(id, geom, std::move(mesh));
    if (rec.skin) {
      const auto *humanoid = rec.skin->binding->humanoid;
      rec.skin->binding = skinBinding(humanoid);
      rec.skin->poseVersion = skinVersions_[humanoid];
    }
    // §40: a ParticleSystem placement draws its particle frame; its own mesh
    // is empty unless it is the GEOMETRY template, and that never removes it.
    if (rec.mesh->indices.empty() && !rec.particles) {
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

void SceneExtractor::Impl::refreshMaterial(RenderItemId id, RenderDelta &delta,
                                      std::unordered_set<RenderItemId> &geometrySeen) {
  RenderItem &rec = items_[id];
  if (rec.path.empty()) return;
  const X3DNode *shape = rec.path.back();
  auto appearance = geombounds::getNode(*shape, "appearance");
  const auto *geom = rec.geometry.node;
  rec.material = materialOf(appearance.get(), geom);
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
  prepareMaterialTextures(rec.material, geom, appearance.get());
  if (geom && !rec.geometry_ext.is_packed() && appearance &&
      geombounds::getNode(*appearance, "textureTransform")) {
    auto raw = cachedRawMesh(geom, nullptr, displacingCoordOwner(geom, rec.path));
    auto mesh = bakedMesh(geom, raw, planTextureCoordinateBake(*raw, rec.material, appearance.get()));
    if (setItemMesh(id, geom, std::move(mesh))) {
      if (geometrySeen.insert(id).second) delta.updatedGeometry.push_back(id);
    }
  }
  if (rec.volume) rec.volume = volumeFor(*shape);
  rememberPendingMaterial(id);
}

} // namespace x3d::runtime::extract
