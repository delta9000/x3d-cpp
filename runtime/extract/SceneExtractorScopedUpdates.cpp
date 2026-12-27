#include "extract/scene_extractor/SceneExtractorDetail.hpp"
#include "LocalFogSystem.hpp"
#include "NodeKind.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DChildNode.hpp"

#include <algorithm>
#include <functional>
#include <iterator>
#include <set>
#include <span>

namespace x3d::runtime::extract {

void SceneExtractor::Impl::refreshSelection(RenderDelta &delta) {
  // Keep the post-incremental records: concurrent scalar edits have already
  // refreshed their payloads. Rebuild active dependencies, including empty
  // selections, using the same scoped traversal as a full snapshot.
  const auto oldLive = liveIds_;
  struct ItemScopes {
    int localFog;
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
    before.emplace(id, ItemScopes{item.localFog, item.clipPlanes, item.geometry,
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
    // descriptors changed need remove-before-add publication. Light indices
    // change only with the light list, which lightsChanged announces.
    bool stateChanged = old.localFog != now.localFog ||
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
  meshes_.forEachGeometry([&](const X3DNode *geom) {
    if (geomOwners_.count(geom)) return;
    dormantGeometry_.insert(geom);
    forEachGeometrySource(geom, PathKey{}, [&](const X3DNode *source) {
      dormantOwners_[source].insert(geom);
    });
  });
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
  meshes_.forEachDisplaced([&](const X3DNode *geom, const X3DNode *segment) {
    if (!activeOwners.count({geom, segment})) inactive.insert(geom);
  });
  for (const auto *geom : inactive) {
    evictMeshCache(geom);
    versions_.advance(geom);
    dormantGeometry_.erase(geom);
  }
  for (auto *ids : {&delta.added, &delta.removed}) std::sort(ids->begin(), ids->end());
}

// Only ordinary, uniquely placed grouping edges can resume without
// replaying the enclosing selection, private scene or descriptor scope.
std::optional<MFNode> SceneExtractor::Impl::structuralChildren(const PathKey &path) const {
  const auto &edit = ctx_.placementEdit();
  const auto arriving = [&](const MFNode &members) {
    MFNode arrived;
    std::ranges::copy_if(members, std::back_inserter(arrived),
                         [&](const auto &child) { return edit.added->contains(child.get()); });
    return arrived;
  };
  if (path.empty()) return arriving(scene_.rootNodes);
  if (!entryMatrix_.contains(path.back())) return std::nullopt;
  bool rooted = false;
  for (const auto &root : scene_.rootNodes) {
    if (root.get() == path.front()) {
      if (rooted && edit.parents.size() > 1) return std::nullopt;
      rooted = true;
    } else if (std::find(path.begin() + 1, path.end(), root.get()) != path.end()) {
      return std::nullopt;
    }
  }
  if (!rooted) return std::nullopt;
  for (std::size_t i = 0; i < path.size(); ++i) {
    const auto *node = path[i];
    if (node == path.back() && !edit.added) {
      if (typeid(*node) != typeid(nodes::Inline) ||
          !geombounds::getField<bool>(*node, "visible", true)) return std::nullopt;
      const auto it = scene_.expandedInlineScenes.find(node);
      if (it == scene_.expandedInlineScenes.end()) return MFNode{};
      return it->second->rootNodes;
    }
    if (typeid(*node) != typeid(nodes::Group) && typeid(*node) != typeid(nodes::Transform))
      return std::nullopt;
    const auto &group = x3d::core::nodeCast<const nodes::X3DGroupingNode>(*node);
    if (!group.getVisible() || zeroScale(node)) return std::nullopt;
    const auto &members = group.getChildren();
    if (node == path.back()) return arriving(members);
    if (std::none_of(members.begin(), members.end(),
                     [&](const auto &child) { return child.get() == path[i + 1]; }))
      return std::nullopt;
  }
  return std::nullopt;
}

bool SceneExtractor::Impl::refreshStructureScoped(RenderDelta &delta) {
  const auto &edit = ctx_.placementEdit();
  const auto placedBefore = [&](const X3DNode *node) {
    return entryMatrix_.contains(node) && dynamic_cast<const nodes::X3DChildNode *>(node);
  };
  // A placed node that stays elsewhere can leave its first placement. A later
  // edit can have retired a kept node, which must not be read.
  const auto keepsPlacedNode = [&] {
    const std::unordered_set<const X3DNode *> gone(edit.retired.begin(), edit.retired.end());
    return std::any_of(edit.kept.begin(), edit.kept.end(), [&](const auto *node) {
      return !gone.contains(node) && placedBefore(node);
    });
  };
  if (edit.before != topologyRevision_ || edit.after != ctx_.sceneTopologyRevision() ||
      !ctx_.isSceneOf(scene_) || edit.parents.empty() || !meshOptions_.scopedSelectionRefresh ||
      !census_.canEditStructure() ||
      !scene_.expandedInlines.empty() ||
      budgetExceeded() || !sizeDropped_.empty() || !geometryDiagnostics_.empty() ||
      keepsPlacedNode() ||
      visibility_.anyLimit() || currentVisibilityInputs().anyLimit())
    return false;
  // The fonts that arrive or leave decide the layout of Text anywhere.
  // Retired nodes are compared, not read.
  const auto namesFont = [&](const auto &nodes) {
    return std::ranges::any_of(fontLibraryNodes_, [&](const X3DNode *font) {
      return std::ranges::find(nodes, font) != std::ranges::end(nodes);
    });
  };
  if (namesFont(edit.retired) || namesFont(edit.kept)) return false;

  // Census the entire arriving graph, including inactive choices, under
  // one budget. Each node may have several USEs within one document.
  const bool batch = edit.parents.size() > 1;
  Census incoming;
  WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  std::unordered_map<const X3DNode *, const X3DNode *> owners;
  std::vector<const X3DNode *> arrivedLights, arrivedEnvironments, arrivedProjectors;
  ParentsOf above; // the arriving edges, one per USE
  const auto check = [&](auto &self, const X3DNode *parent, const X3DNode *holder, const SFNode &node,
                         std::size_t depth) -> bool {
    if (!node) return true;
    if (!budget.spend() || depth >= kMaxNestingDepth || !ctx_.sceneNodes().contains(node.get()))
      return false;
    if (holder) above[node.get()].push_back(holder);
    const auto [it, inserted] = owners.emplace(node.get(), parent);
    if (!inserted) return it->second == parent;
    // Reattaching an existing placement can change which USE is first
    // in scene order. The appearance and geometry of a Shape have no placement
    // of their own.
    if ((edit.added || batch) && placedBefore(node.get())) return false;
    incoming.include(node.get());
    if (!incoming.canEditStructure() || hasNodeKind(node.get(), kKindInline)) return false;
    if (hasNodeKind(node.get(), kKindLight)) arrivedLights.push_back(node.get());
    if (hasNodeKind(node.get(), kKindEnvironmentLight)) arrivedEnvironments.push_back(node.get());
    if (hasNodeKind(node.get(), kKindTextureProjector)) arrivedProjectors.push_back(node.get());
    // Rebuilding geometry in the scalar pass can independently add or
    // remove the same placement. Let the full walk settle overlapping edits.
    if (ctx_.dirtyTracker().flags(node.get()) & DirtyField) return false;
    bool ok = true;
    forEachChildNode(*node, [&](const FieldInfo &, const SFNode &child) {
      if (ok) ok = self(self, parent, node.get(), child, depth + 1);
    });
    return ok;
  };

  // Verify every site before touching the baseline. Distinct Inline leaves
  // with only Group/Transform ancestors cannot overlap.
  std::vector<PathKey> paths;
  std::vector<MFNode> children;
  std::unordered_set<const X3DNode *> sites;
  for (const auto *parent : edit.parents) {
    if (parent && !ctx_.sceneNodes().contains(parent)) return false;
    if (batch && (!sites.insert(parent).second ||
                  scene_.expandedInlineScenes.contains(parent) != edit.retired.empty()))
      return false;
    auto path = ctx_.uniquePlacementPath(parent);
    if (parent && path.empty()) return false;
    auto members = structuralChildren(path);
    if (!members) return false;
    for (const auto &child : *members)
      if (!check(check, parent, parent, child, path.size())) return false;
    paths.push_back(std::move(path));
    children.push_back(std::move(*members));
  }
  // What a PROTO body holds beside its first node is never drawn, but it can
  // hold a light or a texture that the scene draws with.
  const auto drawsNothing = [&](auto &self, const SFNode &node, std::size_t depth) -> bool {
    if (!node || owners.contains(node.get())) return true;
    if (!budget.spend() || depth >= kMaxNestingDepth || placedBefore(node.get()) ||
        hasNodeKind(node.get(), kKindLight | kKindEnvironmentLight | kKindTextureProjector | kKindInline))
      return false;
    owners.emplace(node.get(), node.get());
    incoming.include(node.get());
    bool ok = incoming.canEditStructure();
    forEachChildNode(*node, [&](const FieldInfo &, const SFNode &child) {
      if (ok) ok = self(self, child, depth + 1);
    });
    return ok;
  };
  for (const auto *peer : edit.peers)
    if (!drawsNothing(drawsNothing, ctx_.sceneNodeRef(peer), 0)) return false;
  if (incoming.fontLibraries) return false;

  census_.revision = edit.after;
  moveCensusPaths(census_.lightPaths, std::move(arrivedLights), above, paths);
  census_.lights = !census_.lightPaths.nodes.empty();
  moveCensusPaths(census_.environmentPaths, std::move(arrivedEnvironments), above, paths);
  moveCensusPaths(census_.projectorPaths, std::move(arrivedProjectors), above, paths);
  worldSources_.clear();
  worldSourcesRevision_.reset();
  deltaLocalXf_.clear();
  lodFrames_.clear();
  return refreshSelectionScoped(delta, std::move(paths), children);
}

// The context verified that none of the departing nodes remain reachable.
// Drop their keys before an arriving node can reuse an address, including
// geometry from inactive choices which has no live placement to retire.
void SceneExtractor::Impl::forgetRetiredNodes() {
  if (!ctx_.placementEdit().added)
    for (const auto *parent : ctx_.placementEdit().parents) scopedPaths_.erase(parent);
  for (const auto *node : ctx_.placementEdit().retired) {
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
    textures_.forget(node);
    evictMeshCache(node);
    versions_.forget(node);
  }
}

bool SceneExtractor::Impl::refreshSelectionScoped(RenderDelta &delta, std::vector<PathKey> changed,
                                                 std::span<const MFNode> children) {
  const bool structural = !children.empty();
  deltaSources_.clear();
  // A subtree walk leaves records outside the switched placements alone.
  // Their scopes and the published fog list must still be current. delta()
  // collects the lights and tags every record again when they change.
  refreshCensus(false);
  if (!meshOptions_.scopedSelectionRefresh || census_.scopedSelectionBlocked ||
      census_.renderedTextures ||
      budgetExceeded() || !sizeDropped_.empty())
    return false;

  const auto under = [](const PathKey &path, const PathKey &prefix) {
    return path.size() > prefix.size() &&
           std::equal(prefix.begin(), prefix.end(), path.begin());
  };
  std::vector<PathKey> roots;
  if (structural) {
    // Verified paths are disjoint. Keep each paired with its child range.
    roots = std::move(changed);
  } else {
    // A switched placement below another switched one is re-walked with it.
    // Equal-depth roots allocate new dense IDs in discovery order, independent
    // of the pointer hash buckets that reported the changes.
    std::sort(changed.begin(), changed.end(), [&](const PathKey &a, const PathKey &b) {
      if (a.size() != b.size()) return a.size() < b.size();
      return selectionPlacements_.at(a).order < selectionPlacements_.at(b).order;
    });
    for (auto &path : changed)
      if (std::none_of(roots.begin(), roots.end(),
                       [&](const PathKey &root) { return under(path, root); }))
        roots.push_back(std::move(path));
  }

  struct Choice {
    Mat4 world;
    std::shared_ptr<X3DNode> child;
  };
  std::vector<Choice> choices;
  choices.reserve(roots.size());
  LocalXfCache localXf;
  const auto &fogPaths = census_.fogPaths;
  for (const PathKey &root : roots) {
    const Mat4 here = worldAlongPath(root, localXf);
    if (structural) {
      choices.push_back({here, {}});
      continue;
    }
    auto child = traversedChild(*root.back(), here, eyeWorld(root),
                                &ctx_.forcedLodLevels(viewIndex_), root);
    if (fogPaths.nodes.contains(selectionPlacements_.at(root).child) ||
        fogPaths.nodes.contains(child.get()))
      return false;
    choices.push_back({here, std::move(child)});
  }

  std::optional<std::unordered_set<const X3DNode *>> currentFogDeps;
  if (!fogPaths.nodes.empty()) {
    // A collector can see choices the geometry walk skips. Concurrent edits
    // can also change state outside the switched paths.
    const auto &dirty = ctx_.dirtyTracker();
    const bool stateMayHaveChanged = fogPaths.belowSelection ||
        meshOptions_.maxWalkVisits != kMaxGraphWalkVisits ||
        std::any_of(dirty.changedNodes().begin(), dirty.changedNodes().end(),
                    [&](const X3DNode *node) {
          return (dirty.flags(node) & ~unsigned(DirtyBounds)) &&
              (fogPaths.nodes.contains(node) || hasNodeKind(node, kKindGeoOrigin));
        });
    if (stateMayHaveChanged) {
      WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
      auto fog = localFogSystem();
      currentFogDeps.emplace();
      if (fog.collect(scene_, ctx_.geoProjection(), budget, eyeWorld(), &*currentFogDeps) !=
              localFogs_ || budget.tripped)
        return false;
    }
  }

  const auto &edit = ctx_.placementEdit();
  // An edited child list retires only the placements below its former members.
  const bool listEdit = structural && edit.added;
  const std::unordered_set<const X3DNode *> dropped(
      listEdit ? edit.dropped.begin() : edit.dropped.end(), edit.dropped.end());
  // Joined edits can retire a node that the first of them kept.
  std::unordered_set<const X3DNode *> kept, gone;
  if (listEdit) {
    kept.insert(edit.kept.begin(), edit.kept.end());
    gone.insert(edit.retired.begin(), edit.retired.end());
    std::erase_if(kept, [&](const auto *node) { return gone.contains(node); });
  }
  const auto belowAny = [&](const PathKey &path) {
    if (listEdit)
      return under(path, roots.front()) && dropped.contains(path[roots.front().size()]);
    return std::any_of(roots.begin(), roots.end(),
                       [&](const PathKey &root) { return under(path, root); });
  };

  // 1. Retire outgoing placements. An append has no outgoing paths.
  //    An unload also discards paths made dormant by earlier selections.
  // Keep the verified prefix with each ID so teardown never searches
  // the other sites or follows a path beyond a surviving Inline.
  std::unordered_map<RenderItemId, const PathKey *> retired;
  const bool retirePaths = !structural || !(listEdit ? edit.dropped : edit.retired).empty();
  if (listEdit) {
    // Grouping nodes have no path index. Reading a prefix of each path is
    // cheap next to the walk that a replacement would need.
    if (retirePaths)
      for (RenderItemId id = 0; id < items_.size(); ++id)
        if (belowAny(items_[id].path)) retired.emplace(id, &roots.front());
  } else if (retirePaths) {
    // A placement whose geometry became empty is not live, but an edit of that
    // geometry would still draw it again.
    const auto emptied = [](const RenderItem &item) {
      return item.geometry_ext.is_packed() ? item.geometry_ext.packed->empty()
                                           : !item.mesh || item.mesh->indices.empty();
    };
    for (const auto &root : roots)
      for (RenderItemId id : depsOf(scopedPaths_, root.back()))
        if ((structural || liveIds_.contains(id) || emptied(items_[id])) && under(items_[id].path, root))
          retired.emplace(id, &root);
  }
  // Only selection changes run after the scalar pass. A structural edit
  // starts with an empty delta, before any retired path can be read.
  if (!structural) {
    for (RenderItemId id : delta.added)
      if (belowAny(items_[id].path)) retired.emplace(id, nullptr);
    for (RenderItemId id : delta.removed)
      if (belowAny(items_[id].path)) retired.emplace(id, nullptr);
  }
  const std::unordered_set<RenderItemId> alreadyRemoved(delta.removed.begin(),
                                                        delta.removed.end());
  std::erase_if(delta.added, [&](RenderItemId id) { return retired.count(id) != 0; });
  std::unordered_set<const X3DNode *> retiredGeometry;
  depRetire_.emplace();
  const auto freeStart = freeIds_.size();
  for (const auto &[id, owner] : retired) {
    if (liveIds_.count(id) && !alreadyRemoved.count(id)) delta.removed.push_back(id);
    pendingMaterials_.erase(id);
    if (structural) {
      // Only the surviving prefix can be read. Internal dependencies are
      // erased by node identity below, without following a released path.
      const auto &path = items_[id].path;
      if (kept.contains(items_[id].geometry.node))
        retiredGeometry.insert(items_[id].geometry.node);
      for (const auto *node : *owner)
        if (plainTransform(node)) recordDep(transformDeps_, node, id);
      viewDependentItems_.erase(id);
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
    // Plain LOD paths cannot contain another selection. Otherwise release the
    // placements below the retired paths, and the frames that borrow them.
    if (lodFrames_.empty() || !lodFramesPlain_) {
      lodFrames_.clear();
      for (auto it = selectionPlacements_.begin(); it != selectionPlacements_.end();)
        it = belowAny(it->first) ? selectionPlacements_.erase(it) : std::next(it);
    }
    for (auto it = unplacedPaths_.begin(); it != unplacedPaths_.end();)
      it = belowAny(*it) ? unplacedPaths_.erase(it) : std::next(it);
    for (auto it = unplacedGeometry_.begin(); it != unplacedGeometry_.end();) {
      std::erase_if(it->second, [&](const auto &placement) { return belowAny(placement.path); });
      if (it->second.empty()) {
        if (!structural || kept.contains(it->first))
          retiredGeometry.insert(it->first);
        it = unplacedGeometry_.erase(it);
      } else {
        ++it;
      }
    }
    if (structural) forgetRetiredNodes();
    // Shared content outlives the items, so it has to let go of them.
    for (const auto *node : kept) {
      for (auto *deps : {&scopedPaths_, &transformDeps_, &geomDeps_, &materialDeps_})
        if (const auto it = deps->find(node); it != deps->end()) {
          std::erase_if(it->second, [&](RenderItemId id) { return retired.contains(id); });
          if (it->second.empty()) deps->erase(it);
        }
      for (auto *owners : {&geomOwners_, &dormantOwners_})
        if (const auto it = owners->find(node); it != owners->end()) {
          std::erase_if(it->second, [&](const auto *geom) { return gone.contains(geom); });
          if (it->second.empty()) owners->erase(it);
        }
    }
  }

  // 2. A geometry no remaining placement uses loses its source owners. Its
  //    raw mesh stays cached as DORMANT, exactly as refreshSelection leaves
  //    it, so crossing back over an LOD range reuses mesh and GeomId.
  for (const X3DNode *geom : retiredGeometry) {
    if (geomDeps_.count(geom) || unplacedGeometry_.count(geom)) continue;
    const bool cached = meshes_.contains(geom);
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
  const auto limit = structural ? remainingVisits_ : meshOptions_.maxWalkVisits;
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
    if (structural) {
      activeClips_.clear();
      PathKey path = root;
      std::unordered_set<const X3DNode *> visited;
      for (const auto &node : children[i])
        if (node && visited.insert(node.get()).second)
          walk(node.get(), here, path, walked, externalAnswers, &memo);
      if (budgetExceeded() || !sizeDropped_.empty()) return false;
      continue;
    }
    selectionPlacements_.at(root).child = child.get();
    if (!child) continue;
    // Every applicable scope is already on this path. Extending a selection
    // path also preserves its layer, which is decided at the root LayerSet.
    if (!lights_.empty() || !localFogs_.empty()) {
      tags.lights = lightsAlong(root);
      tags.localFog = localFogAlong(root, false);
      selectionTags_ = &tags;
    }
    activeClips_.clear();
    activeSkinHumanoid_ = nullptr;
    PathKey path = root;
    walk(child.get(), here, path, walked, externalAnswers);
  }
  // A USE waiting since its first walk has no record in geomDeps_. Give
  // it the same Ready answer now, in discovery order, without polling again.
  selectionTags_ = nullptr;
  if (!externalAnswers.empty() && !unplacedGeometry_.empty()) {
    const auto count = walked.added.size();
    for (std::size_t i = 0; i < count; ++i) {
      const auto &item = items_[walked.added[i]];
      if (!item.geometry_ext.is_packed()) continue;
      const auto *geom = item.geometry.node;
      auto waiting = unplacedGeometry_.find(geom);
      if (waiting == unplacedGeometry_.end()) continue;
      const auto packed = item.geometry_ext.packed; // emitPacked may grow items_
      for (const auto &placement : waiting->second) {
        const auto &path = placement.path;
        emitPacked(*path.back(), path, worldAlongPath(path, localXf), geom, packed, walked);
        unplacedPaths_.erase(path);
      }
      unplacedGeometry_.erase(waiting);
    }
  }
  const auto visits = limit - walkBudget_.remaining;
  remainingVisits_ -= std::min(remainingVisits_, visits);
  std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
  for (RenderItemId id : walked.added)
    if (added.insert(id).second) delta.added.push_back(id);
  // A packed answer also applies to USEs outside the walked subtree.
  // Scalar edits may have refreshed those same records earlier this tick.
  if (!walked.updatedGeometry.empty()) {
    std::unordered_set<RenderItemId> published(delta.updatedGeometry.begin(), delta.updatedGeometry.end());
    for (auto id : walked.updatedGeometry)
      if (published.insert(id).second) delta.updatedGeometry.push_back(id);
  }
  if (!walked.removed.empty()) {
    for (auto id : walked.removed) {
      if (liveIds_.contains(id)) delta.removed.push_back(id);
      added.erase(id);
    }
    std::erase_if(delta.added, [&](RenderItemId id) { return !added.contains(id); });
  }
  for (auto it = dormantGeometry_.begin(); it != dormantGeometry_.end();)
    it = geomOwners_.count(*it) ? dormantGeometry_.erase(it) : std::next(it);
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
  generatedCubes = generatedCubes || (kind & kKindGeneratedCubeMap);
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
      (kind & (kKindLayerSet | kKindGeoLOD)) || generatedCubes ||
      type == "Fog";
}

bool SceneExtractor::Impl::Census::canEditStructure() const {
  return !structuralScope && !scopedSelectionBlocked && !localFogs && !renderedTextures &&
         nurbsSets.empty();
}

bool SceneExtractor::Impl::Census::Subtrees::insert(const X3DNode *node) {
  if (!nodes.insert(node).second) return false;
  belowSelection = belowSelection || hasNodeKind(node, kKindLOD | kKindSwitch);
  return true;
}

void SceneExtractor::Impl::moveCensusPaths(
    Census::Subtrees &paths, std::vector<const X3DNode *> arrived, const ParentsOf &parents,
    const std::vector<PathKey> &sites) const {
  if (arrived.empty() && paths.nodes.empty()) return;
  const auto &edit = ctx_.placementEdit();
  // Retired keys go first: an arriving node can have taken an address.
  bool left = false;
  for (const auto *node : edit.retired) left |= paths.nodes.erase(node) != 0;
  for (const auto *node : edit.kept) left |= paths.nodes.contains(node);
  // An arriving node can already hold a light below an inactive choice, so
  // only the nodes climbed here end a climb.
  std::unordered_set<const X3DNode *> climbed;
  for (std::size_t i = 0; i < arrived.size(); ++i) {
    const auto *node = arrived[i];
    if (!climbed.insert(node).second) continue;
    paths.insert(node);
    if (const auto at = parents.find(node); at != parents.end())
      arrived.insert(arrived.end(), at->second.begin(), at->second.end());
  }
  for (const auto &site : sites)
    if (!site.empty() && climbed.contains(site.back()))
      for (const auto *ancestor : site) paths.insert(ancestor);
  // Each site has one placement, so the nodes above it lose their place here
  // once no other child leads to a light.
  if (left)
    for (const auto &site : sites)
      for (auto node = site.rbegin(); node != site.rend(); ++node) {
        bool leads = false;
        forEachSceneChild(scene_.expandedInlineScenes, **node, [&](const FieldInfo &, const SFNode &child) {
          leads = leads || paths.nodes.contains(child.get());
        });
        if (leads) break;
        paths.nodes.erase(*node);
      }
}

void SceneExtractor::Impl::refreshCensus(bool force) {
  if (!force && censusCurrent()) return;
  census_ = {};
  std::vector<const X3DNode *> nodes, lights, fogs, environments, projectors;
  nodes.reserve(ctx_.sceneNodes().size());
  x3d::runtime::detail::forEachNode(scene_, [&](X3DNode *n) {
    census_.include(n);
    nodes.push_back(n);
    if (hasNodeKind(n, kKindLight)) lights.push_back(n);
    if (hasNodeKind(n, kKindLocalFog)) fogs.push_back(n);
    if (hasNodeKind(n, kKindEnvironmentLight)) environments.push_back(n);
    if (hasNodeKind(n, kKindTextureProjector)) projectors.push_back(n);
  });
  if (!scene_.expandedInlines.empty()) {
    // A FontLibrary beside the substituted geometry belongs to the source
    // file. Removing the last InlineGeometry can empty expandedInlines without
    // naming the library among the retired scene nodes. Remember that scope
    // until a full walk has collected the remaining libraries.
    if (!census_.fontLibraries) census_.fontLibraries = !collectFontLibraries(scene_).empty();
    if (census_.fontLibraries) census_.structuralScope = true;
  }
  if (!lights.empty() || !fogs.empty() || !environments.empty() || !projectors.empty()) {
    // Follow reverse containment from each of them through every parent,
    // including from an Inline's loaded scene to the Inline.
    // A visited set handles shared choices and cycles without expanding paths.
    std::vector<std::pair<const X3DNode *, const X3DNode *>> edges; // child, parent
    edges.reserve(nodes.size());
    for (const X3DNode *n : nodes)
      forEachSceneChild(scene_.expandedInlineScenes, *n, [&](const FieldInfo &, const SFNode &child) {
        edges.emplace_back(child.get(), n);
      });
    std::ranges::sort(edges, std::less<>{});
    const auto climb = [&](std::vector<const X3DNode *> &pending, Census::Subtrees &paths) {
      for (std::size_t i = 0; i < pending.size(); ++i) {
        const X3DNode *node = pending[i];
        if (!paths.insert(node)) continue;
        for (auto it = std::ranges::lower_bound(edges, node, std::less<>{}, &decltype(edges)::value_type::first);
             it != edges.end() && it->first == node; ++it)
          pending.push_back(it->second);
      }
    };
    climb(lights, census_.lightPaths);
    climb(fogs, census_.fogPaths);
    climb(environments, census_.environmentPaths);
    climb(projectors, census_.projectorPaths);
  }
  census_.valid = true;
  census_.revision = ctx_.sceneTopologyRevision();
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
