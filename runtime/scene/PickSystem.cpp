#include "PickSystem.hpp"

#include "Billboard.hpp"
#include "BoundsSystem.hpp"
#include "CoordDisplacers.hpp"
#include "DirtyTracker.hpp"
#include "DrawnRegion.hpp"
#include "GeoFrame.hpp"
#include "GeometryBounds.hpp"
#include "GeometryContent.hpp"
#include "GeometryFields.hpp"
#include "Intersect.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "MeshBuilder.hpp"
#include "NodeKind.hpp"
#include "PlacementTraversal.hpp"
#include "Ray.hpp"
#include "SceneEdge.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "X3DProtoClone.hpp"

#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/ClipPlane.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/Layer.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <iterator>
#include <limits>
#include <utility>

namespace x3d::runtime {

PickSystem::PickSystem(std::shared_ptr<const geo::GeoProjection> projection,
                       NurbsWeightMode mode)
    : geoProjection_(projection ? std::move(projection) : geo::builtinProjectionOwner()),
      nurbsWeightMode_(mode) {}

PickSystem::NurbsWeightMode PickSystem::nurbsWeightMode() const { return nurbsWeightMode_; }

void PickSystem::setForcedLodLevels(const ForcedLodLevels *levels) { forcedLodLevels_ = levels; }

const geo::GeoProjection &PickSystem::geoProjection() const { return *geoProjection_; }

void PickSystem::build(const Scene &scene) {
  setRoots(scene);
  refreshInlineScenes(scene);
}

void PickSystem::setRoots(const Scene &scene) {
  roots_.clear();
  for (const auto &r : scene.rootNodes) if (r) roots_.push_back(r.get());
  invalidateOrder();
}

void PickSystem::refreshInlineScenes(const Scene &scene) {
  inlineScenes_ = scene.expandedInlineScenes;
  clearMeshes();
  collidables_.clear();
  indexValid_ = false;
}

std::uint64_t PickSystem::lastIndexVisits() const { return lastIndexVisits_; }

std::uint64_t PickSystem::lastCandidateTests() const { return lastCandidateTests_; }

std::uint64_t PickSystem::lastLiveFrames() const { return lastLiveFrames_; }

PickResult PickSystem::pickClosest(const Ray &worldRay, const BoundsSystem &bounds,
                                   const SFVec3f &cameraPos,
                                   const SFVec3f &cameraUp,
                                   std::size_t maxVisits,
                                   const TransformSystem *ts,
                                   PickLayer layerSelect,
                                   const layout::FrameSource *frames,
                                   std::span<const DirtyTracker *const> unsettled) const {
  PickResult best;
  std::size_t bestOrder = 0;
  best.budgetExceeded = visitHits(worldRay, bounds, cameraPos, cameraUp, maxVisits, ts,
      layerSelect, frames, [&](PickResult hit, const extract::PathKey &path, std::size_t order) {
        if (!best.hit || hit.distance < best.distance ||
            (hit.distance == best.distance && order < bestOrder)) {
          bestOrder = order;
          best = std::move(hit);
          best.path = path;
        }
        return best.distance;
      }, unsettled);
  return best;
}

// The half-spaces that the ClipPlanes leave, worked out for the placements a pick meets.
struct PickSystem::ClipCuts {
  ClipCuts(const PickSystem &picks, const TransformSystem *ts, const SFVec3f &cameraPos,
           const SFVec3f &cameraUp, const layout::FrameSource *frames)
      : picks_(picks), ts_(ts), cameraPos_(cameraPos), cameraUp_(cameraUp), frames_(frames) {}

  // The part of `ray` that `clip` and the planes around it leave, if any.
  std::optional<VisibleSpan> span(std::uint32_t clip, const Ray &ray) {
    if (clip == kNone) return VisibleSpan{};
    double from = 0, to = std::numeric_limits<double>::infinity();
    for (const SFVec4f &p : planesOf(clip)) {
      const double at = double(p.x) * ray.origin.x + double(p.y) * ray.origin.y + double(p.z) * ray.origin.z + p.w;
      const double per = double(p.x) * ray.direction.x + double(p.y) * ray.direction.y + double(p.z) * ray.direction.z;
      if (per > 0) from = std::max(from, -at / per);
      else if (per < 0) to = std::min(to, -at / per);
      else if (at < 0) return std::nullopt;
    }
    if (!(from <= to)) return std::nullopt;
    if (from <= 0 && !std::isfinite(to)) return VisibleSpan{};
    // A surface in the plane shows. Hits round with the size of the coordinates.
    const double length = vec3::length(ray.direction);
    const auto slack = [&](double t) { return 1e-6 * (vec3::length(ray.origin) / length + 4 * t); };
    return VisibleSpan{static_cast<float>(std::max(0.0, from - slack(from))),
                       static_cast<float>(std::isfinite(to) ? to + slack(to) : to)};
  }

private:
  using Planes = std::vector<SFVec4f>;
  static constexpr std::size_t kMost = 6; // as extract::ClipPlaneList

  const Planes &planesOf(std::uint32_t clip) {
    if (planes_.empty()) {
      planes_.emplace_back();
      listOf_.assign(picks_.clips_.size(), kNone);
    }
    std::vector<std::uint32_t> pending;
    std::uint32_t list = 0;
    for (std::uint32_t at = clip; at != kNone; at = picks_.clips_[at].outer) {
      if (listOf_[at] != kNone) {
        list = listOf_[at];
        break;
      }
      pending.push_back(at);
    }
    // Outermost and first counts first: a renderer has room for a few.
    for (auto it = pending.rbegin(); it != pending.rend(); ++it) {
      if (planes_[list].size() < kMost)
        if (const auto plane = planeOf(picks_.clips_[*it])) {
          Planes more = planes_[list];
          more.push_back(*plane);
          list = static_cast<std::uint32_t>(planes_.size());
          planes_.push_back(std::move(more));
        }
      listOf_[*it] = list;
    }
    return planes_[list];
  }

  std::optional<SFVec4f> planeOf(const ClipScope &scope) const {
    const auto &node = dynamic_cast<const x3d::nodes::ClipPlane &>(*scope.plane);
    if (!node.getEnabled()) return std::nullopt;
    extract::PathKey path = *scope.parents;
    path.push_back(scope.plane);
    const Mat4 world = scope.frame == Frame::Still ? picks_.settledWorld(path, ts_)
                                                   : picks_.liveWorldM(path, cameraPos_, cameraUp_, frames_);
    return tryTransformPlane(world, node.getPlane()); // a zero scale clips nothing
  }

