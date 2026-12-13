#include "extract/scene_extractor/SceneExtractorDetail.hpp"
#include "LocalFogSystem.hpp"
#include "NodeKind.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <set>
#include <span>
#include <stdexcept>

namespace x3d::runtime::extract {

void SceneExtractor::Impl::refreshSelection(RenderDelta &delta) {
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

bool SceneExtractor::Impl::refreshStructureScoped(RenderDelta &delta) {
  const auto &edit = ctx_.placementEdit_;
  if (edit.before != topologyRevision_ || edit.after != ctx_.sceneTopologyRevision() ||
      ctx_.scene_ != &scene_ || !ctx_.sceneNodes().contains(edit.parent) ||
      !meshOptions_.scopedSelectionRefresh || !census_.canEditStructure() ||
      !scene_.protoPeerNodes.empty() || !scene_.expandedInlines.empty() ||
      !scene_.expandedSources.empty() || (scene_.authorFields && scene_.authorFields->entryCount()) ||
      budgetExceeded() || !sizeDropped_.empty() || !geometryDiagnostics_.empty() ||
      visibility_.anyLimit() || currentVisibilityInputs().anyLimit())
    return false;

  // Only ordinary, uniquely placed grouping edges can resume without
  // replaying the enclosing selection, private scene or descriptor scope.
  auto path = ctx_.placementEditPath();
  if (path.empty() || !entryMatrix_.contains(edit.parent)) return false;
  bool rooted = false;
  for (const auto &root : scene_.rootNodes) {
    if (root.get() == path.front()) rooted = true;
    else if (std::find(path.begin() + 1, path.end(), root.get()) != path.end()) return false;
  }
  if (!rooted) return false;
  std::span<const SFNode> children;
  for (std::size_t i = 0; i < path.size(); ++i) {
    const auto *node = path[i];
    if (node == edit.parent && !edit.firstChild) {
      if (typeid(*node) != typeid(nodes::Inline) ||
          !geombounds::getField<bool>(*node, "visible", true)) return false;
      auto it = scene_.expandedInlineScenes.find(node);
      if (it != scene_.expandedInlineScenes.end()) children = it->second->rootNodes;
      break;
    }
    if (typeid(*node) != typeid(nodes::Group) && typeid(*node) != typeid(nodes::Transform))
      return false;
    const auto &group = x3d::core::nodeCast<const nodes::X3DGroupingNode>(*node);
    if (!group.getVisible() || zeroScale(node)) return false;
    const auto &members = group.getChildren();
    if (node == edit.parent) {
      if (*edit.firstChild > members.size()) return false;
      children = std::span(members).subspan(*edit.firstChild);
    } else if (std::none_of(members.begin(), members.end(),
                            [&](const auto &child) { return child.get() == path[i + 1]; })) {
      return false;
    }
  }

  // Census the entire arriving graph, including inactive choices. When no
  // scope-bearing node enters or leaves, every existing census flag holds.
  Census incoming;
  WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  std::unordered_set<const X3DNode *> seen;
  const auto check = [&](auto &self, const SFNode &node, std::size_t depth) -> bool {
    if (!node) return true;
    if (!budget.spend() || depth >= kMaxNestingDepth || !ctx_.sceneNodes().contains(node.get()))
      return false;
    if (!seen.insert(node.get()).second) return true;
    // Reattaching an existing placement can change which USE is first
    // in scene order. Appending a new ID would preserve the old order.
    if (edit.firstChild && entryMatrix_.contains(node.get())) return false;
    incoming.include(node.get());
    if (!incoming.canEditStructure() || hasNodeKind(node.get(), kKindInline)) return false;
    // Rebuilding geometry in the scalar pass can independently add or
    // remove the same placement. Let the full walk settle overlapping edits.
    if (ctx_.dirtyTracker().flags(node.get()) & DirtyField) return false;
    bool ok = true;
    forEachChildNode(*node, [&](const FieldInfo &, const SFNode &child) {
      if (ok) ok = self(self, child, depth + 1);
    });
    return ok;
  };
  for (const auto &child : children)
    if (!check(check, child, path.size())) return false;

  census_.revision = edit.after;
  worldSources_.clear();
  worldSourcesRevision_.reset();
  deltaLocalXf_.clear();
  lodFrames_.clear();
  return refreshSelectionScoped(delta, {std::move(path)}, children);
}

// The context verified that none of the departing nodes remain reachable.
// Drop their keys before an arriving node can reuse an address, including
// geometry from inactive choices which has no live placement to retire.
void SceneExtractor::Impl::forgetInlineNodes() {
  scopedPaths_.erase(ctx_.placementEdit_.parent);
  for (const auto *node : ctx_.placementEdit_.retired) {
    scopedPaths_.erase(node);
    entryMatrix_.erase(node);
    zeroScaled_.erase(node);
    itemStateDeps_.erase(node);
    transformDeps_.erase(node);
    geomDeps_.erase(node);
    materialDeps_.erase(node);
    geomOwners_.erase(node);
    dormantGeometry_.erase(node);
    dormantOwners_.erase(node);
    shaderMemo_.erase(node);
    textureRefreshSeen_.erase(node);
    reportedLoads_.erase(node);
    evictMeshCache(node);
    if (auto it = geomVersions_.find(node); it != geomVersions_.end()) {
      if (it->second == std::numeric_limits<std::uint32_t>::max())
        throw std::overflow_error("geometry content identity exhausted; take a full snapshot");
      geomVersionFloor_ = std::max(geomVersionFloor_, it->second + 1);
      geomVersions_.erase(it);
    }
  }
}

bool SceneExtractor::Impl::refreshSelectionScoped(RenderDelta &delta, std::vector<PathKey> changed,
                                            std::optional<std::span<const SFNode>> children) {
  deltaSources_.clear();
  // A subtree walk leaves records outside the switched placements alone.
  // Their scopes and the published light and fog lists must still be current.
  refreshCensus(false);
  if (!meshOptions_.scopedSelectionRefresh || census_.scopedSelectionBlocked ||
      census_.renderedTextures ||
      budgetExceeded() || !sizeDropped_.empty())
    return false;

  // A switched placement below another switched one is re-walked with it.
  // Equal-depth roots allocate new dense IDs in discovery order, independent
  // of the pointer hash buckets that reported the changes. A structural edit
  // supplies just one root, which need not be a selector.
  if (!children)
    std::sort(changed.begin(), changed.end(), [&](const PathKey &a, const PathKey &b) {
      if (a.size() != b.size()) return a.size() < b.size();
      return selectionPlacements_.at(a).order < selectionPlacements_.at(b).order;
    });
  const auto under = [](const PathKey &path, const PathKey &prefix) {
    return path.size() > prefix.size() &&
           std::equal(prefix.begin(), prefix.end(), path.begin());
  };
  std::vector<PathKey> roots;
  for (auto &path : changed)
    if (std::none_of(roots.begin(), roots.end(),
                     [&](const PathKey &root) { return under(path, root); }))
      roots.push_back(std::move(path));

  struct Choice {
    Mat4 world;
    std::shared_ptr<X3DNode> child;
  };
  std::vector<Choice> choices;
  choices.reserve(roots.size());
  LocalXfCache localXf;
  const auto &stateSubtrees = census_.lightOrFogSubtrees;
  for (const PathKey &root : roots) {
    const Mat4 here = worldAlongPath(root, localXf);
    if (children) {
      choices.push_back({here, {}});
      continue;
    }
    auto child = traversedChild(*root.back(), here, eyeWorld(root),
                                &ctx_.forcedLodLevels(viewIndex_), root);
    if (stateSubtrees.contains(selectionPlacements_.at(root).child) ||
        stateSubtrees.contains(child.get()))
      return false;
    choices.push_back({here, std::move(child)});
  }

  std::optional<LightDependencies> currentLightDeps;
  std::optional<std::unordered_set<const X3DNode *>> currentFogDeps;
  if (!stateSubtrees.empty()) {
    // A collector can see choices the geometry walk skips. Concurrent edits
    // or a viewer-facing light can also change state outside the switched paths.
    const auto &dirty = ctx_.dirtyTracker();
    const bool stateMayHaveChanged = census_.selectionCanChangeLightOrFog ||
        meshOptions_.maxWalkVisits != kMaxGraphWalkVisits ||
        (lightDeps_.viewDependent &&
         (lightDeps_.eye != eyeWorld() || lightDeps_.up != upWorld())) ||
        std::any_of(dirty.changedNodes().begin(), dirty.changedNodes().end(),
                    [&](const X3DNode *node) {
          return (dirty.flags(node) & ~unsigned(DirtyBounds)) &&
              (stateSubtrees.contains(node) || hasNodeKind(node, kKindGeoOrigin));
        });
    if (stateMayHaveChanged && census_.lights) {
      WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
      currentLightDeps.emplace();
      if (lightSystem().collect(scene_, ctx_.geoProjection(), budget, eyeWorld(),
                                &*currentLightDeps, upWorld()) != lights_ || budget.tripped)
        return false;
    }
    if (stateMayHaveChanged && census_.localFogs) {
      WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
      auto fog = localFogSystem();
      currentFogDeps.emplace();
      if (fog.collect(scene_, ctx_.geoProjection(), budget, eyeWorld(), &*currentFogDeps) !=
              localFogs_ || budget.tripped)
        return false;
    }
  }

  const auto belowAny = [&](const PathKey &path) {
    return std::any_of(roots.begin(), roots.end(),
                       [&](const PathKey &root) { return under(path, root); });
  };

  // 1. Retire outgoing placements. An append has no outgoing paths.
  //    An unload also discards paths made dormant by earlier selections.
  std::unordered_set<RenderItemId> retired;
  const bool retirePaths = !children || !ctx_.placementEdit_.retired.empty();
  if (retirePaths) {
    for (const auto &root : roots)
      for (RenderItemId id : depsOf(scopedPaths_, root.back()))
        if ((children || liveIds_.contains(id)) && under(items_[id].path, root))
          retired.insert(id);
  }
  for (RenderItemId id : delta.added)
    if (belowAny(items_[id].path)) retired.insert(id);
  for (RenderItemId id : delta.removed)
    if (belowAny(items_[id].path)) retired.insert(id);
  const std::unordered_set<RenderItemId> alreadyRemoved(delta.removed.begin(),
                                                        delta.removed.end());
  std::erase_if(delta.added, [&](RenderItemId id) { return retired.count(id) != 0; });
  std::unordered_set<const X3DNode *> retiredGeometry;
  depRetire_.emplace();
  const auto freeStart = freeIds_.size();
  for (RenderItemId id : retired) {
    if (liveIds_.count(id) && !alreadyRemoved.count(id)) delta.removed.push_back(id);
    pendingMaterials_.erase(id);
    if (children) {
      // Only the surviving prefix can be read. Internal dependencies are
      // erased by node identity below, without following a released path.
      for (const auto *node : roots.front())
        if (plainTransform(node)) recordDep(transformDeps_, node, id);
      viewDependentItems_.erase(id);
      const auto &path = items_[id].path;
      index_.erase(findPath(path, PathKeyHash{}(path)));
      items_[id] = {};
      freeIds_.push_back(id);
      continue;
    }
    if (items_[id].geometry.node) retiredGeometry.insert(items_[id].geometry.node);
    retireReverseIndices(id);
  }
  // Reuse the lowest newly released slot first, regardless of retirement order.
  std::sort(freeIds_.begin() + freeStart, freeIds_.end(), std::greater<>{});
  applyDepRetire();

  if (retirePaths) {
    // Plain LOD paths cannot contain another selection. Structural
    // edits have already released all borrowed placement records.
    if (lodFrames_.empty()) {
      for (auto it = selectionPlacements_.begin(); it != selectionPlacements_.end();)
        it = belowAny(it->first) ? selectionPlacements_.erase(it) : std::next(it);
    }
    for (auto it = unplacedPaths_.begin(); it != unplacedPaths_.end();)
      it = belowAny(*it) ? unplacedPaths_.erase(it) : std::next(it);
    for (auto it = unplacedGeometry_.begin(); it != unplacedGeometry_.end();) {
      std::erase_if(it->second, [&](const auto &placement) { return belowAny(placement.path); });
      if (it->second.empty()) {
        if (!children) retiredGeometry.insert(it->first);
        it = unplacedGeometry_.erase(it);
      } else {
        ++it;
      }
    }
    if (children) forgetInlineNodes();
  }

  // 2. A geometry no remaining placement uses loses its source owners. Its
  //    raw mesh stays cached as DORMANT, exactly as refreshSelection leaves
  //    it, so crossing back over an LOD range reuses mesh and GeomId.
  for (const X3DNode *geom : retiredGeometry) {
    if (geomDeps_.count(geom) || unplacedGeometry_.count(geom)) continue;
    const bool cached = rawMeshCache_.count(geom) != 0;
    forEachGeometrySource(geom, PathKey{}, [&](const X3DNode *source) {
      if (auto owners = geomOwners_.find(source); owners != geomOwners_.end()) {
        owners->second.erase(geom);
        if (owners->second.empty()) geomOwners_.erase(owners);
      }
      if (cached) dormantOwners_[source].insert(geom);
    });
    if (cached) dormantGeometry_.insert(geom);
  }

  // 3. Resume at the current placement frame, using the snapshot's mesh
  //    publication rules for new structural paths.
  const auto limit = children ? remainingVisits_ : meshOptions_.maxWalkVisits;
  walkBudget_ = WalkBudget(limit, &meshOptions_.budget);
  RenderDelta walked;
  ExternalGeometryAnswers externalAnswers;
  SnapshotMemo memo;
  SelectionTags tags;
  struct ResetTags {
    const SelectionTags *&active;
    ~ResetTags() { active = nullptr; }
  } resetTags{selectionTags_};
  for (std::size_t i = 0; i < roots.size(); ++i) {
    const auto &root = roots[i];
    const auto &[here, child] = choices[i];
    if (children) {
      activeClips_.clear();
      PathKey path = root;
      std::unordered_set<const X3DNode *> visited;
      for (const auto &node : *children)
        if (node && visited.insert(node.get()).second)
          walk(node.get(), here, path, walked, externalAnswers, &memo);
      if (budgetExceeded() || !sizeDropped_.empty()) return false;
      continue;
    }
    selectionPlacements_.at(root).child = child.get();
    if (!child) continue;
    // Every applicable scope is already on this path. Extending a selection
    // path also preserves its layer, which is decided at the root LayerSet.
    if (!stateSubtrees.empty()) {
      lightsAlong(root, tags.lights);
      tags.localFog = localFogAlong(root, false);
      selectionTags_ = &tags;
    }
    activeClips_.clear();
    activeSkinHumanoid_ = nullptr;
    PathKey path = root;
    walk(child.get(), here, path, walked, externalAnswers);
  }
  const auto visits = limit - walkBudget_.remaining;
  remainingVisits_ -= std::min(remainingVisits_, visits);
  std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
  for (RenderItemId id : walked.added)
    if (added.insert(id).second) delta.added.push_back(id);
  for (auto it = dormantGeometry_.begin(); it != dormantGeometry_.end();)
    it = geomOwners_.count(*it) ? dormantGeometry_.erase(it) : std::next(it);
  if (currentLightDeps) {
    lightDeps_ = std::move(*currentLightDeps);
    dropCoveredLightSelections();
  }
  if (currentFogDeps) {
    scopedStateDeps_ = *currentFogDeps;
    for (const X3DNode *node : *currentFogDeps)
      if (auto origin = geombounds::getNode(*node, "geoOrigin"))
        scopedStateDeps_.insert(origin.get());
  }
  for (auto *ids : {&delta.added, &delta.removed}) std::sort(ids->begin(), ids->end());
  return true;
}

void SceneExtractor::Impl::Census::include(const X3DNode *n) {
  const auto kind = nodeKind(n);
  if (kind & kKindGeometry) ++geometries;
  lights = lights || (kind & kKindLight);
  localFogs = localFogs || (kind & kKindLocalFog);
  renderedTextures = renderedTextures || (kind & kKindRenderedTexture);
  fontLibraries = fontLibraries || (kind & kKindFontLibrary);
  if (kind & kKindNurbsSet) nurbsSets.push_back(n);
  const auto type = n->nodeTypeName();
  if (!scopedSelectionBlocked) {
    scopedSelectionBlocked =
        type == "ClipPlane" || type == "ScreenGroup" || type == "ScreenFontStyle" ||
        type == "Layout" || type == "LayoutGroup" || type == "LayoutLayer" ||
        type.rfind("HAnim", 0) == 0 || type == "ReceiverPdu" || type == "SignalPdu" ||
        type == "TransmitterPdu";
  }
  structuralScope = structuralScope ||
      (kind & (kKindLayerSet | kKindGeoLOD | kKindText | kKindGeneratedCubeMap)) ||
      type == "Fog";
}

bool SceneExtractor::Impl::Census::canEditStructure() const {
  return !structuralScope && !scopedSelectionBlocked && !lights && !localFogs &&
         !renderedTextures && !fontLibraries && nurbsSets.empty();
}

void SceneExtractor::Impl::refreshCensus(bool force) {
  const auto revision = ctx_.sceneTopologyRevision();
  if (!force && census_.valid && census_.revision == revision) return;
  census_ = {};
  std::vector<const X3DNode *> lightOrFog;
  x3d::runtime::detail::forEachNode(scene_, [&](X3DNode *n) {
    census_.include(n);
    if (hasNodeKind(n, kKindLight | kKindLocalFog)) lightOrFog.push_back(n);
  });
  if (!lightOrFog.empty() && meshOptions_.scopedSelectionRefresh &&
      !census_.scopedSelectionBlocked && !census_.renderedTextures) {
    // Follow reverse containment from lights and fogs through every parent.
    // A visited set handles shared choices and cycles without expanding paths.
    std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> parents;
    x3d::runtime::detail::forEachNode(scene_, [&](X3DNode *n) {
      forEachChildNode(*n, [&](const FieldInfo &, const SFNode &child) {
        parents[child.get()].push_back(n);
      });
    });
    for (std::size_t i = 0; i < lightOrFog.size(); ++i) {
      const X3DNode *node = lightOrFog[i];
      if (!census_.lightOrFogSubtrees.insert(node).second) continue;
      census_.selectionCanChangeLightOrFog = census_.selectionCanChangeLightOrFog ||
          hasNodeKind(node, kKindLOD | kKindSwitch);
      if (const auto it = parents.find(node); it != parents.end())
        lightOrFog.insert(lightOrFog.end(), it->second.begin(), it->second.end());
    }
  }
  census_.valid = true;
  census_.revision = revision;
}

void SceneExtractor::Impl::retireReverseIndices(RenderItemId id) {
  const RenderItem &rec = items_[id];
  if (rec.path.empty()) return;
  const X3DNode *shape = rec.path.back();
  // emit() indexes a volume's own subtree, otherwise the Shape's appearance.
  std::shared_ptr<X3DNode> appearance;
  if (!rec.volume) appearance = geombounds::getNode(*shape, "appearance");
  buildReverseIndices(id, rec.path, rec.geometry.node,
                      rec.volume ? shape : appearance.get());
}

void SceneExtractor::Impl::applyDepRetire() {
  if (!depRetire_) return;
  for (auto &[map, byNode] : *depRetire_)
    for (const auto &entry : byNode) { // not bound: clang 14 lambda capture
      const auto &ids = entry.second;
      auto it = map->find(entry.first);
      if (it == map->end()) continue;
      std::erase_if(it->second, [&](RenderItemId id) { return ids.count(id) != 0; });
      if (it->second.empty()) map->erase(it);
    }
  depRetire_.reset();
}

} // namespace x3d::runtime::extract
