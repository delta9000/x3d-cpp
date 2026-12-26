#include "CollisionIndex.hpp"

#include "CoordDisplacers.hpp"
#include "DirtyTracker.hpp"
#include "GeometryBounds.hpp"
#include "GeometryFields.hpp"
#include "Layering.hpp"
#include "NodeKind.hpp"
#include "PlacementTraversal.hpp"
#include "SceneEdge.hpp"
#include "TransformSystem.hpp"

#include "x3d/nodes/Collision.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime {

using x3d::core::FieldInfo;
using x3d::nodes::X3DNode;

namespace {

// Beyond these an update costs more to track than to redo.
constexpr std::size_t kMaxSources = 64;
constexpr std::size_t kMaxWritten = 4096;
// Path steps an index may store, 32 MB. Deeply nested USEs can place a few
// nodes at far more, which a walk visits without storing.
constexpr std::size_t kMaxPathSteps = 4'000'000;

// A surface test rounds, so a contact can fall just outside the exact box.
Aabb padded(const Aabb &box) {
  float reach = 0.0f;
  for (const float v : {box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z})
    reach = std::max(reach, std::fabs(v));
  return box.grownBy(1e-5f * reach + 1e-6f);
}

const X3DNode *collidingGeometry(const X3DNode &node) {
  if (nodeKind(&node) & kKindParticleSystem) return &node;
  if (const auto geometry = geombounds::sfGeometry(node))
    return CollisionIndex::isLineOrPointGeometry(geometry->nodeTypeName()) ? nullptr : geometry.get();
  return dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&node) ? &node : nullptr;
}

} // namespace

bool CollisionIndex::isLineOrPointGeometry(const std::string &t) {
  return t == "IndexedLineSet" || t == "LineSet" || t == "PointSet" || t == "Polyline2D" ||
         t == "Polypoint2D" || t == "Arc2D" || t == "Circle2D" || t == "NurbsCurve";
}

// A GeoOrigin moves frames as well as points. Any other node that is not a
// geometry source was named by a host, for changes only it knows.
bool CollisionIndex::changesOnlyReaders(const X3DNode *node) {
  const auto kind = nodeKind(node);
  return !(kind & kKindGeoOrigin) && (kind & (kKindPickMeshSource | kKindParticleSystem));
}

void CollisionIndex::setFontMetrics(extract::FontMetrics metrics, extract::FontShaper shaper) {
  fontMetrics_ = std::move(metrics);
  fontShaper_ = std::move(shaper);
  clear();
}

void CollisionIndex::geometryWritten(const X3DNode *node) {
  if (!built_ || !complete_) return;
  if (!changesOnlyReaders(node)) return clear();
  const auto readers = readers_.find(node);
  if (readers == readers_.end()) return;
  if (written_.size() + readers->second.size() > kMaxWritten) return clear();
  built_ = false; // unless the insert succeeds
  written_.insert(written_.end(), readers->second.begin(), readers->second.end());
  built_ = true;
}

struct CollisionIndex::Build {
  const Scene::InlineScenes &inlines;
  const geo::GeoProjection &projection;
  WalkBudget budget;
  extract::PathKey path;
  std::vector<Aabb> boxes;
  std::size_t steps = 0;
};

void CollisionIndex::drop() {
  entries_ = {};
  tree_ = {};
  under_ = {};
  placementsOf_ = {};
  readers_ = {};
  untracked_ = {};
  written_ = {};
}

