#pragma once

#include "CameraFit.hpp"
#include "RenderedTextureScope.hpp"
#include "SceneExtractor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::examples {

namespace ex = runtime::extract;

struct LayerPass {
  ex::LayerDesc layer;
  ex::ViewportRegion region;
  std::vector<ex::RenderItemId> items;
  std::vector<ex::LightDesc> lights;
  std::vector<ex::ProjectorDesc> projectors;
  std::vector<ex::EnvironmentLightDesc> environmentLights; // X3D 4.1 IBL
  std::vector<runtime::Mat4> boxes; // bboxDisplay (§10.3.1): each places kBoxCorners in the world
};

// A box of side 1 around the origin and its edges, drawn as white lines.
inline constexpr std::array<runtime::SFVec3f, 8> kBoxCorners = {{{-.5f, -.5f, -.5f}, {.5f, -.5f, -.5f},
                                                        {-.5f, .5f, -.5f}, {.5f, .5f, -.5f},
                                                        {-.5f, -.5f, .5f}, {.5f, -.5f, .5f},
                                                        {-.5f, .5f, .5f}, {.5f, .5f, .5f}}};
inline constexpr std::array<std::uint32_t, 24> kBoxEdges = {0, 1, 2, 3, 4, 5, 6, 7, 0, 2, 1, 3,
                                                            4, 6, 5, 7, 0, 4, 1, 5, 2, 6, 3, 7};

// The displayed box is aligned with the world, around the authored or
// computed box in its node's frame.
inline runtime::Mat4 boxPlacement(const ex::BoundingBoxDisplayDesc &box) {
  const auto bounds = runtime::Aabb::fromCenterSize(box.center, box.size).transformed(box.world);
  return runtime::Mat4::translation(bounds.center()) * runtime::Mat4::scale(bounds.size());
}

// Use the extractor's live order verbatim, including repeated ordinals and
// layers that only have a background. An incremental consumer supplies its
// live-item set since allocated slots can outlive their placements. Items,
// lights, projectors and environment lights of a RenderedTexture scene (§18.4.7) are left out: the
// host draws those scenes into their textures (renderedTexturePass).
template <typename IsLive>
std::vector<LayerPass> planLayers(ex::SceneExtractor &extractor,
                                  int width, int height, IsLive isLive) {
  std::unordered_map<const nodes::X3DNode *, std::vector<ex::RenderItemId>> itemsByLayer;
  for (ex::RenderItemId id : extractor.placementOrder())
    if (isLive(id)) {
      const auto &item = extractor.item(id);
      if (item.renderedTexture) continue;
      // A Layer reused in another LayerSet slot shares its placements.
      itemsByLayer[item.layer ? item.path[1] : nullptr].push_back(id);
    }

  std::unordered_map<const nodes::X3DNode *, std::vector<ex::LightDesc>> lights;
  std::unordered_map<const nodes::X3DNode *, std::vector<ex::ProjectorDesc>> projectors;
  std::unordered_map<const nodes::X3DNode *, std::vector<ex::EnvironmentLightDesc>> environment;
  if (!itemsByLayer.empty()) {
    for (auto &light : extractor.environmentLights())
      if (!light.renderedScene)
        environment[runtime::layering::layerOfPath(light.path)].push_back(std::move(light));
    for (const auto &light : extractor.snapshotLights())
      if (!runtime::rendered::sceneOfPath(light.path))
        lights[runtime::layering::layerOfPath(light.path)].push_back(light);
    for (auto &projector : extractor.projectors())
      if (!runtime::rendered::sceneOfPath(projector.scopePath))
        projectors[runtime::layering::layerOfPath(projector.scopePath)].push_back(std::move(projector));
  }
  std::unordered_map<const nodes::X3DNode *, std::vector<runtime::Mat4>> boxes;
  for (const auto &box : extractor.boundingBoxDisplays())
    if (!box.renderedTexture)
      boxes[runtime::layering::layerOfPath(box.path)].push_back(boxPlacement(box));

  std::vector<LayerPass> passes;
  for (auto &layer : extractor.layers()) {
    const auto region = ex::viewportRegion(layer.viewport, width, height);
    if (region.empty())
      continue;
    const auto *node = layer.node;
    passes.push_back({std::move(layer), region, itemsByLayer[node], lights[node], projectors[node],
                      environment[node], boxes[node]});
  }
  return passes;
}

// The layer camera already carries the scene's clip planes (CameraDesc
// nearPlane/farPlane). With no far limit, push the far plane out to include
// even distant placements, in the camera coordinates the projection uses.
inline void applyClipDistances(LayerPass &pass, const runtime::X3DExecutionContext &ctx,
                               const ex::SceneExtractor &extractor) {
  auto &camera = pass.layer.camera;
  if (camera.farLimited) return;
  double depth = camera.nearPlane;
  for (auto id : pass.items) {
    const auto &item = extractor.item(id);
    const auto bounds = ctx.localBounds(item.geometry.node).transformed(
        camera.viewMatrix * item.worldTransform);
    if (!bounds.empty) depth = std::max(depth, -static_cast<double>(bounds.min.z));
  }
  camera.farPlane = std::max<double>(camera.farPlane,
      std::min<double>(std::numeric_limits<float>::max(), 2.0 * depth));
}

