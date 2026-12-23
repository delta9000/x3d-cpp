// SplatProjection.hpp — screen-space X3D 4.1 GaussianSplats for a renderer.
// namespace x3d::runtime::extract.
//
// projectSplats() takes the RenderItems that carry MeshData::splats and a
// camera, and returns every visible splat as a 2D Gaussian, sorted back to
// front by distance from the eye (the KHR_gaussian_splatting cameraDistance
// order) across all items. Each splat's covariance M R S Sᵀ Rᵀ Mᵀ is taken to
// eye space and projected with the affine (EWA) approximation; its colour is
// evaluated from the spherical harmonics along the view direction, rotated
// into the splats' local frame. A renderer draws each one as a quad of
// `radius` pixels around (x, y), with alpha = opacity * exp(-0.5 dᵀ C d) for
// pixel offset d and inverse covariance C (conic), dropping fragments beyond
// 3 sigma (exponent below -4.5), testing but not writing depth.
//
// Pixel coordinates follow the GL convention: origin at the bottom-left
// corner, pixel (i, j) centred at (i + 0.5, j + 0.5).
#ifndef X3D_RUNTIME_EXTRACT_SPLAT_PROJECTION_HPP
#define X3D_RUNTIME_EXTRACT_SPLAT_PROJECTION_HPP

#include "Mat4.hpp"
#include "RenderPlacement.hpp"
#include "Splats.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

namespace x3d::runtime::extract {

struct ProjectedSplat {
  float x = 0, y = 0; // centre in pixels
  float depth = 0;    // NDC z of the centre, in [-1, 1]
  float conicA = 0, conicB = 0, conicC = 0; // inverse 2D covariance [[A B] [B C]]
  float radius = 0;   // 3-sigma bound of the longer axis, in pixels
  SFColorRGBA color;  // reconstructed colour (clamped to [0, 1]) and opacity
  bool linearColor = false; // colorSpace LIN_REC709_DISPLAY
};

namespace splat_projection_detail {
using M3 = std::array<std::array<float, 3>, 3>;
inline M3 upper3(const Mat4 &m) {
  M3 r{};
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col) r[row][col] = m.m[col * 4 + row];
  return r;
}
inline M3 mul(const M3 &a, const M3 &b) {
  M3 r{};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k) r[i][j] += a[i][k] * b[k][j];
  return r;
}
} // namespace splat_projection_detail

