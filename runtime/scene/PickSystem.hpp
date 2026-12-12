// Ray picking: world-space AABB broad phase and local-space geometry tests.
// Accumulate transforms per path so shared nodes retain each placement.
#ifndef X3D_RUNTIME_PICK_SYSTEM_HPP
#define X3D_RUNTIME_PICK_SYSTEM_HPP

#include "FieldRead.hpp"
#include "AvatarSweep.hpp"
#include "Billboard.hpp"      // billboardLocalMatrix (§23.4.1)
#include "BoundsSystem.hpp"
#include "RecursionLimits.hpp" // kMaxNestingDepth (walk DoS guard)
#include "Vec3.hpp"
#include "GeometryBounds.hpp" // geombounds::getField/getNode/hasField, localGeometryBounds
#include "LODSelection.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "Intersect.hpp"
#include "Mat4.hpp"
#include "MeshBuilder.hpp" // extract::buildLocalMesh
#include "Ray.hpp"
#include "RenderItem.hpp"  // extract::PathKey (root→hit node chain)
#include "RenderedTextureScope.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include "x3d/nodes/Layer.hpp"
#include "X3DScene.hpp"

#include <unordered_map>
#include <algorithm>
#include <any>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

// §35 layer selection for one pick. By default a pick tests every layer that is
// listed in LayerSet.order and pickable, visible or not (§35.4.2). `restrict` limits
// it to `layer` (null = layer 0): a layered host tests each layer with that
// layer's own camera ray, topmost first.
struct PickLayer {
  bool restrict = false;
  const X3DNode *layer = nullptr;
};

struct PickResult {
  bool hit = false;
  // The layer the hit belongs to (null = layer 0).
  const X3DNode *layer = nullptr;
  X3DNode *node = nullptr;
  SFVec3f point{0,0,0};
  float distance = 0.0f;
  // Root-to-hit path, world-space normal and texture coordinate at the hit.
  // Analytic primitives use §13 parameterization; meshes use barycentric interpolation.
  extract::PathKey path;
  SFVec3f normal{0,0,0};
  SFVec2f texCoord{0,0};
  // True if the pick walk hit maxVisits and stopped early — the result is a
  // partial best-so-far over a pathologically wide (acyclic "doubling DAG") scene.
  bool budgetExceeded = false;
  X3DNode *geometry = nullptr;
  // Triangle ordinal and weights in index-buffer order. Analytic and proxy
  // surfaces have no triangle.
  std::uint32_t triangleIndex = UINT32_MAX;
  SFVec3f barycentric{0,0,0};
};

// Narrow-phase result: entry parameter t plus the local-frame surface normal
// and the surface texture coordinate at the hit. The caller transforms the
// normal to world (inverse-transpose of the node's world matrix); texCoord is a
// surface attribute and is not spatially transformed.
struct NarrowHit {
  float t = 0.0f;
  SFVec3f normal{0,0,0}; // local frame
  SFVec2f texCoord{0,0};
  std::uint32_t triangleIndex = UINT32_MAX;
  SFVec3f barycentric{0,0,0};
};

class PickSystem {
public:
  using NurbsWeightMode = extract::nurbs::NurbsWeightMode;
  explicit PickSystem(std::shared_ptr<const geo::GeoProjection> projection = {},
                      NurbsWeightMode mode = NurbsWeightMode::Premultiplied)
      : geoProjection_(projection ? std::move(projection) : geo::builtinProjectionOwner()),
        nurbsWeightMode_(mode) {}

  NurbsWeightMode nurbsWeightMode() const { return nurbsWeightMode_; }
  void setForcedLodLevels(const ForcedLodLevels *levels) { forcedLodLevels_ = levels; }

  const geo::GeoProjection &geoProjection() const { return *geoProjection_; }

  void build(const Scene &scene) {
    roots_.clear();
    for (const auto &r : scene.rootNodes) if (r) roots_.push_back(r.get());
    refreshInlineScenes(scene);
  }

  void refreshInlineScenes(const Scene &scene) {
    inlineScenes_ = scene.expandedInlineScenes;
    meshCache_.clear();
    indexValid_ = false;
  }

  // ≤ (cached) graph walks: reflective node visits during the last index
  // (re)enumeration. On an unchanged scene with a live TransformSystem this is
  // zero — the whole-graph walk has amortized away. Test hook.
  std::uint64_t lastIndexVisits() const { return lastIndexVisits_; }
  // Placements broadphase-tested during the last pick. O(candidate leaves).
  std::uint64_t lastCandidateTests() const { return lastCandidateTests_; }

