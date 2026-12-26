#include "PickMesh.hpp"

#include "Intersect.hpp"
#include "MeshBuilder.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace x3d::runtime {

namespace {

// Test the triangles of indices [first, last) against the best hit so far. Of
// equally near ones the first stays.
void testTriangles(const extract::MeshData &mesh, const Ray &local, std::size_t first,
                   std::size_t last, std::optional<NarrowHit> &best) {
  for (std::size_t i = first; i + 2 < last; i += 3) {
    const auto &a = mesh.positions[mesh.indices[i]];
    const auto &b = mesh.positions[mesh.indices[i + 1]];
    const auto &c = mesh.positions[mesh.indices[i + 2]];
    float u, v;
    const auto t = rayTriangleBary(local, a, b, c, u, v);
    if (!t || (best && !(*t < best->t))) continue;
    best.emplace();
    best->t = *t;
    best->triangleIndex = static_cast<std::uint32_t>(i / 3);
    best->barycentric = {1.0f - u - v, u, v};
  }
}

// Fill in the attributes of the triangle that won.
std::optional<NarrowHit> finish(const extract::MeshData &mesh, std::optional<NarrowHit> hit) {
  if (!hit) return hit;
  const std::size_t i = std::size_t{hit->triangleIndex} * 3;
  const std::uint32_t ia = mesh.indices[i], ib = mesh.indices[i + 1], ic = mesh.indices[i + 2];
  hit->normal = extract::mesh_detail::faceNormal(mesh.positions[ia], mesh.positions[ib],
                                                 mesh.positions[ic]);
  // Barycentric-interpolate vertex texcoords; (0,0) if there are none.
  if (mesh.texcoords.size() > std::max({ia, ib, ic})) {
    const auto w = extract::texcoordBarycentric(mesh.texcoordWeights, hit->barycentric, ia, ib, ic);
    const auto &ta = mesh.texcoords[ia], &tb = mesh.texcoords[ib], &tc = mesh.texcoords[ic];
    hit->texCoord = {w.x * ta.x + w.y * tb.x + w.z * tc.x, w.x * ta.y + w.y * tb.y + w.z * tc.y};
  }
  return hit;
}

} // namespace

// Use double slabs like the triangle test, including tiny nonzero directions,
// and allow roundoff at shared edges and zero-thickness boxes.
std::optional<double> boxEntry(const Ray &ray, const Aabb &box, double limit) {
  double nearT = 0, farT = limit;
  for (auto axis : {&SFVec3f::x, &SFVec3f::y, &SFVec3f::z}) {
    const double origin = ray.origin.*axis, direction = ray.direction.*axis;
    const double lo = box.min.*axis, hi = box.max.*axis;
    if (direction == 0) {
      if (origin < lo || origin > hi) return std::nullopt;
      continue;
    }
    double a = (lo - origin) / direction, b = (hi - origin) / direction;
    if (a > b) std::swap(a, b);
    nearT = std::max(nearT, a);
    farT = std::min(farT, b);
  }
  if (nearT <= farT + std::abs(farT) * 8 * std::numeric_limits<double>::epsilon()) return nearT;
  return std::nullopt;
}

bool mayHitBox(const Ray &ray, const Aabb &box, double limit) {
  return boxEntry(ray, box, limit).has_value();
}

NarrowHit onUnmappedTriangle(NarrowHit hit, const Aabb &bounds, const SFVec3f &a,
                             const SFVec3f &b, const SFVec3f &c) {
  // The projection depends on the mesh only through its box.
  extract::MeshData mesh;
  mesh.positions = {bounds.min, bounds.max, a, b, c};
  mesh.indices = {2, 3, 4};
  extract::mesh_detail::generateDefaultTexCoords(mesh);
  const auto triangle = std::exchange(hit.triangleIndex, 0u);
  hit = *finish(mesh, hit);
  hit.triangleIndex = triangle;
  return hit;
}

std::optional<NarrowHit> closestTriangle(const extract::MeshData &mesh, const Ray &local) {
  if (mesh.topology != extract::Topology::Triangles) return std::nullopt;
  std::optional<NarrowHit> best;
  testTriangles(mesh, local, 0, mesh.indices.size(), best);
  return finish(mesh, best);
}