  const PickSystem &picks_;
  const TransformSystem *ts_;
  SFVec3f cameraPos_, cameraUp_;
  const layout::FrameSource *frames_;
  std::deque<Planes> planes_;
  std::vector<std::uint32_t> listOf_; // by clips_
};

bool PickSystem::visitHitsImpl(const Ray &worldRay, const BoundsSystem &bounds,
                               const SFVec3f &cameraPos, const SFVec3f &cameraUp, std::size_t maxVisits,
                               const TransformSystem *ts, PickLayer layerSelect,
                               const layout::FrameSource *frames, const HitVisitor &visit,
                               std::span<const DirtyTracker *const> unsettled) const {
  const std::uint64_t trev = ts ? ts->revision() : 0;
  const std::uint64_t srev = ts ? ts->structureRevision() : 0;
  lastIndexVisits_ = 0;
  lastCandidateTests_ = 0;
  lastLiveFrames_ = 0;
  // Only a hierarchy change needs a new walk. An animated transform keeps
  // every cached path; refitting its matrices costs a fraction of a walk,
  // which matters when something moves on every frame a pointer is present.
  const bool needRebuild = !indexValid_ || !ts || srev != cachedStructureRev_ ||
                           maxVisits != cachedMaxVisits_;
  if (needRebuild) {
    clearMeshes();
    rebuildIndex(bounds, maxVisits);
    cachedTransformRev_ = trev;
    cachedStructureRev_ = srev;
    cachedBoundsRev_ = bounds.revision();
    cachedMaxVisits_ = maxVisits;
    indexValid_ = true;
  } else if (trev != cachedTransformRev_ || bounds.revision() != cachedBoundsRev_) {
    if (!refitChanged(bounds, *ts)) {
      if (trev != cachedTransformRev_)
        refitWorld(bounds, bounds.revision() != cachedBoundsRev_, *ts, 0, placements_.size());
      else
        refitAabbs(bounds);
    }
    cachedTransformRev_ = trev;
    cachedBoundsRev_ = bounds.revision();
  }

  if (particlesMoved_)
    for (const std::size_t i : particles_)
      setBox(i, placements_[i].frame == Frame::Surface ? surfaceBox(placements_[i], bounds)
                                                       : reachBox(placements_[i], bounds));
  particlesMoved_ = false;
  if (displacedMoved_)
    for (const std::size_t i : displaced_) setBox(i, boxOf(placements_[i], bounds));
  displacedMoved_ = false;
  refitUnsettled(bounds, unsettled);

  // §35.4.2: listed, pickable layers take part, also while not visible
  // (Layer.pickable stays live).
  const X3DNode *layerSet = layering::rootLayerSet(roots_);
  std::unordered_map<const X3DNode *, bool> layerAllowed;
  const auto allowed = [&](const X3DNode *layer) {
    if (layerSelect.restrict && layer != layerSelect.layer) return false;
    if (!layerSet) return true;
    auto it = layerAllowed.find(layer);
    if (it == layerAllowed.end())
      it = layerAllowed.emplace(layer, layering::listed(layerSet, layer) &&
                                           layering::pickable(layer)).first;
    return it->second;
  };

  std::unordered_map<const X3DNode *, extract::CameraDesc> cameras;
  const auto cameraOf = [&](const X3DNode *layer) -> const extract::CameraDesc & {
    auto it = cameras.find(layer);
    if (it == cameras.end())
      it = cameras.emplace(layer, frames && frames->camera ? frames->camera(layer)
                                                           : extract::CameraDesc{}).first;
    return it->second;
  };
  const layout::Surface surface = frames ? frames->surface : layout::Surface{};
  std::optional<extract::Picture> given;
  if (layerSelect.picture) {
    given = *layerSelect.picture;
    if (given->width <= 0) given->width = surface.width, given->height = surface.height;
  }
  const int pictureWidth = given ? given->width : surface.width;
  const int pictureHeight = given ? given->height : surface.height;
  for (SurfacePlacements &of : surfaces_)
    if (allowed(of.layer)) refitSurface(of, bounds, cameraOf(of.layer), surface, cameraPos, cameraUp);
  for (const std::size_t i : surfaceMoved_) // in a layer that sits this pick out
    if (auto &of = surfaces_[placements_[i].surface]; !allowed(of.layer)) of.valid = false;
  surfaceMoved_.clear();

  if (!widthsValid_) refitWidths();
  // The picture of each layer that draws some of its content in a part of its own.
  std::unordered_map<const X3DNode *, std::optional<PointerSight>> sights;
  const auto pictureOf = [&](const X3DNode *layer) {
    return given && layer == layerSelect.pictured
               ? *given
               : extract::Picture{cameraOf(layer), pictureWidth, pictureHeight};
  };
  const auto sightOf = [&](const DrawnRegion &drawn, const X3DNode *layer) -> const std::optional<PointerSight> & {
    auto it = sights.find(layer);
    if (it == sights.end())
      it = sights.emplace(layer, PointerSight::of(pictureOf(layer), drawn.layer, worldRay)).first;
    return it->second;
  };
  float limit = std::numeric_limits<float>::infinity();
  meshDropped_ = false;
  ClipCuts cuts(*this, ts, cameraPos, cameraUp, frames);
  refitRegions(pictureWidth, pictureHeight);
  for (std::size_t r = 0, next = 0; r < regions_.size(); r = next) {
    next = r + 1;
    Region &region = regions_[r];
    if (!allowed(region.layer)) continue;
    const DrawnRegion &drawn = region.drawn;
    Ray ray = worldRay;
    float perDistance = 1; // of a distance on `ray`, on `worldRay`
    if (drawn.cut())
      if (const auto &sight = sightOf(drawn, region.layer)) {
        if (!sight->within(drawn.viewport)) next = region.end; // what is inside it is not there either
        if (!sight->shows(drawn)) continue;
        if (region.empty()) continue;
        const auto through = sight->through(drawn);
        if (!through) continue;
        ray = *through;
        if (drawn.viewport != drawn.layer) perDistance = sight->perDistance(ray);
      }
    if (region.empty()) continue;

    RayReach pixel; // the size of one
    if (!region.thin.placements.empty()) {
      const auto picture = pictureOf(region.layer);
      layout::Surface size = surface;
      size.width = picture.width;
      size.height = picture.height;
      layout::FrameWalker walker(picture.camera, size);
      walker.setRegion(drawn.viewport);
      const double at0 = walker.metersPerPixel(0), at1 = walker.metersPerPixel(1);
      if (std::isfinite(at0) && std::isfinite(at1)) pixel = {std::max(at0, 0.0), std::max(at1 - at0, 0.0)};
    }
    region.solid.tree.update();
    region.thin.tree.update();

    // Each query yields boxes by entry distance, a lower bound of the hit's, and
    // then in DFS order, so the closest query can break ties by order.
    BoxTree::RayQuery solid(region.solid.tree, ray);
    BoxTree::RayQuery thin(region.thin.tree, ray, pixel.scaled(region.pixels));
    std::unordered_map<std::size_t, Mat4> live; // frames of the live placements looked at
    // Queue a Turning placement again, with the box it has for this viewer.
    const auto resolve = [&](std::size_t i) {
      ++lastLiveFrames_;
      const Placement &p = placements_[i];
      const Mat4 &wm = live.emplace(i, liveWorldM(p.path, cameraPos, cameraUp, frames)).first->second;
      Aabb local;
      if (isParticles(p.node)) {
        const auto mesh = particleSource_ ? particleSource_(p.node) : nullptr;
        if (!mesh) return;
        for (const SFVec3f &v : mesh->positions) local.expand(v);
      } else {
        local = localBox(p, bounds);
      }
      const Aabb box = local.transformed(wm);
      (p.thin ? thin : solid).add(box, p.slot);
    };
    for (;;) {
      auto found = solid.peek();
      if (found) found->box = region.solid.placements[found->box];
      if (auto near = thin.peek()) {
        near->box = region.thin.placements[near->box];
        if (!found || near->entry < found->entry || (near->entry == found->entry && near->box < found->box))
          found = near;
      }
      if (!found || found->entry * perDistance > limit) break;
      const Placement &p = placements_[found->box];
      (p.thin ? thin : solid).next();
      if (p.frame == Frame::Turning && !live.contains(found->box)) {
        resolve(found->box); // the tree held the box of every place it can take
        continue;
      }
      ++lastCandidateTests_;
      const auto visible = cuts.span(p.clip, ray);
      if (!visible) continue;
      PickResult hit;
      evaluate(ray, p, p.frame == Frame::Turning ? live.at(found->box) : p.worldM, cameraPos, cameraUp, hit,
               layerSelect.levels ? layerSelect.levels : forcedLodLevels_, frames,
               p.thin ? &region.widths[p.slot] : nullptr, pixel, *visible);
      if (hit.hit) {
        hit.layer = region.layer;
        hit.distance *= perDistance;
        limit = visit(std::move(hit), p.path, found->box);
      }
    }
  }
  return budgetTripped_ || meshDropped_;
}

Mat4 PickSystem::liveWorld(const extract::PathKey &path, const SFVec3f &cameraPos,
                           const SFVec3f &cameraUp, const layout::FrameSource *frames) const {
  return liveWorldM(path, cameraPos, cameraUp, frames);
}

void PickSystem::fieldWritten(const X3DNode *written) const {
  const auto kind = nodeKind(written);
  if (kind & kKindDrawnWidth) widthsValid_ = false;
  if (kind & kKindLayoutFrameSource) {
    regionsValid_ = false;
    for (SurfacePlacements &of : surfaces_) of.valid = false;
  }
  if (kind & kKindPickMeshSource) invalidateMeshes(written);
}

void PickSystem::invalidateMeshes(const X3DNode *written) const {
  if (!written || !CollisionIndex::changesOnlyReaders(written)) { // it can be anything
    widthsValid_ = false;
    regionsValid_ = false;
    for (SurfacePlacements &of : surfaces_) of.valid = false;
  }
  displacedMoved_ = true;
  particlesMoved_ = true; // or their template geometry changed
  if (!written) {
    clearMeshes();
    collidables_.clear();
    return;
  }
  collidables_.geometryWritten(written);
  if (nodeKind(written) & kKindGeoOrigin) indexValid_ = false; // it moves geographic frames
  if (!CollisionIndex::changesOnlyReaders(written)) return clearMeshes();
  if (const auto readers = meshReaders_.find(written); readers != meshReaders_.end())
    for (const X3DNode *geometry : readers->second) forgetMesh(geometry);
  for (const X3DNode *geometry : untrackedMeshes_) forgetMesh(geometry);
}

void PickSystem::forgetMesh(const X3DNode *geometry) const {
  if (const auto it = meshCache_.find(geometry); it != meshCache_.end()) {
    const std::weak_ptr<const SharedMesh> mesh = it->second;
    const std::size_t hash = it->second->hash;
    meshCache_.erase(it);
    if (mesh.expired()) {
      auto [entry, end] = meshesByContent_.equal_range(hash);
      while (entry != end)
        entry = entry->second.expired() ? meshesByContent_.erase(entry) : std::next(entry);
    }
    meshBudget_.startPass();
  }
  if (displacedMeshes_.erase(geometry)) meshBudget_.startPass();
  scanned_.erase(geometry);
}

void PickSystem::clearMeshes() const {
  meshCache_.clear();
  displacedMeshes_.clear();
  meshesByContent_.clear();
  scanned_.clear();
  meshReaders_.clear();
  untrackedMeshes_.clear();
  meshBudget_.startPass();
}

void PickSystem::setMeshLimit(std::size_t positions) {
  meshLimit_ = positions;
  clearMeshes();
}

void PickSystem::invalidateOrder() const {
  indexValid_ = false;
  collidables_.clear();
}

void PickSystem::setFontMetrics(extract::FontMetrics metrics, extract::FontShaper shaper) {
  fontMetrics_ = std::move(metrics);
  fontShaper_ = std::move(shaper);
  collidables_.setFontMetrics(fontMetrics_, fontShaper_);
  clearMeshes();
}

void PickSystem::setParticleSource(ParticleSource source) {
  particleSource_ = std::move(source);
  particlesMoved_ = true;
}

std::shared_ptr<const extract::MeshData> PickSystem::particleMesh(const X3DNode *system) const {
  return particleSource_ ? particleSource_(system) : nullptr;
}

Mat4 PickSystem::worldOf(const X3DNode *target,
                         std::vector<const X3DNode *> *ancestors) const {
  Mat4 out = Mat4::identity();
  if (ancestors) ancestors->clear();
  // Memoize fully-explored subtrees so a wide (acyclic "doubling") DAG is
  // searched in O(nodes), not O(paths). worldOf returns the first-found
  // placement, so pruning already-explored subtrees never changes the result.
  // A placement in the scene wins over a sensor that only names the node. A
  // node placed nowhere takes the frame of what names it.
  for (const bool named : {false, true}) {
    std::unordered_set<const X3DNode *> visited;
    bool incomplete = false;
    for (X3DNode *r : roots_)
      if (worldOfRec(r, Mat4::identity(), target, named, out, visited, incomplete, 0, ancestors))
        return out;
  }
  return out;
}

// The state of worldsOf. The rules are those of worldOf, node for node.
struct PickSystem::WorldSearch {
  std::unordered_set<const X3DNode *> pending, visited;
  std::unordered_map<const X3DNode *, Mat4> found;
  const std::unordered_set<const X3DNode *> *paths = nullptr;
  bool named = false;
};

std::unordered_map<const X3DNode *, Mat4>
PickSystem::worldsOf(std::span<X3DNode *const> targets,
                     const std::unordered_set<const X3DNode *> *paths) const {
  WorldSearch search;
  search.paths = paths;
  search.pending.insert(targets.begin(), targets.end());
  for (const bool named : {false, true}) {
    search.named = named;
    search.visited.clear();
    for (const X3DNode *root : roots_) {
      if (search.pending.empty()) return std::move(search.found);
      (void)worldsOfRec(root, Mat4::identity(), search, 0);
    }
  }
  return std::move(search.found);
}

PickResult PickSystem::castCollidable(const Ray &worldRay, float maxDist,
                                      const CollisionViewer &viewer,
                                      std::vector<X3DNode *> *groups,
                                      std::size_t maxVisits,
                                      std::optional<const X3DNode *> layer,
                                      const AvatarSweep *sweep,
                                      const TransformSystem *ts,
                                      std::span<const DirtyTracker *const> unsettled) const {
  PickResult best;
  std::vector<X3DNode *> enclosing, bestGroups;
  if (ts && collidables_.refresh(roots_, inlineScenes_, geoProjection(), *ts, unsettled, maxVisits)) {
    best = castIndexed(worldRay, maxDist, viewer, bestGroups, layer, sweep);
    if (groups) *groups = std::move(bestGroups);
    return best;
  }
  std::vector<const X3DNode *> path;
  WalkBudget budget(maxVisits);
  const auto visit = [&](const X3DNode *root) {
    collideWalk(root, Mat4::identity(), worldRay, maxDist, viewer, path, enclosing, budget,
                best, bestGroups, sweep);
  };
  if (layer && *layer) {
    visit(*layer);
  } else {
    for (const X3DNode *root : roots_)
      if (!layer || !layering::isLayerSet(root)) visit(root);
  }
  best.budgetExceeded = budget.tripped;
  if (best.hit && layer) best.layer = *layer;
  if (groups) *groups = best.hit ? bestGroups : std::vector<X3DNode *>{};
  return best;
}

// collideWalk's answer from the boxes the query can reach. An equal distance
// goes to the earlier placement, as in the walk.
PickResult PickSystem::castIndexed(const Ray &worldRay, float maxDist,
                                   const CollisionViewer &viewer,
                                   std::vector<X3DNode *> &groups,
                                   std::optional<const X3DNode *> layer,
                                   const AvatarSweep *sweep) const {
  PickResult best;
  std::size_t bestIndex = 0;
  std::vector<X3DNode *> enclosing;
  const auto test = [&](std::size_t index) {
    const auto &[path, world] = collidables_.entry(index);
    if (!(layer && *layer) && path.size() > kMaxNestingDepth) return; // as the walk
    if (layer && (*layer ? layering::layerOfPath(path) != *layer : layering::isLayerSet(path[0]))) return;
    bool underLod = false;
    if (!CollisionIndex::onCollisionPath(path, enclosing, underLod)) return;
    if (underLod && !shownTo(viewer, path)) return;
    const auto hit = measureAvatarSurface(path, world, worldRay, sweep);
    if (!hit || !(sweep || hit->distance <= maxDist)) return;
    if (best.hit && !(hit->distance < best.distance ||
                      (hit->distance == best.distance && index < bestIndex))) return;
    bestIndex = index;
    best.hit = true;
    best.node = const_cast<X3DNode *>(path.back());
    best.point = hit->point;
    best.distance = hit->distance;
    best.normal = hit->normal;
    best.texCoord = hit->texCoord;
    groups = enclosing;
  };
  if (sweep) {
    for (const auto index : collidables_.tree().touching(avatarReach(*sweep))) test(index);
  } else {
    // A hit's distance is measured in world space and rounds differently.
    const SFVec3f &o = worldRay.origin;
    const float slack = 1e-5f * std::max({std::fabs(o.x), std::fabs(o.y), std::fabs(o.z)});
    BoxTree::RayQuery query(collidables_.tree(), worldRay);
    while (const auto found = query.next()) {
      const float nearest = found->entry - 1e-5f * found->entry - slack;
      if (nearest > maxDist || (best.hit && nearest > best.distance)) break;
      test(found->box);
    }
  }
  if (best.hit) {
    const auto &path = collidables_.entry(bestIndex).path;
    best.path.assign(path.begin() + (layer && *layer ? 1 : 0), path.end()); // from the layer down
    if (layer) best.layer = *layer;
  }
  return best;
}

std::optional<float> PickSystem::intersectGeometry(const X3DNode *geom,
                                                   const geo::GeoProjection &projection,
                                                   const Ray &local,
                                                   NurbsWeightMode mode) {
  auto h = narrowPhase(geom, projection, local, mode);
  if (!h) return std::nullopt;
  return h->t;
}

std::optional<NarrowHit> PickSystem::intersectGeometryHit(const X3DNode *geom,
                                                          const geo::GeoProjection &projection,
                                                          const Ray &local,
                                                          NurbsWeightMode mode) {
  return narrowPhase(geom, projection, local, mode);
}

bool PickSystem::isSplats(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::GaussianSplats *>(n) != nullptr;
}

// GaussianSplats and §41 volume data nodes are their own placements (no
// Shape); a volume picks against the box of its dimensions.
bool PickSystem::isParticles(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::ParticleSystem *>(n) != nullptr;
}

bool PickSystem::isVolume(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(n) != nullptr;
}

bool PickSystem::isSelfPlaced(const X3DNode *n) { return isSplats(n) || isVolume(n); }

// Longitude → s for the body-of-revolution surfaces (Sphere/Cone/Cylinder
// sides). Seam at X=0, Z<0 (the back) → s=0/1; front (+Z) → s=0.5; +X → 0.75;
// -X → 0.25 (the canonical VRML/X3D convention annotated in §13).
float PickSystem::lonToS(float x, float z) { return std::atan2(x, z) / (2.0f * kPi) + 0.5f; }

// Sphere (§13.3.7): seam at X=0, Z<0; wraps CCW viewed from +Y.
SFVec2f PickSystem::sphereTexCoord(const SFVec3f &p, float r) {
  const float s = lonToS(p.x, p.z);
  const float yc = (r > 0.0f) ? std::clamp(p.y / r, -1.0f, 1.0f) : 0.0f;
  const float t = std::asin(yc) / kPi + 0.5f;
  return SFVec2f{s, t};
}

// Box (§13.3.1): six faces, each a full [0,1]² unit square. Face is the
// dominant axis of P normalized by half-extents.
SFVec2f PickSystem::boxTexCoord(const SFVec3f &p, const SFVec3f &half, SFVec3f &n) {
  const float hx = half.x > 0 ? half.x : 1.0f;
  const float hy = half.y > 0 ? half.y : 1.0f;
  const float hz = half.z > 0 ? half.z : 1.0f;
  const float ax = std::fabs(p.x / hx), ay = std::fabs(p.y / hy), az = std::fabs(p.z / hz);
  if (az >= ax && az >= ay) { // front/back (±Z)
    if (p.z >= 0) { n = {0,0,1};  return SFVec2f{( p.x/hx + 1)/2, (p.y/hy + 1)/2}; }
    else          { n = {0,0,-1}; return SFVec2f{(-p.x/hx + 1)/2, (p.y/hy + 1)/2}; }
  } else if (ax >= ay) { // right/left (±X)
    if (p.x >= 0) { n = {1,0,0};  return SFVec2f{(-p.z/hz + 1)/2, (p.y/hy + 1)/2}; }
    else          { n = {-1,0,0}; return SFVec2f{( p.z/hz + 1)/2, (p.y/hy + 1)/2}; }
  } else { // top/bottom (±Y)
    if (p.y >= 0) { n = {0,1,0};  return SFVec2f{( p.x/hx + 1)/2, (-p.z/hz + 1)/2}; }
    else          { n = {0,-1,0}; return SFVec2f{( p.x/hx + 1)/2, ( p.z/hz + 1)/2}; }
  }
}

namespace {

// An IndexedFaceSet that already is a triangle list needs no expanded render
// attributes or crease smoothing to be picked.
struct TriangleList {
  const std::vector<SFVec3f> &points;
  const std::vector<int> &corners; // a, b, c, -1 per triangle
  std::size_t count;

