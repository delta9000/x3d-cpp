// Collect active lights in world space, accumulating transforms per path so USE
// placements retain distinct frames. Authored global flags and grouping scopes
// are preserved. Collection reads the graph on the caller's thread.
#ifndef X3D_RUNTIME_EXTRACT_LIGHT_SYSTEM_HPP
#define X3D_RUNTIME_EXTRACT_LIGHT_SYSTEM_HPP

#include "FieldRead.hpp"
#include "Billboard.hpp"
#include "GeometryBounds.hpp"
#include "Mat4.hpp"
#include "RecursionLimits.hpp"
#include "Vec3.hpp"
#include "RenderItem.hpp"
#include "RenderedTextureScope.hpp"
#include "TransformSystem.hpp"
#include "LODSelection.hpp"
#include "MaterialSystem.hpp"
#include "EnvironmentLight.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <numbers>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::extract {

// What a light collection read, so a caller can tell when to collect again:
// every node on a path to a light node (enabled or not) or to a Switch/LOD
// selection point, plus each LOD's current choice (LOD selection follows the
// viewer, which dirties no node). Covers exactly the graph collect() walks,
// including subtrees the geometry walk skips (visible=FALSE, Collision.proxy,
// GeoLOD rootNode beside loaded children).
struct LightDependencies {
  std::unordered_set<const X3DNode *> nodes;
  struct Selection {
    std::vector<const X3DNode *> path; // root..LOD inclusive
    const X3DNode *selected = nullptr;
  };
  std::vector<Selection> lodSelections;
  // Billboard frames depend on both tracked eye and camera roll.
  bool viewDependent = false;
  SFVec3f eye{}, up{};
  void clear() { nodes.clear(); lodSelections.clear(); viewDependent = false; }
};

