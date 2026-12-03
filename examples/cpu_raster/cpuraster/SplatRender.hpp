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

inline void drawSplats(Framebuffer &fb, const std::vector<const runtime::extract::RenderItem *> &items,
                       const runtime::Mat4 &view, const runtime::Mat4 &proj) {
  using splat_detail::toSrgb;
  for (const runtime::extract::ProjectedSplat &s :
       runtime::extract::projectSplats(items, view, proj, fb.width(), fb.height())) {
    glsl::vec4 color{s.color.r, s.color.g, s.color.b, 0};
    if (s.linearColor) color = {toSrgb(color.x), toSrgb(color.y), toSrgb(color.z), 0};
    const int x0 = std::max(0, static_cast<int>(std::floor(s.x - s.radius)));
    const int x1 = std::min(fb.width() - 1, static_cast<int>(std::ceil(s.x + s.radius)));
    const int y0 = std::max(0, static_cast<int>(std::floor(s.y - s.radius)));
    const int y1 = std::min(fb.height() - 1, static_cast<int>(std::ceil(s.y + s.radius)));
    for (int py = y0; py <= y1; ++py)
      for (int px = x0; px <= x1; ++px) {
        const float dx = px + 0.5f - s.x, dy = py + 0.5f - s.y;
        const float power = -0.5f * (s.conicA * dx * dx + 2.0f * s.conicB * dx * dy + s.conicC * dy * dy);
        if (power > 0.0f || power < -4.5f) continue; // beyond 3 sigma
        color.w = std::min(0.99f, s.color.a * std::exp(power));
        if (color.w < 1.0f / 255.0f || s.depth >= fb.depth(px, py)) continue;
        fb.blendColor(px, py, color);
      }
  }
}

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_SPLAT_RENDER_HPP