// `view` maps world to eye space (looking down -Z); `projection` is a
// perspective matrix; the viewport is width x height pixels. Splats behind the
// eye, outside the depth range, entirely off screen or without a finite
// projection are left out.
inline std::vector<ProjectedSplat> projectSplats(const std::vector<const RenderItem *> &items,
                                                 const Mat4 &view, const Mat4 &projection,
                                                 int width, int height) {
  using splat_projection_detail::M3;
  using splat_projection_detail::mul;
  using splat_projection_detail::upper3;
  struct Entry {
    float distance;
    std::size_t projected;
  };
  const Mat4 eyeFrame = view.inverse();
  const SFVec3f eye{eyeFrame.m[12], eyeFrame.m[13], eyeFrame.m[14]};
  std::vector<Entry> order;
  std::size_t count = 0;
  for (const RenderItem *item : items) {
    if (!item->mesh->splats) continue;
    const std::size_t splats = item->mesh->splats->count();
    if (splats > order.max_size() - count)
      throw std::length_error("too many splats to project");
    count += splats;
  }
  order.reserve(count);

  const float w = static_cast<float>(width), h = static_cast<float>(height);
  const float fx = projection.m[0] * w * 0.5f, fy = projection.m[5] * h * 0.5f;
  const M3 viewRot = upper3(view);
  const auto &p = projection.m;
  constexpr std::size_t culled = std::numeric_limits<std::size_t>::max();
  std::vector<ProjectedSplat> projected;
  projected.reserve(count);
  // Read each placement's splat attributes in mesh order.
  for (const RenderItem *item : items) {
    const MeshData &mesh = *item->mesh;
    if (!mesh.splats) continue;
    const SplatData &s = *mesh.splats;
    const M3 model = upper3(item->worldTransform);
    const M3 a = mul(viewRot, model);
    M3 at{};
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) at[i][j] = a[j][i];
    float columnLength[3];
    for (int col = 0; col < 3; ++col)
      columnLength[col] = std::sqrt(model[0][col] * model[0][col] + model[1][col] * model[1][col] +
                                    model[2][col] * model[2][col]);

    for (std::size_t splat = 0; splat < s.count(); ++splat) {
      const SFVec3f world = item->worldTransform.transformPoint(mesh.positions[splat]);
      const SFVec3f d{world.x - eye.x, world.y - eye.y, world.z - eye.z};
      const float distance = d.x * d.x + d.y * d.y + d.z * d.z;
      order.push_back({std::isnan(distance) ? 0 : distance, culled}); // NaN has no sort order
      const float opacity = s.opacities[splat];
      if (std::isnan(distance) || !(opacity > 0.0f)) continue;
      const SFVec3f t = view.transformPoint(world);
      const float z = -t.z;
      if (z <= 1e-4f) continue; // behind the eye
      const float clipX = p[0] * t.x + p[4] * t.y + p[8] * t.z + p[12];
      const float clipY = p[1] * t.x + p[5] * t.y + p[9] * t.z + p[13];
      const float clipZ = p[2] * t.x + p[6] * t.y + p[10] * t.z + p[14];
      const float clipW = p[3] * t.x + p[7] * t.y + p[11] * t.z + p[15];
      if (clipW <= 1e-6f) continue;
      ProjectedSplat o;
      o.x = (clipX / clipW * 0.5f + 0.5f) * w;
      o.y = (clipY / clipW * 0.5f + 0.5f) * h;
      o.depth = clipZ / clipW;
      if (!(o.depth >= -1.0f && o.depth <= 1.0f)) continue;

      // Eye-space covariance A Σ Aᵀ, A = view rotation * model upper 3x3.
      const auto c6 = splatCovariance(s, splat);
      const M3 sigma = {{{c6[0], c6[1], c6[2]}, {c6[1], c6[3], c6[4]}, {c6[2], c6[4], c6[5]}}};
      const M3 eyeSigma = mul(mul(a, sigma), at);
      // Jacobian of the pixel projection at t.
      const float jac[2][3] = {{fx / z, 0.0f, fx * t.x / (z * z)},
                               {0.0f, fy / z, fy * t.y / (z * z)}};
      float cov[2][2] = {};
      for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 2; ++c)
          for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) cov[r][c] += jac[r][i] * eyeSigma[i][j] * jac[c][j];
      cov[0][0] += 0.3f; // a pixel-sized low-pass, as in the reference rasterizer
      cov[1][1] += 0.3f;
      const float det = cov[0][0] * cov[1][1] - cov[0][1] * cov[1][0];
      if (det <= 0.0f) continue;
      o.conicA = cov[1][1] / det;
      o.conicB = -cov[0][1] / det;
      o.conicC = cov[0][0] / det;
      const float mid = 0.5f * (cov[0][0] + cov[1][1]);
      const float lambda = mid + std::sqrt(std::max(0.1f, mid * mid - det));
      o.radius = std::ceil(3.0f * std::sqrt(lambda));
      if (!std::isfinite(o.x + o.y + o.radius + o.conicA + o.conicB + o.conicC)) continue;
      if (o.x + o.radius < 0 || o.x - o.radius > w || o.y + o.radius < 0 || o.y - o.radius > h)
        continue;

      // View direction in the splats' local frame (the model's normalised columns).
      float local[3] = {0, 0, 0};
      for (int col = 0; col < 3; ++col) {
        const float len = columnLength[col];
        if (len > 0)
          local[col] = (model[0][col] * d.x + model[1][col] * d.y + model[2][col] * d.z) / len;
      }
      const float dl = std::sqrt(local[0] * local[0] + local[1] * local[1] + local[2] * local[2]);
      const SFVec3f dir = dl > 0 ? SFVec3f{local[0] / dl, local[1] / dl, local[2] / dl}
                                 : SFVec3f{0, 0, -1};
      const SFVec3f rgb = splatColor(s, splat, dir);
      o.color = {std::min(rgb.x, 1.0f), std::min(rgb.y, 1.0f), std::min(rgb.z, 1.0f), opacity};
      o.linearColor = s.linearColor;
      order.back().projected = projected.size();
      projected.push_back(o);
    }
  }

  // Sort the same distance sequence as before culling so equal distances
  // retain the existing ordering, including across placements.
  std::sort(order.begin(), order.end(),
            [](const Entry &a, const Entry &b) { return a.distance > b.distance; });
  std::vector<ProjectedSplat> out;
  out.reserve(projected.size());
  for (const Entry &e : order) {
    if (e.projected != culled) out.push_back(projected[e.projected]);
  }
  return out;
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SPLAT_PROJECTION_HPP