  // The bound viewer pose threaded in by the caller (X3DExecutionContext::
  // pick) so Billboard nodes orient view-facing during the pick-path world
  // accumulation, matching the extractor's per-path billboard rotation. The
  // default camera is inert for non-billboard scenes; a scene with a Billboard
  // must pass the live viewer pose for the ray to resolve against the rotated
  // geometry.
  //
  // The pick runs over a PickSystem-owned, lazily maintained index of
  // geometry-bearing placements (one per path — DEF/USE instances each keep their
  // own entry + world AABB). It is rebuilt only when `ts`'s revision changes (a
  // structural re-index or a transform re-accumulation) or `maxVisits` changes;
  // its world AABBs are refit only when the BoundsSystem revision changes.
  // Billboard-affected placements are view-dependent, so they live in a separate
  // list recomputed from the path on every pick. Pass `ts` to enable the cache;
  // with `ts == nullptr` the index is rebuilt every call, with no lifetime coupling.
  PickResult pickClosest(const Ray &worldRay, const BoundsSystem &bounds,
                         const SFVec3f &cameraPos = {0, 0, 0},
                         const SFVec3f &cameraUp = {0, 1, 0},
                         std::size_t maxVisits = kMaxGraphWalkVisits,
                         const TransformSystem *ts = nullptr,
                         PickLayer layerSelect = {},
                         const layout::FrameSource *frames = nullptr) const {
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
        });
    return best;
  }

  // Visit the nearest surface of each candidate placement. The visitor returns
  // the remaining distance limit (infinity to count every hit). Borrow the
  // indexed path separately so rejected hits and sizing calls need no copy.
  // Returns true if the placement walk ran out of visits.
  template<class Visit>
  bool visitHits(const Ray &worldRay, const BoundsSystem &bounds,
                 const SFVec3f &cameraPos, const SFVec3f &cameraUp, std::size_t maxVisits,
                 const TransformSystem *ts, PickLayer layerSelect,
                 const layout::FrameSource *frames, Visit visit) const {
    const std::uint64_t trev = ts ? ts->revision() : 0;
    const std::uint64_t srev = ts ? ts->structureRevision() : 0;
    lastIndexVisits_ = 0;
    lastCandidateTests_ = 0;
    // Only a hierarchy change needs a new walk. An animated transform keeps
    // every cached path; refitting its matrices costs a fraction of a walk,
    // which matters when something moves on every frame a pointer is present.
    const bool needRebuild = !indexValid_ || !ts || srev != cachedStructureRev_ ||
                             maxVisits != cachedMaxVisits_;
    if (needRebuild) {
      meshCache_.clear();
      rebuildIndex(bounds, maxVisits);
      cachedTransformRev_ = trev;
      cachedStructureRev_ = srev;
      cachedBoundsRev_ = bounds.revision();
      cachedMaxVisits_ = maxVisits;
      indexValid_ = true;
    } else if (trev != cachedTransformRev_) {
      const bool boundsChanged = bounds.revision() != cachedBoundsRev_;
      if (boundsChanged) meshCache_.clear();
      refitWorld(bounds, boundsChanged, *ts);
      cachedTransformRev_ = trev;
      cachedBoundsRev_ = bounds.revision();
    } else if (bounds.revision() != cachedBoundsRev_) {
      meshCache_.clear();
      refitAabbs(bounds);
      cachedBoundsRev_ = bounds.revision();
    }

    // An entry distance is a lower bound. Keep equal-distance candidates
    // so the closest query can break ties by DFS order.
    const float dirLen = std::sqrt(worldRay.direction.x * worldRay.direction.x +
                                   worldRay.direction.y * worldRay.direction.y +
                                   worldRay.direction.z * worldRay.direction.z);
    struct Candidate { float entry; std::size_t order; const Placement *p; Mat4 wm; Aabb wb; };
    std::vector<Candidate> candidates;
    auto entryOf = [&](const Aabb &box) -> std::optional<float> {
      auto t = rayAabb(worldRay, box);
      if (!t) return std::nullopt;
      const SFVec3f &o = worldRay.origin;
      const bool inside = o.x >= box.min.x && o.x <= box.max.x && o.y >= box.min.y &&
                          o.y <= box.max.y && o.z >= box.min.z && o.z <= box.max.z;
      return inside ? 0.0f : *t * dirLen;
    };
    for (const Placement &p : statics_)
      if (auto e = entryOf(p.aabb)) candidates.push_back({*e, p.order, &p, p.worldM, p.aabb});
    for (const Placement &p : billboards_) {
      const Mat4 wm = liveWorldM(p.path, cameraPos, cameraUp, frames);
      Aabb local;
      if (isParticles(p.node)) {
        const auto mesh = particleSource_ ? particleSource_(p.node) : nullptr;
        if (!mesh) continue;
        for (const SFVec3f &v : mesh->positions) local.expand(v);
      } else {
        local = bounds.localBounds(p.node);
      }
      const Aabb wb = local.transformed(wm);
      if (auto e = entryOf(wb)) candidates.push_back({*e, p.order, &p, wm, wb});
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
      return a.entry != b.entry ? a.entry < b.entry : a.order < b.order;
    });
    // §35.4.2: listed, pickable layers take part, also while not visible
    // (Layer.pickable stays live).
    const X3DNode *layerSet = layering::rootLayerSet(roots_);
    std::unordered_map<const X3DNode *, bool> layerAllowed;
    auto allowed = [&](const extract::PathKey &path) {
      const X3DNode *layer = layering::layerOfPath(path);
      if (layerSelect.restrict && layer != layerSelect.layer) return false;
      if (!layerSet) return true;
      auto it = layerAllowed.find(layer);
      if (it == layerAllowed.end())
        it = layerAllowed.emplace(layer, layering::listed(layerSet, layer) &&
                                             layering::pickable(layer)).first;
      return it->second;
    };
    float limit = std::numeric_limits<float>::infinity();
    for (const Candidate &c : candidates) {
      if (c.entry > limit) break;
      if (!allowed(c.p->path)) continue;
      ++lastCandidateTests_;
      PickResult hit;
      evaluate(worldRay, c.p->node, c.wm, c.wb, c.p->path, cameraPos, cameraUp, hit, frames);
      if (hit.hit) {
        hit.layer = layering::layerOfPath(c.p->path);
        limit = visit(std::move(hit), c.p->path, c.order);
      }
    }
    return budgetTripped_;
  }

  /// The world frame of a path's last node as the pick sees it: ancestor
  /// transforms, Billboard rotations and §36 layout frames for this viewer.
  Mat4 liveWorld(const extract::PathKey &path, const SFVec3f &cameraPos,
                 const SFVec3f &cameraUp, const layout::FrameSource *frames) const {
    return liveWorldM(path, cameraPos, cameraUp, frames);
  }

  /// Forget tessellated pick meshes (a geometry or its Coordinate/Normal/...
  /// was written). The context calls this from its field-write path.
  void invalidateMeshes() const { meshCache_.clear(); }

  /**
   * @brief Source of the current particle surface of a §40 ParticleSystem in
   *        its local frame (null when none is pickable). Without a source,
   *        particle systems do not pick.
   */
  using ParticleSource = std::function<std::shared_ptr<const extract::MeshData>(const X3DNode *)>;
  void setParticleSource(ParticleSource source) { particleSource_ = std::move(source); }
  /// The current pickable particle surface of `system` (null when none).
  std::shared_ptr<const extract::MeshData> particleMesh(const X3DNode *system) const {
    return particleSource_ ? particleSource_(system) : nullptr;
  }

  // Accumulated world transform at `target` (product of ancestor Transform local
  // matrices). Identity if not found. Used for camera pose in viewMatrix.
  Mat4 worldOf(const X3DNode *target,
               std::vector<const X3DNode *> *ancestors = nullptr) const {
    Mat4 out = Mat4::identity();
    if (ancestors) ancestors->clear();
    // Memoize fully-explored subtrees so a wide (acyclic "doubling") DAG is
    // searched in O(nodes), not O(paths). worldOf returns the first-found
    // placement, so pruning already-explored subtrees never changes the result.
    std::unordered_set<const X3DNode *> visited;
    bool incomplete = false;
    for (X3DNode *r : roots_)
      if (worldOfRec(r, Mat4::identity(), target, out, visited, incomplete, 0, ancestors)) break;
    return out;
  }

  /// Avatar collision query (ISO 19775-1 §23.4.2): the closest hit of a world
  /// ray within `maxDist` against the geometry the avatar collides with. Unlike
  /// picking it follows the Collision rules: a Collision with enabled FALSE
  /// removes its whole subtree (nested Collision nodes included); a Collision
  /// with a proxy collides through the proxy only, never its children; a Switch
  /// contributes only its chosen child; an LOD collides with its first (most
  /// detailed) level. Billboards are treated as plain groups. When `groups` is
  /// given it receives the enabled Collision nodes enclosing the hit, outermost
  /// first, so the caller can fire their isActive/collideTime. A supplied
  /// layer restricts traversal, with nullptr selecting the implicit layer.
  PickResult castCollidable(const Ray &worldRay, float maxDist,
                            std::vector<X3DNode *> *groups = nullptr,
                            std::size_t maxVisits = kMaxGraphWalkVisits,
                            std::optional<const X3DNode *> layer = std::nullopt,
                            const AvatarSweep *sweep = nullptr) const {
    PickResult best;
    std::vector<X3DNode *> enclosing, bestGroups;
    std::vector<const X3DNode *> path;
    WalkBudget budget(maxVisits);
    const auto visit = [&](const X3DNode *root) {
      collideWalk(root, Mat4::identity(), worldRay, maxDist, path, enclosing, budget,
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

  /// Local-frame narrow phase for one geometry node, as picking uses it: the
  /// entry parameter along `local` (which keeps the world ray's parameter when
  /// the direction is transformed without renormalizing), or nullopt.
  static std::optional<float> intersectGeometry(const X3DNode *geom,
                                                const geo::GeoProjection &projection,
                                                const Ray &local,
                                                NurbsWeightMode mode = NurbsWeightMode::Premultiplied) {
    auto h = narrowPhase(geom, projection, local, mode);
    if (!h) return std::nullopt;
    return h->t;
  }

  /// The same narrow phase, with the local-frame surface normal and the
  /// surface texture coordinate at the hit (see NarrowHit).
  static std::optional<NarrowHit> intersectGeometryHit(const X3DNode *geom,
                                                       const geo::GeoProjection &projection,
                                                       const Ray &local,
                                                       NurbsWeightMode mode = NurbsWeightMode::Premultiplied) {
    return narrowPhase(geom, projection, local, mode);
  }

private:
  static bool isSplats(const X3DNode *n) {
    return dynamic_cast<const x3d::nodes::GaussianSplats *>(n) != nullptr;
  }
  // GaussianSplats and §41 volume data nodes are their own placements (no
  // Shape); a volume picks against the box of its dimensions.
  static bool isParticles(const X3DNode *n) {
    return dynamic_cast<const x3d::nodes::ParticleSystem *>(n) != nullptr;
  }
  static bool isSelfPlaced(const X3DNode *n) {
    return isSplats(n) || dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(n) != nullptr;
  }

  // Triangle-bearing types supported by extract::buildLocalMesh.
  static bool isMeshType(const std::string &t) {
    return t == "IndexedFaceSet" || t == "IndexedTriangleSet" || t == "TriangleSet"
        || t == "TriangleStripSet" || t == "TriangleFanSet"
        || t == "IndexedTriangleStripSet" || t == "IndexedTriangleFanSet"
        || t == "NurbsTrimmedSurface";
  }

  // ISO/IEC 19775-1 §13 texture coordinates at the analytic primitive's local hit point.
  static constexpr float kPi = 3.14159265358979323846f;

  // Longitude → s for the body-of-revolution surfaces (Sphere/Cone/Cylinder
  // sides). Seam at X=0, Z<0 (the back) → s=0/1; front (+Z) → s=0.5; +X → 0.75;
  // -X → 0.25 (the canonical VRML/X3D convention annotated in §13).
  static float lonToS(float x, float z) { return std::atan2(x, z) / (2.0f * kPi) + 0.5f; }

  // Sphere (§13.3.7): seam at X=0, Z<0; wraps CCW viewed from +Y.
  static SFVec2f sphereTexCoord(const SFVec3f &p, float r) {
    const float s = lonToS(p.x, p.z);
    const float yc = (r > 0.0f) ? std::clamp(p.y / r, -1.0f, 1.0f) : 0.0f;
    const float t = std::asin(yc) / kPi + 0.5f;
    return SFVec2f{s, t};
  }

  // Box (§13.3.1): six faces, each a full [0,1]² unit square. Face is the
  // dominant axis of P normalized by half-extents.
  static SFVec2f boxTexCoord(const SFVec3f &p, const SFVec3f &half, SFVec3f &n) {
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

  using MeshCache = std::unordered_map<const X3DNode *, std::shared_ptr<const extract::MeshData>>;
  // `cache`, when given, keeps tessellated meshes between picks: a pointer
  // resting on a large IndexedFaceSet otherwise rebuilds it every frame.
  // The nearest triangle of a mesh: face normal and interpolated texcoord.
  static std::optional<NarrowHit> rayMesh(const extract::MeshData &mesh, const Ray &local) {
    if (mesh.topology != extract::Topology::Triangles) return std::nullopt;
    NarrowHit hit;
    bool found = false;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      const std::uint32_t ia = mesh.indices[i], ib = mesh.indices[i+1], ic = mesh.indices[i+2];
      const auto &a = mesh.positions[ia];
      const auto &b = mesh.positions[ib];
      const auto &c = mesh.positions[ic];
      float u, v;
      auto h = rayTriangleBary(local, a, b, c, u, v);
      if (h && (!found || *h < hit.t)) {
        found = true;
        hit.t = *h;
        const float w = 1.0f - u - v; // weight of a
        hit.triangleIndex = static_cast<std::uint32_t>(i / 3);
        hit.barycentric = {w, u, v};
        hit.normal = extract::mesh_detail::faceNormal(a, b, c);
        // Barycentric-interpolate vertex texcoords; (0,0) if none authored.
        if (mesh.texcoords.size() > ia && mesh.texcoords.size() > ib && mesh.texcoords.size() > ic) {
          const auto &ta = mesh.texcoords[ia];
          const auto &tb = mesh.texcoords[ib];
          const auto &tc = mesh.texcoords[ic];
          hit.texCoord = SFVec2f{w*ta.x + u*tb.x + v*tc.x, w*ta.y + u*tb.y + v*tc.y};
        } else {
          hit.texCoord = SFVec2f{0,0};
        }
      }
    }
    if (found) return hit;
    return std::nullopt;
  }

  static std::optional<NarrowHit> narrowPhase(const X3DNode *geom,
                                             const geo::GeoProjection &projection,
                                             const Ray &local, NurbsWeightMode mode,
                                             MeshCache *cache = nullptr) {
    NarrowHit hit;
    const std::string t = geom->nodeTypeName();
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
        hit.t = *hh;
        const SFVec3f p = local.pointAt(*hh);
        const float halfH = h * 0.5f;
        if (bottom && std::fabs(p.y - (-halfH)) < 1e-4f && (p.x*p.x + p.z*p.z) <= r*r + 1e-4f) {
          // Bottom cap (§13.3.2): right-side-up toward -Z; +x→+s, +z→+t.
          hit.normal = {0,-1,0};
          hit.texCoord = SFVec2f{p.x/(2*r) + 0.5f, p.z/(2*r) + 0.5f};
        } else {
          // Lateral surface (§13.3.2).
          // Local normal of a Y-axis cone: radial xz component, plus +Y from slope.
          const float rad = std::sqrt(p.x*p.x + p.z*p.z);
          const float k = (h > 0) ? r / h : 0.0f; // slope
          SFVec3f nrm{0, 1, 0};
          if (rad > 1e-6f) { nrm = {p.x/rad, k, p.z/rad}; }
          const float nl = std::sqrt(nrm.x*nrm.x + nrm.y*nrm.y + nrm.z*nrm.z);
          if (nl > 1e-12f) nrm = {nrm.x/nl, nrm.y/nl, nrm.z/nl};
          hit.normal = nrm;
          const float s = lonToS(p.x, p.z);
          const float tc = (h > 0) ? (halfH - p.y) / h : 0.0f;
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
        hit.t = *hh;
        const SFVec3f p = local.pointAt(*hh);
        const float halfH = h * 0.5f;
        if (std::fabs(p.y - halfH) < 1e-4f && (p.x*p.x + p.z*p.z) <= r*r + 1e-4f) {
          // Top cap (§13.3.3): right-side-up toward +Z; +x→+s, -z→+t.
          hit.normal = {0,1,0};
          hit.texCoord = SFVec2f{p.x/(2*r) + 0.5f, -p.z/(2*r) + 0.5f};
        } else if (std::fabs(p.y - (-halfH)) < 1e-4f && (p.x*p.x + p.z*p.z) <= r*r + 1e-4f) {
          // Bottom cap (§13.3.3): right-side-up toward -Z; +x→+s, +z→+t.
          hit.normal = {0,-1,0};
          hit.texCoord = SFVec2f{p.x/(2*r) + 0.5f, p.z/(2*r) + 0.5f};
        } else {
          // Lateral surface (§13.3.3): radial normal; seam at X=0,Z<0.
          const float rad = std::sqrt(p.x*p.x + p.z*p.z);
          SFVec3f nrm = (rad > 1e-6f) ? SFVec3f{p.x/rad, 0, p.z/rad} : SFVec3f{1,0,0};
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
      // The nearest one-sigma splat ellipsoid (extract::raySplat).
      std::shared_ptr<const extract::MeshData> held;
      if (cache) {
        auto &slot = (*cache)[geom];
        if (!slot) slot = std::make_shared<const extract::MeshData>(extract::buildLocalMesh(geom, projection));
        held = slot;
      } else {
        held = std::make_shared<const extract::MeshData>(extract::buildLocalMesh(geom, projection));
      }
      if (!held->splats) return std::nullopt;
      bool found = false;
      for (std::size_t i = 0; i < held->splats->count(); ++i)
        if (auto h = extract::raySplat(*held->splats, i, held->positions[i], local.origin,
                                       local.direction);
            h && (!found || h->first < hit.t)) {
          found = true;
          hit.t = h->first;
          hit.normal = h->second;
        }
      if (!found) return std::nullopt;
      return hit;
    }
    if (isMeshType(t)) {
      auto build = [&] {
        extract::MeshBuildOptions options;
        options.nurbsWeightMode = mode;
        return std::make_shared<const extract::MeshData>(extract::buildLocalMesh(geom, projection, options));
      };
      std::shared_ptr<const extract::MeshData> held;
      if (cache) {
        auto &slot = (*cache)[geom];
        if (!slot) slot = build();
        held = slot;
      } else {
        held = build();
      }
      const extract::MeshData &mesh = *held;
      // Use triangles when available; otherwise fall back to the geometry AABB.
      if (!mesh.indices.empty()) return rayMesh(mesh, local);
      if (t == "NurbsTrimmedSurface") return std::nullopt;
    }
    // Long-tail / AABB-proxy fallback (exact for Box). Best-effort normal from
    // the AABB face the local hit lands on; texcoord (0,0). For Box this yields
    // the spec §13.3.1 per-face parameterization (size = full extents).
    const Aabb bb = localGeometryBounds(geom, projection);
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

  // Lazily-maintained index entry: one per geometry-bearing placement (per path).
  struct Placement {
    extract::PathKey path; // root→geometry-bearing node chain
    X3DNode *node = nullptr;
    Mat4 worldM;           // valid for a non-billboard entry (cached)
    Aabb aabb;             // valid for a non-billboard entry (cached)
    std::size_t order = 0; // global DFS order (tie-break parity with the walk)
  };

  // Record geometry placements in DFS order. Billboard descendants are kept
  // separately and recomputed from the live camera pose for each pick.
  // Bound traversal by node visits and nesting depth; reject cycles.
  void enumerate(const X3DNode *n, const Mat4 &worldM, bool billboardSeen,
                 const BoundsSystem &bounds, extract::PathKey &path,
                 WalkBudget &budget) const {
    if (!budget.spend()) return;
    ++lastIndexVisits_;
    if (path.size() >= kMaxNestingDepth) return;
    for (const X3DNode *ancestor : path)
      if (ancestor == n) return; // n is its own ancestor: containment cycle.
    path.push_back(n);
    const Mat4 childM =
        TransformSystem::isTransform(n) ? worldM * TransformSystem::localMatrix(n, geoProjection()) : worldM;
    // Billboard and §36 layout frames depend on the viewer: their placements are
    // re-resolved on every pick.
    const bool childBillboard = billboardSeen ||
        dynamic_cast<const x3d::nodes::Billboard *>(n) != nullptr || layout::isLayoutFrame(n);
    // X3D 4.1 GaussianSplats (pointerEvents is read per pick, in evaluate())
    // and §41 volume data nodes are their own placements.
    if (isParticles(n)) {
      // §40: particles move every tick, so a particle system is re-resolved
      // on every pick against its current surface.
      Placement p;
      p.path = path;
      p.node = const_cast<X3DNode *>(n);
      p.order = orderCounter_++;
      billboards_.push_back(std::move(p));
    } else if (isSelfPlaced(n) || geombounds::hasField(*n, "geometry")) {
      if (isSelfPlaced(n) || geombounds::sfGeometry(*n)) {
        Placement p;
        p.path = path;
        p.node = const_cast<X3DNode *>(n);
        p.order = orderCounter_++;
        if (childBillboard) {
          billboards_.push_back(std::move(p));
        } else {
          // The walk resolves a geometry-bearing node's own world frame with the
          // accumulated world (not its own TRS) — mirror that exactly.
          p.worldM = worldM;
          p.aabb = bounds.localBounds(n).transformed(worldM);
          statics_.push_back(std::move(p));
        }
      }
    }
    forEachChild(n, [&](const X3DNode *c) {
      enumerate(c, childM, childBillboard, bounds, path, budget);
    });
    path.pop_back();
  }

  // Accumulate the world matrix at a placement's node from its path, applying each
  // ancestor transform and (view-dependently) each Billboard rotation with the
  // live camera pose. The final element is the geometry-bearing node itself,
  // whose own TRS the walk never folds into its geometry.
  Mat4 liveWorldM(const extract::PathKey &path, const SFVec3f &cameraPos,
                  const SFVec3f &cameraUp, const layout::FrameSource *frames = nullptr) const {
    // §36 layout frames need the camera of the path's layer and the surface.
    std::optional<layout::FrameWalker> walker;
    if (std::any_of(path.begin(), path.end(), [](const X3DNode *n) { return layout::isLayoutFrame(n); })) {
      const X3DNode *layer = layering::layerOfPath(path);
      walker.emplace(frames && frames->camera ? frames->camera(layer) : extract::CameraDesc{},
                     frames ? frames->surface : layout::Surface{});
    }
    Mat4 m = Mat4::identity();
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
      const X3DNode *n = path[i];
      if (TransformSystem::isTransform(n)) m = m * TransformSystem::localMatrix(n, geoProjection());
      if (dynamic_cast<const x3d::nodes::Billboard *>(n) != nullptr) {
        const SFVec3f axis = geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0});
        m = m * billboardLocalMatrix(m, cameraPos, cameraUp, axis);
      }
      if (walker) m = walker->enter(*n, m, path[i + 1]);
    }
    // A Shape with ScreenFontStyle text sets its own geometry's frame.
    if (walker && !path.empty() && layout::isScreenText(*path.back()))
      m = walker->enter(*path.back(), m);
    return m;
  }

  // §10.4.3/§23.4.3: picking follows the active transformation path (ADR-0034).
  // Check live selection so Switch and camera-driven LOD changes do not require
  // rebuilding the geometry-placement index. Only an LOD needs the world frame
  // (its distance is measured in its own frame, through §36 layout frames as
  // ViewDependentSystem does), so the walk accumulates matrices only up to the
  // last LOD on the path and reads children by reference.
  bool pathActive(const extract::PathKey &path, const SFVec3f &cameraPos,
                  const SFVec3f &cameraUp, const layout::FrameSource *frames = nullptr) const {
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
        const int selected = forcedLodLevels_ && lod->getForceTransitions()
            ? activeLodChildIndex(*lod, world, cameraPos, forcedLodLevels_,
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

  // Broad-phase (cached/live world AABB) + narrow-phase one placement.
  void evaluate(const Ray &worldRay, X3DNode *shape, const Mat4 &worldM,
                const Aabb &worldAabb, const extract::PathKey &path,
                const SFVec3f &cameraPos, const SFVec3f &cameraUp,
                PickResult &hit,
                const layout::FrameSource *frames = nullptr) const {
    // The ray/AABB test is the cheap reject; the path checks walk the whole
    // ancestor chain. Every test must pass, so their order changes nothing but
    // cost (a CAVE pointer picks thousands of placements every frame).
    if (!rayAabb(worldRay, worldAabb)) return;
    if (!pathActive(path, cameraPos, cameraUp, frames)) return;
    // Layer.pickable is inputOutput: inspect the retained path on every pick so
    // toggling it takes effect without invalidating the geometry placement cache.
    for (const X3DNode *n : path)
      if (dynamic_cast<const x3d::nodes::Layer *>(n) != nullptr &&
          !geombounds::getField<bool>(*n, "pickable", true))
        return;
    std::shared_ptr<X3DNode> geom;
    std::optional<NarrowHit> particleHit;
    if (isParticles(shape)) {
      const auto mesh = particleSource_ ? particleSource_(shape) : nullptr;
      if (!mesh) return;
      const Mat4 toLocal = worldM.inverse();
      particleHit = rayMesh(*mesh, Ray{toLocal.transformPoint(worldRay.origin),
                                      toLocal.transformDirection(worldRay.direction)});
      if (!particleHit) return;
    } else if (isSelfPlaced(shape)) {
      if (isSplats(shape) && !geombounds::getField<bool>(*shape, "pointerEvents", true)) return;
      geom = std::shared_ptr<X3DNode>(std::shared_ptr<X3DNode>{}, shape); // non-owning
    } else {
      geom = geombounds::sfGeometry(*shape);
    }
    if (!geom && !particleHit) return;
    Mat4 inv = worldM.inverse();
    Ray local{inv.transformPoint(worldRay.origin), inv.transformDirection(worldRay.direction)};
    auto h = particleHit ? particleHit : narrowPhase(geom.get(), geoProjection(), local, nurbsWeightMode_, &meshCache_);
    if (!h) return;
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

  void rebuildIndex(const BoundsSystem &bounds, std::size_t maxVisits) const {
    statics_.clear();
    billboards_.clear();
    orderCounter_ = 0;
    lastIndexVisits_ = 0;
    WalkBudget budget(maxVisits);
    extract::PathKey path;
    for (X3DNode *r : roots_)
      enumerate(r, Mat4::identity(), false, bounds, path, budget);
    budgetTripped_ = budget.tripped;
  }

  // Recompute each cached placement's world matrix along its stored path, the
  // way enumerate() accumulated it (ancestors only, never the node's own TRS),
  // from the TransformSystem's cached local matrices (refreshed by propagate,
  // which is also when the transform revision moves). Only placements whose
  // matrix changed, or all when bounds changed, get a new world AABB:
  // localBounds can be costly for large meshes.
  void refitWorld(const BoundsSystem &bounds, bool boundsChanged,
                  const TransformSystem &ts) const {
    for (Placement &p : statics_) {
      Mat4 m = Mat4::identity();
      for (std::size_t i = 0; i + 1 < p.path.size(); ++i) {
        const X3DNode *n = p.path[i];
        if (!TransformSystem::isTransform(n)) continue;
        if (const Mat4 *cached = ts.cachedLocal(n)) m = m * *cached;
        else m = m * TransformSystem::localMatrix(n, geoProjection());
      }
      if (!boundsChanged && m.m == p.worldM.m) continue;
      p.worldM = m;
      p.aabb = bounds.localBounds(p.node).transformed(m);
    }
  }

  void refitAabbs(const BoundsSystem &bounds) const {
    for (Placement &p : statics_)
      p.aabb = bounds.localBounds(p.node).transformed(p.worldM);
  }

  // Transpose the world-to-local linear transform for world-space normals.
  static Mat4 transposeLinear(const Mat4 &inv) {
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
  bool worldOfRec(const X3DNode *n, const Mat4 &worldM, const X3DNode *target,
                  Mat4 &out, std::unordered_set<const X3DNode *> &visited,
                  bool &incomplete, std::size_t depth = 0,
                  std::vector<const X3DNode *> *ancestors = nullptr) const {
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
    forEachChild(n, [&](const X3DNode *c) {
      if (!found && worldOfRec(c, here, target, out, visited, childIncomplete, depth + 1, ancestors))
        found = true;
    });
    if (found) {
      if (ancestors) ancestors->push_back(n); // the found path, target's parent first
      return true;
    }
    if (childIncomplete) incomplete = true; // truncated -> do not memoize n
    else visited.insert(n);                 // fully explored, target absent -> memoize
    return false;
  }

  static bool isLineOrPointGeometry(const std::string &t) {
    return t == "IndexedLineSet" || t == "LineSet" || t == "PointSet" || t == "Polyline2D" ||
           t == "Polypoint2D" || t == "Arc2D" || t == "Circle2D" || t == "NurbsCurve";
  }

  struct CollisionSurfaceHit {
    SFVec3f point;
    float distance;
    SFVec3f normal{};
    SFVec2f texCoord{};
  };

  std::optional<CollisionSurfaceHit> measureAvatarSurface(
      const X3DNode &node, const Mat4 &world, const Ray &ray, const AvatarSweep *sweep) const {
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
      const auto hit = rayMesh(*mesh, local);
      return hit && hit->t >= 0.0f ? std::optional{measureRay(*hit, local, *inverse)} : std::nullopt;
    }

    const auto geometry = geombounds::sfGeometry(node);
    const auto *geom = geometry.get();
    // A volume is placed directly and exposes its box for avatar collision.
    if (!geom && dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&node)) geom = &node;
    if (!geom || isLineOrPointGeometry(geom->nodeTypeName())) return std::nullopt;
    if (sweep) return measureSweep(sweepGeometry(*sweep, *geom, world));
    const auto inverse = world.tryInverse();
    if (!inverse) return std::nullopt;
    const Ray local{inverse->transformPoint(ray.origin), inverse->transformDirection(ray.direction)};
    const auto hit = narrowPhase(geom, geoProjection(), local, nurbsWeightMode_);
    return hit && hit->t >= 0.0f ? std::optional{measureRay(*hit, local, *inverse)} : std::nullopt;
  }

  std::optional<AvatarSurfaceHit> sweepGeometry(const AvatarSweep &sweep,
                                                const X3DNode &geometry,
                                                const Mat4 &world) const;

  void collideWalk(const X3DNode *n, const Mat4 &worldM, const Ray &worldRay,
                   float maxDist, std::vector<const X3DNode *> &path,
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

    if (const auto hit = measureAvatarSurface(*n, worldM, worldRay, sweep);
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
      collideWalk(c, childM, worldRay, maxDist, path, enclosing, budget, best, bestGroups, sweep);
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
      if (!kids.empty() && kids[0]) visit(kids[0].get());
    } else {
      forEachChild(n, visit);
    }
    if (isCollision) enclosing.pop_back();
    path.pop_back();
  }

  template <class F>
  void forEachChild(const X3DNode *n, F &&f) const {
    // §40: a ParticleSystem's emitter, physics and template geometry are
    // parameters, not placements.
    if (isParticles(n)) return;
    // §18.4.7: a RenderedTexture's scene is drawn into the texture, not placed.
    forEachSceneChild(inlineScenes_, *n, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &c) {
      if (rendered::isSceneField(*n, field)) return;
      // An outputOnly node field (a pick sensor's pickedGeometry) reports
      // nodes placed elsewhere; it places nothing.
      if (field.access == x3d::core::AccessType::OutputOnly) return;
      f(c.get());
    });
  }

  const std::shared_ptr<const geo::GeoProjection> geoProjection_;
  const NurbsWeightMode nurbsWeightMode_;
  const ForcedLodLevels *forcedLodLevels_ = nullptr;
  Scene::InlineScenes inlineScenes_;
  std::vector<X3DNode *> roots_;

  // Lazily-maintained pick index (see pickClosest). Mutable so the const pick can
  // refresh it on demand. statics_ keeps non-billboard placements in DFS order
  // with cached world frames/AABBs; billboards_ holds the view-dependent entries,
  // re-resolved per pick. Keyed on the TransformSystem + BoundsSystem revisions.
  mutable std::vector<Placement> statics_;
  mutable std::vector<Placement> billboards_;
  mutable bool indexValid_ = false;
  mutable std::uint64_t cachedTransformRev_ = 0;
  mutable std::uint64_t cachedStructureRev_ = 0;
  mutable MeshCache meshCache_;   // see narrowPhase; cleared by invalidateMeshes()
  ParticleSource particleSource_;
  mutable std::uint64_t cachedBoundsRev_ = 0;
  mutable std::size_t cachedMaxVisits_ = 0;
  mutable bool budgetTripped_ = false;
  mutable std::size_t orderCounter_ = 0;
  mutable std::uint64_t lastIndexVisits_ = 0;
  mutable std::uint64_t lastCandidateTests_ = 0;
};

} // namespace x3d::runtime
#endif
