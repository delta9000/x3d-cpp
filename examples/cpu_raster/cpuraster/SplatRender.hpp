// SplatRender.hpp — draws X3D 4.1 GaussianSplats (RenderItems whose mesh
// carries MeshData::splats) with the Mip-Splatting filters (ADR-0116): back to front,
// alpha = opacity * G(x) cut at 3 sigma, depth-tested without writing depth.
// Each sample accumulates in linear light until the layer ends (ADR-0120).
#ifndef X3D_CPURASTER_SPLAT_RENDER_HPP
#define X3D_CPURASTER_SPLAT_RENDER_HPP

#include "Framebuffer.hpp"
#include "SceneExtractor.hpp"
#include "SplatLod.hpp"
#include "SplatProjection.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>

namespace x3d::cpuraster {

namespace splat_detail {
namespace ex = runtime::extract;
using glsl::vec3;

// ADR-0121: the options, and the hierarchies kept per mesh with their build time.
struct SplatLod {
  double pixels = 1;
  std::size_t budget = 0;
  double buildMs = 0;
  std::size_t selected = 0;
  std::map<std::weak_ptr<const ex::MeshData>, ex::SplatHierarchy, std::owner_less<>> cache;

  const ex::SplatHierarchy &tree(const ex::RenderItem &item) {
    const auto start = std::chrono::steady_clock::now();
    const auto [entry, built] = cache.try_emplace(item.mesh, *item.mesh);
    if (built)
      buildMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return entry->second;
  }

