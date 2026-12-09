// PickSensorSystem.hpp — the §38 Picking component's pick sensors.
// LinePickSensor, PointPickSensor, PrimitivePickSensor and VolumePickSensor
// test their own `pickingGeometry` against the shapes under `pickTarget` each
// tick (they are not pointer-driven, unlike §20's TouchSensor). The scene is
// walked once per tick to place every target instance (a DEF/USE target is
// tested at every place it appears) and to collect the PickableGroups above
// it; then each sensor:
//   - filters candidate shapes by the `pickable` and `objectType` of the
//     PickableGroups and the Layer or LayoutLayer above them (§35.3.1) against
//     its own `objectType` under `matchCriterion` (§38.3.1, §38.3.2);
//     a nested pick sensor's targets are not candidates of an outer one, and
//     a hit inside an Inline reports the Inline (§38.2.3);
//   - tests each candidate by `intersectionType`: BOUNDS against the target
//     geometry's bounding box, GEOMETRY (and any other value) against the
//     geometry itself;
//   - orders the picked geometry by `sortOrder` (ANY, CLOSEST, ALL,
//     ALL_SORTED; another value acts as CLOSEST) with each sensor's §38.4
//     distance, and posts isActive, pickedGeometry and the sensor's picked
//     point outputs (in the sensor's local frame) when they change.
// Exact tests: line segments against analytic primitives and triangles (every
// crossing along the segment), points inside primitives or closed meshes
// (ray parity), primitive and convex-hull volumes against primitives,
// triangles, segments and boxes by GJK (ConvexOverlap.hpp).
// namespace x3d::runtime.
#ifndef X3D_RUNTIME_PICK_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_PICK_SENSOR_SYSTEM_HPP

#include "ConvexOverlap.hpp"
#include "FieldRead.hpp"
#include "GeometryBounds.hpp" // geombounds::getField/getNode/hasField, localGeometryBounds
#include "Intersect.hpp"
#include "Mat4.hpp"
#include "MeshBuilder.hpp"
#include "PickSystem.hpp"
#include "Ray.hpp"
#include "RenderedTextureScope.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DPickSensorNode.hpp"

#include <algorithm>
#include <optional>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


/**
 * @brief Drives the X3D pick sensors (§38): Line, Point, Primitive and Volume
 *        pick sensors, with PickableGroup and layer filtering.
 */
class PickSensorSystem : public System {
public:
  explicit PickSensorSystem(const Scene *scene = nullptr) : scene_(scene) {}

  void attach(X3DNode *node, X3DExecutionContext & /*ctx*/) override {
    if (node && dynamic_cast<const x3d::nodes::X3DPickSensorNode *>(node) != nullptr &&
        std::find(sensors_.begin(), sensors_.end(), node) == sensors_.end())
      sensors_.push_back(node);
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    sensors_.erase(std::remove(sensors_.begin(), sensors_.end(), node), sensors_.end());
    last_.erase(node);
  }

  // §38.2.2: "At the start of the next frame any intersections are reported":
  // evaluate the scene the previous frame left, before this tick's inputs.
  void beginTick(double /*now*/, X3DExecutionContext &ctx) override {
    if (sensors_.empty()) return;
    meshes_.clear();
    placeTargets(ctx);
    for (X3DNode *s : sensors_) evaluate(s, ctx);
  }

private:
  enum class Kind { Line, Point, Primitive, Volume, Other };
  enum class Sort { Any, Closest, All, AllSorted };

  // A shape under a pickTarget, placed in the world.
  struct Candidate {
    X3DNode *geometry = nullptr;
    std::shared_ptr<X3DNode> report; // pickedGeometry entry: the geometry, or its Inline
    Mat4 world;                // geometry local -> world
    std::vector<const X3DNode *> groups; // enclosing PickableGroups and layer, outermost first
  };

  // Where a pickTarget sits: the frame of its parent and the PickableGroups
  // and layer above it. `excluded` when one of them is not pickable.
  struct Placement {
    Mat4 parentWorld;
    std::vector<const X3DNode *> groups;
    bool excluded = false;
    std::shared_ptr<X3DNode> expandedTarget{};
    extract::PathKey parentPath;
  };

  // One picked geometry and what the sensor reports for it.
  struct Picked {
    std::shared_ptr<X3DNode> node;
    float distance = 0.0f;
    std::vector<std::pair<float, SFVec3f>> points; // (distance, sensor-local point)
    std::vector<SFVec3f> normals;                  // parallel to points (Line)
    std::vector<SFVec3f> texCoords;                // parallel to points (Line)
    std::vector<std::size_t> pointIndices;         // picking points inside (Point)
  };

  struct Outputs {
    bool active = false;
    MFNode geometry;
    MFVec3f point, normal, texCoord;
  };

  // A crossing of a line segment with a surface, in the surface's local frame.
  struct SegmentHit {
    float t = 0.0f; // segment parameter in [0, 1]
    SFVec3f normal{0, 0, 0};
    SFVec3f texCoord{0, 0, 0};
  };

  static constexpr std::size_t kMaxVisits = 1u << 20;
  static constexpr std::size_t kMaxDepth = 256;

  // ── Small math helpers ───────────────────────────────────────────────────

  // Mᵀ·v over the upper 3x3: the normal transform when M is an inverse.
  static SFVec3f transposeLinear(const Mat4 &m, const SFVec3f &v) {
    return {m.m[0] * v.x + m.m[1] * v.y + m.m[2] * v.z,
            m.m[4] * v.x + m.m[5] * v.y + m.m[6] * v.z,
            m.m[8] * v.x + m.m[9] * v.y + m.m[10] * v.z};
  }