class LightSystem {
public:
  // One full walk; returns every active (on==true) light, world-resolved. The
  // self-budgeted overload caps the fan-out with a fresh default budget.
  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection) {
    WalkBudget budget(kMaxGraphWalkVisits);
    return collect(scene, projection, budget, SFVec3f{0, 0, 0});
  }

  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection,
                                const SFVec3f &eyeWorld,
                                const SFVec3f &upWorld = {0, 1, 0}) {
    WalkBudget budget(kMaxGraphWalkVisits);
    return collect(scene, projection, budget, eyeWorld, nullptr, upWorld);
  }

  // collect against a shared node-visit budget — the extractor threads the
  // same budget through light collection and its geometry walk, so one snapshot
  // ceiling covers both. `budget.tripped` reports an early stop.
  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection,
                                WalkBudget &budget) {
    return collect(scene, projection, budget, SFVec3f{0, 0, 0});
  }

  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection,
                                WalkBudget &budget, const SFVec3f &eyeWorld,
                                LightDependencies *deps = nullptr,
                                const SFVec3f &upWorld = {0, 1, 0}) {
    if (deps) { deps->eye = eyeWorld; deps->up = upWorld; }
    std::vector<LightDesc> out;
    auto leaf = [&](const X3DNode *n, const Mat4 &worldM, const X3DNode *scopeRoot,
                    const PathKey &path) {
      bool isLight = false;
      LightDesc::Type type = lightType(n->nodeTypeName(), isLight);
      if (!isLight) return false;
      // on==true gate (spec default true) — skip disabled lights entirely.
      if (geombounds::getField<bool>(*n, "on", true)) {
        out.push_back(makeLight(*n, type, worldM, scopeRoot));
        out.back().node = n;
        out.back().path = path;
        if (scopeRoot)
          out.back().scopePath.assign(path.begin(),
              std::find(path.rbegin(), path.rend(), scopeRoot).base());
      }
      return true; // a light bears no children; nothing below it to scope.
    };
    std::unordered_set<const X3DNode *> walkedRoots; // a repeated root is one path
    for (const auto &root : scene.rootNodes) {
      if (!root || !walkedRoots.insert(root.get()).second) continue;
      // A root light has no enclosing grouping node => scopeRoot null.
      std::vector<const X3DNode *> path;
      walk(scene, root.get(), Mat4::identity(), /*scopeRoot=*/nullptr, leaf, budget,
           eyeWorld, projection, 0, deps, &path, upWorld);
    }
    walkRenderedScenes(scene, leaf, budget, eyeWorld, upWorld, projection, deps);
    return out;
  }

  // The viewer of a RenderedTexture's scene (its camera), for Billboard and
  // LOD choices there. Unset: the navigation layer's viewer.
  std::function<std::pair<SFVec3f, SFVec3f>(const X3DNode *)> renderedView;
  // An indexed display eye belongs to the navigation layer only.
  std::function<std::pair<SFVec3f, SFVec3f>(const PathKey &)> placementView;
  const ForcedLodLevels *forcedLodLevels = nullptr;

  // §42 texture projectors (TextureProjector, TextureProjectorParallel): the
  // same walk, world resolution and scoping as lights; on==false skipped. The
  // texture ref is extracted but not resolved (SceneExtractor::projectors()).
  std::vector<ProjectorDesc> collectProjectors(const Scene &scene,
                                               const geo::GeoProjection &projection,
                                               WalkBudget &budget,
                                               const SFVec3f &eyeWorld,
                                               const SFVec3f &upWorld = {0, 1, 0}) {
    std::vector<ProjectorDesc> out;
    auto leaf = [&](const X3DNode *n, const Mat4 &worldM, const X3DNode *scopeRoot,
                    const PathKey &path) {
      const std::string t = n->nodeTypeName();
      if (t != "TextureProjector" && t != "TextureProjectorParallel") return false;
      if (geombounds::getField<bool>(*n, "on", true)) {
        out.push_back(makeProjector(*n, t == "TextureProjectorParallel", worldM,
                                    scopeRoot));
        out.back().renderedScene = rendered::sceneOfPath(path);
        if (scopeRoot)
          out.back().scopePath.assign(path.begin(),
              std::find(path.rbegin(), path.rend(), scopeRoot).base());
      }
      return true;
    };
    std::unordered_set<const X3DNode *> walkedRoots; // a repeated root is one path
    for (const auto &root : scene.rootNodes)
      if (root && walkedRoots.insert(root.get()).second) {
        PathKey path;
        walk(scene, root.get(), Mat4::identity(), nullptr, leaf, budget, eyeWorld, projection,
             0, nullptr, &path, upWorld);
      }
    walkRenderedScenes(scene, leaf, budget, eyeWorld, upWorld, projection, nullptr);
    return out;
  }

  // X3D 4.1 EnvironmentLight: the same walk, world resolution and scoping as
  // lights; on==false skipped. Texture refs are extracted but not resolved
  // (SceneExtractor::environmentLights()).
  std::vector<EnvironmentLightDesc> collectEnvironmentLights(
      const Scene &scene, const geo::GeoProjection &projection, WalkBudget &budget,
      const SFVec3f &eyeWorld, const SFVec3f &upWorld = {0, 1, 0}) {
    std::vector<EnvironmentLightDesc> out;
    auto leaf = [&](const X3DNode *n, const Mat4 &worldM, const X3DNode *scopeRoot,
                    const PathKey &path) {
      if (n->nodeTypeName() != "EnvironmentLight") return false;
      if (geombounds::getField<bool>(*n, "on", true)) {
        out.push_back(makeEnvironmentLight(*n, worldM, scopeRoot));
        out.back().node = n;
        out.back().path = path;
        out.back().renderedScene = rendered::sceneOfPath(path);
        if (scopeRoot)
          out.back().scopePath.assign(path.begin(),
              std::find(path.rbegin(), path.rend(), scopeRoot).base());
      }
      return true;
    };
    std::unordered_set<const X3DNode *> walkedRoots; // a repeated root is one path
    for (const auto &root : scene.rootNodes)
      if (root && walkedRoots.insert(root.get()).second) {
        PathKey path;
        walk(scene, root.get(), Mat4::identity(), nullptr, leaf, budget, eyeWorld, projection,
             0, nullptr, &path, upWorld);
      }
    walkRenderedScenes(scene, leaf, budget, eyeWorld, upWorld, projection, nullptr);
    return out;
  }