  // The points of triangle i, or null if it is malformed. The general
  // tessellator then handles the whole geometry.
  const int *corner(std::size_t i) const {
    const int *face = &corners[4 * i];
    if (face[3] != -1) return nullptr;
    for (std::size_t k = 0; k < 3; ++k) {
      const auto j = static_cast<std::size_t>(face[k]);
      if (j >= points.size()) return nullptr;
      const auto &p = points[j];
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return nullptr;
    }
    return face;
  }
};

std::optional<TriangleList> triangleListOf(const X3DNode &geom) {
  const auto *ifs = dynamic_cast<const x3d::nodes::IndexedFaceSet *>(&geom);
  if (!ifs || !ifs->getConvex() || ifs->getTexCoord()) return std::nullopt;
  const auto *coord = dynamic_cast<const x3d::nodes::Coordinate *>(ifs->getCoord().get());
  if (!coord) return std::nullopt;
  const auto &idx = ifs->getCoordIndex();
  const auto count = idx.size() / 4;
  if (!count || idx.size() % 4 || count > extract::MeshBuildOptions{}.maxMeshVertices / 3)
    return std::nullopt;
  return TriangleList{coord->getPoint(), idx, count};
}

constexpr std::size_t kScanBlock = 64;

// Test every triangle in source order without keeping anything. False if one is
// malformed.
bool scanTriangles(const TriangleList &list, const Ray &ray, std::optional<NarrowHit> &hit) {
  Aabb bounds;
  for (std::size_t first = 0; first < list.count; first += kScanBlock) {
    Aabb box;
    const auto end = std::min(first + kScanBlock, list.count);
    for (auto i = first; i < end; ++i) {
      const int *face = list.corner(i);
      if (!face) return false;
      for (std::size_t k = 0; k < 3; ++k) box.expand(list.points[static_cast<std::size_t>(face[k])]);
    }
    bounds.unionWith(box);
    if (!mayHitBox(ray, box, std::numeric_limits<double>::infinity())) continue;
    for (auto i = first; i < end; ++i) {
      const auto [a, b, c] = std::array{list.points[static_cast<std::size_t>(list.corners[4 * i])],
                                        list.points[static_cast<std::size_t>(list.corners[4 * i + 1])],
                                        list.points[static_cast<std::size_t>(list.corners[4 * i + 2])]};
      float u = 0, v = 0;
      const auto t = rayTriangleBary(ray, a, b, c, u, v);
      if (!t || (hit && !(*t < hit->t))) continue;
      hit.emplace();
      hit->t = *t;
      hit->triangleIndex = static_cast<std::uint32_t>(i);
      hit->barycentric = {1.0f - u - v, u, v};
    }
  }
  if (hit) {
    const int *face = &list.corners[4 * std::size_t{hit->triangleIndex}];
    hit = onUnmappedTriangle(*hit, bounds, list.points[static_cast<std::size_t>(face[0])],
                             list.points[static_cast<std::size_t>(face[1])],
                             list.points[static_cast<std::size_t>(face[2])]);
  }
  return true;
}

std::optional<PickMesh> indexTriangles(const X3DNode &geom) {
  const auto list = triangleListOf(geom);
  if (!list) return std::nullopt;
  // Many face sets can share a few large Coordinates. Keep no more points than
  // this one has corners.
  const bool share = list->points.size() <= 3 * list->count;
  std::vector<SFVec3f> points;
  if (!share) points.reserve(3 * list->count);
  std::vector<std::uint32_t> indices;
  indices.reserve(3 * list->count);
  for (std::size_t i = 0; i < list->count; ++i) {
    const int *face = list->corner(i);
    if (!face) return std::nullopt;
    for (std::size_t k = 0; k < 3; ++k) {
      indices.push_back(static_cast<std::uint32_t>(share ? static_cast<std::size_t>(face[k]) : points.size()));
      if (!share) points.push_back(list->points[static_cast<std::size_t>(face[k])]);
    }
  }
  return PickMesh(share ? list->points : std::move(points), std::move(indices));
}

} // namespace

extract::MeshBuildOptions PickSystem::meshOptions() const {
  extract::MeshBuildOptions options;
  options.nurbsWeightMode = nurbsWeightMode_;
  options.fontMetrics = fontMetrics_;
  options.fontShaper = fontShaper_;
  options.maxSceneVertices = meshLimit_;
  return options;
}

// Two placements can displace one geometry differently, and a weight changes
// every frame, so these are kept by owner and never shared by content.
const PickMesh &PickSystem::displacedMeshOf(const X3DNode &geom, const X3DNode &owner) const {
  auto &slot = displacedMeshes_[&geom][&owner];
  if (!slot) {
    trackSources(geom, geom);
    for (const auto &displacer : geombounds::getField<MFNode>(owner, "displacers", {}))
      if (displacer) trackSources(geom, *displacer);
    auto options = meshOptions();
    options.hanimCoordOwner = &owner;
    extract::MeshBudget::Charge charge;
    const auto build = [&] {
      if (meshBudget_.refuses(&geom, options)) return PickMesh(extract::droppedMesh());
      PickMesh made(extract::buildLocalMesh(&geom, geoProjection(), options));
      const auto size = std::max(made.data().positions.size(), made.data().indices.size());
      if (!meshBudget_.charge(size, meshLimit_, charge)) return PickMesh(extract::droppedMesh());
      return made;
    };
    PickMesh mesh = build();
    slot = std::make_shared<const SharedMesh>(SharedMesh{std::move(mesh), nullptr, 0, std::move(charge)});
  }
  meshDropped_ |= slot->mesh.data().droppedForSize;
  return slot->mesh;
}

const PickMesh &PickSystem::meshOf(const X3DNode &geom, const X3DNode *owner) const {
  if (owner) return displacedMeshOf(geom, *owner);
  if (const auto it = meshCache_.find(&geom); it != meshCache_.end()) {
    meshDropped_ |= it->second->mesh.data().droppedForSize;
    return it->second->mesh;
  }
  trackSources(geom, geom);

  extract::geometry_content::ValueHashes values;
  // A Text can be meshed again once the host has its glyphs: keep it per node.
  const auto hash = dynamic_cast<const x3d::nodes::Text *>(&geom)
      ? std::nullopt : extract::geometry_content::hash(geom, values);
  if (hash) {
    const auto [first, end] = meshesByContent_.equal_range(*hash);
    for (auto entry = first; entry != end; ++entry)
      if (auto shared = entry->second.lock();
          shared && extract::geometry_content::equal(*shared->content, geom))
        return meshCache_.emplace(&geom, std::move(shared)).first->second->mesh;
  }

  const auto options = meshOptions();
  extract::MeshBudget::Charge charge;
  const auto build = [&] {
    if (meshBudget_.refuses(&geom, options)) return PickMesh(extract::droppedMesh());
    auto triangles = indexTriangles(geom);
    PickMesh made = triangles ? std::move(*triangles)
                              : PickMesh(extract::buildLocalMesh(&geom, geoProjection(), options));
    const auto size = std::max(made.data().positions.size(), made.data().indices.size());
    if (!meshBudget_.charge(size, meshLimit_, charge)) return PickMesh(extract::droppedMesh());
    return made;
  };
  PickMesh mesh = build();
  meshDropped_ |= mesh.data().droppedForSize;
  // The copy borrows `geom` only for the call and shares its field data.
  const std::shared_ptr<X3DNode> borrowed(std::shared_ptr<X3DNode>(), const_cast<X3DNode *>(&geom));
  auto built = std::make_shared<const SharedMesh>(
      SharedMesh{std::move(mesh), hash ? deepClone(borrowed) : nullptr, hash.value_or(0),
                 std::move(charge)});
  if (hash) meshesByContent_.emplace(*hash, built);
  return meshCache_.emplace(&geom, std::move(built)).first->second->mesh;
}

// A mesh of `geom` is built from `read`: itself, or a displacer.
void PickSystem::trackSources(const X3DNode &geom, const X3DNode &read) const {
  bool complete = true;
  for (const X3DNode *source : CollisionIndex::geometrySources(read, inlineScenes_, complete))
    meshReaders_[source].insert(&geom);
  if (!complete) untrackedMeshes_.insert(&geom);
}

// Boxes over the triangles cost about as much as two scans. Geometry that
// changes between picks never earns them, and a short list never needs them.
bool PickSystem::scanInstead(const X3DNode &geom, std::size_t triangles) const {
  if (meshCache_.contains(&geom)) return false;
  if (triangles <= kScanBlock) return true;
  if (!scanned_.insert(&geom).second) return false;
  trackSources(geom, geom);
  return true;
}

std::optional<NarrowHit> PickSystem::narrowPhase(const X3DNode *geom,
                                                 const geo::GeoProjection &projection,
                                                 const Ray &local, NurbsWeightMode mode,
                                                 const PickSystem *cache, const X3DNode *owner) {
  NarrowHit hit;
  const std::string t = geom->nodeTypeName();
  std::optional<PickMesh> own;
  const auto meshOf = [&]() -> const PickMesh & {
    if (cache) return cache->meshOf(*geom, owner);
    extract::MeshBuildOptions options;
    options.nurbsWeightMode = mode;
    options.hanimCoordOwner = owner;
    return own.emplace(extract::buildLocalMesh(geom, projection, options));
  };
  if (t == "Sphere") {
    const float r = geombounds::getField<float>(*geom, "radius", 1.0f);
    if (auto h = raySphere(local, r)) {
      hit.t = *h;
      const SFVec3f p = local.pointAt(*h);
      // outward normal = position / radius (sphere centered at origin).
      const float inv = r > 0 ? 1.0f / r : 0.0f;
      hit.normal = {p.x*inv, p.y*inv, p.z*inv};
      hit.texCoord = sphereTexCoord(p, r);
      return hit;
    }
    return std::nullopt;
  }
  // Analytic Cone — axis=Y, apex at (0,+height/2,0), base radius.
  if (t == "Cone") {
    const float r = geombounds::getField<float>(*geom, "bottomRadius", 1.0f);
    const float h = geombounds::getField<float>(*geom, "height", 2.0f);
    const bool side   = geombounds::getField<bool>(*geom, "side",   true);
    const bool bottom = geombounds::getField<bool>(*geom, "bottom", true);
    if (auto hh = rayCone(local, r, h, side, bottom)) {
      hit.t = hh->t;
      const SFVec3f p = local.pointAt(hh->t);
      const float halfH = h * 0.5f;
      if (hh->surface == SolidSurface::Bottom) {
        // Bottom cap (§13.3.2): right-side-up toward -Z; +x→+s, +z→+t.
        hit.normal = {0,-1,0};
        hit.texCoord = SFVec2f{p.x/(2*r) + 0.5f, p.z/(2*r) + 0.5f};
      } else {
        // Lateral surface (§13.3.2).
        // Local normal of a Y-axis cone: radial xz component, plus +Y from slope.
        const float rad = std::sqrt(p.x*p.x + p.z*p.z);
        const float k = (h > 0) ? r / h : 0.0f; // slope
        SFVec3f nrm{0, 1, 0};
        if (rad > 0.0f) { nrm = {p.x/rad, k, p.z/rad}; }
        const float nl = std::sqrt(nrm.x*nrm.x + nrm.y*nrm.y + nrm.z*nrm.z);
        if (nl > 1e-12f) nrm = {nrm.x/nl, nrm.y/nl, nrm.z/nl};
        hit.normal = nrm;
        const float s = lonToS(p.x, p.z);
        const float tc = (h > 0) ? (p.y + halfH) / h : 0.0f;
        hit.texCoord = SFVec2f{s, tc};
      }
      return hit;
    }
    return std::nullopt;
  }
  // Analytic Cylinder — axis=Y, caps at ±height/2.
  if (t == "Cylinder") {
    const float r = geombounds::getField<float>(*geom, "radius", 1.0f);
    const float h = geombounds::getField<float>(*geom, "height", 2.0f);
    const bool side   = geombounds::getField<bool>(*geom, "side",   true);
    const bool top    = geombounds::getField<bool>(*geom, "top",    true);
    const bool bottom = geombounds::getField<bool>(*geom, "bottom", true);
    if (auto hh = rayCylinder(local, r, h, side, top, bottom)) {
      hit.t = hh->t;
      const SFVec3f p = local.pointAt(hh->t);
      const float halfH = h * 0.5f;
      if (hh->surface == SolidSurface::Top) {
        // Top cap (§13.3.3): right-side-up toward +Z; +x→+s, -z→+t.
        hit.normal = {0,1,0};
        hit.texCoord = SFVec2f{p.x/(2*r) + 0.5f, -p.z/(2*r) + 0.5f};
      } else if (hh->surface == SolidSurface::Bottom) {
        // Bottom cap (§13.3.3): right-side-up toward -Z; +x→+s, +z→+t.
        hit.normal = {0,-1,0};
        hit.texCoord = SFVec2f{p.x/(2*r) + 0.5f, p.z/(2*r) + 0.5f};
      } else {
        // Lateral surface (§13.3.3): radial normal; seam at X=0,Z<0.
        const float rad = std::sqrt(p.x*p.x + p.z*p.z);
        SFVec3f nrm = (rad > 0.0f) ? SFVec3f{p.x/rad, 0, p.z/rad} : SFVec3f{1,0,0};
        hit.normal = nrm;
        const float s = lonToS(p.x, p.z);
        const float tc = (h > 0) ? (p.y + halfH) / h : 0.0f;
        hit.texCoord = SFVec2f{s, tc};
      }
      return hit;
    }
    return std::nullopt;
  }
  if (t == "GaussianSplats") {
    return meshOf().closestSplat(local); // one-sigma ellipsoids
  }
  // Every other surface is its triangles. A Box and a volume are their bounds,
  // and lines and points are picked by theirs.
  if (t != "Box" && !isSelfPlaced(geom) && !CollisionIndex::isLineOrPointGeometry(t)) {
    if (const auto list = owner ? std::nullopt : triangleListOf(*geom);
        list && (!cache || cache->scanInstead(*geom, list->count))) {
      std::optional<NarrowHit> found;
      if (scanTriangles(*list, local, found)) return found;
    }
    const PickMesh &mesh = meshOf();
    if (!mesh.data().indices.empty()) return mesh.closest(local);
    if (t == "NurbsTrimmedSurface") return std::nullopt; // trimmed away
  }
  // The bounds of what has no triangles (exact for Box). Best-effort normal from
  // the AABB face the local hit lands on; texcoord (0,0). For Box this yields
  // the spec §13.3.1 per-face parameterization (size = full extents).
  const Aabb bb = owner ? extract::displacedPointBounds(*geom, *owner, projection)
                : cache ? localGeometryBounds(geom, projection, cache->fontMetrics_, cache->fontShaper_)
                        : localGeometryBounds(geom, projection);
  if (auto h = rayAabb(local, bb)) {
    hit.t = *h;
    const SFVec3f p = local.pointAt(*h);
    if (t == "Box") {
      const SFVec3f sz = geombounds::getField<SFVec3f>(*geom, "size", {2,2,2});
      SFVec3f half{sz.x*0.5f, sz.y*0.5f, sz.z*0.5f};
      SFVec3f n{0,0,0};
      hit.texCoord = boxTexCoord(p, half, n);
      hit.normal = n;
    } else {
      // Generic AABB proxy: pick the dominant face from the local hit point.
      const SFVec3f c{(bb.min.x+bb.max.x)*0.5f, (bb.min.y+bb.max.y)*0.5f, (bb.min.z+bb.max.z)*0.5f};
      const SFVec3f e{std::max(1e-6f,(bb.max.x-bb.min.x)*0.5f),
                      std::max(1e-6f,(bb.max.y-bb.min.y)*0.5f),
                      std::max(1e-6f,(bb.max.z-bb.min.z)*0.5f)};
      const float rx = (p.x-c.x)/e.x, ry = (p.y-c.y)/e.y, rz = (p.z-c.z)/e.z;
      const float ax = std::fabs(rx), ay = std::fabs(ry), az = std::fabs(rz);
      if (az >= ax && az >= ay)      hit.normal = {0,0, rz >= 0 ? 1.0f : -1.0f};
      else if (ax >= ay)             hit.normal = {rx >= 0 ? 1.0f : -1.0f, 0, 0};
      else                           hit.normal = {0, ry >= 0 ? 1.0f : -1.0f, 0};
      hit.texCoord = SFVec2f{0,0};
    }
    return hit;
  }
  return std::nullopt;
}

namespace {

bool isClipPlane(const X3DNode &n) { return dynamic_cast<const x3d::nodes::ClipPlane *>(&n) != nullptr; }

// Whether a ClipPlane among the children cuts those after it, as in what is
// drawn. A Switch and an LOD show one child, and the others hold no ClipPlane.
bool scopesClips(const X3DNode &n) {
  const std::string type = n.nodeTypeName();
  return type != "Switch" && type != "LOD" && type != "LayerSet" && type != "HAnimHumanoid" && type != "CADFace";
}

} // namespace

// Record geometry placements in DFS order, with a world box for each.
// Bound traversal by node visits and nesting depth; reject cycles.
void PickSystem::enumerate(const X3DNode *n, const Mat4 &worldM, Frame frame,
                           const BoundsSystem &bounds, IndexWalk &walk) const {
  if (!walk.budget.spend()) return;
  ++lastIndexVisits_;
  auto &path = walk.path;
  if (path.size() >= kMaxNestingDepth) return;
  for (const X3DNode *ancestor : path)
    if (ancestor == n) return; // n is its own ancestor: containment cycle.
  path.push_back(n);
  const Mat4 childM =
      TransformSystem::isTransform(n) ? worldM * TransformSystem::localMatrix(n, geoProjection()) : worldM;
  const IndexWalk::Scope above = walk.scope;
  const std::size_t before = placements_.size(), regionsBefore = regions_.size(), clipsBefore = clips_.size();
  const bool isLayer = path.size() == 2 && layering::layerOfPath(path) == n;
  if (isLayer || DrawnRegion::changedBy(*n)) {
    Region region;
    region.outer = walk.scope.region;
    region.layer = isLayer ? n : regions_[walk.scope.region].layer;
    region.node = n;
    region.isLayer = isLayer;
    walk.scope.region = static_cast<std::uint32_t>(regions_.size());
    regions_.push_back(std::move(region));
  }
  Frame childFrame = frame;
  if (layout::isLayoutFrame(n)) childFrame = Frame::Surface;
  else if (frame == Frame::Still && dynamic_cast<const x3d::nodes::Billboard *>(n))
    childFrame = Frame::Turning;
  // X3D 4.1 GaussianSplats (pointerEvents is read per pick, in evaluate())
  // and §41 volume data nodes are their own placements.
  const bool particles = isParticles(n);
  if (particles || isSelfPlaced(n) ||
      (geombounds::hasField(*n, "geometry") && geombounds::sfGeometry(*n))) {
    Placement p;
    p.path = path;
    p.node = const_cast<X3DNode *>(n);
    p.frame = particles && childFrame == Frame::Still ? Frame::Turning : childFrame;
    if (particles) particles_.push_back(placements_.size());
    const auto geometry = particles || isSelfPlaced(n) ? nullptr : geombounds::sfGeometry(*n);
    if (geometry && (p.owner = displacedCoordOwner(geometry.get(), path)))
      displaced_.push_back(placements_.size());
    Aabb box;
    if (p.frame == Frame::Still) {
      // The walk resolves a geometry-bearing node's own world frame with the
      // accumulated world (not its own TRS) — mirror that exactly.
      p.worldM = worldM;
      box = localBox(p, bounds).transformed(worldM);
    } else if (p.frame == Frame::Turning) {
      box = reachBox(p, bounds);
    } else { // refitSurface() finds the box
      p.surface = surfaceOf(path);
      surfaces_[p.surface].placements.push_back(placements_.size());
    }
    hasLive_ |= p.frame != Frame::Still;
    placementsOf_[n].push_back(placements_.size());
    p.thin = geometry && CollisionIndex::isLineOrPointGeometry(geometry->nodeTypeName());
    p.clip = above.clip;
    p.region = above.region;
    Region &region = regions_[p.region];
    BoxSet &set = p.thin ? region.thin : region.solid;
    p.slot = static_cast<std::uint32_t>(set.boxes.size());
    set.boxes.push_back(box);
    set.placements.push_back(static_cast<std::uint32_t>(placements_.size()));
    placements_.push_back(std::move(p));
  }
  const std::size_t under = placements_.size();
  const bool clips = scopesClips(*n);
  forEachChild(n, [&](const X3DNode *c, SceneEdge edge) {
    if (edge != SceneEdge::Placed) return;
    enumerate(c, childM, childFrame, bounds, walk);
    if (clips) enterClip(c, childFrame, walk);
  });
  if (placements_.size() > under && TransformSystem::isTransform(n))
    movedBy_[n].emplace_back(under, placements_.size());
  // Keep only the regions and planes that something pickable is in.
  if (placements_.size() == before) regions_.resize(regionsBefore);
  if (regions_.size() > regionsBefore && walk.scope.region != above.region)
    regions_[regionsBefore].end = static_cast<std::uint32_t>(regions_.size());
  while (clips_.size() > clipsBefore && clips_.back().before == placements_.size()) clips_.pop_back();
  walk.scope = above;
  path.pop_back();
}

void PickSystem::enterClip(const X3DNode *n, Frame frame, IndexWalk &walk) const {
  if (walk.budget.tripped || !isClipPlane(*n)) return;
  ClipScope scope;
  scope.plane = n;
  scope.outer = walk.scope.clip;
  scope.before = placements_.size();
  scope.frame = frame;
  // One in scope that is as deep is a sibling.
  if (scope.outer != kNone && clips_[scope.outer].parents->size() == walk.path.size())
    scope.parents = clips_[scope.outer].parents;
  else
    scope.parents = std::make_shared<const extract::PathKey>(walk.path);
  walk.scope.clip = static_cast<std::uint32_t>(clips_.size());
  clips_.push_back(std::move(scope));
}

namespace {

// World frames along paths, with each ancestor transform, each Billboard turned
// to the camera and each §36 layout frame. Paths that follow in DFS order share
// the frames of their common ancestors.
class LiveFrames {
public:
  LiveFrames(const geo::GeoProjection &projection, const SFVec3f &cameraPos, const SFVec3f &cameraUp,
             std::optional<layout::FrameWalker> walker)
      : projection_(projection), cameraPos_(cameraPos), cameraUp_(cameraUp) {
    stack_.push_back({nullptr, nullptr, Mat4::identity(), std::move(walker)});
  }

