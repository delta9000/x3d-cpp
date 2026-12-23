// VolumeRender.hpp — draws X3D §41 volumes (RenderItems carrying
// RenderItem::volume) by casting one ray per pixel through the SDK's
// reference evaluator (VolumeTrace.hpp). Each ray stops at the depth already
// in the framebuffer, so opaque geometry inside or in front of a volume hides
// what lies behind it; volumes are blended back to front over the frame and
// do not write depth.
#ifndef X3D_CPURASTER_VOLUME_RENDER_HPP
#define X3D_CPURASTER_VOLUME_RENDER_HPP

#include "Framebuffer.hpp"
#include "RenderItem.hpp"
#include "SceneExtractor.hpp"
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace x3d::cpuraster {

// Draw into `region` of `fb`. `lights` are the pass's world lights, of which
// each volume takes those in scope (§17.2.1.2, ex::lightApplies); with
// `headlight` the viewer's headlight (§23.4.4) joins them. A volume takes its
// LocalFog, else `boundFog`.
inline void drawVolumes(Framebuffer &fb,
                        const std::vector<const runtime::extract::RenderItem *> &items,
                        const std::vector<runtime::extract::LightDesc> &lights, bool headlight,
                        const runtime::extract::FogDesc &boundFog,
                        const std::vector<runtime::extract::LocalFogDesc> &localFogs,
                        const runtime::Mat4 &view, const runtime::Mat4 &proj,
                        const runtime::extract::ViewportRegion &region) {
  namespace ex = runtime::extract;
  using x3d::core::SFColorRGBA;
  using x3d::core::SFVec3f;
  if (region.empty() || items.empty()) return;
  const runtime::Mat4 viewProj = proj * view;
  const auto invVP = viewProj.tryInverse();
  if (!invVP) return;
  const runtime::Mat4 invView = view.inverse();
  ex::LightDesc viewerLight;
  viewerLight.worldDirection = invView.transformDirection({0, 0, -1});
  const glsl::mat4 unproject(*invVP);
  // Back to front by eye depth of the placement origin.
  std::vector<std::pair<float, const ex::RenderItem *>> order;
  for (const ex::RenderItem *it : items) {
    const SFVec3f e = view.transformPoint(it->worldTransform.transformPoint({0, 0, 0}));
    order.emplace_back(e.z, it);
  }
  std::stable_sort(order.begin(), order.end(),
                   [](const auto &a, const auto &b) { return a.first < b.first; });
  const int left = std::max(0, region.x), bottom = std::max(0, region.y);
  const int right = std::min(fb.width(), region.x + region.width);
  const int top = std::min(fb.height(), region.y + region.height);
  for (const auto &[z, it] : order) {
    (void)z;
    if (!it->volume->volumeStyleEnabled()) continue;
    const ex::PreparedVolume prep = ex::prepareVolume(*it->volume);
    if (!prep.ready()) continue;
    const auto invWorld = it->worldTransform.tryInverse();
    if (!invWorld) continue;
    ex::VolumeTraceOptions opt;
    opt.world = it->worldTransform;
    opt.fog = ex::fogOfItem(*it, boundFog, localFogs);
    opt.eye = invView.transformPoint({0, 0, 0});
    for (const ex::LightDesc &L : lights)
      if (ex::lightApplies(L, *it)) opt.lights.push_back(L);
    if (headlight) opt.lights.push_back(viewerLight);
    // Reuse the tracer's voxel spacing and lighting transform across rays.
    ex::detail_volume_trace::Tracer tracer(prep, opt);

    // Screen rectangle of the box (the whole region when a corner is behind
    // the eye).
    int x0 = left, x1 = right, y0 = bottom, y1 = top;
    {
      const SFVec3f d = it->volume->dimensions;
      float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
      bool behind = false;
      for (int c = 0; c < 8; ++c) {
        const SFVec3f p{(c & 1 ? 0.5f : -0.5f) * d.x, (c & 2 ? 0.5f : -0.5f) * d.y,
                        (c & 4 ? 0.5f : -0.5f) * d.z};
        const SFVec3f w = it->worldTransform.transformPoint(p);
        const auto &m = viewProj.m;
        const float cw = m[3] * w.x + m[7] * w.y + m[11] * w.z + m[15];
        if (cw <= 1e-6f) { behind = true; break; }
        const SFVec3f ndc = viewProj.transformPoint(w);
        for (int a = 0; a < 2; ++a) {
          // Clamp before the float->int conversion below: a corner just in front of
          // the eye plane yields NDC far outside int range.
          float v = (a == 0 ? ndc.x : ndc.y) / cw;
          v = std::isfinite(v) ? std::clamp(v, -2.0f, 2.0f) : (v > 0 ? 2.0f : -2.0f);
          lo[a] = std::min(lo[a], v);
          hi[a] = std::max(hi[a], v);
        }
      }
      if (!behind) {
        x0 = std::max(left, region.x + static_cast<int>(std::floor((lo[0] * 0.5f + 0.5f) * region.width)));
        x1 = std::min(right, region.x + static_cast<int>(std::ceil((hi[0] * 0.5f + 0.5f) * region.width)) + 1);
        y0 = std::max(bottom, region.y + static_cast<int>(std::floor((lo[1] * 0.5f + 0.5f) * region.height)));
        y1 = std::min(top, region.y + static_cast<int>(std::ceil((hi[1] * 0.5f + 0.5f) * region.height)) + 1);
      }
    }
    for (int py = y0; py < y1; ++py)
      for (int px = x0; px < x1; ++px) {
        const float nx = (static_cast<float>(px - region.x) + 0.5f) / region.width * 2 - 1;
        const float ny = (static_cast<float>(py - region.y) + 0.5f) / region.height * 2 - 1;
        const float depth = fb.depth(px, py); // sample 0 under multisampling
        if (depth >= 1.0f) continue;
        const auto start = unproject * glsl::vec4{nx, ny, 1, 1};
        const auto end = unproject * glsl::vec4{nx, ny, depth, 1};
        const auto o = invWorld->transformPoint((start.xyz() / start.w).toSF());
        // At infinity the homogeneous endpoint is a direction. Only the
        // volume box bounds the ray, even when the camera is translated.
        SFColorRGBA c;
        if (end.w == 0) {
          const auto dir = invWorld->transformDirection(end.xyz().toSF());
          c = tracer.trace(o, dir, std::numeric_limits<float>::infinity());
        } else {
          const auto e = invWorld->transformPoint((end.xyz() / end.w).toSF());
          c = tracer.trace(o, {e.x - o.x, e.y - o.y, e.z - o.z}, 1.0f);
        }
        if (c.a < 1.0f / 255.0f) continue;
        fb.blendColor(px, py, glsl::vec4{c.r, c.g, c.b, c.a});
      }
  }
}

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_VOLUME_RENDER_HPP