bool CollisionIndex::refresh(const std::vector<X3DNode *> &roots, const Scene::InlineScenes &inlines,
                             const geo::GeoProjection &projection, const TransformSystem &transforms,
                             std::span<const DirtyTracker *const> unsettled, std::size_t maxVisits) {
  // An index over an edited hierarchy can name nodes that are gone.
  for (const auto *tracker : unsettled)
    for (const auto &[node, flags] : tracker->changes())
      if (flags & DirtyChildren) return false;

  if (!built_ || structureRevision_ != transforms.structureRevision() || maxVisits_ != maxVisits) {
    built_ = false;
    drop();
    Build build{inlines, projection, WalkBudget(maxVisits), {}, {}, 0};
    for (const X3DNode *root : roots) enumerate(root, Mat4::identity(), build);
    complete_ = !build.budget.tripped;
    if (complete_) tree_.reset(std::move(build.boxes));
    else drop();
    maxVisits_ = maxVisits;
    structureRevision_ = transforms.structureRevision();
    transformRevision_ = transforms.revision();
    built_ = true;
  } else if (complete_) {
    // A geographic frame also reads its GeoOrigin, whose writes leave the
    // cached matrix behind.
    const auto live = [&](const X3DNode *node) {
      return (nodeKind(node) & (kKindGeoLocation | kKindGeoTransform | kKindEspduTransform)) ||
             std::any_of(unsettled.begin(), unsettled.end(), [&](const auto *tracker) {
        return (tracker->flags(node) & DirtyLocalTransform) != 0;
      });
    };
    // One node can be in the log many times and at many placements.
    std::unordered_set<const X3DNode *> nodes;
    const auto move = [&](const X3DNode *node) { nodes.insert(node); };
    for (const auto *tracker : unsettled)
      for (const auto &[node, flags] : tracker->changes())
        if (flags & DirtyLocalTransform) move(node);
    std::vector<Range> moved;
    if (transforms.movedNodes().since(transformRevision_, move)) {
      for (const X3DNode *node : nodes)
        if (const auto it = under_.find(node); it != under_.end())
          moved.insert(moved.end(), it->second.begin(), it->second.end());
    } else {
      moved.push_back({0, entries_.size()});
    }
    std::sort(moved.begin(), moved.end());
    std::size_t done = 0;
    for (const auto &[first, last] : moved) {
      for (std::size_t i = std::max(first, done); i < last; ++i) {
        Entry &entry = entries_[i];
        Mat4 world = Mat4::identity();
        for (std::size_t k = 0; k + 1 < entry.path.size(); ++k) {
          const X3DNode *node = entry.path[k];
          if (!TransformSystem::isTransform(node)) continue;
          const Mat4 *cached = live(node) ? nullptr : transforms.cachedLocal(node);
          world = world * (cached ? *cached : TransformSystem::localMatrix(node, projection));
        }
        if (world.m == entry.world.m) continue;
        tree_.set(i, worldBox(entry.path, world, projection));
        entry.world = world;
      }
      done = std::max(done, last);
    }
    transformRevision_ = transforms.revision();
    std::sort(written_.begin(), written_.end());
    written_.erase(std::unique(written_.begin(), written_.end()), written_.end());
    for (const X3DNode *geometry : written_)
      for (const std::size_t i : placementsOf_.at(geometry))
        tree_.set(i, worldBox(entries_[i].path, entries_[i].world, projection));
    written_.clear();
  }
  if (complete_) tree_.update();
  return complete_;
}

// The box of the local surface, as the narrow phase bounds it. An authored
// Shape.bboxSize is a hint for culling and does not limit what collides.
Aabb CollisionIndex::worldBox(const extract::PathKey &path, const Mat4 &world,
                              const geo::GeoProjection &projection) const {
  const X3DNode &placed = *path.back();
  const X3DNode *geometry = collidingGeometry(placed);
  if (!geometry || geometry == &placed || untracked_.contains(geometry)) return Aabb::everywhere();
  const X3DNode *owner = displacedCoordOwner(geometry, path);
  const Aabb local = owner ? extract::displacedPointBounds(*geometry, *owner, projection)
                           : localGeometryBounds(geometry, projection, fontMetrics_, fontShaper_);
  if (local.empty) return Aabb::everywhere();
  const Aabb box = padded(padded(local).transformed(world));
  for (const float v : {box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z})
    if (!std::isfinite(v)) return Aabb::everywhere();
  return box.empty ? Aabb::everywhere() : box;
}