  // The frame at the last node of `path`, whose own transform is not in it.
  Mat4 at(const extract::PathKey &path) {
    std::size_t common = 0;
    while (common + 1 < path.size() && common + 1 < stack_.size() && holds(stack_[common + 1], path, common))
      ++common;
    stack_.erase(stack_.begin() + static_cast<std::ptrdiff_t>(common + 1), stack_.end());
    for (std::size_t i = common; i + 1 < path.size(); ++i) {
      const X3DNode *n = path[i];
      Level level = stack_.back();
      level.node = n;
      level.next = path[i + 1];
      if (TransformSystem::isTransform(n)) level.world = level.world * TransformSystem::localMatrix(n, projection_);
      if (hasNodeKind(n, kKindBillboard)) {
        const SFVec3f axis = geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0});
        level.world = level.world * billboardLocalMatrix(level.world, cameraPos_, cameraUp_, axis);
      }
      if (level.walker) level.world = level.walker->enter(*n, level.world, level.next);
      stack_.push_back(std::move(level));
    }
    const Level &above = stack_.back();
    // A Shape with ScreenFontStyle text sets its own geometry's frame.
    if (!above.walker || path.empty() || !layout::isScreenText(*path.back())) return above.world;
    auto walker = *above.walker;
    return walker.enter(*path.back(), above.world);
  }

private:
  struct Level {
    const X3DNode *node, *next;
    Mat4 world; // what the node gives its children
    std::optional<layout::FrameWalker> walker;
  };
  // Only under a Billboard does the layout frame depend on which child follows.
  static bool holds(const Level &level, const extract::PathKey &path, std::size_t i) {
    return level.node == path[i] && (level.next == path[i + 1] || !hasNodeKind(level.node, kKindBillboard));
  }