PickMesh::PickMesh(extract::MeshData mesh) {
  mesh_.topology = mesh.topology;
  mesh_.positions = std::move(mesh.positions);
  mesh_.indices = std::move(mesh.indices);
  mesh_.texcoords = std::move(mesh.texcoords);
  mesh_.texcoordWeights = std::move(mesh.texcoordWeights);
  mesh_.splats = std::move(mesh.splats);
  mesh_.droppedForSize = mesh.droppedForSize;
  buildBoxes();
}

PickMesh::PickMesh(std::vector<SFVec3f> points, std::vector<std::uint32_t> indices)
    : unmapped_(true) {
  mesh_.topology = extract::Topology::Triangles;
  mesh_.positions = std::move(points);
  mesh_.indices = std::move(indices);
  buildBoxes();
}

void PickMesh::buildBoxes() {
  if (mesh_.topology != extract::Topology::Triangles) return;
  triangleIndices_ = mesh_.indices.size() / 3 * 3;
  if (!triangleIndices_) return;
  auto &runs = levels_.emplace_back((triangleIndices_ + kRun - 1) / kRun);
  for (std::size_t i = 0; i < triangleIndices_; ++i)
    runs[i / kRun].expand(mesh_.positions[mesh_.indices[i]]);
  while (levels_.back().size() > kFan) {
    std::vector<Aabb> above((levels_.back().size() + kFan - 1) / kFan);
    for (std::size_t i = 0; i < levels_.back().size(); ++i)
      above[i / kFan].unionWith(levels_.back()[i]);
    levels_.push_back(std::move(above));
  }
}

