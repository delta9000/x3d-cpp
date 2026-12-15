// SplatRender.hpp — draws X3D 4.1 GaussianSplats (RenderItems whose mesh
// carries MeshData::splats) with the Mip-Splatting filters (ADR-0116): back to front,
// alpha = opacity * G(x) cut at 3 sigma, depth-tested without writing depth.
// Splats in LIN_REC709_DISPLAY are encoded to sRGB per splat before blending
// into the sRGB framebuffer, an approximation of blending in linear space and
// converting the result.
#ifndef X3D_CPURASTER_SPLAT_RENDER_HPP
#define X3D_CPURASTER_SPLAT_RENDER_HPP

#include "Framebuffer.hpp"
#include "SceneExtractor.hpp"
#include "SplatLod.hpp"
#include "SplatProjection.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace x3d::cpuraster {

namespace splat_detail {
// projectSplats already dilates the ellipse and discards its original area.
// Project here so each convolution can preserve the integral of its input.
inline bool ellipse(ex::ProjectedSplat &out, const Kernel &kernel,
                    const vec3 &jx, const vec3 &jy) {
  // Project the smoothed covariance using the rows of J V M.
  const auto &c6 = kernel.covariance;
  glsl::mat3 sigma;
  sigma.m = {c6[0], c6[1], c6[2], c6[1], c6[3], c6[4], c6[2], c6[4], c6[5]};
  const vec3 y = sigma * jy;
  const float xx = dot(jx, sigma * jx), xy = dot(jx, y), yy = dot(jy, y);
  constexpr float mip = 0.3f; // pixel squared, also at 4x MSAA
  const float a = xx + mip, c = yy + mip;
  const float area2 = xx * yy - xy * xy, det = a * c - xy * xy;
  if (!(area2 > 0 && det > 0 && std::isfinite(det))) return false;
  out.color.a = kernel.opacity * std::sqrt(area2 / det);
  if (!(out.color.a >= 1.0f / 255.0f)) return false;
  out.conicA = c / det;
  out.conicB = -xy / det;
  out.conicC = a / det;
  const float mid = 0.5f * (a + c);
  out.radius = std::ceil(3.0f * std::sqrt(mid + std::sqrt(std::max(0.0f, mid * mid - det))));
  return std::isfinite(out.radius);
}

inline vec3 column(const runtime::Mat4 &m, int i) {
  return {m.m[4 * i], m.m[4 * i + 1], m.m[4 * i + 2]};
}

// Keep the SDK's complete distance sequence (including culled entries) so
// std::sort orders ties identically across placements and both renderers.
struct Entry {
  float distance;
  std::size_t index;
};
constexpr std::size_t culled = std::numeric_limits<std::size_t>::max();

inline void project(const std::vector<const ex::RenderItem *> &items,
                    const runtime::Mat4 &view, const runtime::Mat4 &proj, float w, float h,
                    std::vector<Entry> &order, std::vector<ex::ProjectedSplat> &visible) {
  auto *lod = SplatLod::active();
  std::size_t count = 0, placements = 0;
  for (const auto *item : items) {
    if (!item->mesh->splats) continue;
    const auto n = item->mesh->splats->count();
    if (n > std::min(order.max_size(), visible.max_size()) - count)
      throw std::length_error("too many splats to project");
    count += n;
    if (n) ++placements;
  }
  std::size_t available = lod ? std::min(count, lod->budget) : count;
  order.reserve(available);
  visible.reserve(available);
  const vec3 eye = column(view.inverse(), 3);
  const float fx = proj.m[0] * w * 0.5f, fy = proj.m[5] * h * 0.5f;
  for (const auto *item : items) {
    if (!item->mesh->splats || !item->mesh->splats->count()) continue;
    const auto &data = *item->mesh->splats;
    const auto &model = item->worldTransform;
    const auto mv = view * model;
    const vec3 mx = normalize(column(model, 0)), my = normalize(column(model, 1)),
               mz = normalize(column(model, 2));
    const auto localRow = [&](vec3 j) {
      return vec3{dot(j, column(mv, 0)), dot(j, column(mv, 1)), dot(j, column(mv, 2))};
    };
    const Hierarchy *tree = nullptr;
    const auto n = data.count();
    std::vector<Index> ids;
    if (lod) {
      if (!available) break;
      --placements;
      const auto limit = available <= placements ? 1 : !placements ? available :
          std::min(available-placements, splitBudget(available, count, n));
      tree = &lod->hierarchy(*item);
      ids = cut(*tree, mv, proj, w, h, lod->pixels, limit);
      count -= n;
      available = std::min(count, available-ids.size());
      lod->selected += ids.size();
      if (ids.size() == n) tree = nullptr; // Original mesh order, including ties.
    }
    const auto selected = tree ? ids.size() : n;
    for (std::size_t j = 0; j < selected; ++j) {
      const std::size_t i = tree ? ids[j] : j;
      const Parent *parent = i < n ? nullptr : &tree->parents[i-n];
      const auto world = model.transformPoint(parent ? parent->centre.toSF() : item->mesh->positions[i]);
      const vec3 d = vec3(world) - eye;
      order.push_back({dot(d, d), culled});
      if ((parent ? parent->kernel.opacity : data.opacities[i]) <= 0) continue;
      const vec3 t = view.transformPoint(world);
      const auto clip = glsl::mat4(proj) * glsl::vec4(t, 1);
      if (t.z >= -1e-4f || clip.w <= 1e-6f) continue;
      ex::ProjectedSplat s;
      s.depth = clip.z / clip.w;
      if (s.depth < -1 || s.depth > 1) continue;
      s.x = (clip.x / clip.w * 0.5f + 0.5f) * w;
      s.y = (clip.y / clip.w * 0.5f + 0.5f) * h;
      // For an orthographic camera w=1 and its derivative is zero.
      const float dw = -proj.m[11] / (clip.w * clip.w);
      if (!ellipse(s, parent ? parent->kernel : smoothKernel(data, i),
                   localRow({fx / clip.w, 0, fx * t.x * dw}),
                   localRow({0, fy / clip.w, fy * t.y * dw}))) continue;
      if (s.x + s.radius < 0 || s.x - s.radius > w || s.y + s.radius < 0 || s.y - s.radius > h)
        continue;
      const vec3 dir{dot(mx, d), dot(my, d), dot(mz, d)};
      const auto rgb = ex::splatColor(parent ? tree->colours : data, parent ? i-n : i,
                                      (length(dir) > 0 ? normalize(dir) : vec3{0, 0, -1}).toSF());
      s.color = {std::min(rgb.x, 1.0f), std::min(rgb.y, 1.0f), std::min(rgb.z, 1.0f), s.color.a};
      s.linearColor = data.linearColor;
      order.back().index = visible.size();
      visible.push_back(s);
    }
  }
  std::sort(order.begin(), order.end(), [](const Entry &a, const Entry &b) { return a.distance > b.distance; });
}

// With byte inputs source-over has an odd denominator (255), so a
// half-byte tie cannot depend on the backend's blend rounding mode.
inline float unorm8(float c) {
  return std::floor(c * 255.0f + 0.5f) / 255.0f;
}

// Match WGSL at alpha rounding boundaries. Reduce [-4.5, 0] to
// [-ln(2)/2, ln(2)/2], where the degree-seven Taylor error is below 8e-9.
inline float gaussian(float power) {
  constexpr float ln2 = 0.69314718056f;
  const int k = static_cast<int>(0.5f - power / ln2);
  const float r = power + k * ln2;
  float p = 1.0f / 5040;
  for (float c : {1.0f / 720, 1.0f / 120, 1.0f / 24, 1.0f / 6, 0.5f, 1.0f, 1.0f})
    p = p * r + c;
  return p / (1 << k);
}
} // namespace splat_detail