  const geo::GeoProjection &projection_;
  SFVec3f cameraPos_, cameraUp_;
  std::vector<Level> stack_;
};

constexpr float kPointerPixels = 3; // how far beside a thin line a pointer still hits it
constexpr float kMostPixels = 1000; // no renderer draws wider

} // namespace

// The world matrix at a placement's node, with every ancestor transform,
// Billboard rotation and §36 layout frame for the live camera pose. The final
// element is the geometry-bearing node itself, whose own TRS the walk never
// folds into its geometry.
Mat4 PickSystem::liveWorldM(const extract::PathKey &path, const SFVec3f &cameraPos,
                            const SFVec3f &cameraUp, const layout::FrameSource *frames) const {
  // §36 layout frames need the camera of the path's layer and the surface.
  std::optional<layout::FrameWalker> walker;
  if (std::any_of(path.begin(), path.end(), [](const X3DNode *n) { return layout::isLayoutFrame(n); })) {
    const X3DNode *layer = layering::layerOfPath(path);
    walker.emplace(frames && frames->camera ? frames->camera(layer) : extract::CameraDesc{},
                   frames ? frames->surface : layout::Surface{});
  }
  return LiveFrames(geoProjection(), cameraPos, cameraUp, std::move(walker)).at(path);
}

std::uint32_t PickSystem::surfaceOf(const extract::PathKey &path) const {
  const X3DNode *layer = layering::layerOfPath(path);
  auto it = std::find_if(surfaces_.begin(), surfaces_.end(),
                         [&](const SurfacePlacements &of) { return of.layer == layer; });
  if (it == surfaces_.end()) {
    surfaces_.emplace_back().layer = layer;
    it = std::prev(surfaces_.end());
  }
  it->turning |= std::any_of(path.begin(), path.end(),
                             [](const X3DNode *n) { return hasNodeKind(n, kKindBillboard); });
  return static_cast<std::uint32_t>(it - surfaces_.begin());
}