namespace {

constexpr std::size_t kScanAlways = 64; // boxes over fewer primitives save nothing
constexpr double kNoLimit = std::numeric_limits<double>::infinity();

struct Vec3d {
  double x = 0, y = 0, z = 0;
};
Vec3d operator-(const Vec3d &a, const Vec3d &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double dot(const Vec3d &a, const Vec3d &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3d along(const Vec3d &a, const Vec3d &d, double t) { return {a.x + t * d.x, a.y + t * d.y, a.z + t * d.z}; }
bool finite(const Vec3d &v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

Vec3d placed(const Mat4 &world, const SFVec3f &p) {
  const auto &m = world.m;
  const double x = p.x, y = p.y, z = p.z;
  return {m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13],
          m[2] * x + m[6] * y + m[10] * z + m[14]};
}

// The one-sigma extent of splat i, with room for the rounding of the box. A
// splat that no ray hits has an empty one.
Aabb splatBox(const extract::MeshData &mesh, std::size_t i) {
  const auto &s = *mesh.splats;
  const SFVec3f &c = mesh.positions[i], &sc = s.scales[i];
  const double q[]{s.rotations[i].x, s.rotations[i].y, s.rotations[i].z, s.rotations[i].w};
  if (!(sc.x > 0 && sc.y > 0 && sc.z > 0) || !(s.opacities[i] > 0)) return {};
  const auto [x, y, z, w] = q;
  const double rows[3][3] = {
      {1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
      {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
      {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
  constexpr double most = std::numeric_limits<float>::max();
  const float centre[]{c.x, c.y, c.z};
  float lo[3], hi[3];
  for (int k = 0; k < 3; ++k) {
    const double half = std::hypot(rows[k][0] * sc.x, rows[k][1] * sc.y, rows[k][2] * sc.z) * (1 + 1e-5) +
                        std::abs(double{centre[k]}) * 1e-6 + std::numeric_limits<float>::min();
    if (!std::isfinite(centre[k]) || std::isnan(half)) return {};
    lo[k] = static_cast<float>(std::max(centre[k] - half, -most));
    hi[k] = static_cast<float>(std::min(centre[k] + half, most));
  }
  return {{lo[0], lo[1], lo[2]}, {hi[0], hi[1], hi[2]}, false};
}

// The least distance at which a ray of unit `direction` can hit a line or
// point in `box`: it has to come within the reach at the box's far side.
std::optional<double> thinEntry(const Vec3d &origin, const Vec3d &direction, const Aabb &box,
                                const Mat4 &world, const RayReach &reach) {
  const auto &m = world.m;
  const double c[]{0.5 * (double{box.min.x} + box.max.x), 0.5 * (double{box.min.y} + box.max.y),
                   0.5 * (double{box.min.z} + box.max.z)};
  const double e[]{box.max.x - c[0], box.max.y - c[1], box.max.z - c[2]};
  const double o[]{origin.x, origin.y, origin.z}, d[]{direction.x, direction.y, direction.z};
  double mid[3], half[3], far = 0;
  for (std::size_t k = 0; k < 3; ++k) {
    mid[k] = m[k] * c[0] + m[4 + k] * c[1] + m[8 + k] * c[2] + m[12 + k] - o[k];
    half[k] = std::abs(m[k]) * e[0] + std::abs(m[4 + k]) * e[1] + std::abs(m[8 + k]) * e[2];
    const double corner = std::abs(mid[k]) + half[k];
    far += corner * corner;
  }
  const double grow = reach.at(std::sqrt(far)) * (1 + 1e-9);
  double nearT = 0, farT = kNoLimit;
  for (std::size_t k = 0; k < 3; ++k) {
    const double h = half[k] + grow + 1e-12 * std::abs(mid[k]);
    if (d[k] == 0) {
      if (std::abs(mid[k]) > h) return std::nullopt;
      continue;
    }
    const double t = mid[k] / d[k], w = h / std::abs(d[k]);
    nearT = std::max(nearT, t - w);
    farT = std::min(farT, t + w);
  }
  if (nearT > farT) return std::nullopt;
  return nearT;
}

// The part of segment a + s e, 0 <= s <= 1, relative to the ray's origin, that
// is ahead of it and within its reach, and in that part the point closest to
// the ray. What a ray reaches is a convex cone, so the part is an interval.
std::optional<Vec3d> hitSegment(const Vec3d &a, const Vec3d &e, const Vec3d &d, const RayReach &reach) {
  double lo = 0, hi = 1;
  const auto keepAbove = [&](double value, double slope) { // value + s slope >= 0
    if (slope > 0) lo = std::max(lo, -value / slope);
    else if (slope < 0) hi = std::min(hi, -value / slope);
    else if (value < 0) hi = -1;
  };
  const double t = dot(a, d), dt = dot(e, d);
  keepAbove(t, dt);
  const Vec3d p = along(a, d, -t), dp = along(e, d, -dt); // off the ray
  const double r = reach.at(t), dr = reach.perDistance * dt;
  const double qa = dot(dp, dp) - dr * dr, qb = dot(p, dp) - r * dr, qc = dot(p, p) - r * r;
  const double disc = qb * qb - qa * qc;
  const double scale = dot(e, e);
  if (std::abs(qa) <= 1e-14 * scale) { // as steep as the cone itself
    keepAbove(-qc, -2 * qb);
  } else if (qa > 0) {
    if (disc < 0) return std::nullopt;
    const double root = std::sqrt(disc);
    lo = std::max(lo, (-qb - root) / qa);
    hi = std::min(hi, (-qb + root) / qa);
  } else if (disc >= 0) { // it stays inside from one root on, away from the origin
    const double root = std::sqrt(disc);
    if (dt > 0) lo = std::max(lo, (-qb - root) / qa);
    else hi = std::min(hi, (-qb + root) / qa);
  }
  if (!(lo <= hi)) return std::nullopt;
  const double off = dot(dp, dp);
  return along(a, e, std::clamp(off > 0 ? -dot(p, dp) / off : lo, lo, hi));
}

} // namespace

float PickWidth::point(double distance) const {
  const double by = attenuation.x + attenuation.y * distance + attenuation.z * distance * distance;
  const double size = by > 0 ? std::min(std::max(pointScale / by, double{pointMin}), double{pointMax})
                             : pointMax;
  return std::max(pixels, static_cast<float>(size));
}

float PickWidth::most() const { return std::max(pixels, pointMax); }

template <class BoxOf, class Enter, class Test>
void PickMesh::visitPrimitives(std::size_t count, const BoxOf &boxOf, const Enter &enter,
                               const Test &test) const {
  if (!primitives_ && (count <= kScanAlways || !std::exchange(queried_, true))) {
    for (std::size_t i = 0; i < count; ++i) test(i);
    return;
  }
  if (!primitives_) {
    std::vector<Aabb> boxes(count);
    for (std::size_t i = 0; i < count; ++i) boxes[i] = boxOf(i);
    primitives_.emplace(boxes);
  }
  primitives_->visit(kNoLimit, enter, test);
}

std::optional<NarrowHit> PickMesh::closestSplat(const Ray &local) const {
  if (!mesh_.splats) return std::nullopt;
  std::optional<NarrowHit> best;
  std::size_t nearest = 0;
  const auto limit = [&] { return best ? double{best->t} : kNoLimit; };
  visitPrimitives(mesh_.splats->count(), [&](std::size_t i) { return splatBox(mesh_, i); },
      [&](const Aabb &box) { return boxEntry(local, box, limit()); },
      [&](std::size_t i) {
        const auto hit = extract::raySplat(*mesh_.splats, i, mesh_.positions[i], local.origin, local.direction);
        if (hit && (!best || hit->first < best->t || (hit->first == best->t && i < nearest))) {
          best.emplace();
          best->t = hit->first;
          best->normal = hit->second;
          nearest = i;
        }
        return limit();
      });
  return best;
}

bool PickMesh::thin() const {
  return !mesh_.splats && mesh_.topology != extract::Topology::Triangles && !mesh_.indices.empty();
}

std::optional<ThinHit> PickMesh::closestThin(const Ray &ray, const Mat4 &world, const RayReach &pixel,
                                             const PickWidth &width) const {
  const double length = std::hypot(double{ray.direction.x}, double{ray.direction.y}, double{ray.direction.z});
  const Vec3d origin{ray.origin.x, ray.origin.y, ray.origin.z};
  if (!thin() || !(length > 0) || !std::isfinite(length) || !finite(origin)) return std::nullopt;
  const Vec3d direction{ray.direction.x / length, ray.direction.y / length, ray.direction.z / length};
  const bool lines = mesh_.topology == extract::Topology::Lines;
  const std::size_t corners = lines ? 2 : 1;
  const auto corner = [&](std::size_t i, std::size_t k) -> const SFVec3f & {
    return mesh_.positions[mesh_.indices[corners * i + k]];
  };
  const RayReach most = pixel.scaled(lines ? width.pixels : width.most());
  std::optional<Vec3d> best; // from the origin
  double distance = kNoLimit;
  std::size_t nearest = 0;
  visitPrimitives(mesh_.indices.size() / corners, [&](std::size_t i) {
        Aabb box;
        for (std::size_t k = 0; k < corners; ++k) box.expand(corner(i, k));
        return box;
      },
      [&](const Aabb &box) { return thinEntry(origin, direction, box, world, most); },
      [&](std::size_t i) {
        const Vec3d a = placed(world, corner(i, 0)) - origin;
        std::optional<Vec3d> hit;
        if (lines) {
          hit = hitSegment(a, placed(world, corner(i, 1)) - origin - a, direction, most);
        } else if (const double t = dot(a, direction); t >= 0) {
          const Vec3d off = along(a, direction, -t);
          const double reach = pixel.at(t) * width.point(std::sqrt(dot(a, a)));
          if (dot(off, off) <= reach * reach) hit = a;
        }
        if (!hit || !finite(*hit)) return distance;
        const double d = std::sqrt(dot(*hit, *hit));
        if (d < distance || (d == distance && i < nearest)) {
          best = hit;
          distance = d;
          nearest = i;
        }
        return distance;
      });
  if (!best) return std::nullopt;
  return ThinHit{{static_cast<float>(origin.x + best->x), static_cast<float>(origin.y + best->y),
                  static_cast<float>(origin.z + best->z)},
                 static_cast<float>(distance)};
}

std::optional<NarrowHit> PickMesh::closest(const Ray &local) const {
  std::optional<NarrowHit> best;
  const auto enter = [&](const Aabb &box) {
    return mayHitBox(local, box, best ? best->t : std::numeric_limits<double>::infinity());
  };
  const auto test = [&](std::size_t first, std::size_t last) {
    testTriangles(mesh_, local, first, last, best);
  };
  descend(enter, test);
  if (!best || !unmapped_) return finish(mesh_, best);
  Aabb bounds;
  for (const Aabb &box : levels_.back()) bounds.unionWith(box);
  const auto corner = [&](std::size_t k) -> const SFVec3f & {
    return mesh_.positions[mesh_.indices[std::size_t{best->triangleIndex} * 3 + k]];
  };
  return onUnmappedTriangle(*best, bounds, corner(0), corner(1), corner(2));
}

} // namespace x3d::runtime
