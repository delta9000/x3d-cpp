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
      walk(root.get(), Mat4::identity(), path, /*scopeDepth=*/0, out, budget,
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
          walk(child.get(), Mat4::identity(), scenePath, /*scopeDepth=*/1, out, budget, eye,
               projection, frames, dependencies);
    }
    return out;
  }

  // The viewer position of a RenderedTexture's scene, for LOD choices there.
  // Unset: the navigation layer's viewer.
  std::function<SFVec3f(const X3DNode *)> renderedEye;
  const ForcedLodLevels *forcedLodLevels = nullptr;

  // Mean of the upper-3x3 column norms: uniform scale is exact; non-uniform
  // scale uses the documented isotropic approximation for global and local fog.
  static float worldScale(const Mat4 &m) {
    auto norm = [&](int c) {
      const float x = m.m[c * 4 + 0], y = m.m[c * 4 + 1], z = m.m[c * 4 + 2];
      return std::hypot(double(x), double(y), double(z));
    };
    return static_cast<float>((norm(0) + norm(1) + norm(2)) / 3.0);
  }

private:
  static bool isGroupingNode(const X3DNode *n) {
    return n && geombounds::hasField(*n, "children");
  }

  static LocalFogDesc makeFog(const X3DNode &n, const Mat4 &worldM,
                              const PathKey &path, std::size_t scopeDepth) {
    LocalFogDesc f;
    f.color = geombounds::getField<SFColor>(n, "color", SFColor{1.0f, 1.0f, 1.0f});
    const std::string tok = enumToken(n, "fogType", "LINEAR");
    f.fogType = (tok == "EXPONENTIAL") ? FogDesc::Type::Exponential
                                       : FogDesc::Type::Linear;
    f.visibilityRange = geombounds::getField<float>(n, "visibilityRange", 0.0f);
    f.visibilityRange *= worldScale(worldM);
    f.scopePath.assign(path.begin(), path.begin() + scopeDepth);
    f.scopeRoot = f.scopePath.empty() ? nullptr : f.scopePath.back();
    return f;
  }

  void walk(const X3DNode *n, const Mat4 &worldM, PathKey &path, std::size_t scopeDepth,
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
    const Mat4 here = frame
        ? worldM * TransformSystem::localMatrix(n, projection) : worldM;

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
    const std::size_t childScopeDepth = isGroupingNode(n) ? path.size() : scopeDepth;
    const std::string typeName = n->nodeTypeName();
    if (typeName == "Switch" || typeName == "LOD") {
      if (auto child = traversedChild(*n, here, eyeWorld, forcedLodLevels, path))
        walk(child.get(), here, path, childScopeDepth, out, budget, eyeWorld,
             projection, frames, dependencies);
    } else {
      // A child listed twice under this node has one path: walk it once.
      std::unordered_set<const X3DNode *> walkedChildren;
      forEachChildNode(*n, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &c) {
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
        walk(c.get(), here, path, childScopeDepth, out, budget, eyeWorld,
             projection, frames, dependencies);
      });
    }
    if (frame) frames.pop_back();
    path.pop_back();
  }
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_LOCAL_FOG_SYSTEM_HPP