Aabb PickSystem::surfaceBox(const Placement &p, const BoundsSystem &bounds) const {
  if (!isParticles(p.node)) return localBox(p, bounds).transformed(p.worldM);
  if (!particleSource_) return {};
  const auto box = bounds.particleBounds(p.node);
  return box ? box->transformed(p.worldM) : Aabb::everywhere();
}

void PickSystem::refitSurface(SurfacePlacements &of, const BoundsSystem &bounds,
                              const extract::CameraDesc &camera, const layout::Surface &surface,
                              const SFVec3f &cameraPos, const SFVec3f &cameraUp) const {
  const bool same = of.valid && camera.sameValue(of.camera) && surface == of.surface &&
                    (!of.turning || (cameraPos == of.viewer && cameraUp == of.up));
  if (same && surfaceMoved_.empty()) return;
  LiveFrames live(geoProjection(), cameraPos, cameraUp, layout::FrameWalker(camera, surface));
  const auto refit = [&](std::size_t i) {
    ++lastLiveFrames_;
    Placement &p = placements_[i];
    p.worldM = live.at(p.path);
    setBox(i, surfaceBox(p, bounds));
  };
  if (same) {
    for (const std::size_t i : surfaceMoved_)
      if (&surfaces_[placements_[i].surface] == &of) refit(i);
    return;
  }
  of.valid = false; // unless every frame is worked out
  for (const std::size_t i : of.placements) refit(i);
  of.camera = camera;
  of.surface = surface;
  of.viewer = cameraPos;
  of.up = cameraUp;
  of.valid = true;
}

// As the reference renderers size lines (§12.4.4) and points (§12.4.7).
PickWidth PickSystem::widthOf(const X3DNode &shape) const {
  PickWidth width;
  width.pixels = kPointerPixels;
  const auto appearance = geombounds::getNode(shape, "appearance");
  if (!appearance) return width;
  const auto half = [](const X3DNode &n, const char *field, float fallback) {
    return std::min(std::max(0.0f, 0.5f * geombounds::getField<float>(n, field, fallback)), kMostPixels);
  };
  if (const auto line = geombounds::getNode(*appearance, "lineProperties");
      line && geombounds::getField<bool>(*line, "applied", true))
    width.pixels = std::max(width.pixels, half(*line, "linewidthScaleFactor", 0));
  if (const auto point = geombounds::getNode(*appearance, "pointProperties")) {
    width.pointScale = half(*point, "pointSizeScaleFactor", 1);
    width.pointMin = half(*point, "pointSizeMinValue", 1);
    width.pointMax = half(*point, "pointSizeMaxValue", 1);
    width.attenuation = geombounds::getField<SFVec3f>(*point, "attenuation", {1, 0, 0});
  }
  return width;
}

void PickSystem::refitWidths() const {
  for (Region &region : regions_) {
    region.pixels = 0;
    region.widths.clear();
    for (const auto i : region.thin.placements) {
      region.widths.push_back(widthOf(*placements_[i].node));
      region.pixels = std::max(region.pixels, region.widths.back().most());
    }
  }
  widthsValid_ = true;
}

void PickSystem::refitRegions(int surfaceWidth, int surfaceHeight) const {
  if (regionsValid_ && regionsWidth_ == surfaceWidth && regionsHeight_ == surfaceHeight) return;
  for (Region &region : regions_) {
    region.drawn = region.outer == kNone ? DrawnRegion{} : regions_[region.outer].drawn;
    if (region.node) region.drawn.enter(*region.node, region.isLayer, surfaceWidth, surfaceHeight);
  }
  regionsWidth_ = surfaceWidth;
  regionsHeight_ = surfaceHeight;
  regionsValid_ = true;
}

void PickSystem::setBox(std::size_t i, const Aabb &box) const {
  const Placement &p = placements_[i];
  Region &region = regions_[p.region];
  (p.thin ? region.thin : region.solid).tree.set(p.slot, box);
}

Aabb PickSystem::localBox(const Placement &p, const BoundsSystem &bounds) const {
  if (!p.owner) return bounds.localBounds(p.node);
  const auto geometry = geombounds::sfGeometry(*p.node);
  return geometry ? extract::displacedPointBounds(*geometry, *p.owner, geoProjection()) : Aabb{};
}

Aabb PickSystem::boxOf(const Placement &p, const BoundsSystem &bounds) const {
  return p.frame == Frame::Turning ? reachBox(p, bounds) : surfaceBox(p, bounds);
}

// §10.4.3/§23.4.3: picking follows the active transformation path (ADR-0034).
// Check live selection so Switch and camera-driven LOD changes do not require
// rebuilding the geometry-placement index. Only an LOD needs the world frame
// (its distance is measured in its own frame, through §36 layout frames as
// ViewDependentSystem does), so the walk accumulates matrices only up to the
// last LOD on the path and reads children by reference.
bool PickSystem::pathActive(const extract::PathKey &path, const SFVec3f &cameraPos,
                            const SFVec3f &cameraUp, const ForcedLodLevels *levels,
                            const layout::FrameSource *frames) const {
  std::size_t lastLod = 0;
  bool anyLod = false;
  for (std::size_t i = 0; i + 1 < path.size(); ++i)
    if (dynamic_cast<const x3d::nodes::LOD *>(path[i]) != nullptr) {
      lastLod = i;
      anyLod = true;
    }
  std::optional<layout::FrameWalker> walker;
  if (anyLod && std::any_of(path.begin(), path.begin() + static_cast<std::ptrdiff_t>(lastLod + 1),
                            [](const X3DNode *n) { return layout::isLayoutFrame(n); })) {
    const X3DNode *layer = layering::layerOfPath(path);
    walker.emplace(frames && frames->camera ? frames->camera(layer) : extract::CameraDesc{},
                   frames ? frames->surface : layout::Surface{});
  }
  Mat4 world = Mat4::identity();
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    const X3DNode *n = path[i];
    const bool needWorld = anyLod && i <= lastLod;
    if (needWorld && TransformSystem::isTransform(n))
      world = world * TransformSystem::localMatrix(n, geoProjection());
    if (const auto *sw = dynamic_cast<const x3d::nodes::Switch *>(n)) {
      const MFNode &kids = sw->getChildren();
      const int selected = sw->getWhichChoice();
      if (selected < 0 || selected >= static_cast<int>(kids.size()) ||
          kids[static_cast<std::size_t>(selected)].get() != path[i + 1]) return false;
    } else if (const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(n)) {
      const MFNode &kids = lod->getChildren();
      const int selected = levels && lod->getForceTransitions()
          ? activeLodChildIndex(*lod, world, cameraPos, levels,
                                extract::PathKey(path.begin(), path.begin() + i + 1))
          : lodChildIndex(*lod, world, cameraPos);
      if (selected < 0 || kids[static_cast<std::size_t>(selected)].get() != path[i + 1])
        return false;
    }
    if (needWorld) {
      if (dynamic_cast<const x3d::nodes::Billboard *>(n) != nullptr) {
        const SFVec3f axis = geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0});
        world = world * billboardLocalMatrix(world, cameraPos, cameraUp, axis);
      }
      if (walker) world = walker->enter(*n, world, path[i + 1]);
    }
  }
  return true;
}

// Narrow-phase one placement whose world box the ray meets.
void PickSystem::evaluate(const Ray &worldRay, const Placement &placement, const Mat4 &worldM,
                          const SFVec3f &cameraPos, const SFVec3f &cameraUp,
                          PickResult &hit, const ForcedLodLevels *levels,
                          const layout::FrameSource *frames, const PickWidth *width,
                          const RayReach &pixel, const VisibleSpan &visible) const {
  X3DNode *const shape = placement.node;
  const extract::PathKey &path = placement.path;
  if (!pathActive(path, cameraPos, cameraUp, levels, frames)) return;
  // Layer.pickable is inputOutput: inspect the retained path on every pick so
  // toggling it takes effect without invalidating the geometry placement cache.
  for (const X3DNode *n : path)
    if (dynamic_cast<const x3d::nodes::Layer *>(n) != nullptr &&
        !geombounds::getField<bool>(*n, "pickable", true))
      return;
  // A singular frame (a zero scale) has no local ray, as for avatar collision.
  const auto inverse = worldM.tryInverse();
  if (!inverse) return;
  const Mat4 &inv = *inverse;
  // What the planes cut away in front of `from` is not there.
  const Ray start{visible.from > 0 ? worldRay.pointAt(visible.from) : worldRay.origin, worldRay.direction};
  const Ray local{inv.transformPoint(start.origin), inv.transformDirection(worldRay.direction)};
  std::shared_ptr<X3DNode> geom;
  std::optional<NarrowHit> particleHit;
  if (isParticles(shape)) {
    const auto mesh = particleSource_ ? particleSource_(shape) : nullptr;
    if (!mesh) return;
    particleHit = closestTriangle(*mesh, local);
    if (!particleHit) return;
  } else if (isSelfPlaced(shape)) {
    if (isSplats(shape) && !geombounds::getField<bool>(*shape, "pointerEvents", true)) return;
    geom = std::shared_ptr<X3DNode>(std::shared_ptr<X3DNode>{}, shape); // non-owning
  } else {
    geom = geombounds::sfGeometry(*shape);
  }
  if (!geom && !particleHit) return;
  if (width)
    if (const PickMesh &mesh = meshOf(*geom, placement.owner); mesh.thin()) {
      const float length = vec3::length(worldRay.direction);
      const float before = visible.from * length;
      const auto thin = mesh.closestThin(start, worldM, {pixel.at(before), pixel.perDistance}, *width);
      if (!thin || before + thin->distance > visible.to * length) return;
      hit.hit = true;
      hit.node = shape;
      hit.geometry = geom.get();
      hit.point = thin->point;
      hit.distance = before + thin->distance;
      // It has no surface: the normal faces the ray.
      hit.normal = vec3::normalize(vec3::scale(worldRay.direction, -1));
      return;
    }
  auto h = particleHit ? particleHit : narrowPhase(geom.get(), geoProjection(), local, nurbsWeightMode_, this, placement.owner);
  if (h && visible.from > 0 && isVolume(shape) &&
      localGeometryBounds(shape, geoProjection()).contains(local.origin)) {
    // A volume is drawn from the cut on, which faces the ray.
    h->t = 0;
    h->normal = vec3::scale(inv.transformDirection(vec3::normalize(worldRay.direction)), -1);
  }
  if (!h || visible.from + h->t > visible.to) return;
  SFVec3f wp = worldM.transformPoint(local.pointAt(h->t));
  float dx = wp.x - worldRay.origin.x, dy = wp.y - worldRay.origin.y,
        dz = wp.z - worldRay.origin.z;
  hit.hit = true;
  hit.node = shape;
  hit.geometry = geom.get();
  hit.point = wp;
  hit.distance = std::sqrt(dx * dx + dy * dy + dz * dz);
  // World-space normal = normalize(inverse-transpose(worldM) · n).
  hit.normal = vec3::normalize(transposeLinear(inv).transformDirection(h->normal));
  hit.texCoord = h->texCoord;
  hit.triangleIndex = h->triangleIndex;
  hit.barycentric = h->barycentric;
}

