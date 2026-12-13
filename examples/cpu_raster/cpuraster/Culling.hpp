// Visibility tests for a single placement in one camera or light view.
#ifndef X3D_CPURASTER_CULLING_HPP
#define X3D_CPURASTER_CULLING_HPP

#include "Aabb.hpp"
#include "Rasterizer.hpp"
#include "RenderPlacement.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace x3d::cpuraster::culling {

namespace ex = runtime::extract;

// The feed shares immutable meshes across USE placements. Bound the positions
// actually drawn, once per mesh per frame. Skins and particles have temporary,
// view-dependent meshes whose addresses must never enter the table.
class MeshBounds {
public:
  runtime::Aabb get(const ex::RenderItem &item, const ex::MeshData &mesh) {
    if (&mesh != item.mesh.get()) return compute(mesh);
    auto [it, inserted] = local_.try_emplace(&mesh);
    if (inserted) it->second = compute(mesh);
    return it->second;
  }

private:
  static runtime::Aabb compute(const ex::MeshData &mesh) {
    runtime::Aabb box;
    for (const auto &p : mesh.positions) {
      if (!(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z))) return {};
      box.expand(p);
    }
    return box;
  }

  std::unordered_map<const ex::MeshData *, runtime::Aabb> local_;
};

// Test the transformed box by pulling the plane back into mesh space. Its
// maximum is at the corner selected by the signs of the coefficients. Allow
// for float dot products and clipping even when large terms cancel.
inline bool outside(const runtime::Aabb &box, const glsl::mat4 &matrix, glsl::vec4 plane) {
  const glsl::vec4 lo(box.min, 1), hi(box.max, 1);
  double maximum = 0, magnitude = 0;
  for (int col = 0; col < 4; ++col) {
    double coefficient = 0, scale = 0;
    for (int row = 0; row < 4; ++row) {
      const double term = double(matrix.m[4 * col + row]) * plane[row];
      coefficient += term;
      scale += std::abs(term);
    }
    maximum += coefficient * (coefficient < 0 ? lo[col] : hi[col]);
    magnitude += scale * std::max(std::abs(lo[col]), std::abs(hi[col]));
  }
  constexpr double tolerance = 32 * std::numeric_limits<float>::epsilon();
  return magnitude < std::numeric_limits<float>::max() / 4 &&
         maximum < -tolerance * std::max(1.0, magnitude);
}

