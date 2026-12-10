// SplatRender.hpp — draws X3D 4.1 GaussianSplats (RenderItems whose mesh
// carries MeshData::splats) with the KHR_gaussian_splatting ellipse kernel,
// from the SDK's screen-space splats (SplatProjection.hpp): back to front,
// alpha = opacity * G(x) cut at 3 sigma, depth-tested without writing depth.
// Splats in LIN_REC709_DISPLAY are encoded to sRGB per splat before blending
// into the sRGB framebuffer, an approximation of blending in linear space and
// converting the result.
#ifndef X3D_CPURASTER_SPLAT_RENDER_HPP
#define X3D_CPURASTER_SPLAT_RENDER_HPP

#include "Framebuffer.hpp"
#include "RenderItem.hpp"
#include "SplatProjection.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace x3d::cpuraster {

namespace splat_detail {
inline float toSrgb(float c) {
  c = std::clamp(c, 0.0f, 1.0f);
  return c <= 0.0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}
} // namespace splat_detail

// Draw into `region` of `fb` (a layer's viewport): splats project onto the
// region's pixels and are clipped to it.
inline void drawSplats(Framebuffer &fb, const std::vector<const runtime::extract::RenderItem *> &items,
                       const runtime::Mat4 &view, const runtime::Mat4 &proj,
                       const runtime::extract::ViewportRegion &region) {
  using splat_detail::toSrgb;
  if (region.empty()) return;
  const int left = std::max(0, region.x), bottom = std::max(0, region.y);
  const int right = std::min(fb.width(), region.x + region.width) - 1;
  const int top = std::min(fb.height(), region.y + region.height) - 1;
  for (const runtime::extract::ProjectedSplat &s :
       runtime::extract::projectSplats(items, view, proj, region.width, region.height)) {
    glsl::vec4 color{s.color.r, s.color.g, s.color.b, 0};
    if (s.linearColor) color = {toSrgb(color.x), toSrgb(color.y), toSrgb(color.z), 0};
    const float sx = s.x + static_cast<float>(region.x), sy = s.y + static_cast<float>(region.y);
    const int x0 = std::max(left, static_cast<int>(std::floor(sx - s.radius)));
    const int x1 = std::min(right, static_cast<int>(std::ceil(sx + s.radius)));
    const int y0 = std::max(bottom, static_cast<int>(std::floor(sy - s.radius)));
    const int y1 = std::min(top, static_cast<int>(std::ceil(sy + s.radius)));
    for (int py = y0; py <= y1; ++py)
      for (int px = x0; px <= x1; ++px) {
        const float dx = px + 0.5f - sx, dy = py + 0.5f - sy;
        const float power = -0.5f * (s.conicA * dx * dx + 2.0f * s.conicB * dx * dy + s.conicC * dy * dy);
        if (power > 0.0f || power < -4.5f) continue; // beyond 3 sigma
        color.w = std::min(0.99f, s.color.a * std::exp(power));
        if (color.w < 1.0f / 255.0f) continue;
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
