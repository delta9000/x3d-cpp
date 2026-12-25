#include "TransformSystem.hpp"

#include "DirtyTracker.hpp"
#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "GeometryFields.hpp"
#include "NodeKind.hpp"
#include "NodeListDiff.hpp"
#include "PlacementTraversal.hpp"
#include "RecursionLimits.hpp"
#include "SceneEdge.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <cmath>
#include <typeinfo>
#include <utility>

namespace x3d::runtime {

std::atomic<std::uint64_t> TransformSystem::localMatrixCalls_{0};

TransformSystem::TransformSystem(std::shared_ptr<const geo::GeoProjection> projection)
    : geoProjection_(projection ? std::move(projection) : geo::builtinProjectionOwner()) {}

std::uint64_t TransformSystem::localMatrixCallCount() {
  return localMatrixCalls_.load(std::memory_order_relaxed);
}

void TransformSystem::buildIndex(const Scene &scene) {
  buildInitialIndex(scene, nullptr);
}

Mat4 TransformSystem::worldTransform(const X3DNode *n) const {
  auto it = world_.find(n);
  if (it != world_.end()) return it->second.world;
  auto nt = nearestTransform_.find(n);
  if (nt == nearestTransform_.end() || !nt->second) return Mat4::identity();
  auto wt = world_.find(nt->second);
  return wt == world_.end() ? Mat4::identity() : wt->second.world;
}

Mat4 TransformSystem::worldTransformAny(const X3DNode *n, const DirtyTracker *dirty) const {
  if (!n) return Mat4::identity();
  const auto local = [&](const X3DNode *a, const Placement &placement) {
    // Until the next propagate() a frame in the index can be gone already.
    if (placement.lifetime.expired()) return placement.local;
    if (dirty && !(dirty->flags(a) & (DirtyLocalTransform | DirtyField)) &&
        !hasNodeKind(a, kKindGeoLocation | kKindGeoTransform))
      return placement.local;
    return localMatrix(a, geoProjection());
  };
  // Only non-Transform nodes have a nearestTransform_ entry. Every
  // indexed Transform has a world_ entry, including roots with no parent.
  if (auto it = nearestTransform_.find(n); it != nearestTransform_.end()) n = it->second;
  auto placed = world_.find(n);
  if (placed == world_.end()) return Mat4::identity();
  Mat4 m = local(n, placed->second);
  while (const X3DNode *a = placed->second.parent) {
    if ((placed = world_.find(a)) == world_.end()) break;
    m = local(a, placed->second) * m;
  }
  return m;
}

Mat4 TransformSystem::worldRotationAny(const X3DNode *n) const {
  Mat4 m = Mat4::identity();
  if (auto it = nearestTransform_.find(n); it != nearestTransform_.end()) n = it->second;
  for (auto placed = world_.find(n); placed != world_.end(); placed = world_.find(placed->second.parent)) {
    // Until the next propagate() a frame in the index can be gone already.
    if (!placed->second.lifetime.expired()) m = localRotation(placed->first, geoProjection()) * m;
    if (!placed->second.parent) break;
  }
  return m;
}

Mat4 TransformSystem::worldTransformUnder(const X3DNode *parent, const X3DNode *n) const {
  if (!n || !isTransform(n)) return Mat4::identity();
  if (!parent) {
    auto pit = world_.find(n);
    return (pit != world_.end() && pit->second.parent == nullptr)
               ? worldTransform(n)
               : Mat4::identity();
  }
  auto it = children_.find(parent);
  if (it == children_.end()) return Mat4::identity();
  for (const X3DNode *c : it->second)
    if (c == n) return worldTransform(parent) * localMatrix(n, geoProjection());
  return Mat4::identity();
}

const Mat4 *TransformSystem::cachedLocal(const X3DNode *n) const {
  auto it = world_.find(n);
  return it == world_.end() ? nullptr : &it->second.local;
}

std::vector<const X3DNode *> TransformSystem::framesOf(const X3DNode *geoOrigin) const {
  std::vector<const X3DNode *> frames;
  for (const auto &[n, placement] : world_) {
    const auto live = placement.lifetime.lock();
    if (live && hasNodeKind(n, kKindGeoLocation | kKindGeoTransform | kKindEspduTransform) &&
        geombounds::getNode(*n, "geoOrigin").get() == geoOrigin)
      frames.push_back(n);
  }
  return frames;
}

void TransformSystem::propagate(DirtyTracker &dirty) {
  // Collect the dirtied Transform roots: nodes flagged DirtyLocalTransform with
  // no ancestor also so flagged (the ancestor's subtree pass covers them).
  // Also collect the grouping nodes whose children changed. Snapshot both
  // before marking -- recompute/reindex append to changedNodes().
  std::vector<std::pair<const X3DNode *, Placement *>> roots;
  std::vector<const X3DNode *> structural;
  for (const auto [n, f] : dirty.changes()) {
    if (f & DirtyChildren) structural.push_back(n);
    if (!(f & DirtyLocalTransform)) continue;
    moved_.add(revision_ + 1, n);
    auto placement = world_.find(n);
    if (placement == world_.end()) continue;
    bool ancestorDirty = false;
    for (const X3DNode *p = placement->second.parent; p; p = parentOf(p))
      if (dirty.flags(p) & DirtyLocalTransform) { ancestorDirty = true; break; }
    if (!ancestorDirty) roots.emplace_back(n, &placement->second);
  }
  ++propagation_;
  for (auto [r, placement] : roots) {
    const auto *parent = placement->parent;
    recompute(r, *placement, parent ? worldTransform(parent) : Mat4::identity(), dirty, true);
  }

  bool changed = !roots.empty();
  sharedEdgeRemoved_ = false;
  keptBySharing_.clear();
  for (const X3DNode *g : structural)
    if (reindexChildren(g, dirty)) {
      changed = true;
      ++structureRevision_;
    }
  // Removing an edge to a shared subtree can change the serving Transform of
  // its non-Transform nodes as well as the canonical parent of descendants.
  // Rebuild once from live roots in that case; patching just the direct child's
  // parent leaves stale flattened edges/ancestor pointers below a shared Group.
  if (sharedEdgeRemoved_ || std::any_of(keptBySharing_.begin(), keptBySharing_.end(),
                                        [&](const auto *n) { return lifetime_.contains(n); })) {
    Scene scene;
    for (const X3DNode *r : roots_) {
      auto it = lifetime_.find(r);
      if (it != lifetime_.end())
        if (auto live = it->second.lock()) scene.rootNodes.push_back(live);
    }
    scene.expandedInlineScenes = inlineScenes_;
    buildInitialIndex(scene, nullptr, &dirty);
    return;
  }
  if (changed) ++revision_;
}

namespace {

SFVec3f getVec(const X3DNode *n, const char *name) {
  for (const auto &f : n->fields())
    if (f.x3dName == name) {
      FieldRef<SFVec3f> v(*n, f);
      return v ? *v : SFVec3f{0, 0, 0};
    }
  return SFVec3f{0, 0, 0};
}

SFRotation getRot(const X3DNode *n, const char *name) {
  for (const auto &f : n->fields())
    if (f.x3dName == name) {
      FieldRef<SFRotation> v(*n, f);
      return v ? *v : SFRotation{0, 0, 1, 0};
    }
  return SFRotation{0, 0, 1, 0};
}

constexpr std::uint32_t kGeoFrame = kKindGeoLocation | kKindGeoTransform | kKindEspduTransform;

// The local matrix of a kGeoFrame node, with `scale` in place of its field.
Mat4 geoMatrix(const X3DNode *n, std::uint64_t kind, const geo::GeoProjection &projection,
               const SFVec3f &scale) {
  if (kind & kKindGeoLocation) {
    Mat4 frame;
    return geo::tangentFrameOf(*n, geo::fieldOf<SFVec3d>(*n, "geoCoords", {0,0,0}), frame, projection)
               ? frame : Mat4::identity(); // §25.3.3: east/up/south at geoCoords
  }
  if (kind & kKindGeoTransform) {
    // §25.3.10: ordinary Transform fields operate in the geoCenter tangent frame.
    const Mat4 trs = transformMatrix(getVec(n, "translation"), getRot(n, "rotation"),
                                     scale, {0,0,0}, getRot(n, "scaleOrientation"));
    Mat4 placed;
    return geo::transformInTangentFrame(*n, geo::fieldOf<SFVec3d>(*n, "geoCenter", {0,0,0}), trs,
                                        placed, projection)
               ? placed : Mat4::identity();
  }
  // §28.2.3: authored geoCoords place the entity's frame on the globe
  // (as GeoLocation); the Transform fields act within it.
  const SFVec3d coords = geo::fieldOf<SFVec3d>(*n, "geoCoords", {0, 0, 0});
  const Mat4 trs = transformMatrix(getVec(n, "translation"), getRot(n, "rotation"), scale,
                                   getVec(n, "center"), getRot(n, "scaleOrientation"));
  Mat4 frame;
  if ((coords.x != 0 || coords.y != 0 || coords.z != 0) && geo::tangentFrameOf(*n, coords, frame, projection))
    return frame * trs;
  return trs;
}

} // namespace

template <class Node>
static Mat4 fieldMatrix(const X3DNode &n) {
  const auto &node = x3d::core::nodeCast<const Node>(n);
  return transformMatrix(node.getTranslation(), node.getRotation(), node.getScale(),
                         node.getCenter(), node.getScaleOrientation());
}

Mat4 TransformSystem::localMatrix(const X3DNode *n, const geo::GeoProjection &projection) {
  localMatrixCalls_.fetch_add(1, std::memory_order_relaxed);
  if (n && typeid(*n) == typeid(x3d::nodes::Transform)) return fieldMatrix<x3d::nodes::Transform>(*n);
  if (n && typeid(*n) == typeid(x3d::nodes::HAnimJoint)) return fieldMatrix<x3d::nodes::HAnimJoint>(*n);
  const auto kind = nodeKind(n);
  if (kind & kGeoFrame) return geoMatrix(n, kind, projection, getVec(n, "scale"));
  if (kind & kKindCollidable)
    // §37.3.1: translation and rotation place the collidable; no scale.
    return transformMatrix(getVec(n, "translation"), getRot(n, "rotation"), {1, 1, 1},
                           {0, 0, 0}, {0, 0, 1, 0});
  // HAnim joint limits are application hints (§26.3.3).
  return transformMatrix(getVec(n, "translation"), getRot(n, "rotation"),
                         getVec(n, "scale"), getVec(n, "center"),
                         getRot(n, "scaleOrientation"));
}

std::optional<Mat4> TransformSystem::grownMatrix(const X3DNode *n) {
  if (hasNodeKind(n, kGeoFrame) || !zeroScale(n)) return std::nullopt;
  SFVec3f scale = getVec(n, "scale");
  for (float *axis : {&scale.x, &scale.y, &scale.z})
    if (*axis == 0) *axis = 1;
  return transformMatrix(getVec(n, "translation"), getRot(n, "rotation"), scale,
                         getVec(n, "center"), getRot(n, "scaleOrientation"));
}

Mat4 TransformSystem::localRotation(const X3DNode *n, const geo::GeoProjection &projection) {
  const Mat4 rotation = Mat4::rotation(getRot(n, "rotation"));
  const auto kind = nodeKind(n);
  if (!(kind & kGeoFrame)) return rotation;
  Mat4 frame = geoMatrix(n, kind, projection, {1, 1, 1});
  frame.m[12] = frame.m[13] = frame.m[14] = 0.0f;
  return orthonormalizeRotation(frame) ? frame : rotation; // drops the projection's own scale
}

bool TransformSystem::isTransform(const X3DNode *n) { return hasNodeKind(n, kKindTransform); }

void TransformSystem::buildInitialIndex(const Scene &scene, const std::vector<SceneTreeEntry> *tree,
                                        DirtyTracker *rebuilt) {
  inlineScenes_ = scene.expandedInlineScenes;
  world_.clear(); children_.clear(); walked_.clear();
  nearestTransform_.clear(); directChildren_.clear(); refCount_.clear(); listedChildren_.clear();
  roots_.clear(); lifetime_.clear();
  initialEdges_.clear();
  mountedEdges_.clear();
  namedOnly_.clear();
  ++structureRevision_;
  roots_.reserve(scene.rootNodes.size());
  if (tree) {
    initialEdges_.reserve(tree->size());
    nearestTransform_.reserve(tree->size());
    indexTree(*tree);
  } else {
    for (const auto &root : scene.rootNodes)
      if (root) {
        roots_.push_back(root.get());
        walk(root, /*parentNode=*/nullptr, /*parentTransform=*/nullptr, 0, rebuilt);
      }
    walkNamed(rebuilt);
  }
  ++revision_;
}

bool TransformSystem::indexes(const X3DNode *n) const {
  return lifetime_.contains(n) || world_.contains(n) || nearestTransform_.contains(n);
}

bool TransformSystem::editRoots(const Scene &scene, std::span<const SFNode> arrived,
                                const std::unordered_set<const X3DNode *> &departed,
                                std::span<const SFNode> added) {
  if (!initialEdges_.empty()) expandInitialEdges();
  keptBySharing_.clear();
  sharedEdgeRemoved_ = false;
  for (const X3DNode *root : departed) {
    if (const auto references = refCount_.find(root); references != refCount_.end() && references->second > 1)
      return false;
    eraseSubtree(root, nullptr);
  }
  const auto indexed = [&](const auto &nodes) {
    return std::ranges::any_of(nodes, [&](const auto &n) { return lifetime_.contains(&*n); });
  };
  if (indexed(keptBySharing_) || indexed(added) || indexed(arrived)) return false;
  roots_.clear();
  for (const auto &root : scene.rootNodes) roots_.push_back(root.get());
  for (const auto &root : arrived) walk(root, nullptr, nullptr);
  walkNamed(nullptr);
  std::unordered_set<const X3DNode *> fresh;
  for (const auto &node : added) fresh.insert(node.get());
  for (const auto &node : added)
    if (const auto below = directChildren_.find(node.get()); below != directChildren_.end())
      if (std::ranges::any_of(below->second, [&](const auto *child) { return !fresh.contains(child); }))
        return false;
  ++structureRevision_;
  ++revision_;
  return true;
}

const X3DNode *TransformSystem::parentOf(const X3DNode *n) const {
  auto it = world_.find(n);
  return it == world_.end() ? nullptr : it->second.parent;
}

// The transform-bearing node serving a containing node's children: the node
// itself if Transform-bearing, else its nearest ancestor Transform (or null).
const X3DNode *TransformSystem::servingTransformOf(const X3DNode *p) const {
  if (!p) return nullptr;
  if (world_.count(p)) return p;
  auto it = nearestTransform_.find(p);
  return it == nearestTransform_.end() ? nullptr : it->second;
}

void TransformSystem::indexTree(std::span<const SceneTreeEntry> tree) {
  // The captured preorder lets descendants inherit their frame directly.
  struct Frame { const X3DNode *node, *transform; };
  std::vector<Frame> path;
  const X3DNode *source = nullptr;
  auto *edges = &initialEdges_;
  for (const auto &[owner, parent, mount] : tree) {
    const auto *node = owner.get();
    if (source != mount) {
      source = mount;
      edges = mount ? &mountedEdges_[mount] : &initialEdges_;
    }
    edges->push_back({node, parent, owner});
    if (!parent) roots_.push_back(node);
    while (!path.empty() && path.back().node != parent) path.pop_back();
    const auto *ancestor = path.empty() ? servingTransformOf(parent) : path.back().transform;
    if (isTransform(node)) {
      registerEdge(owner, ancestor, /*unique=*/true);
      ancestor = node;
    } else if (ancestor) {
      nearestTransform_.emplace(node, ancestor);
    }
    path.push_back({node, ancestor});
  }
}

// Each mounted forest owns its compact edge list. Only its top-level
// transforms can occur in a surviving transform's children.
void TransformSystem::removeMount(const X3DNode *mount) {
  const auto *ancestor = servingTransformOf(mount);
  if (auto edges = mountedEdges_.find(mount); edges != mountedEdges_.end()) {
    for (const auto &edge : edges->second) {
      if (world_.erase(edge.node)) children_.erase(edge.node);
      else nearestTransform_.erase(edge.node);
    }
    mountedEdges_.erase(edges);
    if (ancestor) {
      auto kids = children_.find(ancestor);
      if (kids != children_.end())
        std::erase_if(kids->second, [&](const auto *n) { return !world_.contains(n); });
    }
  }
  inlineScenes_.erase(inlineScenes_.find(mount));
  ++structureRevision_;
  ++revision_;
}

// Only a child-set diff needs the mutable, all-node adjacency tables.
// Recreate them from the original edges, never from the already edited
// fields. Even an expired child must still be present on the old side.
void TransformSystem::expandInitialEdges() {
  const auto expand = [&](const auto &edges) {
    for (const auto &[node, parent, owner] : edges) {
      walked_.insert(node);
      lifetime_.emplace(node, owner);
      if (parent) directChildren_.try_emplace(parent, 2).first->second.insert(node);
    }
  };
  std::size_t count = initialEdges_.size();
  for (const auto &[_, edges] : mountedEdges_) count += edges.size();
  lifetime_.reserve(count);
  walked_.reserve(count);
  expand(initialEdges_);
  for (const auto &[_, edges] : mountedEdges_) expand(edges);
  mountedEdges_.clear();
  std::vector<InitialEdge>().swap(initialEdges_);
}

// Record a Transform node's edge to `parentTransform`: canonical parent/world
// on the first edge seen, and a children_ entry on every edge so a USE-shared
// node under two parents is reachable via both (worldTransformUnder()).
void TransformSystem::registerEdge(const SFNode &owner, const X3DNode *parentTransform, bool unique) {
  const auto *n = owner.get();
  auto &placement = world_.try_emplace(n, Placement{parentTransform, {}, {}, {}}).first->second;
  placement.lifetime = owner;
  placement.local = localMatrix(n, geoProjection());
  if (placement.parent == parentTransform)
    placement.world = (parentTransform ? worldTransform(parentTransform) : Mat4::identity()) * placement.local;
  if (parentTransform) {
    auto &kids = children_[parentTransform];
    if (unique || std::find(kids.begin(), kids.end(), n) == kids.end()) kids.push_back(n);
  }
}

// A humanoid's lists (§26.3.2) and output fields never supply a spatial parent
// (including after field replacement): the skeleton does. What a sensor names
// gets the sensor's frame only when nothing else places it.
template<class F>
void TransformSystem::forEachSpatialChild(const X3DNode &node, F &&visit) const {
  const bool humanoid = hasNodeKind(&node, kKindHAnimHumanoid);
  const FieldInfo *last = nullptr;
  SceneEdge edge{};
  forEachSceneChild(inlineScenes_, node, [&](const FieldInfo &field, const auto &child) {
    if (std::exchange(last, &field) != &field) edge = sceneEdge(node, field);
    const bool named = edge == SceneEdge::Named;
    if (edge != SceneEdge::Reported && !(named && humanoid)) visit(child, named);
  });
}

// DFS the scene graph over node-typed fields; index Transforms + seed worlds.
// Descent stops at kMaxNestingDepth, like the extractor's walk, so a deep
// graph (Inline chains, embedder-built scenes) cannot exhaust the stack.
void TransformSystem::walk(const std::shared_ptr<X3DNode> &node, const X3DNode *parentNode,
                           const X3DNode *parentTransform, std::size_t depth,
                           DirtyTracker *rebuilt, bool named) {
  const X3DNode *n = node.get();
  const bool first = lifetime_.insert_or_assign(n, node).second;
  if (named) {
    if (first) namedOnly_.insert(n);
  } else if (namedOnly_.erase(n)) {
    sharedEdgeRemoved_ = true; // the scene now places it: rebuild its frame
  }
  const X3DNode *nextParent = parentTransform;
  if (isTransform(n)) {
    registerEdge(node, parentTransform);
    if (first && rebuilt) rebuilt->markDirty(n, DirtyWorldTransform);
    nextParent = n;
  } else if (parentTransform) {
    // Non-Transform node inherits the nearest ancestor Transform; used by
    // worldTransformAny() to compute the world matrix of any node without
    // needing to walk down from roots (which can find a non-Transform path).
    nearestTransform_.try_emplace(n, parentTransform); // first path wins, as world_ does
  }
  // Record the direct-parent edge (all node types) for structural diffing; a
  // USE-shared node reached via several parents counts each distinct edge.
  if ((!parentNode || directChildren_[parentNode].insert(n).second) && !first)
    ++refCount_.try_emplace(n, 1).first->second; // the first reference is implicit
  // Recurse each subtree once: a USE-shared node reachable by many paths must not
  // re-walk its subtree per path (multiplicative explosion / hang). world_ stays the
  // documented per-node (first-path) approximation; the extractor re-accumulates
  // per-path itself, so the render path is unaffected.
  if (depth >= kMaxNestingDepth || !walked_.insert(n).second) return;
  forEachSpatialChild(*n, [&](const std::shared_ptr<X3DNode> &c, bool names) {
    if (names && !named) namedEdges_.push_back({c, n, nextParent, depth + 1});
    else walk(c, n, nextParent, depth + 1, rebuilt, named);
  });
}

// Runs after the walks that place nodes, so a sensor earlier in the document
// cannot supply the frame of a node placed later.
void TransformSystem::walkNamed(DirtyTracker *rebuilt) {
  const auto edges = std::exchange(namedEdges_, {});
  for (const auto &edge : edges)
    walk(edge.node, edge.parent, edge.transform, edge.depth, rebuilt, /*named=*/true);
}

// Recompute world = parentWorld * local for `n`, then recurse its canonical
// child Transforms. A USE-shared node reached via a NON-canonical parent edge
// is left to worldTransformUnder()'s live resolution, so the canonical world
// (first path) is never clobbered by another path.
void TransformSystem::recompute(const X3DNode *n, Placement &placement,
                                const Mat4 &parentWorld, DirtyTracker &dirty, bool localDirty) {
  // Guard shared edges and cycles in the placement we already looked up.
  // A moving parent can reach thousands of descendants in one propagation.
  if (placement.lastPropagation == propagation_) return;
  placement.lastPropagation = propagation_;
  auto live = placement.lifetime.lock();
  if (!live) return; // a dirty ancestor may precede the removing parent's diff
  // DirtyField too: a non-TRS field can still feed the local matrix (a geo
  // node's geoSystem) when the writer's classification did not say so.
  if (localDirty || (dirty.flags(n) & (DirtyLocalTransform | DirtyField))) {
    placement.local = localMatrix(n, geoProjection());
    // Flagged transforms are already logged; this covers the DirtyField case
    // for a node also placed outside this subtree.
    if (!(dirty.flags(n) & DirtyLocalTransform)) moved_.add(revision_ + 1, n);
  }
  placement.world = parentWorld * placement.local;
  dirty.markDirty(n, DirtyWorldTransform);
  auto it = children_.find(n);
  if (it == children_.end()) return;
  for (const X3DNode *c : it->second) {
    auto child = world_.find(c);
    if (child != world_.end() && child->second.parent == n)
      recompute(c, child->second, placement.world, dirty);
  }
}

// Remove one occurrence of `c` from children_[serving] (no-op if absent).
void TransformSystem::removeEdgeChild(const X3DNode *serving, const X3DNode *c) {
  auto it = children_.find(serving);
  if (it == children_.end()) return;
  auto &v = it->second;
  auto p = std::find(v.begin(), v.end(), c);
  if (p != v.end()) v.erase(p);
}

// Drop the parent edge g -> c. Erases c's whole subtree only when no other
// indexed parent still reaches it (USE sharing).
void TransformSystem::dropEdge(const X3DNode *g, const X3DNode *c) {
  auto it = directChildren_.find(g);
  if (it == directChildren_.end() || !it->second.erase(c)) return;
  const X3DNode *serving = servingTransformOf(g);
  if (world_.count(c) && serving) removeEdgeChild(serving, c);
  auto rc = refCount_.find(c);
  if (rc != refCount_.end() && rc->second > 1) {
    --rc->second;
    keptBySharing_.push_back(c);
    return;
  }
  if (rc != refCount_.end()) refCount_.erase(rc);
  eraseSubtree(c, serving);
}

// Erase `c` (already detached from its parent edge) and every descendant edge
// that loses its last reference. `parentServing` is the transform serving c's
// siblings (inherited by non-Transform children).
void TransformSystem::eraseSubtree(const X3DNode *c, const X3DNode *parentServing) {
  // Removed children may already be destroyed. Classification comes from the
  // index, never from a virtual call through a cached raw pointer.
  const X3DNode *serving = world_.count(c) ? c : parentServing;
  auto it = directChildren_.find(c);
  if (it != directChildren_.end()) {
    std::vector<const X3DNode *> kids(it->second.begin(), it->second.end());
    directChildren_.erase(it);
    for (const X3DNode *k : kids) {
      auto rc = refCount_.find(k);
      if (rc != refCount_.end() && rc->second > 1) {
        --rc->second;
        keptBySharing_.push_back(k);
        continue;
      }
      if (rc != refCount_.end()) refCount_.erase(rc);
      if (world_.count(k) && serving) removeEdgeChild(serving, k);
      eraseSubtree(k, serving);
    }
  }
  world_.erase(c); children_.erase(c); lifetime_.erase(c);
  nearestTransform_.erase(c); walked_.erase(c); refCount_.erase(c); namedOnly_.erase(c);
  listedChildren_.erase(c);
}

// Re-walk only the direct children of grouping node `g` whose set changed: new
// children are indexed (their whole subtree), removed children are dropped (if
// no other parent still references them), and unchanged children are left
// untouched. Returns true when the index changed.
bool TransformSystem::reindexChildren(const X3DNode *g, DirtyTracker &dirty) {
  if (!initialEdges_.empty()) expandInitialEdges();
  if (!walked_.count(g)) return false; // g is not part of the indexed graph
  auto live = lifetime_.at(g).lock();
  if (!live) return false; // removed earlier in the same batch of field writes
  auto &listed = listedChildren_[g];
  if (listed.empty())
    if (const auto old = directChildren_.find(g); old != directChildren_.end())
      for (const X3DNode *c : old->second) listed.push_back({c, lifetime_.at(c)});
  // A new child can stand at the address of a destroyed one.
  std::vector<const X3DNode *> before, removed;
  before.reserve(listed.size());
  for (const auto &[c, lifetime] : listed) {
    if (lifetime.expired()) removed.push_back(c);
    before.push_back(lifetime.expired() ? nullptr : c);
  }
  std::vector<const X3DNode *> now;
  now.reserve(listed.size() + 1);
  forEachSpatialChild(*g, [&](const SFNode &c, bool) { now.push_back(c.get()); });
  const auto diff = diffNodeLists(before, now);
  removed.insert(removed.end(), diff.left.begin(), diff.left.end());
  if (removed.empty() && diff.joined.empty()) return false;

  std::vector<std::pair<SFNode, bool>> added;
  listed.clear();
  forEachSpatialChild(*g, [&](const SFNode &c, bool names) {
    if (added.size() < diff.joined.size() && diff.joined[added.size()] == listed.size())
      added.emplace_back(c, names);
    listed.push_back({c.get(), c});
  });

  const X3DNode *serving = servingTransformOf(g);
  for (const X3DNode *c : removed) dropEdge(g, c);
  const bool named = namedOnly_.contains(g);
  for (const auto &[c, names] : added) {
    walk(c, g, serving, 0, nullptr, named || names);
    dirty.markDirty(c.get(), DirtyWorldTransform);
  }
  walkNamed(nullptr);
  return true;
}

} // namespace x3d::runtime
