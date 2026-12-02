#pragma once

#include "SceneExtractor.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::examples {

namespace ex = runtime::extract;

struct LayerPass {
  ex::LayerDesc layer;
  ex::ViewportRegion region;
  std::vector<ex::RenderItemId> items;
};

// Use the extractor's live order verbatim, including repeated ordinals and
// layers that only have a background. An incremental consumer supplies its
// live-item set since allocated slots can outlive their placements.
template <typename IsLive>
std::vector<LayerPass> planLayers(const ex::SceneExtractor &extractor,
                                  int width, int height, IsLive isLive) {
  std::unordered_map<int, std::vector<ex::RenderItemId>> itemsByLayer;
  for (ex::RenderItemId id = 0; id < extractor.itemCount(); ++id)
    if (isLive(id))
      itemsByLayer[extractor.item(id).layer].push_back(id);

  std::vector<LayerPass> passes;
  for (auto &layer : extractor.layers()) {
    const auto region = ex::viewportRegion(layer.viewport, width, height);
    if (region.empty())
      continue;
    const auto ordinal = layer.ordinal;
    passes.push_back({std::move(layer), region, itemsByLayer[ordinal]});
  }
  return passes;
}

inline runtime::Mat4 perspective(float minFov, float aspect, float near,
                                 float far) {
  float fovY = minFov;
  if (aspect < 1.0f)
    fovY = 2.0f * std::atan(std::tan(minFov * 0.5f) / aspect);
  const float f = 1.0f / std::tan(fovY * 0.5f);
  runtime::Mat4 proj{};
  proj.m[0] = f / aspect;
  proj.m[5] = f;
  proj.m[10] = (far + near) / (near - far);
  proj.m[11] = -1.0f;
  proj.m[14] = (2.0f * far * near) / (near - far);
  return proj;
}

inline runtime::Mat4 projection(const ex::CameraDesc &camera, float aspect) {
  const float near = camera.nearPlane, far = camera.farPlane;
  if (!camera.ortho)
    return perspective(camera.fieldOfView, aspect, near, far);

  // Match cameraRay(): widen the longer axis around the authored center.
  const auto &fov = camera.orthoFieldOfView;
  const float left = fov.size() > 0 ? fov[0] : -1.0f;
  const float bottom = fov.size() > 1 ? fov[1] : -1.0f;
  const float right = fov.size() > 2 ? fov[2] : 1.0f;
  const float top = fov.size() > 3 ? fov[3] : 1.0f;
  const float halfW =
      std::max({(right - left) * 0.5f, (top - bottom) * 0.5f * aspect, 1e-6f});
  const float halfH = halfW / aspect;
  auto proj = runtime::Mat4::identity();
  proj.m[0] = 1.0f / halfW;
  proj.m[5] = 1.0f / halfH;
  proj.m[10] = -2.0f / (far - near);
  proj.m[12] = -(left + right) * 0.5f / halfW;
  proj.m[13] = -(bottom + top) * 0.5f / halfH;
  proj.m[14] = -(far + near) / (far - near);
  return proj;
}

inline void applyClipDistances(ex::LayerDesc &layer,
                               const nodes::X3DNode *viewpoint) {
  using runtime::geombounds::getField;
  auto &camera = layer.camera;
  float near =
      viewpoint ? getField<float>(*viewpoint, "nearDistance", -1.0f) : -1.0f;
  float far =
      viewpoint ? getField<float>(*viewpoint, "farDistance", -1.0f) : -1.0f;
  if (layer.navigationInfo) {
    if (!(near > 0)) {
      const auto avatar =
          getField<core::MFFloat>(*layer.navigationInfo, "avatarSize", {});
      if (!avatar.empty())
        near = avatar.front() * 0.5f;
    }
    if (!(far > 0))
      far = getField<float>(*layer.navigationInfo, "visibilityLimit", 0.0f);
  }
  if (near > 0 && std::isfinite(near))
    camera.nearPlane = near;
  if (far > 0 && std::isfinite(far))
    camera.farPlane = far;
  if (!(camera.farPlane > camera.nearPlane))
    camera.nearPlane = camera.farPlane * 0.5f;
}

inline bool contains(const ex::ViewportRegion &region, float x, float y) {
  return x >= region.x && x < region.x + region.width && y >= region.y &&
         y < region.y + region.height;
}

inline runtime::Aabb layerBounds(const ex::SceneExtractor &extractor,
                                 const LayerPass &pass) {
  runtime::Aabb bounds;
  for (auto id : pass.items) {
    const auto &item = extractor.item(id);
    runtime::Aabb local;
    for (const auto &p : item.mesh->positions)
      local.expand(p);
    bounds.unionWith(local.transformed(item.worldTransform));
  }
  return bounds;
}

inline std::vector<ex::LightDesc>
layerLights(const ex::SceneExtractor &extractor, const ex::LayerDesc &layer) {
  std::vector<ex::LightDesc> lights;
  for (const auto &light : extractor.snapshotLights())
    if (runtime::layering::layerOfPath(light.path) == layer.node)
      lights.push_back(light);
  return lights;
}

inline std::vector<ex::ProjectorDesc>
layerProjectors(ex::SceneExtractor &extractor, const ex::LayerDesc &layer) {
  auto projectors = extractor.projectors();
  // In a Layer or LayoutLayer, the enclosing layer is a grouping scope even for
  // a global projector. Its scope path still identifies the placement.
  std::erase_if(projectors, [&](const auto &projector) {
    return runtime::layering::layerOfPath(projector.scopePath) != layer.node;
  });
  return projectors;
}

} // namespace x3d::examples