void PickSystem::rebuildIndex(const BoundsSystem &bounds, std::size_t maxVisits) const {
  placements_.clear();
  surfaces_.clear();
  surfaceMoved_.clear();
  regions_.clear();
  regions_.emplace_back(); // the content of layer 0
  clips_.clear();
  widthsValid_ = false;
  regionsValid_ = false;
  particles_.clear();
  displaced_.clear();
  unsettledBoxes_.clear();
  hasLive_ = false;
  movedBy_.clear();
  placementsOf_.clear();
  lastIndexVisits_ = 0;
  IndexWalk walk{WalkBudget(maxVisits), {}, {}};
  for (X3DNode *r : roots_) {
    enumerate(r, Mat4::identity(), Frame::Still, bounds, walk);
    enterClip(r, Frame::Still, walk);
  }
  regions_.front().end = static_cast<std::uint32_t>(regions_.size());
  for (Region &region : regions_)
    for (BoxSet *set : {&region.solid, &region.thin}) set->tree.reset(std::exchange(set->boxes, {}));
  budgetTripped_ = walk.budget.tripped;
}

// Each affine output coordinate is monotone in each input coordinate.
// Select its extremal corners by coefficient sign, retaining transformPoint's
// operation order. If a corner overflows, use the ordinary eight-corner
// walk, which discards entire non-finite points rather than individual axes.
static Aabb refitBox(const Aabb &box, const Mat4 &world) {
  if (box.empty) return box;
  const auto extent = [&](int row, bool high) {
    const auto *m = world.m.data() + row;
    const float x = ((m[0] < 0) != high) ? box.max.x : box.min.x;
    const float y = ((m[4] < 0) != high) ? box.max.y : box.min.y;
    const float z = ((m[8] < 0) != high) ? box.max.z : box.min.z;
    return m[0] * x + m[4] * y + m[8] * z + m[12];
  };
  const SFVec3f lo{extent(0, false), extent(1, false), extent(2, false)};
  const SFVec3f hi{extent(0, true), extent(1, true), extent(2, true)};
  if (!std::isfinite(lo.x) || !std::isfinite(lo.y) || !std::isfinite(lo.z) ||
      !std::isfinite(hi.x) || !std::isfinite(hi.y) || !std::isfinite(hi.z))
    return box.transformed(world);
  return {lo, hi, false};
}

namespace {

// The corner of the box farthest from the origin.
float farthest(const Aabb &b) {
  return std::hypot(std::max(std::fabs(b.min.x), std::fabs(b.max.x)),
                    std::max(std::fabs(b.min.y), std::fabs(b.max.y)),
                    std::max(std::fabs(b.min.z), std::fabs(b.max.z)));
}

// How far from the origin `m` can take a point of the ball |p| <= radius.
float farthest(float radius, const Mat4 &matrix) {
  const auto *m = matrix.m.data();
  float column = 0, row = 0;
  for (int i = 0; i < 3; ++i) {
    column = std::max(column, std::fabs(m[4 * i]) + std::fabs(m[4 * i + 1]) + std::fabs(m[4 * i + 2]));
    row = std::max(row, std::fabs(m[i]) + std::fabs(m[4 + i]) + std::fabs(m[8 + i]));
  }
  return radius * std::sqrt(column) * std::sqrt(row) + std::hypot(m[12], m[13], m[14]);
}

// The cached matrix of a geographic frame misses writes to its GeoOrigin.
bool readsGeoOrigin(const X3DNode *n) {
  return nodeKind(n) & (kKindGeoLocation | kKindGeoTransform | kKindEspduTransform);
}

} // namespace

// A Billboard only turns what is under it about its own origin, so a ball around
// that origin holds the content for every viewer.
Aabb PickSystem::reachBox(const Placement &p, const BoundsSystem &bounds) const {
  Aabb box;
  if (!isParticles(p.node)) {
    box = localBox(p, bounds);
  } else if (particleSource_) {
    box = bounds.particleBounds(p.node).value_or(Aabb::everywhere());
  }
  if (box.empty) return box;
  // The live frame multiplies the same matrices from the root down and rounds
  // differently. `reach` grows with every length that enters the product.
  float reach = farthest(box);
  std::optional<float> radius;     // the ball `box` holds, above a Billboard
  Mat4 frame = Mat4::identity(); // from the last Billboard passed
  for (std::size_t i = p.path.size() - 1; i-- > 0;) {
    const X3DNode *n = p.path[i];
    if (dynamic_cast<const x3d::nodes::Billboard *>(n)) {
      const float corner = farthest(box.transformed(frame));
      const float r = radius ? std::min(corner, farthest(*radius, frame)) : corner;
      if (!(r < 1e30f) || !(reach < 1e30f)) return Aabb::everywhere();
      radius = r;
      box = {{-r, -r, -r}, {r, r, r}, false};
      frame = Mat4::identity();
    } else if (TransformSystem::isTransform(n)) {
      const Mat4 local = TransformSystem::localMatrix(n, geoProjection());
      frame = local * frame;
      const auto *m = local.m.data();
      reach = reach * std::max({std::hypot(m[0], m[1], m[2]), std::hypot(m[4], m[5], m[6]),
                                std::hypot(m[8], m[9], m[10])}) +
              std::hypot(m[12], m[13], m[14]);
    }
  }
  if (!(reach < 1e30f)) return Aabb::everywhere();
  const float pad = 5e-7f * reach * static_cast<float>(p.path.size()) + 1e-6f;
  return box.transformed(frame).grownBy(pad);
}

// The live frame of a placement that is not Still already has the transform writes that
// `ts` has yet to propagate, so its box needs them too.
void PickSystem::refitUnsettled(const BoundsSystem &bounds,
                                std::span<const DirtyTracker *const> unsettled) const {
  std::vector<std::size_t> again = std::exchange(unsettledBoxes_, {}); // a write can be undone
  if (hasLive_)
    for (const auto *tracker : unsettled)
      for (const auto &[node, flags] : tracker->changes()) {
        if (!(flags & DirtyLocalTransform)) continue;
        const auto moved = movedBy_.find(node);
        if (moved == movedBy_.end()) continue;
        for (const auto &[first, last] : moved->second)
          for (std::size_t i = first; i < last; ++i)
            if (placements_[i].frame != Frame::Still) unsettledBoxes_.push_back(i);
      }
  std::sort(unsettledBoxes_.begin(), unsettledBoxes_.end());
  unsettledBoxes_.erase(std::unique(unsettledBoxes_.begin(), unsettledBoxes_.end()), unsettledBoxes_.end());
  again.insert(again.end(), unsettledBoxes_.begin(), unsettledBoxes_.end());
  for (const std::size_t i : again) {
    if (placements_[i].frame == Frame::Surface) surfaceMoved_.push_back(i);
    else setBox(i, reachBox(placements_[i], bounds));
  }
}

// The world frame of a path's last node, as the placements at rest have it.
Mat4 PickSystem::settledWorld(const extract::PathKey &path, const TransformSystem *ts) const {
  Mat4 world = Mat4::identity();
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    const X3DNode *n = path[i];
    if (const Mat4 *cached = !ts || readsGeoOrigin(n) ? nullptr : ts->cachedLocal(n)) world = world * *cached;
    else if (TransformSystem::isTransform(n)) world = world * TransformSystem::localMatrix(n, geoProjection());
  }
  return world;
}

// Adjacent DFS placements often share all but their last Transform. Keep
// the accumulated frames of the previous path only for this refit. A USE
// under a different parent must recompute even if its own node is shared.
void PickSystem::refitWorld(const BoundsSystem &bounds, bool boundsChanged,
                            const TransformSystem &ts, std::size_t first,
                            std::size_t last) const {
  struct Ancestor { const X3DNode *node; Mat4 world; };
  std::vector<Ancestor> stack;
  for (std::size_t index = first; index < last; ++index) {
    Placement &p = placements_[index];
    if (p.frame == Frame::Surface) surfaceMoved_.push_back(index);
    if (p.frame == Frame::Turning) setBox(index, reachBox(p, bounds));
    if (p.frame != Frame::Still) continue;
    const auto ancestors = p.path.size() - 1; // exclude the geometry node's own TRS
    std::size_t common = 0;
    while (common < ancestors && common < stack.size() && stack[common].node == p.path[common])
      ++common;
    stack.resize(common);
    Mat4 m = common ? stack.back().world : Mat4::identity();
    for (std::size_t i = common; i < ancestors; ++i) {
      const X3DNode *n = p.path[i];
      // Only transform-bearing nodes have a cached local matrix.
      const Mat4 *cached = readsGeoOrigin(n) ? nullptr : ts.cachedLocal(n);
      if (cached) m = m * *cached;
      else if (TransformSystem::isTransform(n)) m = m * TransformSystem::localMatrix(n, geoProjection());
      stack.push_back({n, m});
    }
    if (!boundsChanged && m.m == p.worldM.m) continue;
    setBox(index, refitBox(localBox(p, bounds), m));
    p.worldM = m;
  }
}

// Refit only the placements under a moved transform or with a changed local
// box. False when a log no longer covers the span since the last pick.
bool PickSystem::refitChanged(const BoundsSystem &bounds, const TransformSystem &ts) const {
  // One node can be in the log many times and at many placements.
  std::unordered_set<const X3DNode *> nodes;
  if (!ts.movedNodes().since(cachedTransformRev_, [&](const X3DNode *n) { nodes.insert(n); }))
    return false;
  std::vector<std::pair<std::size_t, std::size_t>> moved;
  for (const X3DNode *n : nodes)
    if (const auto it = movedBy_.find(n); it != movedBy_.end())
      moved.insert(moved.end(), it->second.begin(), it->second.end());
  std::vector<std::size_t> resized;
  if (!bounds.changedBounds().since(cachedBoundsRev_, [&](const X3DNode *n) {
        if (const auto it = placementsOf_.find(n); it != placementsOf_.end())
          resized.insert(resized.end(), it->second.begin(), it->second.end());
      }))
    return false;
  std::sort(moved.begin(), moved.end());
  std::size_t done = 0;
  for (const auto &[first, last] : moved) {
    if (last <= done) continue; // nested in, or repeating, an earlier range
    refitWorld(bounds, true, ts, std::max(first, done), last);
    done = last;
  }
  for (const std::size_t i : resized)
    setBox(i, placements_[i].frame == Frame::Turning   ? reachBox(placements_[i], bounds)
              : placements_[i].frame == Frame::Surface ? surfaceBox(placements_[i], bounds)
                                                       : refitBox(localBox(placements_[i], bounds), placements_[i].worldM));
  return true;
}

