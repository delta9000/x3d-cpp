// Collect active lights in world space, accumulating transforms per path so USE
// placements retain distinct frames. Authored global flags and grouping scopes
// are preserved. Collection reads the graph on the caller's thread.
#ifndef X3D_RUNTIME_EXTRACT_LIGHT_SYSTEM_HPP
#define X3D_RUNTIME_EXTRACT_LIGHT_SYSTEM_HPP

#include "Billboard.hpp"
#include "CoreTypes.hpp"
#include "GeometryFields.hpp"
#include "LODSelection.hpp"
#include "Mat4.hpp"
#include "RecursionLimits.hpp"
#include "RenderItem.hpp"
#include "RenderedTextureScope.hpp"
#include "SceneEdge.hpp"
#include "TransformSystem.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime::extract {

struct EnvironmentLightDesc;

// What a light collection read, so a caller can tell when to collect again:
// every node on a path to a light node (enabled or not) or to a Switch/LOD
// selection point, plus each LOD's current choice (LOD selection follows the
// viewer, which dirties no node). Covers exactly the graph collect() walks,
// including subtrees the geometry walk skips (visible=FALSE, Collision.proxy).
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
  void clear();
};

class LightSystem {
public:
  // One full walk; returns every active (on==true) light, world-resolved. The
  // self-budgeted overload caps the fan-out with a fresh default budget.
  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection);

  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection,
                                const SFVec3f &eyeWorld,
                                const SFVec3f &upWorld = {0, 1, 0});

  // collect against a shared node-visit budget — the extractor threads the
  // same budget through light collection and its geometry walk, so one snapshot
  // ceiling covers both. `budget.tripped` reports an early stop.
  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection,
                                WalkBudget &budget);

  std::vector<LightDesc> collect(const Scene &scene,
                                const geo::GeoProjection &projection,
                                WalkBudget &budget, const SFVec3f &eyeWorld,
                                LightDependencies *deps = nullptr,
                                const SFVec3f &upWorld = {0, 1, 0});

  // The viewer of a RenderedTexture's scene (its camera), for Billboard and
  // LOD choices there. Unset: the navigation layer's viewer.
  std::function<std::pair<SFVec3f, SFVec3f>(const X3DNode *)> renderedView;
  // An indexed display eye belongs to the navigation layer only.
  std::function<std::pair<SFVec3f, SFVec3f>(const PathKey &)> placementView;
  const ForcedLodLevels *forcedLodLevels = nullptr;
  // Every node on a path to a DirectionalLight, PointLight or SpotLight, when
  // the caller knows them: collect() visits no other node.
  const std::unordered_set<const X3DNode *> *lightPaths = nullptr;
  // The same for EnvironmentLights and collectEnvironmentLights(), and for
  // texture projectors and collectProjectors().
  const std::unordered_set<const X3DNode *> *environmentPaths = nullptr;
  const std::unordered_set<const X3DNode *> *projectorPaths = nullptr;
  // False when the caller knows that the scene has no RenderedTexture.
  bool renderedTextures = true;

  // §42 texture projectors (TextureProjector, TextureProjectorParallel): the
  // same walk, world resolution and scoping as lights; on==false skipped. The
  // texture ref is extracted but not resolved (SceneExtractor::projectors()).
  std::vector<ProjectorDesc> collectProjectors(const Scene &scene,
                                               const geo::GeoProjection &projection,
                                               WalkBudget &budget,
                                               const SFVec3f &eyeWorld,
                                               const SFVec3f &upWorld = {0, 1, 0});

  // X3D 4.1 EnvironmentLight: the same walk, world resolution and scoping as
  // lights; on==false skipped. Texture refs are extracted but not resolved
  // (SceneExtractor::environmentLights()).
  std::vector<EnvironmentLightDesc> collectEnvironmentLights(
      const Scene &scene, const geo::GeoProjection &projection, WalkBudget &budget,
      const SFVec3f &eyeWorld, const SFVec3f &upWorld = {0, 1, 0});

private:
  // §18.4.7: each RenderedTexture's scene, on paths starting at the
  // RenderedTexture (the origin of its children, and their light scope).
  template <typename Leaf>
  void walkRenderedScenes(const Scene &scene, Leaf &leaf, WalkBudget &budget,
                          const SFVec3f &eyeWorld, const SFVec3f &upWorld,
                          const geo::GeoProjection &projection, LightDependencies *deps,
                          const std::unordered_set<const X3DNode *> *only = nullptr) {
    if (!renderedTextures) return;
    for (const X3DNode *texture : rendered::collect(scene)) {
      auto view = renderedView ? renderedView(texture) : std::make_pair(eyeWorld, upWorld);
      const auto children = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
          *texture, "children", {});
      std::vector<const X3DNode *> path{texture};
      std::unordered_set<const X3DNode *> walkedChildren;
      for (const auto &child : children)
        if (child && walkedChildren.insert(child.get()).second)
          walk(scene, child.get(), Mat4::identity(), texture, leaf, budget, view.first, projection,
               1, deps, &path, view.second, only);
    }
  }

  // `leaf(node, world, scopeRoot, path)` collects a light-like node and returns true
  // to stop the descent there.
  // `path` is always the root..parent chain, including untracked collections.
  // With `deps`, the walk also records what it read (LightDependencies).
  // With `only`, it visits no other node.
  template <typename Leaf>
  void walk(const Scene &scene, const X3DNode *n, const Mat4 &worldM, const X3DNode *scopeRoot,
            Leaf &leaf, WalkBudget &budget,
            const SFVec3f &eyeWorld,
            const geo::GeoProjection &projection,
            std::size_t depth, LightDependencies *deps,
            std::vector<const X3DNode *> *path,
            const SFVec3f &upWorld,
            const std::unordered_set<const X3DNode *> *only = nullptr) {
    if (!n || (only && !only->contains(n))) return;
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
             depth + 1, deps, path, upWorld, only);
      path->pop_back();
      return;
    }
    path->push_back(n);
    if (billboard) ++billboardDepth_;
    auto descend = [&](const std::shared_ptr<X3DNode> &child) {
      walk(scene, child.get(), here, childScope, leaf, budget, eyeWorld, projection,
           depth + 1, deps, path, upWorld, only);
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
        if (only && !only->contains(c.get())) return;
        // A light in a proxy still lights the scene.
        const SceneEdge edge = sceneEdge(*n, f);
        if (edge != SceneEdge::Placed && edge != SceneEdge::Proxy) return;
        if (!walkedChildren.insert(c.get()).second) return;
        descend(c);
      });
    }
    if (billboard) --billboardDepth_;
    path->pop_back();
  }

  mutable int billboardDepth_ = 0; // Billboards enclosing the node being walked
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_LIGHT_SYSTEM_HPP