// Draw into `region` of `fb` (a layer's viewport): splats project onto the
// region's pixels and are clipped to it.
inline void drawSplats(Framebuffer &fb, const std::vector<const runtime::extract::RenderItem *> &items,
                       const runtime::Mat4 &view, const runtime::Mat4 &proj,
                       const runtime::extract::ViewportRegion &region) {
  using splat_detail::unorm8;
  if (region.empty() || items.empty()) return;
  const int left = std::max(0, region.x), bottom = std::max(0, region.y);
  const int right = std::min(fb.width(), region.x + region.width) - 1;
  const int top = std::min(fb.height(), region.y + region.height) - 1;
  std::vector<splat_detail::Entry> order;
  std::vector<runtime::extract::ProjectedSplat> visible;
  splat_detail::project(items, view, proj, region.width, region.height, order, visible);
  for (const auto &e : order) {
    if (e.index == splat_detail::culled) continue;
    const auto &s = visible[e.index];
    glsl::vec3 rgb{s.color.r, s.color.g, s.color.b};
    if (s.linearColor) rgb = glsl::linearToSRGB(rgb);
    glsl::vec4 color{unorm8(rgb.x), unorm8(rgb.y), unorm8(rgb.z), 0};
    const float sx = s.x + static_cast<float>(region.x), sy = s.y + static_cast<float>(region.y);
    const int x0 = static_cast<int>(std::max<float>(left, std::floor(sx - s.radius)));
    const int x1 = static_cast<int>(std::min<float>(right, std::ceil(sx + s.radius)));
    const int y0 = static_cast<int>(std::max<float>(bottom, std::floor(sy - s.radius)));
    const int y1 = static_cast<int>(std::min<float>(top, std::ceil(sy + s.radius)));
    for (int py = y0; py <= y1; ++py)
      for (int px = x0; px <= x1; ++px) {
        const float dx = px - region.x + 0.5f - s.x, dy = py - region.y + 0.5f - s.y;
        const float power = -0.5f * (s.conicA * dx * dx + 2.0f * s.conicB * dx * dy + s.conicC * dy * dy);
        if (!(power <= 0.0f && power >= -4.5f)) continue; // beyond 3 sigma
        const float alpha = std::min(0.99f, s.color.a * splat_detail::gaussian(power));
        if (alpha < 1.0f / 255.0f) continue;
        color.w = unorm8(alpha);
        fb.fragment(px, py, s.depth, color, /*blend=*/true);   // depth-tested per sample
      }
  }
}

inline void drawSplats(Framebuffer &fb, const std::vector<const runtime::extract::RenderItem *> &items,
                       const runtime::Mat4 &view, const runtime::Mat4 &proj) {
  drawSplats(fb, items, view, proj,
             {0, 0, fb.width(), fb.height(),
              static_cast<float>(fb.width()) / static_cast<float>(std::max(1, fb.height()))});
}

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_SPLAT_RENDER_HPP
