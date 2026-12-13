// LocalFogSystem.hpp — §24.4.4 LocalFog extraction: collect every ENABLED
// LocalFog in the scene, resolved to world scale at collection time, each
// carrying the full placement path of its enclosing grouping scope. namespace
// x3d::runtime::extract. Header-only, node-as-truth (field reads go through
// geombounds reflection).
//
// WHY a separate walk (the LightSystem pattern): LocalFog is bound-independent
// — unlike global Fog it is not selected by the binding stack. It applies to
// geometry within its PARENT grouping node's scope. This walk re-accumulates
// worldM and the enclosing grouping scope down each path (the
// worldOfRec idiom) so a USE'd LocalFog under two Transforms keeps each
// placement distinct.
//
// enabled==false LocalFogs are SKIPPED entirely (like on==false lights): a
// disabled LocalFog leaves the nearest outer enabled LocalFog, or global Fog,
// unchanged within its scope.
//
// SEAM/threading: single-threaded; collect() is a pure read over the scene graph.
#ifndef X3D_RUNTIME_EXTRACT_LOCAL_FOG_SYSTEM_HPP
#define X3D_RUNTIME_EXTRACT_LOCAL_FOG_SYSTEM_HPP

#include "Billboard.hpp"
#include "FieldRead.hpp"
#include "GeometryBounds.hpp"
#include "LODSelection.hpp"
#include "Mat4.hpp"
#include "RecursionLimits.hpp"
#include "RenderItem.hpp"
#include "RenderedTextureScope.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/LocalFog.hpp"
#include "X3DScene.hpp"

#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::extract {

class LocalFogSystem {
public:
  std::vector<LocalFogDesc> collect(const Scene &scene,
                                   const geo::GeoProjection &projection) {
    WalkBudget budget(kMaxGraphWalkVisits);
    return collect(scene, projection, budget, SFVec3f{0, 0, 0});
  }

  // collect against a shared node-visit budget (threaded with the geometry
  // walk by the extractor), so one snapshot ceiling covers both. When requested,
  // dependencies receives every LocalFog (even disabled) and each of its static
  // Transform ancestors, independently of whether its scope emits any geometry.
  // The caller owns/clears this additive set; each USE path contributes frames.
  std::vector<LocalFogDesc> collect(const Scene &scene,
                                    const geo::GeoProjection &projection,
                                    WalkBudget &budget,
                                    const SFVec3f &eyeWorld,
                                    std::unordered_set<const X3DNode *> *dependencies = nullptr) {
    std::vector<LocalFogDesc> out;
    std::vector<const X3DNode *> frames;
    PathKey path;
    std::unordered_set<const X3DNode *> walkedRoots; // a repeated root is one path
    for (const auto &root : scene.rootNodes) {
      if (!root || !walkedRoots.insert(root.get()).second) continue;
      // A root LocalFog has no enclosing grouping node => scopeRoot null; a
      // root-level LocalFog applies scene-wide (§24.4.4).
      walk(scene, root.get(), Mat4::identity(), path, /*scopeDepth=*/0, out, budget,
           eyeWorld, projection, frames, dependencies);
    }
    // §18.4.7: each RenderedTexture's scene, on paths starting at the
    // RenderedTexture; a LocalFog among its children covers that whole scene.
    for (const X3DNode *texture : rendered::collect(scene)) {
      const SFVec3f eye = renderedEye ? renderedEye(texture) : eyeWorld;
      PathKey scenePath{texture};
      std::unordered_set<const X3DNode *> walkedChildren;
      for (const auto &child : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
               *texture, "children", {}))
        if (child && walkedChildren.insert(child.get()).second)
          walk(scene, child.get(), Mat4::identity(), scenePath, /*scopeDepth=*/1, out, budget, eye,
               projection, frames, dependencies);
    }
    return out;
  }

  // The viewer position of a RenderedTexture's scene, for LOD choices there.
  // Unset: the navigation layer's viewer.
  std::function<SFVec3f(const X3DNode *)> renderedEye;
  std::function<std::pair<SFVec3f, SFVec3f>(const PathKey &)> placementView;
  const ForcedLodLevels *forcedLodLevels = nullptr;

  // The legacy scalar distance is measured using the mean ancestor scale.
  static float worldScale(const Mat4 &world) {
    const auto norm = [](const SFVec3f &v) { return std::hypot(double(v.x), double(v.y), double(v.z)); };
    return static_cast<float>((norm(world.transformDirection({1, 0, 0})) +
                               norm(world.transformDirection({0, 1, 0})) +
                               norm(world.transformDirection({0, 0, 1}))) / 3.0);
  }

  // §24.4.2 and §24.4.4 measure distance in the fog frame. Retain the
  // scaled range for existing consumers and map into the same scaled units.
  // For singular placements the existing isotropic approximation still applies.
  static void resolveDistanceFrame(const Mat4 &world, float &range, Mat4 &worldToDistance) {
    if (range <= 0.0f) return;
    const float scale = worldScale(world);
    range *= scale;
    Mat4 frame = world;
    frame.m[12] = frame.m[13] = frame.m[14] = 0.0f;
    if (const auto inverse = frame.tryInverse())
      worldToDistance = Mat4::scale({scale, scale, scale}) * *inverse;
  }