  std::vector<ex::RenderItem> select(const std::vector<const ex::RenderItem *> &items,
                                     const runtime::Mat4 &view, const runtime::Mat4 &proj, double width,
                                     double height) {
    std::erase_if(cache, [](const auto &e) { return e.first.expired(); });
    std::vector<ex::RenderItem> result;
    std::vector<ex::SplatLodPlacement> placements;
    for (const auto *item : items) {
      if (!item->mesh->splats) continue;
      result.push_back(*item);
      placements.push_back({item->mesh.get(), &tree(*item), item->worldTransform});
    }
    const auto cut = ex::selectSplats(placements, {view, proj, width, height, pixels, budget});
    for (std::size_t j = 0; j < cut.size(); ++j) {
      selected += cut[j]->splats->count();
      result[j].mesh = cut[j];
    }
    return result;
  }
};

inline thread_local SplatLod lod;

// projectSplats already dilates the ellipse and discards its original area.
// Project here so each convolution can preserve the integral of its input.
inline bool ellipse(ex::ProjectedSplat &out, const ex::SplatData &data, std::size_t i,
                    const vec3 &jx, const vec3 &jy) {
  // Estimate the finest capture pitch in local units. The ratio of the
  // products of principal spreads is sqrt(det(original) / det(smoothed)).
  const vec3 s = data.scales[i];
  const float pitch = std::min({s.x, s.y, s.z});
  const float variance = 0.2f * pitch * pitch;
  const vec3 smooth{std::sqrt(s.x * s.x + variance), std::sqrt(s.y * s.y + variance),
                    std::sqrt(s.z * s.z + variance)};
  float opacity = data.opacities[i];
  if (pitch > 0)
    opacity *= (s.x / smooth.x) * (s.y / smooth.y) * (s.z / smooth.z);

  // Project the smoothed covariance using the rows of J V M.
  const auto c6 = ex::splatCovariance(smooth.toSF(), data.rotations[i]);
  glsl::mat3 sigma;
  sigma.m = {c6[0], c6[1], c6[2], c6[1], c6[3], c6[4], c6[2], c6[4], c6[5]};
  const vec3 y = sigma * jy;
  const float xx = dot(jx, sigma * jx), xy = dot(jx, y), yy = dot(jy, y);
  constexpr float mip = 0.3f; // pixel squared, also at 4x MSAA
  const float a = xx + mip, c = yy + mip;
  const float area2 = xx * yy - xy * xy, det = a * c - xy * xy;
  if (!(area2 > 0 && det > 0 && std::isfinite(det))) return false;
  out.color.a = opacity * std::sqrt(area2 / det);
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
  std::size_t count = 0;
  for (const auto *item : items) {
    if (!item->mesh->splats) continue;
    const auto n = item->mesh->splats->count();
    if (n > std::min(order.max_size(), visible.max_size()) - count)
      throw std::length_error("too many splats to project");
    count += n;
  }
  order.reserve(count);
  visible.reserve(count);
  const vec3 eye = column(view.inverse(), 3);
  const float fx = proj.m[0] * w * 0.5f, fy = proj.m[5] * h * 0.5f;
  for (const auto *item : items) {
    if (!item->mesh->splats) continue;
    const auto &data = *item->mesh->splats;
    const auto &model = item->worldTransform;
    const auto mv = view * model;
    const vec3 mx = normalize(column(model, 0)), my = normalize(column(model, 1)),
               mz = normalize(column(model, 2));
    const auto localRow = [&](vec3 j) {
      return vec3{dot(j, column(mv, 0)), dot(j, column(mv, 1)), dot(j, column(mv, 2))};
    };
    for (std::size_t i = 0; i < data.count(); ++i) {
      const auto world = model.transformPoint(item->mesh->positions[i]);
      const vec3 d = vec3(world) - eye;
      const float distance = dot(d, d);
      order.push_back({std::isnan(distance) ? 0 : distance, culled}); // NaN has no sort order
      if (std::isnan(distance) || data.opacities[i] <= 0) continue;
      const vec3 t = view.transformPoint(world);
      const auto clip = glsl::mat4(proj) * glsl::vec4(t, 1);
      if (t.z >= 0 || clip.w <= 0) continue;
      ex::ProjectedSplat s;
      // Match Rasterizer::toScreen even when rounding 1/w changes a tie.
      s.depth = clip.z * (1.0f / clip.w);
      if (!(s.depth > 0 && s.depth <= 1)) continue;
      s.x = (clip.x / clip.w * 0.5f + 0.5f) * w;
      s.y = (clip.y / clip.w * 0.5f + 0.5f) * h;
      // For an orthographic camera w=1 and its derivative is zero.
      const float dw = -proj.m[11] / (clip.w * clip.w);
      if (!ellipse(s, data, i, localRow({fx / clip.w, 0, fx * t.x * dw}),
                               localRow({0, fy / clip.w, fy * t.y * dw}))) continue;
      if (s.x + s.radius < 0 || s.x - s.radius > w || s.y + s.radius < 0 || s.y - s.radius > h)
        continue;
      const vec3 dir{dot(mx, d), dot(my, d), dot(mz, d)};
      const auto rgb = ex::splatColor(data, i, (length(dir) > 0 ? normalize(dir) : vec3{0, 0, -1}).toSF());
      s.color = {std::min(rgb.x, 1.0f), std::min(rgb.y, 1.0f), std::min(rgb.z, 1.0f), s.color.a};
      s.linearColor = data.linearColor;
      order.back().index = visible.size();
      visible.push_back(s);
    }
  }
  std::sort(order.begin(), order.end(), [&](const Entry &a, const Entry &b) {
    // With LOD, equal distances keep the order of the cut (ADR-0121).
    return a.distance > b.distance || (lod.budget && a.distance == b.distance && a.index < b.index);
  });
}

// Match the shader's x^2.4 = x² fifthRoot(x²), with one Newton step
// to reduce native pow error near final sRGB byte boundaries.
inline vec3 decode(vec3 rgb) {
  auto linear = [](float x) {
    if (x <= 0.04045f) return x / 12.92f;
    const float t = lod.budget ? (x + 0.055f) * (1.0f / 1.055f) : (x + 0.055f) / 1.055f;
    if (lod.budget) {
      // Bracket t^0.4 between t^0.5 and t^0.25 for a common Newton seed.
      const float root = std::sqrt(t);
      float y = (root + std::sqrt(root)) * 0.5f;
      for (int i = 0; i < 4; ++i)
        y += (t * t / (y * y * y * y) - y) * 0.2f;
      return t * t * y;
    }
    const float y = std::pow(t, 0.4f);
    return t * t * (y + (t * t / (y * y * y * y) - y) * 0.2f);
  };
  return {linear(rgb.x), linear(rgb.y), linear(rgb.z)};
}

// Round directly at linear-light half-byte boundaries. Native pow in
// the final sRGB encode can otherwise choose different bytes across devices.
inline vec3 lodEncode(vec3 rgb) {
  static const auto boundaries = [] {
    std::array<float, 255> values{};
    for (std::size_t i = 0; i < values.size(); ++i) {
      const double c = (i + 0.5) / 255;
      values[i] = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    }
    return values;
  }();
  const auto encode = [](float x) {
    return (std::upper_bound(boundaries.begin(), boundaries.end(), x) - boundaries.begin()) / 255.0f;
  };
  return {encode(rgb.x), encode(rgb.y), encode(rgb.z)};
}

// Match the WGSL Gaussian in f32. Reduce [-4.5, 0] to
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
  if (region.empty() || items.empty()) return;
  const int left = std::max(0, region.x), bottom = std::max(0, region.y);
  const int right = std::min(fb.width(), region.x + region.width) - 1;
  const int top = std::min(fb.height(), region.y + region.height) - 1;
  std::vector<splat_detail::Entry> order;
  std::vector<runtime::extract::ProjectedSplat> visible;
  if (splat_detail::lod.budget) {
    const auto cut = splat_detail::lod.select(items, view, proj, region.width, region.height);
    std::vector<const runtime::extract::RenderItem *> selected;
    for (const auto &item : cut) selected.push_back(&item);
    splat_detail::project(selected, view, proj, region.width, region.height, order, visible);
  } else
    splat_detail::project(items, view, proj, region.width, region.height, order, visible);
  if (visible.empty() || right < left || top < bottom) return;
  const std::size_t width = right - left + 1;
  const auto index = [&](int x, int y, int k) {
    return ((y - bottom) * width + (x - left)) * fb.samples() + k;
  };
  // Negative alpha marks untouched samples, which need no transfer conversion.
  std::vector<glsl::vec4> linear(width * (top - bottom + 1) * fb.samples(), {0, 0, 0, -1});
  for (const auto &e : order) {
    if (e.index == splat_detail::culled) continue;
    const auto &s = visible[e.index];
    glsl::vec3 rgb{s.color.r, s.color.g, s.color.b};
    if (!s.linearColor) rgb = splat_detail::decode(rgb);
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
        for (int k = 0; k < fb.samples(); ++k) {
          if (!(s.depth > fb.sampleDepth(px, py, k))) continue;
          auto &dst = linear[index(px, py, k)];
          if (dst.w < 0) {
            const auto bg = fb.sampleColor(px, py, k);
            dst = glsl::vec4(splat_detail::decode(bg.xyz()), bg.w);
          }
          dst = glsl::vec4(rgb, 1) * alpha + dst * (1 - alpha);
        }
      }
  }
  for (int y = bottom; y <= top; ++y)
    for (int x = left; x <= right; ++x)
      for (int k = 0; k < fb.samples(); ++k) {
        const auto &c = linear[index(x, y, k)];
        if (c.w >= 0) {
          const auto rgb = splat_detail::lod.budget ? splat_detail::lodEncode(c.xyz()) : glsl::linearToSRGB(c.xyz());
          fb.setSampleColor(x, y, k, glsl::vec4(rgb, c.w));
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
