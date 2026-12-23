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
    const auto &w = hit->barycentric;
    const auto &ta = mesh.texcoords[ia], &tb = mesh.texcoords[ib], &tc = mesh.texcoords[ic];
    hit->texCoord = {w.x * ta.x + w.y * tb.x + w.z * tc.x, w.x * ta.y + w.y * tb.y + w.z * tc.y};
  }
  return hit;
}

} // namespace

// Use double slabs like the triangle test, including tiny nonzero directions,
// and allow roundoff at shared edges and zero-thickness boxes.
bool mayHitBox(const Ray &ray, const Aabb &box, double limit) {
  double nearT = 0, farT = limit;
  for (auto axis : {&SFVec3f::x, &SFVec3f::y, &SFVec3f::z}) {
    const double origin = ray.origin.*axis, direction = ray.direction.*axis;
    const double lo = box.min.*axis, hi = box.max.*axis;
    if (direction == 0) {
      if (origin < lo || origin > hi) return false;
      continue;
    }
    double a = (lo - origin) / direction, b = (hi - origin) / direction;
    if (a > b) std::swap(a, b);
    nearT = std::max(nearT, a);
    farT = std::min(farT, b);
  }
  return nearT <= farT + std::abs(farT) * 8 * std::numeric_limits<double>::epsilon();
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
  mesh_.splats = std::move(mesh.splats);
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