private:
  static LocalFogDesc makeFog(const X3DNode &n, const Mat4 &worldM,
                              const PathKey &path, std::size_t scopeDepth) {
    LocalFogDesc f;
    f.color = geombounds::getField<SFColor>(n, "color", SFColor{1.0f, 1.0f, 1.0f});
    const std::string tok = enumToken(n, "fogType", "LINEAR");
    f.fogType = (tok == "EXPONENTIAL") ? FogDesc::Type::Exponential
                                       : FogDesc::Type::Linear;
    f.visibilityRange = geombounds::getField<float>(n, "visibilityRange", 0.0f);
    resolveDistanceFrame(worldM, f.visibilityRange, f.worldToFogDistance);
    f.scopePath.assign(path.begin(), path.begin() + scopeDepth);
    f.scopeRoot = f.scopePath.empty() ? nullptr : f.scopePath.back();
    return f;
  }

  void walk(const Scene &scene, const X3DNode *n, const Mat4 &worldM, PathKey &path, std::size_t scopeDepth,
            std::vector<LocalFogDesc> &out, WalkBudget &budget,
            const SFVec3f &eyeWorld, const geo::GeoProjection &projection,
            std::vector<const X3DNode *> &frames,
            std::unordered_set<const X3DNode *> *dependencies) {
    if (!n) return;
    if (!budget.spend()) return;
    if (path.size() >= kMaxNestingDepth) return;
    for (const X3DNode *ancestor : path)
      if (ancestor == n) return; // reject back-edges, not separate USE placements.
    const bool frame = TransformSystem::isTransform(n);
    Mat4 here = frame
        ? worldM * TransformSystem::localMatrix(n, projection) : worldM;
    if (placementView && n->nodeTypeName() == "Billboard") {
      const auto [eye, up] = placementView(path);
      here = worldM * billboardLocalMatrix(worldM, eye, up,
          geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0}));
    }

    if (dynamic_cast<const x3d::nodes::LocalFog *>(n) != nullptr) {
      if (dependencies) {
        dependencies->insert(n);
        dependencies->insert(frames.begin(), frames.end());
      }
      // enabled==false (spec default true): skip entirely, exactly like a light
      // with on==false — an outer LocalFog or global Fog remains in scope.
      if (geombounds::getField<bool>(*n, "enabled", true))
        out.push_back(makeFog(*n, here, path, scopeDepth));
      return; // LocalFog bears no children; nothing below it to scope.
    }

    path.push_back(n);
    if (frame) frames.push_back(n);
    const std::size_t childScopeDepth = hasChildScope(*n) ? path.size() : scopeDepth;
    const std::string typeName = n->nodeTypeName();
    if (typeName == "Switch" || typeName == "LOD") {
      const auto eye = placementView && typeName == "LOD" ? placementView(path).first : eyeWorld;
      if (auto child = traversedChild(*n, here, eye, forcedLodLevels, path))
        walk(scene, child.get(), here, path, childScopeDepth, out, budget, eyeWorld,
             projection, frames, dependencies);
    } else {
      // A child listed twice under this node has one path: walk it once.
      std::unordered_set<const X3DNode *> walkedChildren;
      forEachSceneChild(scene.expandedInlineScenes, *n, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &c) {
        if (rendered::isSceneField(*n, field)) return; // walked as its own scene
        // Only visual placements establish fog scopes. H-Anim also indexes
        // its skeleton through joints, segments, and sites reference lists.
        if (field.x3dName == "metadata" ||
            (typeName == "MetadataSet" && field.x3dName == "value") ||
            (typeName == "GeoMetadata" && field.x3dName == "data") ||
            (typeName == "Collision" && field.x3dName == "proxy") ||
            (typeName == "HAnimHumanoid" && field.x3dName != "skeleton" &&
             field.x3dName != "skin")) return;
        if (!walkedChildren.insert(c.get()).second) return;
        walk(scene, c.get(), here, path, childScopeDepth, out, budget, eyeWorld,
             projection, frames, dependencies);
      });
    }
    if (frame) frames.pop_back();
    path.pop_back();
  }
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_LOCAL_FOG_SYSTEM_HPP
