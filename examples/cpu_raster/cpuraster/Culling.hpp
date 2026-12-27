// Visibility tests for a single placement in one camera or light view.
#ifndef X3D_CPURASTER_CULLING_HPP
#define X3D_CPURASTER_CULLING_HPP

#include "Visibility.hpp"
#include "Rasterizer.hpp"
#include "RenderPlacement.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace x3d::cpuraster::culling {

namespace ex = runtime::extract;

using ex::MeshBounds;

// Coverage uses vertices rounded to 1/16 pixel. A covered sample can therefore
// lie 1/32 pixel outside the unsnapped triangle on each axis. At 4x the pixel
// centre used for ClipPlane can be another 3/8 pixel away. Check interpolation only for
// placements wholly outside a user plane, using positions alone.
inline bool rejectsFragments(const ex::MeshData &mesh, const glsl::mat4 &mv,
                             const glsl::mat4 &mvp, const ex::ViewportRegion &region,
                             int samples, bool shadow, const glsl::vec4 &plane) {
  // Keep 1/16 pixel offsets exactly representable and leave ample headroom
  // for the products and reciprocals in float interpolation.
  constexpr float limit = 0x1p20f;
  if (!(std::abs(plane.w) < limit)) return false;
  for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    std::array<glsl::vec4, 3> clip;
    for (int k = 0; k < 3; ++k) {
      auto &c = clip[k];
      c = mvp * glsl::vec4(mesh.positions[mesh.indices[i + k]], 1);
      // Let the ordinary clipper handle polygons that need new vertices.
      const float side = raster_detail::clipSide(shadow);
      if (!(c.w > 1 / limit && c.w < limit && raster_detail::inside(c, side)))
        return false;
    }
    raster_detail::ScreenTriangle screen;
    if (!screen.setup(clip[0], clip[1], clip[2], region, true, false)) continue;
    std::array<double, 3> distance;
    double scale = 1;
    for (int k = 0; k < 3; ++k) {
      if (!(std::abs(screen.x[k]) < limit && std::abs(screen.y[k]) < limit &&
            std::abs(screen.z[k]) < limit)) return false;
      const auto eye = mv * glsl::vec4(mesh.positions[mesh.indices[i + k]], 1);
      double d = plane.w, size = std::abs(d);
      for (int j = 0; j < 3; ++j) {
        if (!(std::abs(eye[j]) < limit && std::abs(plane[j]) < limit)) return false;
        const double term = double(eye[j]) * plane[j];
        d += term;
        size += std::abs(term);
      }
      distance[k] = -d * screen.invw[k]; // numerator of the perspective-correct plane test
      scale = std::max(scale, size * screen.invw[k]);
    }
    const auto span = [](const auto &a) { return double(std::ranges::max(a)) - std::ranges::min(a); };
    const double dx = span(screen.x), dy = span(screen.y);
    const double radius = samples == 4 ? 13.0 / 32 : 1.0 / 32;
    // A linear interpolant's gradient is bounded by twice its range times
    // the opposite screen extent divided by the area. Bound roundoff in the
    // float edges and weighted sums separately, including thin triangles.
    const double error = 64 * std::numeric_limits<float>::epsilon() * (dx + 1) * (dy + 1);
    const auto above = [&](const auto &values, double magnitude, double threshold) {
      return std::abs(screen.area2) * (std::ranges::min(values) - threshold) >
             2 * radius * (dx + dy) * span(values) + error * magnitude;
    };
    if (!above(distance, scale, 0) ||
        !above(screen.invw, std::ranges::max(screen.invw), 1e-12))
      return false;
  }
  return true;
}

// The frustum test needs only bounds. Fetch posed corners lazily if a
// user clip plane requires a fragment coverage check.
template <typename FetchMesh>
inline bool culled(const ex::RenderItem &item, ex::Topology topology, FetchMesh fetchMesh,
                   const runtime::Aabb &box, const glsl::mat4 &view, const glsl::mat4 &proj,
                   const ex::ViewportRegion &region, int samples, bool shadow = false) {
  if (box.empty) return false;
  const glsl::mat4 model(item.worldTransform);
  const auto mv = view * model;
  // Match the rasterizer's matrix association, including the line path.
  const auto mvp = topology == ex::Topology::Lines ? proj * view * model : proj * mv;
  if (!item.shaderProgram && !ex::Frustum(runtime::Mat4{mvp.m}).visible(box)) return true;
  // Lines and points clip the segment or centre to the frustum before
  // stamping their footprint. Only triangles evaluate user clip planes.
  if (topology == ex::Topology::Triangles) {
    for (const auto &cp : item.clipPlanes) {
      const glsl::vec4 p(cp.planeWorld);
      if (!ex::pullPlane(item.worldTransform, {p.x, p.y, p.z, p.w}).outside(box)) continue;
      const glsl::vec4 eye(runtime::transformPlane(runtime::Mat4{view.m}, cp.planeWorld));
      if (rejectsFragments(fetchMesh(), mv, mvp, region, samples, shadow, eye)) return true;
    }
  }
  return false;
}

inline bool culled(const ex::RenderItem &item, const ex::MeshData &mesh,
                   const runtime::Aabb &box, const glsl::mat4 &view, const glsl::mat4 &proj,
                   const ex::ViewportRegion &region, int samples, bool shadow = false) {
  return culled(item, mesh.topology, [&]() -> const auto & { return mesh; },
                box, view, proj, region, samples, shadow);
}

} // namespace x3d::cpuraster::culling
#endif // X3D_CPURASTER_CULLING_HPP