// GLFW reports continuous window coordinates from the top left. Scale once
// to the pixels of the displayed frame, preserving the half-open viewport edges.
inline void feedLayerPointer(runtime::X3DExecutionContext &ctx, std::span<const LayerPass> passes,
                             double windowX, double windowY, int windowWidth, int windowHeight,
                             int frameWidth, int frameHeight) {
  if (windowWidth <= 0 || windowHeight <= 0 || frameWidth <= 0 || frameHeight <= 0) {
    ctx.setPointerPresent(false);
    ctx.setPointerLayerRays({});
    return;
  }
  const double x = windowX * frameWidth / windowWidth;
  const double topY = windowY * frameHeight / windowHeight;
  const double y = frameHeight - topY;
  ctx.setPointerScreen(x / frameWidth, y / frameHeight);
  bool present = false;
  std::vector<runtime::PointerState::LayerRay> rays;
  for (const auto &pass : passes) {
    const auto &region = pass.region;
    const int bottom = frameHeight - region.y;
    const bool inside = x >= region.x && x < region.x + region.width &&
                        topY >= bottom - region.height && topY < bottom;
    present |= inside;
    const auto &camera = pass.layer.camera;
    float range = 0;
    auto ray = ex::cameraRay(camera, region, x, y, &range);
    if (range == 0) {
      // Viewpoint bearings start at the eye. Host bearings already start
      // on their near plane, which may be oblique to the Viewpoint.
      const auto dir = ray.direction;
      const float depth = -camera.viewMatrix.transformDirection(dir).z;
      if (!(depth > 0)) continue;
      ray.origin = ray.pointAt(camera.nearPlane / depth);
      const float length = std::hypot(dir.x, dir.y, dir.z);
      range = (camera.farPlane - camera.nearPlane) * (length / depth);
    }
    if (pass.layer.active) {
      ctx.setPointerScreen((x - region.x) / region.width, (y - region.y) / region.height);
      ctx.setPointer(ray);
    }
    if (!inside || !pass.layer.pickable) range = 0;
    rays.push_back({pass.layer.node, ray, range});
  }
  ctx.setPointerPresent(present);
  ctx.setPointerLayerRays(std::move(rays));
}

inline runtime::Aabb layerBounds(const ex::SceneExtractor &extractor,
                                 const LayerPass &pass) {
  runtime::Aabb bounds;
  for (auto id : pass.items) {
    const auto &item = extractor.item(id);
    runtime::Aabb local;
    // Packed (binary resolver) items carry an empty AoS mesh; their payload
    // records its local bounds.
    if (item.geometry_ext.is_packed() && item.geometry_ext.packed)
      local = item.geometry_ext.packed->bounds;
    else
      for (const auto &p : item.mesh->positions)
        local.expand(p);
    if (!local.empty) bounds.unionWith(local.transformed(item.worldTransform));
  }
  for (const auto &box : pass.boxes)
    for (const auto &corner : kBoxCorners) bounds.expand(box.transformPoint(corner));
  return bounds;
}

// Render-target sides a scene may request (RenderedTexture width/height,
// GeneratedCubeMapTexture size) are clamped to [1, this]: the SDK passes the
// authored value through, and an example renderer must not allocate from it.
inline constexpr int kMaxRenderTargetSide = 4096;

inline int renderTargetSide(int authored) { return std::clamp(authored, 1, kMaxRenderTargetSide); }

// The layer pass a GeneratedCubeMapTexture's faces are drawn with
// (SceneExtractor::generatedCubeMaps): that of the EnvironmentLight it lights
// for, else that of its first user, else the first pass. Null when there are no
// passes.
inline const LayerPass *generatedCubePass(const std::vector<LayerPass> &passes,
                                          const ex::GeneratedCubeMapDesc &cube) {
  for (const LayerPass &pass : passes)
    for (const ex::EnvironmentLightDesc &L : pass.environmentLights)
      if (L.diffuseTexture.generatedCube.node == cube.node ||
          L.specularTexture.generatedCube.node == cube.node)
        return &pass;
  if (!cube.users.empty())
    for (const LayerPass &pass : passes)
      if (std::find(pass.items.begin(), pass.items.end(), cube.users.front()) != pass.items.end())
        return &pass;
  return passes.empty() ? nullptr : &passes.front();
}

// One pass that draws the scene of a RenderedTexture into its own target:
// that scene's items, lights and projectors, Background, Fog and headlight,
// seen by its camera with clip planes fitted to the scene. `isLive` is the
// same live-item predicate planLayers takes.
template <typename IsLive>
LayerPass renderedTexturePass(ex::SceneExtractor &extractor,
                              const ex::RenderedTextureDesc &texture, IsLive isLive) {
  LayerPass pass;
  pass.layer.camera = texture.camera;
  pass.layer.background = texture.background;
  pass.layer.fog = texture.fog;
  pass.layer.headlight = texture.headlight;
  const int width = renderTargetSide(texture.width), height = renderTargetSide(texture.height);
  pass.region = {0, 0, width, height, static_cast<float>(width) / static_cast<float>(height)};
  for (ex::RenderItemId id : extractor.placementOrder())
    if (isLive(id) && extractor.item(id).renderedTexture == texture.node) pass.items.push_back(id);
  pass.lights = extractor.lights(texture.node);
  for (auto &projector : extractor.projectors())
    if (runtime::rendered::sceneOfPath(projector.scopePath) == texture.node)
      pass.projectors.push_back(std::move(projector));
  for (auto &light : extractor.environmentLights())
    if (light.renderedScene == texture.node) pass.environmentLights.push_back(std::move(light));
  for (const auto &box : extractor.boundingBoxDisplays())
    if (box.renderedTexture == texture.node) pass.boxes.push_back(boxPlacement(box));
  if (const auto bounds = layerBounds(extractor, pass); !bounds.empty)
    ex::fitClipPlanes(pass.layer.camera, bounds);
  return pass;
}

} // namespace x3d::examples