// Coverage uses vertices rounded to 1/16 pixel. A covered sample can therefore
// lie 1/32 pixel outside the unsnapped triangle on each axis. At 4x the pixel
// centre used for ClipPlane can be another 3/8 pixel away. The colour far
// test also uses interpolated depth. For these planes a box alone cannot
// guarantee rejection. Check only box rejects, using positions alone.
inline bool rejectsFragments(const ex::MeshData &mesh, const glsl::mat4 &mv,
                             const glsl::mat4 &mvp, const ex::ViewportRegion &region,
                             int samples, bool shadow, const glsl::vec4 *plane) {
  // Keep 1/16 pixel offsets exactly representable and leave ample headroom
  // for the products and reciprocals in float interpolation.
  constexpr float limit = 0x1p20f;
  if (plane && !(std::abs(plane->w) < limit)) return false;
  for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    std::array<glsl::vec4, 3> clip;
    for (int k = 0; k < 3; ++k) {
      auto &c = clip[k];
      c = mvp * glsl::vec4(mesh.positions[mesh.indices[i + k]], 1);
      // Let the ordinary clipper handle polygons that need new vertices.
      if (!(c.w > 1 / limit && c.w < limit && c.z >= -c.w)) return false;
      if (shadow && (c.z < 0 || c.z > c.w || std::abs(c.x) > c.w || std::abs(c.y) > c.w))
        return false;
    }
    raster_detail::ScreenTriangle screen;
    if (!screen.setup(clip[0], clip[1], clip[2], region, true, false)) continue;
    std::array<double, 3> distance;
    double scale = 1;
    for (int k = 0; k < 3; ++k) {
      if (!(std::abs(screen.x[k]) < limit && std::abs(screen.y[k]) < limit &&
            std::abs(screen.z[k]) < limit)) return false;
      if (plane) {
        const auto eye = mv * glsl::vec4(mesh.positions[mesh.indices[i + k]], 1);
        double d = plane->w, size = std::abs(d);
        for (int j = 0; j < 3; ++j) {
          if (!(std::abs(eye[j]) < limit && std::abs((*plane)[j]) < limit)) return false;
          const double term = double(eye[j]) * (*plane)[j];
          d += term;
          size += std::abs(term);
        }
        distance[k] = -d * screen.invw[k]; // numerator of the perspective-correct plane test
        scale = std::max(scale, size * screen.invw[k]);
      } else {
        distance[k] = double(screen.z[k]) - 1;
        scale = std::max(scale, std::abs(distance[k]) + 1);
      }
    }
    const auto span = [](const auto &a) { return double(std::ranges::max(a)) - std::ranges::min(a); };
    const double dx = span(screen.x), dy = span(screen.y);
    const double radius = plane && samples == 4 ? 13.0 / 32 : 1.0 / 32;
    // A linear interpolant's gradient is bounded by twice its range times
    // the opposite screen extent divided by the area. Bound roundoff in the
    // float edges and weighted sums separately, including thin triangles.
    const double error = 64 * std::numeric_limits<float>::epsilon() * (dx + 1) * (dy + 1);
    const auto above = [&](const auto &values, double magnitude, double threshold) {
      return std::abs(screen.area2) * (std::ranges::min(values) - threshold) >
             2 * radius * (dx + dy) * span(values) + error * magnitude;
    };
    if (!above(distance, scale, 0) ||
        (plane && !above(screen.invw, std::ranges::max(screen.invw), 1e-12)))
      return false;
  }
  return true;
}

inline bool culled(const ex::RenderItem &item, const ex::MeshData &mesh,
                   const runtime::Aabb &box, const glsl::mat4 &view, const glsl::mat4 &proj,
                   const ex::ViewportRegion &region, int samples, bool shadow = false) {
  if (box.empty) return false;
  const glsl::mat4 model(item.worldTransform);
  const auto mv = view * model;
  // Match the rasterizer's matrix association, including the line path.
  const auto mvp = mesh.topology == ex::Topology::Lines ? proj * view * model : proj * mv;
  if (outside(box, mvp, {0, 0, 1, shadow ? 0.0f : 1.0f})) return true;
  const bool triangles = mesh.topology == ex::Topology::Triangles;
  // The colour pass clips triangles only at the near plane. When the box
  // crosses the eye, leave the perspective divide to the clipped polygon.
  if (!shadow && triangles && !outside(box, mvp, {0, 0, 0, -1})) return false;
  if (outside(box, mvp, {1, 0, 0, 1}) || outside(box, mvp, {-1, 0, 0, 1}) ||
      outside(box, mvp, {0, 1, 0, 1}) || outside(box, mvp, {0, -1, 0, 1})) return true;
  if (outside(box, mvp, {0, 0, -1, 1}) &&
      (shadow || !triangles || rejectsFragments(mesh, mv, mvp, region, samples, shadow, nullptr)))
    return true;
  // Lines and points clip the segment or centre to the frustum before
  // stamping their footprint. Only triangles evaluate user clip planes.
  if (triangles) {
    for (const auto &cp : item.clipPlanes) {
      if (!outside(box, model, cp.planeWorld)) continue;
      const glsl::vec4 eye(runtime::transformPlane(runtime::Mat4{view.m}, cp.planeWorld));
      if (rejectsFragments(mesh, mv, mvp, region, samples, shadow, &eye)) return true;
    }
  }
  return false;
}

} // namespace x3d::cpuraster::culling
#endif // X3D_CPURASTER_CULLING_HPP
