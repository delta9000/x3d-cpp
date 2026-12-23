#include "TriangleSegmentIndex.hpp"

#include "Vec3.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace x3d::runtime {

namespace {

constexpr float kEdge = 1e-6f;
constexpr std::size_t kLeafSize = 4;
constexpr std::array<float SFVec3f::*, 3> kAxes{&SFVec3f::x, &SFVec3f::y, &SFVec3f::z};

bool finite(const SFVec3f &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

} // namespace

TriangleSegmentIndex::TriangleSegmentIndex(const extract::MeshData &mesh) {
  std::vector<Triangle> source;
  std::vector<Box> boxes;
  source.reserve(mesh.indices.size() / 3);
  boxes.reserve(mesh.indices.size() / 3);
  for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    const SFVec3f &a = mesh.positions[mesh.indices[i]];
    const SFVec3f &b = mesh.positions[mesh.indices[i + 1]];
    const SFVec3f &c = mesh.positions[mesh.indices[i + 2]];
    const Triangle t{a, vec3::sub(b, a), vec3::sub(c, a), static_cast<std::uint32_t>(i / 3)};
    if (!finite(a) || !finite(t.edge1) || !finite(t.edge2)) continue;
    Box box;
    for (const auto axis : kAxes) {
      const float lo = std::min({a.*axis, b.*axis, c.*axis});
      const float hi = std::max({a.*axis, b.*axis, c.*axis});
      // The plane test rounds, so a hit can land just outside the exact box.
      const float pad = 1e-5f * std::max(std::fabs(lo), std::fabs(hi));
      box.min.*axis = lo - pad;
      box.max.*axis = hi + pad;
    }
    source.push_back(t);
    boxes.push_back(box);
  }
  if (source.empty()) return;
  std::vector<std::uint32_t> ids(source.size());
  for (std::size_t i = 0; i < ids.size(); ++i) ids[i] = static_cast<std::uint32_t>(i);
  triangles_.reserve(source.size());
  build(boxes, ids, 0, ids.size(), source);
}

// Splits at the median, so the depth is log2 of the triangle count.
void TriangleSegmentIndex::build(std::vector<Box> &boxes, std::vector<std::uint32_t> &ids,
                                 std::size_t first, std::size_t last,
                                 const std::vector<Triangle> &source) {
  Box box = boxes[ids[first]];
  for (std::size_t i = first + 1; i < last; ++i)
    for (const auto axis : kAxes) {
      box.min.*axis = std::min(box.min.*axis, boxes[ids[i]].min.*axis);
      box.max.*axis = std::max(box.max.*axis, boxes[ids[i]].max.*axis);
    }
  const std::size_t self = nodes_.size();
  nodes_.push_back({box, 0, 0});
  if (last - first <= kLeafSize) {
    nodes_[self].next = static_cast<std::uint32_t>(triangles_.size());
    nodes_[self].count = static_cast<std::uint32_t>(last - first);
    for (std::size_t i = first; i < last; ++i) triangles_.push_back(source[ids[i]]);
    return;
  }
  auto widest = kAxes[0];
  for (const auto axis : kAxes)
    if (0.5f * (box.max.*axis) - 0.5f * (box.min.*axis) >
        0.5f * (box.max.*widest) - 0.5f * (box.min.*widest))
      widest = axis;
  const auto centre = [&](std::uint32_t id) {
    return 0.5f * (boxes[id].min.*widest) + 0.5f * (boxes[id].max.*widest);
  };
  const std::size_t middle = first + (last - first) / 2;
  const auto at = [&](std::size_t i) { return ids.begin() + static_cast<std::ptrdiff_t>(i); };
  std::nth_element(at(first), at(middle), at(last),
                   [&](std::uint32_t a, std::uint32_t b) { return centre(a) < centre(b); });
  build(boxes, ids, first, middle, source);
  nodes_[self].next = static_cast<std::uint32_t>(nodes_.size());
  build(boxes, ids, middle, last, source);
}

std::optional<TriangleSegmentIndex::Hit> TriangleSegmentIndex::firstHit(const SFVec3f &p0,
                                                                        const SFVec3f &p1,
                                                                        float after) const {
  if (nodes_.empty()) return std::nullopt;
  const SFVec3f d = vec3::sub(p1, p0);
  const Box reach{{std::min(p0.x, p1.x), std::min(p0.y, p1.y), std::min(p0.z, p1.z)},
                  {std::max(p0.x, p1.x), std::max(p0.y, p1.y), std::max(p0.z, p1.z)}};
  const Triangle *nearest = nullptr;
  float nearestT = 0.0f;
  // One pending right child per level; 2^32 triangles need 32 levels.
  std::array<std::uint32_t, 40> pending;
  std::size_t depth = 0;
  std::uint32_t at = 0;
  for (;;) {
    const Node &node = nodes_[at];
    const bool meets = reach.min.x <= node.box.max.x && reach.max.x >= node.box.min.x &&
                       reach.min.y <= node.box.max.y && reach.max.y >= node.box.min.y &&
                       reach.min.z <= node.box.max.z && reach.max.z >= node.box.min.z;
    if (meets && node.count == 0) {
      pending[depth++] = node.next;
      ++at;
      continue;
    }
    if (meets)
      for (std::uint32_t i = node.next; i < node.next + node.count; ++i) {
        const Triangle &tri = triangles_[i];
        const SFVec3f pv = vec3::cross(d, tri.edge2);
        const float det = vec3::dot(tri.edge1, pv);
        if (std::fabs(det) < 1e-12f) continue;
        const SFVec3f tv = vec3::sub(p0, tri.origin);
        const SFVec3f qv = vec3::cross(tv, tri.edge1);
        const float inv = 1.0f / det;
        const float t = vec3::dot(tri.edge2, qv) * inv;
        // Written so that an overflowed product rejects the triangle.
        if (!(t > after && t <= 1.0f)) continue;
        const float u = vec3::dot(tv, pv) * inv;
        const float v = vec3::dot(d, qv) * inv;
        // A little past each edge, so rounding leaves no crack between neighbours.
        if (!(u >= -kEdge && v >= -kEdge && u + v <= 1.0f + kEdge)) continue;
        if (!nearest || t < nearestT || (t == nearestT && tri.order < nearest->order)) {
          nearest = &tri;
          nearestT = t;
        }
      }
    if (depth == 0) break;
    at = pending[--depth];
  }
  if (!nearest) return std::nullopt;
  return Hit{nearestT, vec3::normalize(vec3::cross(nearest->edge1, nearest->edge2))};
}

} // namespace x3d::runtime
