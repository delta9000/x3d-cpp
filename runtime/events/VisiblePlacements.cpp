#include "VisiblePlacements.hpp"
#include "Billboard.hpp"
#include "GeometryBounds.hpp"
#include "GeometryFields.hpp"
#include "InlineRuntimeSystem.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "MeshBuilder.hpp"
#include "NodeKind.hpp"
#include "PlacementTraversal.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <map>

namespace x3d::runtime {

using namespace extract;

bool visitVisiblePlacements(const X3DExecutionContext &ctx, const VisiblePlacementVisitor &visit,
                            VisiblePlacementOptions options) {
  const auto *scene = options.scene;
  auto &budget = options.budget;
  extract::PathKey path;
  auto peers = scene ? protoPeersInSceneOrder(*scene) : ProtoPeersByPrimary{};
  if (scene)
    if (const auto *inlines = ctx.findSystem<InlineRuntimeSystem>())
      inlines->visitActiveGeoLodTiles([&](const auto *, const Scene &tile) {
        peers.merge(protoPeersInSceneOrder(tile));
      });
  const auto withPeers = [&](auto &self, const X3DNode *node, auto &seen,
                             const auto &emit, std::size_t depth = 0) -> void {
    if (!node || !seen.insert(node).second || budget.tripped) return;
    if (depth >= kMaxNestingDepth) { budget.tripped = true; return; }
    emit(node);
    if (const auto found = peers.find(node); found != peers.end())
      for (const auto *peer : found->second) self(self, peer, seen, emit, depth + 1);
  };
  std::unordered_map<const X3DNode *, SFVec3f> eyes;
  const auto &levels = ctx.forcedLodLevels(options.view);
  const auto walk = [&](auto &self, const X3DNode *node, Mat4 here, const X3DNode *layer,
                        bool inSkin, bool inLayout) -> void {
    if (scene && node && path.size() >= kMaxNestingDepth) { budget.tripped = true; return; }
    if (!node || !budget.spend() || path.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end() ||
        !geombounds::getField<bool>(*node, "visible", true) || zeroScale(node))
      return;

    path.push_back(node);
    auto [view, firstOnLayer] = eyes.try_emplace(layer);
    const auto *selected = layer == ctx.activeLayer() ? options.eye : nullptr;
    if (firstOnLayer) view->second = selected ? selected->position : ctx.cameraWorldPosition(layer);
    const SFVec3f eye = view->second;
    inLayout = inLayout || layout::isLayoutFrame(node);
    if (inLayout) {
      here = ctx.layoutPathFrame(path, node, selected);
    } else if (TransformSystem::isTransform(node)) {
      here = here * TransformSystem::localMatrix(node, ctx.geoProjection());
    } else if (const auto *billboard = dynamic_cast<const x3d::nodes::Billboard *>(node)) {
      here = here * billboardLocalMatrix(here, eye, selected ? selected->up : ctx.cameraWorldUp(layer),
                                         billboard->getAxisOfRotation());
    }

    if (visit(path, here, layer, inSkin)) {
      std::unordered_set<const X3DNode *> siblings;
      visitPlacementChildren(*node, here, path, eye, levels, false, ctx.inlineScenes(),
          [&](const X3DNode *child, PlacementBranch branch) {
            const auto *childLayer = path.size() == 1 && layering::isLayerSet(node)
                ? child : layer;
            const auto emit = [&](const X3DNode *sibling) {
              self(self, sibling, here, childLayer, inSkin || branch == PlacementBranch::Skin, inLayout);
            };
            if (scene) withPeers(withPeers, child, siblings, emit);
            else emit(child);
          });
    }
    path.pop_back();
  };

  const auto *layerSet = ctx.layerIndex().layerSet();
  const bool drawLayerZero = layering::rendered(layerSet, nullptr);
  const auto emitRoot = [&](const X3DNode *root) {
    if (root == layerSet || drawLayerZero) walk(walk, root, Mat4::identity(), nullptr, false, false);
  };
  if (scene) {
    std::unordered_set<const X3DNode *> roots;
    for (const auto &root : scene->rootNodes) withPeers(withPeers, root.get(), roots, emitRoot);
  } else {
    for (const X3DNode *root : ctx.sceneRoots()) emitRoot(root);
  }
  return !budget.tripped;
}

namespace {

void visitBounds(const X3DExecutionContext &ctx, const Scene *scene,
                 const GeometryBoundsVisitor &visit) {
  bool stopped = false;
  const auto emit = [&](const extract::PathKey &path, const X3DNode *layer, const Aabb &bounds) {
    if (!bounds.empty) stopped = !visit(path, layer, bounds);
  };
  std::map<std::pair<const X3DNode *, const X3DNode *>, Aabb> boundsByGeometry;
  const auto boundsOf = [&](const X3DNode *geom, const extract::PathKey &path) -> const Aabb & {
    const auto *owner = displacingCoordOwner(geom, path);
    auto [entry, inserted] = boundsByGeometry.try_emplace({geom, owner});
    Aabb &bounds = entry->second;
    if (!inserted) return bounds;
    if (!owner) {
      bounds = dynamic_cast<const x3d::nodes::Text *>(geom)
          ? ctx.localBounds(geom) : localGeometryBounds(geom, ctx.geoProjection());
    }
    if (bounds.empty) {
      MeshBuildOptions options;
      options.hanimCoordOwner = owner;
      const auto mesh = buildLocalMesh(geom, ctx.geoProjection(), options);
      for (const auto &point : mesh.positions) bounds.expand(point);
    }
    return bounds;
  };

  visitVisiblePlacements(ctx, [&](const extract::PathKey &path, const Mat4 &here, const X3DNode *layer, bool inSkin) {
    if (stopped) return false;
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::ParticleSystem *>(node)) {
      emit(path, layer, ctx.localBounds(node).transformed(here));
      return false;
    }
    const auto geometry = geombounds::sfGeometry(*node);
    const bool directSkinGeometry = inSkin && recognizedGeometryType(node->nodeTypeName()) &&
        std::none_of(path.begin(), path.end() - 1, [](const X3DNode *ancestor) {
          return dynamic_cast<const x3d::nodes::Shape *>(ancestor) != nullptr;
        });
    if (geometry) emit(path, layer, boundsOf(geometry.get(), path).transformed(here));
    else if (dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(node) || dynamic_cast<const x3d::nodes::GaussianSplats *>(node) ||
             directSkinGeometry)
      emit(path, layer, boundsOf(node, path).transformed(here));
    return !stopped;
  }, {.scene = scene});
}

} // namespace

void visitGeometryBounds(const X3DExecutionContext &ctx, const Scene &scene,
                         const GeometryBoundsVisitor &visit) {
  visitBounds(ctx, &scene, visit);
}

Aabb visibleGeometryBounds(const X3DExecutionContext &ctx, const Scene *scene) {
  Aabb result;
  visitBounds(ctx, scene, [&](const extract::PathKey &, const X3DNode *, const Aabb &bounds) {
    result.unionWith(bounds);
    return true;
  });
  return result;
}

std::vector<X3DExecutionContext::SoundInstance>
visibleSoundInstances(const X3DExecutionContext &ctx) {
  std::vector<X3DExecutionContext::SoundInstance> result;
  visitVisiblePlacements(ctx, [&](const extract::PathKey &path, const Mat4 &here, const X3DNode *layer, bool) {
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::Sound *>(node) ||
        dynamic_cast<const x3d::nodes::SpatialSound *>(node)) {
      result.push_back({path, {here, layer}});
      return false;
    }
    return !dynamic_cast<const x3d::nodes::ParticleSystem *>(node);
  });
  return result;
}

} // namespace x3d::runtime