  static SFVec3f center(const Aabb &b) {
    return {(b.min.x + b.max.x) * 0.5f, (b.min.y + b.max.y) * 0.5f, (b.min.z + b.max.z) * 0.5f};
  }

  static Aabb transformed(const Aabb &b, const Mat4 &m) { return b.transformed(m); }

  static bool isPrimitive(const std::string &t) {
    return t == "Sphere" || t == "Box" || t == "Cone" || t == "Cylinder";
  }

  static Kind kindOf(const X3DNode &s) {
    const std::string &t = s.nodeTypeName();
    if (t == "LinePickSensor") return Kind::Line;
    if (t == "PointPickSensor") return Kind::Point;
    if (t == "PrimitivePickSensor") return Kind::Primitive;
    if (t == "VolumePickSensor") return Kind::Volume;
    return Kind::Other;
  }

  // The §13.3 primitive as a convex volume placed by `world`.
  static convex::Volume primitiveVolume(const X3DNode &g, const Mat4 &world) {
    using K = convex::Volume::Kind;
    const std::string &t = g.nodeTypeName();
    if (t == "Sphere")
      return convex::Volume::primitive(K::Sphere, geombounds::getField<float>(g, "radius", 1.0f),
                                       0, {}, world);
    if (t == "Cylinder")
      return convex::Volume::primitive(K::Cylinder, geombounds::getField<float>(g, "radius", 1.0f),
                                       geombounds::getField<float>(g, "height", 2.0f), {}, world);
    if (t == "Cone")
      return convex::Volume::primitive(K::Cone, geombounds::getField<float>(g, "bottomRadius", 1.0f),
                                       geombounds::getField<float>(g, "height", 2.0f), {}, world);
    const SFVec3f size = geombounds::getField<SFVec3f>(g, "size", {2, 2, 2});
    return convex::Volume::box({size.x * 0.5f, size.y * 0.5f, size.z * 0.5f}, world);
  }

  const extract::MeshData &meshOf(const X3DNode *geom, X3DExecutionContext &ctx) {
    auto &slot = meshes_[geom];
    if (!slot && dynamic_cast<const x3d::nodes::ParticleSystem *>(geom)) {
      // §40.2.5: a particle system is its current particle surface.
      slot = ctx.particlePickMesh(geom);
      if (!slot) slot = std::make_shared<const extract::MeshData>();
    }
    if (!slot) {
      extract::MeshBuildOptions options;
      options.nurbsWeightMode = ctx.nurbsWeightMode();
      slot = std::make_shared<const extract::MeshData>(
          extract::buildLocalMesh(geom, ctx.geoProjection(), options));
    }
    return *slot;
  }

  // The local bounds of a target geometry (a particle system's are those of
  // its current particle surface).
  Aabb boundsOf(const X3DNode *geom, X3DExecutionContext &ctx) {
    if (!dynamic_cast<const x3d::nodes::ParticleSystem *>(geom))
      return localGeometryBounds(geom, ctx.geoProjection());
    Aabb b;
    for (const SFVec3f &p : meshOf(geom, ctx).positions) b.expand(p);
    return b;
  }

  // ── Scene walk ───────────────────────────────────────────────────────────