void PickSystem::refitAabbs(const BoundsSystem &bounds) const {
  for (std::size_t i = 0; i < placements_.size(); ++i) {
    setBox(i, boxOf(placements_[i], bounds));
  }
}

// Transpose the world-to-local linear transform for world-space normals.
Mat4 PickSystem::transposeLinear(const Mat4 &inv) {
  Mat4 r = Mat4::identity();
  // transpose of inv's upper-left 3x3 (column-major: m[c*4+row]).
  for (int c = 0; c < 3; ++c)
    for (int row = 0; row < 3; ++row)
      r.m[c*4+row] = inv.m[row*4+c];
  return r;
}

// Pure Transform accumulation: the product of ancestor Transform local
// matrices to `target`. Deliberately does not fold in Billboard view-facing
// rotation — its sole caller (X3DExecutionContext::viewMatrix) uses this to
// compute the bound Viewpoint's world frame, and injecting view-dependent
// billboard orientation here would feed camera pose back into the very
// computation that defines it.
// `incomplete` is set true if this subtree was not fully explored (a descendant
// hit the depth cap). Such a subtree is not memoized — `target` could still lie
// within it via a shallower path that stays under the cap.
bool PickSystem::worldOfRec(const X3DNode *n, const Mat4 &worldM, const X3DNode *target,
                            bool named, Mat4 &out, std::unordered_set<const X3DNode *> &visited,
                            bool &incomplete, std::size_t depth,
                            std::vector<const X3DNode *> *ancestors) const {
  // a hard depth cap stops a USE-cyclic / pathologically deep graph from
  // overrunning the stack when `target` is absent (full traversal). The cap also
  // breaks containment cycles (a node re-reached before it completes recurses to
  // the cap, then stops). Mark this exploration incomplete so an ancestor is not
  // memoized on the strength of a truncated subtree.
  if (depth >= kMaxNestingDepth) { incomplete = true; return false; }
  // skip a subtree already fully explored without finding `target`. A
  // completed false return proves `target` is not under `n`; a depth-truncated
  // one does not, so only complete subtrees are inserted below.
  if (visited.count(n)) return false;
  Mat4 here = TransformSystem::isTransform(n) ? worldM * TransformSystem::localMatrix(n, geoProjection()) : worldM;
  if (n == target) { out = here; return true; }
  bool found = false;
  bool childIncomplete = false;
  forEachChild(n, [&](const X3DNode *c, SceneEdge edge) {
    if (found || edge == SceneEdge::OwnScene || edge == SceneEdge::Reported ||
        (!named && edge != SceneEdge::Placed && edge != SceneEdge::Proxy))
      return;
    found = worldOfRec(c, here, target, named, out, visited, childIncomplete, depth + 1, ancestors);
  });
  if (found) {
    if (ancestors) ancestors->push_back(n); // the found path, target's parent first
    return true;
  }
  if (childIncomplete) incomplete = true; // truncated -> do not memoize n
  else visited.insert(n);                 // fully explored, target absent -> memoize
  return false;
}

// Returns whether the walk below `n` was complete. Only then may it be skipped
// where `n` is placed again, as in worldOfRec.
bool PickSystem::worldsOfRec(const X3DNode *n, const Mat4 &worldM, WorldSearch &search,
                             std::size_t depth) const {
  if (depth >= kMaxNestingDepth) return false;
  if (search.visited.contains(n)) return true;
  const Mat4 here = TransformSystem::isTransform(n)
                        ? worldM * TransformSystem::localMatrix(n, geoProjection())
                        : worldM;
  if (search.pending.erase(n)) search.found.emplace(n, here);
  bool complete = true;
  forEachChild(n, [&](const X3DNode *c, SceneEdge edge) {
    if (search.pending.empty() || (search.paths && !search.paths->contains(c)) ||
        edge == SceneEdge::OwnScene || edge == SceneEdge::Reported ||
        (!search.named && edge != SceneEdge::Placed && edge != SceneEdge::Proxy))
      return;
    complete = worldsOfRec(c, here, search, depth + 1) && complete;
  });
  if (complete) search.visited.insert(n);
  return complete;
}

std::optional<PickSystem::CollisionSurfaceHit> PickSystem::measureAvatarSurface(
    const extract::PathKey &path, const Mat4 &world, const Ray &ray, const AvatarSweep *sweep) const {
  const X3DNode &node = *path.back();
  const auto measureRay = [&](const NarrowHit &hit, const Ray &local, const Mat4 &inverse) {
    const auto point = world.transformPoint(local.pointAt(hit.t));
    return CollisionSurfaceHit{point, vec3::length(vec3::sub(point, ray.origin)),
                               vec3::normalize(transposeLinear(inverse).transformDirection(hit.normal)),
                               hit.texCoord};
  };
  const auto measureSweep = [](const std::optional<AvatarSurfaceHit> &hit)
      -> std::optional<CollisionSurfaceHit> {
    if (!hit) return std::nullopt;
    return CollisionSurfaceHit{hit->point, hit->distance};
  };
  // §40.2.5: particles use their current triangles when they have a surface.
  if (isParticles(&node)) {
    const auto mesh = particleSource_ ? particleSource_(&node) : nullptr;
    if (!mesh) return std::nullopt;
    if (sweep) return measureSweep(sweepAvatar(*sweep, *mesh, world));
    const auto inverse = world.tryInverse();
    if (!inverse) return std::nullopt;
    const Ray local{inverse->transformPoint(ray.origin), inverse->transformDirection(ray.direction)};
    const auto hit = closestTriangle(*mesh, local);
    return hit && hit->t >= 0.0f ? std::optional{measureRay(*hit, local, *inverse)} : std::nullopt;
  }

  const auto geometry = geombounds::sfGeometry(node);
  const auto *geom = geometry.get();
  // A volume is placed directly and exposes its box for avatar collision.
  if (!geom && dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&node)) geom = &node;
  if (!geom || CollisionIndex::isLineOrPointGeometry(geom->nodeTypeName())) return std::nullopt;
  const X3DNode *owner = displacedCoordOwner(geom, path);
  if (sweep) return measureSweep(sweepGeometry(*sweep, *geom, owner, world));
  const auto inverse = world.tryInverse();
  if (!inverse) return std::nullopt;
  const Ray local{inverse->transformPoint(ray.origin), inverse->transformDirection(ray.direction)};
  const auto hit = narrowPhase(geom, geoProjection(), local, nurbsWeightMode_, this, owner);
  return hit && hit->t >= 0.0f ? std::optional{measureRay(*hit, local, *inverse)} : std::nullopt;
}

void PickSystem::collideWalk(const X3DNode *n, const Mat4 &worldM, const Ray &worldRay,
                             float maxDist, const CollisionViewer &viewer,
                             std::vector<const X3DNode *> &path,
                             std::vector<X3DNode *> &enclosing, WalkBudget &budget,
                             PickResult &best, std::vector<X3DNode *> &bestGroups,
                             const AvatarSweep *sweep) const {
  if (!budget.spend()) return;
  if (path.size() >= kMaxNestingDepth) return;
  for (const X3DNode *a : path)
    if (a == n) return; // containment cycle
  const std::string type = n->nodeTypeName();
  const bool isCollision = type == "Collision";
  if (isCollision && !geombounds::getField<bool>(*n, "enabled", true))
    return; // §23.4.2: disables the whole subtree, nested Collision included.
  path.push_back(n);
  if (isCollision) enclosing.push_back(const_cast<X3DNode *>(n));
  const Mat4 childM =
      TransformSystem::isTransform(n) ? worldM * TransformSystem::localMatrix(n, geoProjection()) : worldM;

  if (const auto hit = measureAvatarSurface(path, worldM, worldRay, sweep);
      hit && (sweep || hit->distance <= maxDist) && (!best.hit || hit->distance < best.distance)) {
    best.hit = true;
    best.node = const_cast<X3DNode *>(n);
    best.point = hit->point;
    best.distance = hit->distance;
    best.path = path;
    best.normal = hit->normal;
    best.texCoord = hit->texCoord;
    bestGroups = enclosing;
  }

  auto visit = [&](const X3DNode *c) {
    collideWalk(c, childM, worldRay, maxDist, viewer, path, enclosing, budget, best, bestGroups, sweep);
  };
  if (isCollision) {
    if (auto proxy = geombounds::getNode(*n, "proxy")) {
      visit(proxy.get()); // the proxy stands in for the children entirely
    } else {
      for (const auto &c : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
               *n, "children", {}))
        if (c) visit(c.get());
    }
  } else if (type == "Switch") {
    const auto kids = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
        *n, "children", {});
    const int which = geombounds::getField<int>(*n, "whichChoice", -1);
    if (which >= 0 && which < static_cast<int>(kids.size()) && kids[which])
      visit(kids[which].get());
  } else if (type == "LOD") {
    const auto kids = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
        *n, "children", {});
    // The walk of one layer starts below the LayerSet, but the level is looked
    // up by the whole path: it names the layer, with its camera and region.
    extract::PathKey whole = path;
    if (const X3DNode *set = layering::rootLayerSet(roots_); layering::ordinalOf(set, path[0]) > 0)
      whole.insert(whole.begin(), set);
    for (const auto &kid : kids) {
      if (!kid) continue;
      whole.push_back(kid.get());
      const bool shown = shownTo(viewer, whole);
      whole.pop_back();
      if (!shown) continue;
      visit(kid.get());
      break;
    }
  } else {
    forEachChild(n, [&](const X3DNode *c, SceneEdge edge) {
      if (edge == SceneEdge::Placed) visit(c);
    });
  }
  if (isCollision) enclosing.pop_back();
  path.pop_back();
}

template <class F>
void PickSystem::forEachChild(const X3DNode *n, F &&f) const {
  // §40: a ParticleSystem's emitter, physics and template geometry are
  // parameters, not placements.
  if (isParticles(n)) return;
  forEachSceneChild(inlineScenes_, *n, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &c) {
    f(c.get(), sceneEdge(*n, field));
  });
}

} // namespace x3d::runtime