private:
  static EnvironmentLightDesc makeEnvironmentLight(const X3DNode &n, const Mat4 &worldM,
                                                   const X3DNode *scopeRoot) {
    EnvironmentLightDesc L;
    L.color = geombounds::getField<SFColor>(n, "color", SFColor{1, 1, 1});
    L.intensity = geombounds::getField<float>(n, "intensity", 1.0f);
    L.ambientIntensity = geombounds::getField<float>(n, "ambientIntensity", 0.0f);
    L.shadows = geombounds::getField<bool>(n, "shadows", false);
    L.shadowIntensity = geombounds::getField<float>(n, "shadowIntensity", 1.0f);
    L.global = geombounds::getField<bool>(n, "global", true);
    L.scopeRoot = scopeRoot;
    L.diffuseCoefficients = geombounds::getField<std::vector<float>>(n, "diffuseCoefficients", {});
    for (auto [field, ref] : {std::pair{"diffuseTexture", &L.diffuseTexture},
                              std::pair{"specularTexture", &L.specularTexture}})
      if (auto tex = geombounds::getNode(n, field))
        *ref = matsys::refOf(tex, TextureRef::Slot::Emissive);
    L.worldOrigin =
        worldM.transformPoint(geombounds::getField<SFVec3f>(n, "origin", SFVec3f{0, 0, 0}));
    // The world frame's rotation (Gram-Schmidt drops scale and shear), then
    // the rotation field.
    SFVec3f x = vec3::normalizeOrZero(worldM.transformDirection({1, 0, 0}));
    SFVec3f y = worldM.transformDirection({0, 1, 0});
    y = vec3::normalizeOrZero(vec3::sub(y, vec3::scale(x, vec3::dot(x, y))));
    SFVec3f z = vec3::cross(x, y);
    Mat4 world = Mat4::identity();
    if (vec3::length(z) > 0.5f) {
      world.m[0] = x.x; world.m[1] = x.y; world.m[2] = x.z;
      world.m[4] = y.x; world.m[5] = y.y; world.m[6] = y.z;
      world.m[8] = z.x; world.m[9] = z.y; world.m[10] = z.z;
    }
    L.environmentToWorld =
        world * Mat4::rotation(geombounds::getField<SFRotation>(n, "rotation", {0, 0, 1, 0}));
    return L;
  }

  // §18.4.7: each RenderedTexture's scene, on paths starting at the
  // RenderedTexture (the origin of its children, and their light scope).
  template <typename Leaf>
  void walkRenderedScenes(const Scene &scene, Leaf &leaf, WalkBudget &budget,
                          const SFVec3f &eyeWorld, const SFVec3f &upWorld,
                          const geo::GeoProjection &projection, LightDependencies *deps) {
    for (const X3DNode *texture : rendered::collect(scene)) {
      auto view = renderedView ? renderedView(texture) : std::make_pair(eyeWorld, upWorld);
      const auto children = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
          *texture, "children", {});
      std::vector<const X3DNode *> path{texture};
      std::unordered_set<const X3DNode *> walkedChildren;
      for (const auto &child : children)
        if (child && walkedChildren.insert(child.get()).second)
          walk(scene, child.get(), Mat4::identity(), texture, leaf, budget, view.first, projection,
               1, deps, &path, view.second);
    }
  }

  static LightDesc::Type lightType(const std::string &t, bool &isLight) {
    isLight = true;
    if (t == "DirectionalLight") return LightDesc::Type::Directional;
    if (t == "PointLight") return LightDesc::Type::Point;
    if (t == "SpotLight") return LightDesc::Type::Spot;
    isLight = false;
    return LightDesc::Type::Directional;
  }


  // `leaf(node, world, scopeRoot, path)` collects a light-like node and returns true
  // to stop the descent there.
  // `path` is always the root..parent chain, including untracked collections.
  // With `deps`, the walk also records what it read (LightDependencies).
  template <typename Leaf>
  void walk(const Scene &scene, const X3DNode *n, const Mat4 &worldM, const X3DNode *scopeRoot,
            Leaf &leaf, WalkBudget &budget,
            const SFVec3f &eyeWorld,
            const geo::GeoProjection &projection,
            std::size_t depth, LightDependencies *deps,
            std::vector<const X3DNode *> *path,
            const SFVec3f &upWorld) {
    if (!n) return;
    // bound total node-visits so a wide acyclic ("doubling DAG") light
    // fan-out collects a bounded number of LightDescs (the shared budget makes
    // the extractor report the trip via budgetExceeded()).
    if (!budget.spend()) return;
    // a hard depth cap keeps light collection from stack-overflowing on a
    // USE-cyclic / pathologically deep graph (this walk runs before the
    // extractor's own walk in fullSnapshot, so it must be self-safe too).
    if (depth >= kMaxNestingDepth) return;
    Mat4 here = TransformSystem::isTransform(n)
        ? worldM * TransformSystem::localMatrix(n, projection) : worldM;

    const bool billboard = n->nodeTypeName() == "Billboard";
    if (billboard) {
      const auto [eye, up] = placementView ? placementView(*path) : std::pair{eyeWorld, upWorld};
      here = worldM * billboardLocalMatrix(worldM, eye, up,
          geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0}));
    }
    const bool track = deps != nullptr;
    auto record = [&] {
      deps->nodes.insert(path->begin(), path->end());
      deps->nodes.insert(n);
    };
    if (leaf(n, here, scopeRoot, *path)) {
      if (track) {
        record();
        // Only a light below a Billboard moves with the eye; a Billboard with
        // no light under it must not re-collect lights on every head move.
        if (billboardDepth_ > 0) deps->viewDependent = true;
      }
      return;
    }

    // Descend. The scopeRoot handed to children is this node when it is a
    // grouping node, else the inherited one (a non-grouping passthrough keeps
    // the enclosing group as the scope anchor).
    const X3DNode *childScope = hasChildScope(*n) ? n : scopeRoot;
    const std::string typeName = n->nodeTypeName();
    if (typeName == "Switch" || typeName == "LOD") {
      if (track) {
        record(); // a selection change can expose or hide a light
      }
      path->push_back(n);
      const auto eye = placementView && typeName == "LOD" ? placementView(*path).first : eyeWorld;
      auto child = traversedChild(*n, here, eye, forcedLodLevels, *path);
      if (track && typeName == "LOD") deps->lodSelections.push_back({*path, child.get()});
      if (child)
        walk(scene, child.get(), here, childScope, leaf, budget, eyeWorld, projection,
             depth + 1, deps, path, upWorld);
      path->pop_back();
      return;
    }
    path->push_back(n);
    if (billboard) ++billboardDepth_;
    auto descend = [&](const std::shared_ptr<X3DNode> &child) {
      walk(scene, child.get(), here, childScope, leaf, budget, eyeWorld, projection,
           depth + 1, deps, path, upWorld);
    };
    if (typeName == "LayerSet") {
      // Slots can USE one layer. Each pass sees its lights and projectors once.
      std::unordered_set<const X3DNode *> visited;
      for (const auto &layer : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(*n, "layers", {}))
        if (visited.insert(layer.get()).second) descend(layer);
    } else {
      // A child listed twice under this node has one path: walk it once.
      std::unordered_set<const X3DNode *> walkedChildren;
      forEachSceneChild(scene.expandedInlineScenes, *n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
        if (rendered::isSceneField(*n, f)) return; // walked as its own scene
        if (!walkedChildren.insert(c.get()).second) return;
        descend(c);
      });
    }
    if (billboard) --billboardDepth_;
    path->pop_back();
  }

  mutable int billboardDepth_ = 0; // Billboards enclosing the node being walked

  // Read every light field reflection-generic by spec name; world-resolve the
  // direction/location through the accumulated matrix. Unset fields fall back to
  // their X3D spec defaults (which also match the LightDesc member defaults).
  static LightDesc makeLight(const X3DNode &n, LightDesc::Type type,
                             const Mat4 &worldM, const X3DNode *scopeRoot) {
    LightDesc L;
    L.type = type;

    // Shared across all three: color/intensity/ambientIntensity.
    L.color = geombounds::getField<SFColor>(n, "color", SFColor{1, 1, 1});
    L.intensity = geombounds::getField<float>(n, "intensity", 1.0f);
    L.ambientIntensity =
        geombounds::getField<float>(n, "ambientIntensity", 0.0f);

    // X3D 4.0 §17.3.1 shadow controls (X3DLightNode, all three types).
    L.shadows = geombounds::getField<bool>(n, "shadows", false);
    L.shadowIntensity =
        geombounds::getField<float>(n, "shadowIntensity", 1.0f);

    // carried authored global — verified defaults differ by type, so the
    // fallback matches the spec for this node type (never blanket-promoted).
    bool defaultGlobal = (type != LightDesc::Type::Directional);
    L.global = geombounds::getField<bool>(n, "global", defaultGlobal);
    L.scopeRoot = scopeRoot;

    // Directional/Spot carry a direction; world-resolve (w=0) + renormalize.
    if (type == LightDesc::Type::Directional || type == LightDesc::Type::Spot) {
      SFVec3f dir = geombounds::getField<SFVec3f>(n, "direction", SFVec3f{0, 0, -1});
      L.worldDirection = vec3::normalize(worldM.transformDirection(dir));
    }
    // Point/Spot carry a location/attenuation/radius; world-resolve location.
    if (type == LightDesc::Type::Point || type == LightDesc::Type::Spot) {
      SFVec3f loc = geombounds::getField<SFVec3f>(n, "location", SFVec3f{0, 0, 0});
      L.worldLocation = worldM.transformPoint(loc);
      L.attenuation =
          geombounds::getField<SFVec3f>(n, "attenuation", SFVec3f{1, 0, 0});
      const float radius = geombounds::getField<float>(n, "radius", 100.0f);
      // §17.4.2–3: ancestor scale affects a positional light's radius.
      const SFVec3f sx = worldM.transformDirection({1, 0, 0});
      const SFVec3f sy = worldM.transformDirection({0, 1, 0});
      const SFVec3f sz = worldM.transformDirection({0, 0, 1});
      const float scale = std::max({vec3::length(sx), vec3::length(sy), vec3::length(sz)});
      L.radius = radius * scale;
      // §17.2.2.3: evaluate distance and cone angle in the light's frame.
      // Scaling the inverse preserves the units of the radius and coefficients
      // exposed by older descriptors. Singular transforms retain that fallback.
      if (scale > 0.0f && std::isfinite(scale)) {
        Mat4 frame = worldM;
        frame.m[12] = frame.m[13] = frame.m[14] = 0;
        if (const auto inverse = frame.tryInverse())
          L.worldToFalloff = Mat4::scale({scale, scale, scale}) * *inverse;
        L.attenuation.y /= scale;
        L.attenuation.z /= scale * scale;
      }
    }
    // Spot-only beam parameters.
    if (type == LightDesc::Type::Spot) {
      L.cutOffAngle = geombounds::getField<float>(n, "cutOffAngle", std::numbers::pi_v<float> / 2);
      L.beamWidth = std::min(L.cutOffAngle,
          geombounds::getField<float>(n, "beamWidth", 3 * std::numbers::pi_v<float> / 16));
    }
    return L;
  }


  // §42.4: the projector frame is location/direction/upVector in the node's
  // local frame (ADR-0061). Both projector types have upVector (X3D 4.1 added
  // it to TextureProjectorParallel and moved the default from 0 0 1 to 0 1 0;
  // the parse front door gives a pre-4.1 projector without upVector the old
  // default, see applyVersionDefaults). It falls back to +Y, then +Z, when it
  // is parallel to the direction. Distances and the parallel extents scale
  // with the local frame along their own axes.
  static ProjectorDesc makeProjector(const X3DNode &n, bool parallel,
                                     const Mat4 &worldM, const X3DNode *scopeRoot) {
    ProjectorDesc P;
    P.type = parallel ? ProjectorDesc::Type::Parallel : ProjectorDesc::Type::Perspective;
    P.color = geombounds::getField<SFColor>(n, "color", SFColor{1, 1, 1});
    P.intensity = geombounds::getField<float>(n, "intensity", 1.0f);
    P.ambientIntensity = geombounds::getField<float>(n, "ambientIntensity", 0.0f);
    P.shadows = geombounds::getField<bool>(n, "shadows", false);
    P.shadowIntensity = geombounds::getField<float>(n, "shadowIntensity", 1.0f);
    P.global = geombounds::getField<bool>(n, "global", true);
    P.scopeRoot = scopeRoot;

    SFVec3f dir = vec3::normalize(geombounds::getField<SFVec3f>(n, "direction", SFVec3f{0, 0, 1}));
    if (vec3::length(dir) <= 1e-6f) dir = {0, 0, 1};
    SFVec3f up = geombounds::getField<SFVec3f>(n, "upVector", SFVec3f{0, 1, 0});
    for (const SFVec3f &candidate : {up, SFVec3f{0, 1, 0}, SFVec3f{0, 0, 1}}) {
      up = candidate;
      if (vec3::length(vec3::cross(dir, up)) > 1e-4f * std::max(vec3::length(up), 1e-6f)) break;
    }
    const SFVec3f right = vec3::normalize(vec3::cross(dir, up));
    const SFVec3f trueUp = vec3::cross(right, dir);

    const SFVec3f loc = geombounds::getField<SFVec3f>(n, "location", SFVec3f{0, 0, 0});
    P.worldLocation = worldM.transformPoint(loc);
    const SFVec3f wd = worldM.transformDirection(dir);
    const SFVec3f wu = worldM.transformDirection(trueUp);
    const SFVec3f wr = worldM.transformDirection(right);
    const float depthScale = vec3::length(wd), upScale = vec3::length(wu), rightScale = vec3::length(wr);
    P.worldDirection = vec3::normalize(wd);
    const SFVec3f r = vec3::normalize(vec3::cross(P.worldDirection, wu));
    P.worldUp = vec3::cross(r, P.worldDirection);

    const float nearD = geombounds::getField<float>(n, "nearDistance", -1.0f);
    const float farD = geombounds::getField<float>(n, "farDistance", -1.0f);
    P.nearDistance = nearD > 0.0f ? nearD * depthScale : -1.0f;
    P.farDistance = farD > 0.0f ? farD * depthScale : -1.0f;

    // view: rows right, up, -direction; translation moves the location to 0.
    const SFVec3f &f = P.worldDirection, &u = P.worldUp, &o = P.worldLocation;
    Mat4 v = Mat4::identity();
    v.m[0] = r.x; v.m[4] = r.y; v.m[8] = r.z;
    v.m[1] = u.x; v.m[5] = u.y; v.m[9] = u.z;
    v.m[2] = -f.x; v.m[6] = -f.y; v.m[10] = -f.z;
    v.m[12] = -(r.x * o.x + r.y * o.y + r.z * o.z);
    v.m[13] = -(u.x * o.x + u.y * o.y + u.z * o.z);
    v.m[14] = f.x * o.x + f.y * o.y + f.z * o.z;
    P.view = v;

    const auto texture = geombounds::getNode(n, "texture");
    P.texture = matsys::refOf(texture, TextureRef::Slot::BaseColor);
    if (P.texture.source == TextureRef::Source::Inline &&
        P.texture.inlinePixels.width > 0 && P.texture.inlinePixels.height > 0)
      P.aspectRatio = static_cast<float>(P.texture.inlinePixels.width) /
                      static_cast<float>(P.texture.inlinePixels.height);
    if (P.texture.source == TextureRef::Source::Movie && !P.texture.url.empty()) {
      // The consumer decodes movie frames and reports their dimensions through
      // reportTextureLoaded. Use that size for the perspective frustum too.
      const auto width = geombounds::getField<int>(*texture, "width", 0);
      const auto height = geombounds::getField<int>(*texture, "height", 0);
      if (width > 0 && height > 0)
        P.aspectRatio = static_cast<float>(width) / static_cast<float>(height);
    }

    if (parallel) {
      // fieldOfView (minX, minY, maxX, maxY) in the projector's local frame.
      const SFVec4f fov = geombounds::getField<SFVec4f>(n, "fieldOfView", SFVec4f{-1, -1, 1, 1});
      P.parallelFieldOfView = {fov.x * rightScale, fov.y * upScale, fov.z * rightScale,
                               fov.w * upScale};
    } else {
      P.fieldOfView = geombounds::getField<float>(n, "fieldOfView", 0.7854f);
    }
    P.updateProjection();
    return P;
  }
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_LIGHT_SYSTEM_HPP