  // The children a pick traversal enters: a Switch's chosen child, an LOD's
  // current level, never a RenderedTexture's scene or a pick sensor's fields.
  template <class F>
  static void forEachPickChild(const X3DNode *n, const extract::PathKey &path,
                               const X3DExecutionContext &ctx, F &&f) {
    const std::string &type = n->nodeTypeName();
    if (type == "Switch" || type == "LOD") {
      const auto kids = geombounds::getField<MFNode>(*n, "children", {});
      int which = type == "Switch"
                            ? geombounds::getField<int>(*n, "whichChoice", -1)
                            : std::max(0, geombounds::getField<int>(*n, "level_changed", 0));
      if (const auto level = ctx.forcedLodLevels().find(path);
          level != ctx.forcedLodLevels().end())
        which = level->second;
      if (which >= 0 && which < static_cast<int>(kids.size()) && kids[which]) f(kids[which]);
      return;
    }
    forEachChildNode(*n, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &c) {
      if (rendered::isSceneField(*n, field)) return;
      f(c);
    });
  }

  static bool isPickSensor(const X3DNode *n) {
    return dynamic_cast<const x3d::nodes::X3DPickSensorNode *>(n) != nullptr;
  }

  // A node whose `pickable` and `objectType` filter the pick sensors below it:
  // a PickableGroup (§38.4.4) or a layer (§35.3.1 X3DLayerNode).
  static bool isPickFilter(const X3DNode *n) {
    const std::string &type = n->nodeTypeName();
    return type == "PickableGroup" || type == "Layer" || type == "LayoutLayer";
  }

  // Record where every pickTarget of every enabled sensor sits in the scene.
  void placeTargets(X3DExecutionContext &ctx) {
    placements_.clear();
    std::unordered_set<const X3DNode *> targets;
    for (X3DNode *s : sensors_) {
      if (!geombounds::getField<bool>(*s, "enabled", true)) continue;
      for (const auto &t : geombounds::getField<MFNode>(*s, "pickTarget", {}))
        if (t) targets.insert(t.get());
    }
    if (targets.empty()) return;
    std::size_t visits = 0;
    std::vector<const X3DNode *> path, groups;
    for (const X3DNode *root : ctx.sceneRoots())
      if (root) placeWalk(root, Mat4::identity(), false, targets, path, groups, visits, ctx);
  }

  void placeWalk(const X3DNode *n, const Mat4 &world, bool excluded,
                 const std::unordered_set<const X3DNode *> &targets,
                 std::vector<const X3DNode *> &path, std::vector<const X3DNode *> &groups,
                 std::size_t &visits, X3DExecutionContext &ctx) {
    if (++visits > kMaxVisits || path.size() >= kMaxDepth) return;
    if (std::find(path.begin(), path.end(), n) != path.end()) return; // cycle
    if (targets.count(n)) placements_[n].push_back(Placement{world, groups, excluded, {}, path});
    if (const auto inl = originalInline(n); inl && targets.count(inl.get())) {
      if (auto expanded = ctx.sceneNodeRef(n))
        placements_[inl.get()].push_back(Placement{world, groups, excluded, std::move(expanded), path});
    }
    if (isPickSensor(n)) return; // its pickTarget is not part of the scene's placement
    const bool group = isPickFilter(n);
    if (group) {
      if (!geombounds::getField<bool>(*n, "pickable", true)) excluded = true;
      groups.push_back(n);
    }
    const Mat4 here = TransformSystem::isTransform(n)
                          ? world * TransformSystem::localMatrix(n, ctx.geoProjection())
                          : world;
    path.push_back(n);
    forEachPickChild(n, path, ctx, [&](const std::shared_ptr<X3DNode> &c) {
      if (c) placeWalk(c.get(), here, excluded, targets, path, groups, visits, ctx);
    });
    path.pop_back();
    if (group) groups.pop_back();
  }

  // Every placed shape under target `t`, with its enclosing PickableGroups and layer.
  void gatherCandidates(const std::shared_ptr<X3DNode> &target, X3DExecutionContext &ctx,
                        std::vector<Candidate> &out) {
    const X3DNode *t = target.get();
    std::vector<Placement> where;
    if (auto it = placements_.find(t); it != placements_.end()) {
      where = it->second;
    } else {
      // Not reachable from the scene roots: place it by the transform index.
      Mat4 parent = ctx.worldTransformAny(t);
      if (TransformSystem::isTransform(t))
        parent = parent * TransformSystem::localMatrix(t, ctx.geoProjection()).inverse();
      where.push_back(Placement{parent, {}, false, {}, {}});
    }
    for (const Placement &p : where) {
      if (p.excluded) continue;
      std::vector<const X3DNode *> groups = p.groups, path = p.parentPath;
      std::size_t visits = 0;
      gatherWalk(p.expandedTarget ? p.expandedTarget : target, p.parentWorld, nullptr,
                 groups, path, visits, ctx, out);
    }
  }

  std::shared_ptr<X3DNode> originalInline(const X3DNode *node) const {
    if (!scene_) return {};
    const auto found = scene_->expandedInlines.find(const_cast<X3DNode *>(node));
    if (found == scene_->expandedInlines.end() || found->second->nodeTypeName() != "Inline")
      return {};
    return found->second;
  }

  void gatherWalk(const std::shared_ptr<X3DNode> &node, const Mat4 &world,
                  std::shared_ptr<X3DNode> inlineWrapper,
                  std::vector<const X3DNode *> &groups, std::vector<const X3DNode *> &path,
                  std::size_t &visits, X3DExecutionContext &ctx, std::vector<Candidate> &out) {
    const X3DNode *n = node.get();
    if (++visits > kMaxVisits || path.size() >= kMaxDepth) return;
    if (std::find(path.begin(), path.end(), n) != path.end()) return;
    if (isPickSensor(n)) return; // §38.3.2: a nested sensor's targets are its own
    const bool group = isPickFilter(n);
    if (group) {
      if (!geombounds::getField<bool>(*n, "pickable", true)) return;
      groups.push_back(n);
    }
    if (!inlineWrapper) {
      inlineWrapper = originalInline(n);
      if (n->nodeTypeName() == "Inline") inlineWrapper = node;
    }
    const Mat4 here = TransformSystem::isTransform(n)
                          ? world * TransformSystem::localMatrix(n, ctx.geoProjection())
                          : world;
    // §40.2.5: a ParticleSystem is picked as its current particles (QUAD,
    // TRIANGLE and GEOMETRY; POINT, SPRITE and LINE particles cannot be
    // picked). Its template geometry, emitter and physics are not targets.
    if (dynamic_cast<const x3d::nodes::ParticleSystem *>(n)) {
      if (ctx.particlePickMesh(n))
        out.push_back(Candidate{node.get(), inlineWrapper ? inlineWrapper : node, here, groups});
      if (group) groups.pop_back();
      return;
    }
    if (geombounds::hasField(*n, "geometry")) {
      if (auto g = geombounds::getNode(*n, "geometry"))
        out.push_back(Candidate{g.get(), inlineWrapper ? inlineWrapper : g, here, groups});
    }
    path.push_back(n);
    forEachPickChild(n, path, ctx, [&](const std::shared_ptr<X3DNode> &c) {
      if (c) gatherWalk(c, here, inlineWrapper, groups, path, visits, ctx, out);
    });
    path.pop_back();
    if (group) groups.pop_back();
  }

  // ── objectType matching (§38.3.1, §38.3.2) ───────────────────────────────

  static bool has(const MFString &v, const char *s) {
    return std::find(v.begin(), v.end(), s) != v.end();
  }

  // Sensor `want` against one PickableGroup's or layer's `objectType` under `criterion`.
  static bool labelsMatch(const MFString &want, const MFString &have, const std::string &criterion) {
    if (has(have, "NONE") || has(want, "NONE")) return false;
    if (has(have, "ALL") || has(want, "ALL")) return true;
    std::size_t common = 0;
    for (const std::string &w : want)
      if (has(have, w.c_str())) ++common;
    if (criterion == "MATCH_EVERY") return common == want.size();
    if (criterion == "MATCH_ONLY_ONE") return common == 1;
    return common >= 1; // MATCH_ANY
  }

  static bool candidateMatches(const Candidate &c, const MFString &want,
                               const std::string &criterion) {
    for (const X3DNode *g : c.groups)
      if (!labelsMatch(want, geombounds::getField<MFString>(*g, "objectType", MFString{"ALL"}),
                       criterion))
        return false;
    return true;
  }

  // ── Line tests ───────────────────────────────────────────────────────────

  // When segment ab lies in the plane of triangle (p0, p1, p2): the parameter
  // interval of ab inside the triangle (first > second when it misses).
  static std::optional<std::pair<float, float>> coplanarInterval(
      const SFVec3f &a, const SFVec3f &b, const SFVec3f &p0, const SFVec3f &p1,
      const SFVec3f &p2) {
    const SFVec3f n = vec3::normalizeOrZero(vec3::cross(vec3::sub(p1, p0), vec3::sub(p2, p0)));
    if (vec3::dot(n, n) == 0.0f) return std::nullopt;
    const float scale = std::max({1.0f, vec3::length(vec3::sub(b, a)),
                                  vec3::length(vec3::sub(p1, p0)), vec3::length(vec3::sub(p2, p0))});
    const float eps = 1e-5f * scale;
    if (std::fabs(vec3::dot(n, vec3::sub(a, p0))) > eps ||
        std::fabs(vec3::dot(n, vec3::sub(b, p0))) > eps)
      return std::nullopt;
    float lo = 0.0f, hi = 1.0f;
    const SFVec3f *v[3] = {&p0, &p1, &p2};
    for (int e = 0; e < 3; ++e) {
      const SFVec3f &from = *v[e], &to = *v[(e + 1) % 3];
      const SFVec3f inward = vec3::cross(n, vec3::sub(to, from));
      const float sa = vec3::dot(inward, vec3::sub(a, from));
      const float sb = vec3::dot(inward, vec3::sub(b, from));
      const float tol = eps * vec3::length(inward);
      if (sa < -tol && sb < -tol) return std::pair{1.0f, 0.0f};
      if (sa < -tol || sb < -tol) {
        const float t = sa / (sa - sb);
        if (sa < sb) lo = std::max(lo, t); else hi = std::min(hi, t);
      }
    }
    return std::pair{lo, hi};
  }

  // Barycentric (u, v) of in-plane point p in triangle (p0, p1, p2); false
  // when p lies outside it.
  static bool barycentric(const SFVec3f &p, const SFVec3f &p0, const SFVec3f &p1,
                          const SFVec3f &p2, float &u, float &v) {
    const SFVec3f e1 = vec3::sub(p1, p0), e2 = vec3::sub(p2, p0), d = vec3::sub(p, p0);
    const float d11 = vec3::dot(e1, e1), d12 = vec3::dot(e1, e2), d22 = vec3::dot(e2, e2);
    const float d1 = vec3::dot(d, e1), d2 = vec3::dot(d, e2);
    const float den = d11 * d22 - d12 * d12;
    if (den == 0.0f) return false;
    u = (d22 * d1 - d12 * d2) / den;
    v = (d11 * d2 - d12 * d1) / den;
    const float tol = 1e-4f;
    return u >= -tol && v >= -tol && u + v <= 1.0f + tol;
  }

  // Every crossing of the local segment a + t·(b − a), t in [0, 1], with `geom`.
  std::vector<SegmentHit> segmentHits(const X3DNode *geom, const SFVec3f &a, const SFVec3f &b,
                                      X3DExecutionContext &ctx) {
    std::vector<SegmentHit> hits;
    const SFVec3f dir = vec3::sub(b, a);
    const std::string &t = geom->nodeTypeName();
    const extract::MeshData *mesh = isPrimitive(t) ? nullptr : &meshOf(geom, ctx);
    if (mesh && mesh->topology == extract::Topology::Triangles && !mesh->indices.empty()) {
      const bool smooth = mesh->normals.size() == mesh->positions.size();
      const bool uv = mesh->texcoords.size() == mesh->positions.size();
      const bool uvw = mesh->texcoords3.size() == mesh->positions.size();
      const Ray ray{a, dir};
      // Hit attributes at barycentric (u, v) of triangle i.
      auto attributes = [&](std::size_t i, float u, float v, SegmentHit &hit) {
        const std::uint32_t ia = mesh->indices[i], ib = mesh->indices[i + 1], ic = mesh->indices[i + 2];
        const float w = 1.0f - u - v;
        if (smooth) {
          const auto &na = mesh->normals[ia], &nb = mesh->normals[ib], &nc = mesh->normals[ic];
          hit.normal = vec3::normalizeOrZero(
              {w * na.x + u * nb.x + v * nc.x, w * na.y + u * nb.y + v * nc.y,
               w * na.z + u * nb.z + v * nc.z});
        } else {
          hit.normal = vec3::normalizeOrZero(
              vec3::cross(vec3::sub(mesh->positions[ib], mesh->positions[ia]),
                          vec3::sub(mesh->positions[ic], mesh->positions[ia])));
        }
        if (uvw) { // §33 TextureCoordinate3D/4D: (s, t, r).
          const auto &ta = mesh->texcoords3[ia], &tb = mesh->texcoords3[ib],
                     &tc = mesh->texcoords3[ic];
          hit.texCoord = {w * ta.x + u * tb.x + v * tc.x, w * ta.y + u * tb.y + v * tc.y,
                          w * ta.z + u * tb.z + v * tc.z};
        } else if (uv) {
          const auto &ta = mesh->texcoords[ia], &tb = mesh->texcoords[ib], &tc = mesh->texcoords[ic];
          hit.texCoord = {w * ta.x + u * tb.x + v * tc.x, w * ta.y + u * tb.y + v * tc.y, 0};
        }
      };
      std::vector<std::pair<float, float>> coplanar; // segment intervals inside coplanar faces
      std::vector<std::size_t> coplanarFaces;
      for (std::size_t i = 0; i + 2 < mesh->indices.size(); i += 3) {
        const SFVec3f &pa = mesh->positions[mesh->indices[i]],
                      &pb = mesh->positions[mesh->indices[i + 1]],
                      &pc = mesh->positions[mesh->indices[i + 2]];
        if (auto in = coplanarInterval(a, b, pa, pb, pc)) {
          if (in->second >= in->first) coplanar.push_back(*in);
          coplanarFaces.push_back(i);
          continue;
        }
        float u = 0, v = 0;
        auto h = rayTriangleBary(ray, pa, pb, pc, u, v);
        if (!h || *h > 1.0f) continue;
        SegmentHit hit;
        hit.t = *h;
        attributes(i, u, v, hit);
        hits.push_back(hit);
      }
      // §38.4.1: a segment lying in a polygon intersects it at the polygon's
      // edges, or at the segment's start when it lies wholly inside.
      if (!coplanar.empty()) {
        std::sort(coplanar.begin(), coplanar.end());
        std::vector<std::pair<float, float>> merged{coplanar.front()};
        for (const auto &in : coplanar)
          if (in.first <= merged.back().second + 1e-5f)
            merged.back().second = std::max(merged.back().second, in.second);
          else
            merged.push_back(in);
        std::vector<float> at;
        if (merged.size() == 1 && merged[0].first <= 1e-5f && merged[0].second >= 1.0f - 1e-5f) {
          at.push_back(0.0f);
        } else {
          for (const auto &in : merged)
            for (float t : {in.first, in.second})
              if (t > 1e-5f && t < 1.0f - 1e-5f) at.push_back(t);
        }
        for (float t : at) {
          const SFVec3f p = vec3::add(a, vec3::scale(dir, t));
          for (std::size_t i : coplanarFaces) {
            float u = 0, v = 0;
            if (!barycentric(p, mesh->positions[mesh->indices[i]],
                             mesh->positions[mesh->indices[i + 1]],
                             mesh->positions[mesh->indices[i + 2]], u, v))
              continue;
            SegmentHit hit;
            hit.t = t;
            attributes(i, u, v, hit);
            hits.push_back(hit);
            break;
          }
        }
      }
      std::sort(hits.begin(), hits.end(),
                [](const SegmentHit &l, const SegmentHit &r) { return l.t < r.t; });
      // A crossing on an edge shared by two triangles is one crossing.
      hits.erase(std::unique(hits.begin(), hits.end(),
                             [](const SegmentHit &l, const SegmentHit &r) {
                               return std::fabs(l.t - r.t) < 1e-5f;
                             }),
                 hits.end());
      return hits;
    }
    if (mesh && mesh->topology != extract::Topology::Triangles && !mesh->positions.empty())
      return hits; // lines and points have no surface for a line to cross
    // Analytic primitives (and unrecognized geometry, by its bounds): march
    // the narrow phase along the segment to collect every crossing.
    float start = 0.0f;
    for (int k = 0; k < 16 && start <= 1.0f; ++k) {
      const Ray ray{vec3::add(a, vec3::scale(dir, start)), dir};
      auto h = PickSystem::intersectGeometryHit(geom, ctx.geoProjection(), ray, ctx.nurbsWeightMode());
      if (!h) break;
      const float tAbs = start + h->t;
      if (tAbs > 1.0f + 1e-6f) break;
      hits.push_back(SegmentHit{std::min(tAbs, 1.0f), h->normal,
                                {h->texCoord.x, h->texCoord.y, 0}});
      start = tAbs + 1e-4f;
    }
    return hits;
  }

  // ── Point tests ──────────────────────────────────────────────────────────

  // True when local point `p` lies inside `geom` (a primitive, or a closed
  // triangle mesh by the parity of a ray's crossings).
  bool pointInside(const X3DNode *geom, const SFVec3f &p, X3DExecutionContext &ctx) {
    const std::string &t = geom->nodeTypeName();
    if (isPrimitive(t)) return convex::contains(primitiveVolume(*geom, Mat4::identity()), p);
    const extract::MeshData &mesh = meshOf(geom, ctx);
    if (mesh.topology != extract::Topology::Triangles) return false;
    if (mesh.indices.empty()) {
      const Aabb b = localGeometryBounds(geom, ctx.geoProjection());
      return !b.empty && p.x >= b.min.x && p.x <= b.max.x && p.y >= b.min.y &&
             p.y <= b.max.y && p.z >= b.min.z && p.z <= b.max.z;
    }
    // An off-axis direction keeps the ray clear of shared edges and vertices.
    const Ray ray{p, vec3::normalize({0.5773503f, 0.5810210f, 0.5737011f})};
    std::size_t crossings = 0;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      float u = 0, v = 0;
      if (rayTriangleBary(ray, mesh.positions[mesh.indices[i]], mesh.positions[mesh.indices[i + 1]],
                          mesh.positions[mesh.indices[i + 2]], u, v))
        ++crossings;
    }
    return (crossings % 2) == 1;
  }

  static bool insideBox(const Aabb &b, const SFVec3f &p) {
    constexpr float e = 1e-5f;
    return !b.empty && p.x >= b.min.x - e && p.x <= b.max.x + e && p.y >= b.min.y - e &&
           p.y <= b.max.y + e && p.z >= b.min.z - e && p.z <= b.max.z + e;
  }

  // ── Volume tests ─────────────────────────────────────────────────────────

  // True when volume `v` (world) overlaps the geometry of candidate `c`.
  bool volumeOverlapsGeometry(const convex::Volume &v, const Candidate &c,
                              X3DExecutionContext &ctx) {
    const std::string &t = c.geometry->nodeTypeName();
    if (isPrimitive(t)) return convex::intersects(v, primitiveVolume(*c.geometry, c.world));
    const extract::MeshData &mesh = meshOf(c.geometry, ctx);
    if (mesh.positions.empty()) {
      const Aabb b = boundsOf(c.geometry, ctx);
      return !b.empty && convex::intersects(v, convex::Volume::aabb(b, c.world));
    }
    const std::size_t stride = mesh.topology == extract::Topology::Triangles ? 3
                               : mesh.topology == extract::Topology::Lines   ? 2
                                                                             : 1;
    std::vector<SFVec3f> piece;
    for (std::size_t i = 0; i + stride <= mesh.indices.size(); i += stride) {
      piece.clear();
      for (std::size_t k = 0; k < stride; ++k)
        piece.push_back(c.world.transformPoint(mesh.positions[mesh.indices[i + k]]));
      if (convex::intersects(v, convex::Volume::hull(piece, Mat4::identity()))) return true;
    }
    // Wholly inside a closed mesh: no element touches, but the volume does.
    if (mesh.topology == extract::Topology::Triangles) {
      if (auto inv = c.world.tryInverse())
        return pointInside(c.geometry, inv->transformPoint(v.center()), ctx);
    }
    return false;
  }

  // The picking geometry of a VolumePickSensor as its convex hull (§38.4.5).
  convex::Volume hullOf(const X3DNode &geom, const Mat4 &world, X3DExecutionContext &ctx) {
    if (isPrimitive(geom.nodeTypeName())) return primitiveVolume(geom, world);
    const extract::MeshData &mesh = meshOf(&geom, ctx);
    if (!mesh.positions.empty()) return convex::Volume::hull(mesh.positions, world);
    const Aabb b = localGeometryBounds(&geom, ctx.geoProjection());
    if (b.empty) return {};
    return convex::Volume::aabb(b, world);
  }

  // The vertices a VolumePickSensor tests, in world space.
  std::vector<SFVec3f> verticesOf(const Candidate &c, X3DExecutionContext &ctx) {
    std::vector<SFVec3f> out;
    const extract::MeshData &mesh = meshOf(c.geometry, ctx);
    if (!mesh.positions.empty()) {
      out.reserve(mesh.positions.size());
      for (const SFVec3f &p : mesh.positions) out.push_back(c.world.transformPoint(p));
      return out;
    }
    const Aabb b = boundsOf(c.geometry, ctx);
    if (b.empty) return out;
    for (int i = 0; i < 8; ++i)
      out.push_back(c.world.transformPoint({(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y,
                                            (i & 4) ? b.max.z : b.min.z}));
    return out;
  }

  // ── Evaluation ───────────────────────────────────────────────────────────

  static Sort sortOf(const X3DNode &s, Kind kind) {
    const std::string v = geombounds::getField<SFString>(s, "sortOrder", "CLOSEST");
    Sort sort = Sort::Closest;
    if (v == "ANY") sort = Sort::Any;
    else if (v == "ALL") sort = Sort::All;
    else if (v == "ALL_SORTED") sort = Sort::AllSorted;
    // §38.4.3: points have no extent, so CLOSEST is ANY and ALL_SORTED is ALL.
    if (kind == Kind::Point) {
      if (sort == Sort::Closest) sort = Sort::Any;
      if (sort == Sort::AllSorted) sort = Sort::All;
    }
    return sort;
  }

  static Picked &entryFor(std::vector<Picked> &picked, const std::shared_ptr<X3DNode> &node,
                          float distance) {
    for (Picked &p : picked)
      if (p.node.get() == node.get()) {
        p.distance = std::min(p.distance, distance);
        return p;
      }
    picked.push_back(Picked{node, distance, {}, {}, {}, {}});
    return picked.back();
  }

  void evaluate(X3DNode *s, X3DExecutionContext &ctx) {
    Outputs &last = last_[s];
    if (!geombounds::getField<bool>(*s, "enabled", true)) {
      // A disabled sensor is not evaluated; drop isActive once.
      if (last.active) {
        ctx.postPhysicalEvent(s, "isActive", std::any(SFBool{false}));
        last.active = false;
      }
      return;
    }
    const Kind kind = kindOf(*s);
    const MFString want = geombounds::getField<MFString>(*s, "objectType", MFString{"ALL"});
    const std::string criterion = enumToken(*s, "matchCriterion", "MATCH_ANY");
    const bool bounds =
        geombounds::getField<SFString>(*s, "intersectionType", "BOUNDS") == "BOUNDS";
    auto geomPtr = geombounds::getNode(*s, "pickingGeometry");
    const X3DNode *geom = geomPtr.get();

    std::vector<Picked> picked; // in candidate (scene) order
    const Mat4 sensorWorld = ctx.worldTransformAny(s);
    const auto sensorInvOpt = sensorWorld.tryInverse();
    if (geom && sensorInvOpt && !has(want, "NONE")) {
      const Mat4 sensorInv = *sensorInvOpt;
      std::vector<Candidate> candidates;
      for (const auto &t : geombounds::getField<MFNode>(*s, "pickTarget", {}))
        if (t) gatherCandidates(t, ctx, candidates);
      candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                      [&](const Candidate &c) {
                                        return !candidateMatches(c, want, criterion);
                                      }),
                       candidates.end());
      switch (kind) {
      case Kind::Line: pickLine(*geom, sensorWorld, sensorInv, bounds, candidates, picked, ctx); break;
      case Kind::Point: pickPoint(*geom, sensorWorld, bounds, candidates, picked, ctx); break;
      case Kind::Primitive: pickPrimitive(*geom, sensorWorld, bounds, candidates, picked, ctx); break;
      case Kind::Volume: pickVolume(*geom, sensorWorld, bounds, candidates, picked, ctx); break;
      case Kind::Other: break;
      }
    }

    // §38.3.2 sortOrder.
    const Sort sort = sortOf(*s, kind);
    if (sort == Sort::Closest || sort == Sort::AllSorted)
      std::stable_sort(picked.begin(), picked.end(),
                       [](const Picked &l, const Picked &r) { return l.distance < r.distance; });
    if ((sort == Sort::Closest || sort == Sort::Any) && picked.size() > 1) picked.resize(1);

    Outputs now;
    now.active = !picked.empty();
    std::vector<bool> seenPoint;
    for (Picked &p : picked) {
      now.geometry.push_back(p.node);
      if (kind == Kind::Point) {
        for (std::size_t i : p.pointIndices) {
          if (i >= seenPoint.size()) seenPoint.resize(i + 1, false);
          if (seenPoint[i]) continue;
          seenPoint[i] = true;
          now.point.push_back(pointsOf_[i]);
        }
        continue;
      }
      // Line: this target's crossings, nearest the segment start first.
      std::vector<std::size_t> order(p.points.size());
      for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
      std::stable_sort(order.begin(), order.end(), [&](std::size_t l, std::size_t r) {
        return p.points[l].first < p.points[r].first;
      });
      for (std::size_t i : order) {
        now.point.push_back(p.points[i].second);
        if (i < p.normals.size()) now.normal.push_back(p.normals[i]);
        if (i < p.texCoords.size()) now.texCoord.push_back(p.texCoords[i]);
      }
    }
    post(s, kind, last, now, ctx);
  }

  void post(X3DNode *s, Kind kind, Outputs &last, const Outputs &now, X3DExecutionContext &ctx) {
    auto sameNodes = [](const MFNode &a, const MFNode &b) {
      if (a.size() != b.size()) return false;
      for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].get() != b[i].get()) return false;
      return true;
    };
    if (!sameNodes(last.geometry, now.geometry))
      ctx.postPhysicalEvent(s, "pickedGeometry", std::any(MFNode{now.geometry}));
    if (kind == Kind::Line || kind == Kind::Point) {
      if (last.point != now.point) ctx.postPhysicalEvent(s, "pickedPoint", std::any(MFVec3f{now.point}));
    }
    if (kind == Kind::Line) {
      if (last.normal != now.normal) ctx.postPhysicalEvent(s, "pickedNormal", std::any(MFVec3f{now.normal}));
      if (last.texCoord != now.texCoord)
        ctx.postPhysicalEvent(s, "pickedTextureCoordinate", std::any(MFVec3f{now.texCoord}));
    }
    if (last.active != now.active) ctx.postPhysicalEvent(s, "isActive", std::any(SFBool{now.active}));
    last = now;
  }

  // LinePickSensor (§38.4.1): the segments of an IndexedLineSet / LineSet.
  void pickLine(const X3DNode &geom, const Mat4 &sensorWorld, const Mat4 &sensorInv, bool bounds,
                const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                X3DExecutionContext &ctx) {
    const extract::MeshData &lines = meshOf(&geom, ctx);
    if (lines.topology != extract::Topology::Lines) return;
    for (const Candidate &c : candidates) {
      const auto invOpt = c.world.tryInverse();
      if (!invOpt) continue;
      const Mat4 &inv = *invOpt;
      const Aabb box = bounds ? boundsOf(c.geometry, ctx) : Aabb{};
      for (std::size_t i = 0; i + 1 < lines.indices.size(); i += 2) {
        const SFVec3f wa = sensorWorld.transformPoint(lines.positions[lines.indices[i]]);
        const SFVec3f wb = sensorWorld.transformPoint(lines.positions[lines.indices[i + 1]]);
        const SFVec3f la = inv.transformPoint(wa), lb = inv.transformPoint(wb);
        std::vector<SegmentHit> hits;
        if (bounds) {
          if (auto t = rayAabb(Ray{la, vec3::sub(lb, la)}, box); t && *t <= 1.0f) {
            const SFVec3f p = Ray{la, vec3::sub(lb, la)}.pointAt(*t);
            hits.push_back(SegmentHit{*t, boxFaceNormal(box, p), {0, 0, 0}});
          }
        } else {
          hits = segmentHits(c.geometry, la, lb, ctx);
        }
        for (const SegmentHit &h : hits) {
          const SFVec3f world = c.world.transformPoint(vec3::add(la, vec3::scale(vec3::sub(lb, la), h.t)));
          const float d = vec3::length(vec3::sub(world, wa));
          const SFVec3f worldNormal = vec3::normalizeOrZero(transposeLinear(inv, h.normal));
          Picked &p = entryFor(picked, c.report, d);
          p.points.emplace_back(d, sensorInv.transformPoint(world));
          p.normals.push_back(vec3::normalizeOrZero(transposeLinear(sensorWorld, worldNormal)));
          p.texCoords.push_back(h.texCoord);
        }
      }
    }
  }

  static SFVec3f boxFaceNormal(const Aabb &b, const SFVec3f &p) {
    const SFVec3f c = center(b);
    const SFVec3f e{std::max(1e-6f, (b.max.x - b.min.x) * 0.5f),
                    std::max(1e-6f, (b.max.y - b.min.y) * 0.5f),
                    std::max(1e-6f, (b.max.z - b.min.z) * 0.5f)};
    const float rx = (p.x - c.x) / e.x, ry = (p.y - c.y) / e.y, rz = (p.z - c.z) / e.z;
    const float ax = std::fabs(rx), ay = std::fabs(ry), az = std::fabs(rz);
    if (az >= ax && az >= ay) return {0, 0, rz >= 0 ? 1.0f : -1.0f};
    if (ax >= ay) return {rx >= 0 ? 1.0f : -1.0f, 0, 0};
    return {0, ry >= 0 ? 1.0f : -1.0f, 0};
  }

  // PointPickSensor (§38.4.3): the points of a PointSet.
  void pickPoint(const X3DNode &geom, const Mat4 &sensorWorld, bool bounds,
                 const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                 X3DExecutionContext &ctx) {
    const extract::MeshData &pts = meshOf(&geom, ctx);
    if (pts.topology != extract::Topology::Points) return;
    pointsOf_ = pts.positions;
    for (const Candidate &c : candidates) {
      const auto invOpt = c.world.tryInverse();
      if (!invOpt) continue;
      const Aabb box = bounds ? boundsOf(c.geometry, ctx) : Aabb{};
      for (std::size_t i = 0; i < pts.positions.size(); ++i) {
        const SFVec3f local = invOpt->transformPoint(sensorWorld.transformPoint(pts.positions[i]));
        const bool in = bounds ? insideBox(box, local) : pointInside(c.geometry, local, ctx);
        if (!in) continue;
        entryFor(picked, c.report, 0.0f).pointIndices.push_back(i);
      }
    }
  }

  // PrimitivePickSensor (§38.4.4): a Box, Cone, Cylinder or Sphere volume.
  void pickPrimitive(const X3DNode &geom, const Mat4 &sensorWorld, bool bounds,
                     const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                     X3DExecutionContext &ctx) {
    if (!isPrimitive(geom.nodeTypeName())) return;
    const convex::Volume prim = primitiveVolume(geom, sensorWorld);
    // Sort distance from the cone's apex, else the centre (§38.4.4).
    const SFVec3f origin =
        geom.nodeTypeName() == "Cone"
            ? sensorWorld.transformPoint({0, prim.height * 0.5f, 0})
            : sensorWorld.transformPoint({0, 0, 0});
    for (const Candidate &c : candidates) {
      const Aabb box = boundsOf(c.geometry, ctx);
      if (box.empty && !isPrimitive(c.geometry->nodeTypeName())) continue;
      const convex::Volume boxVolume = convex::Volume::aabb(box, c.world);
      if (!box.empty && !convex::intersects(prim, boxVolume)) continue;
      if (!bounds && !volumeOverlapsGeometry(prim, c, ctx)) continue;
      const float d = vec3::length(vec3::sub(center(box.transformed(c.world)), origin));
      entryFor(picked, c.report, d);
    }
  }

  // VolumePickSensor (§38.4.5): the convex hull of any geometry; a target is
  // picked when one of its vertices lies inside.
  void pickVolume(const X3DNode &geom, const Mat4 &sensorWorld, bool bounds,
                  const std::vector<Candidate> &candidates, std::vector<Picked> &picked,
                  X3DExecutionContext &ctx) {
    const convex::Volume hull = hullOf(geom, sensorWorld, ctx);
    if (hull.empty()) return;
    const SFVec3f origin = center(hull.bounds());
    for (const Candidate &c : candidates) {
      const Aabb box = boundsOf(c.geometry, ctx);
      if (box.empty) continue;
      if (!convex::intersects(hull, convex::Volume::aabb(box, c.world))) continue;
      if (!bounds) {
        bool any = false;
        for (const SFVec3f &v : verticesOf(c, ctx))
          if (convex::contains(hull, v)) { any = true; break; }
        if (!any) continue;
      }
      const float d = vec3::length(vec3::sub(center(box.transformed(c.world)), origin));
      entryFor(picked, c.report, d);
    }
  }

  std::vector<X3DNode *> sensors_;
  std::unordered_map<X3DNode *, Outputs> last_;
  const Scene *scene_;
  std::unordered_map<const X3DNode *, std::vector<Placement>> placements_;
  std::unordered_map<const X3DNode *, std::shared_ptr<const extract::MeshData>> meshes_;
  std::vector<SFVec3f> pointsOf_; // the PointPickSensor being evaluated: its local points
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PICK_SENSOR_SYSTEM_HPP