// The same nodes in the same order as PickSystem::collideWalk, but with every
// branch the live fields could choose.
void CollisionIndex::enumerate(const X3DNode *node, const Mat4 &world, Build &build) {
  if (!build.budget.spend()) return;
  auto &path = build.path;
  // The walk of one layer starts below the LayerSet, so it reaches a step deeper.
  if (path.size() >= kMaxNestingDepth + (path.empty() || !layering::isLayerSet(path[0]) ? 0 : 1)) return;
  if (std::find(path.begin(), path.end(), node) != path.end()) return; // containment cycle
  path.push_back(node);
  const bool transform = TransformSystem::isTransform(node);
  if (const X3DNode *geometry = collidingGeometry(*node)) {
    build.steps += path.size();
    if (build.steps > kMaxPathSteps) {
      build.budget.remaining = 0; // stop the walk; the next visit trips it
      build.budget.tripped = true;
      return;
    }
    auto &placements = placementsOf_[geometry];
    if (placements.empty()) indexSources(geometry, *geometry, build.inlines);
    if (const auto *owner = displacedCoordOwner(geometry, path))
      for (const auto &displacer : geombounds::getField<MFNode>(*owner, "displacers", {}))
        if (displacer) indexSources(geometry, *displacer, build.inlines);
    placements.push_back(entries_.size());
    entries_.push_back({path, world});
    build.boxes.push_back(worldBox(path, world, build.projection));
  }
  const std::size_t under = entries_.size();
  // §40: a ParticleSystem's emitter, physics and template geometry are
  // parameters, not placements.
  if (!(nodeKind(node) & kKindParticleSystem)) {
    const Mat4 childWorld =
        transform ? world * TransformSystem::localMatrix(node, build.projection) : world;
    forEachSceneChild(build.inlines, *node,
                      [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
      const auto edge = sceneEdge(*node, field);
      if (edge == SceneEdge::Placed || edge == SceneEdge::Proxy)
        enumerate(child.get(), childWorld, build);
    });
  }
  if (transform && entries_.size() > under) under_[node].emplace_back(under, entries_.size());
  path.pop_back();
}

std::vector<const X3DNode *> CollisionIndex::geometrySources(const X3DNode &geometry,
                                                             const Scene::InlineScenes &inlines,
                                                             bool &complete) {
  std::vector<const X3DNode *> sources{&geometry};
  for (std::size_t i = 0; i < sources.size() && sources.size() < kMaxSources; ++i)
    forEachSceneChild(inlines, *sources[i],
                      [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
      if (sceneEdge(*sources[i], field) != SceneEdge::Metadata && sources.size() < kMaxSources &&
          std::find(sources.begin(), sources.end(), child.get()) == sources.end())
        sources.push_back(child.get());
    });
  complete = sources.size() < kMaxSources;
  return sources;
}

// `geometry` is measured from `read`, which is itself or a displacer.
void CollisionIndex::indexSources(const X3DNode *geometry, const X3DNode &read,
                                  const Scene::InlineScenes &inlines) {
  bool complete = true;
  for (const X3DNode *source : geometrySources(read, inlines, complete))
    readers_[source].push_back(geometry);
  if (!complete) untracked_.insert(geometry);
}

bool CollisionIndex::onCollisionPath(const extract::PathKey &path, std::vector<X3DNode *> &groups,
                                     bool &underLod) {
  groups.clear();
  underLod = false;
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    const X3DNode *node = path[i];
    const X3DNode *next = path[i + 1];
    if (const auto *collision = dynamic_cast<const x3d::nodes::Collision *>(node)) {
      if (!collision->getEnabled()) return false; // §23.4.2: the whole subtree
      const auto &proxy = collision->getProxy();
      if (proxy && proxy.get() != next) return false; // it stands in for the children
      groups.push_back(const_cast<X3DNode *>(node));
    } else if (const auto *choice = dynamic_cast<const x3d::nodes::Switch *>(node)) {
      const auto &children = choice->getChildren();
      const int which = choice->getWhichChoice();
      if (which < 0 || which >= static_cast<int>(children.size()) ||
          children[static_cast<std::size_t>(which)].get() != next)
        return false;
    } else if (dynamic_cast<const x3d::nodes::LOD *>(node)) {
      underLod = true;
    }
  }
  return true;
}

} // namespace x3d::runtime
