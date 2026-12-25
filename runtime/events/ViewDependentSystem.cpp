#include "ViewDependentSystem.hpp"

#include "Billboard.hpp"
#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "GeometryFields.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "LODSelection.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "SceneEdge.hpp"
#include "TransformSensorTarget.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"

#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/GeoProximitySensor.hpp"
#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/ProximitySensor.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/TransformSensor.hpp"
#include "x3d/nodes/VisibilitySensor.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace x3d::runtime {

void ViewDependentSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
  (void)ctx;
  const std::string t = node ? node->nodeTypeName() : "";
  if (t == "LOD" || t == "GeoLOD") {
    const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(node);
    if (lodLevel_.try_emplace(node).second && lod && lod->getForceTransitions()) {
      ++forcedLodCount_;
      forcedBelow_.invalidate();
    }
  }
  else if (t == "ProximitySensor" || t == "GeoProximitySensor" ||
           t == "VisibilitySensor" || t == "TransformSensor") {
    auto [entry, inserted] = sensorIndex_.try_emplace(node, sensors_.end());
    if (inserted) {
      try {
        entry->second = sensors_.insert(sensors_.end(), SensorState{node, false});
      } catch (...) {
        sensorIndex_.erase(entry);
        throw;
      }
      sensorBelow_.invalidate();
    }
  }
}

void ViewDependentSystem::beforeDetach(X3DNode *node, X3DExecutionContext &ctx) {
  if (auto it = sensorIndex_.find(node); it != sensorIndex_.end())
    leaveHierarchy(node, it->second->active, ctx.now(), ctx);
}

void ViewDependentSystem::detach(X3DNode *node, X3DExecutionContext &) {
  const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(node);
  if (lodLevel_.erase(node) && lod && lod->getForceTransitions()) {
    --forcedLodCount_;
    forcedBelow_.invalidate();
  }
  if (auto it = sensorIndex_.find(node); it != sensorIndex_.end()) {
    sensors_.erase(it->second);
    sensorIndex_.erase(it);
  }
  proxState_.erase(node);
  trSensorState_.erase(node);
  motion_.erase(node);
  sensorPaths_.erase(node);
  sensorBelow_.nodes.erase(node);
  sensorBelow_.invalidate();
}

bool ViewDependentSystem::budgetExceeded() const { return budgetExceeded_; }

void ViewDependentSystem::setLevelChangedHook(std::function<void(X3DNode *, int)> h) { levelHook_ = std::move(h); }

void ViewDependentSystem::setSensorHook(std::function<void(X3DNode *, bool, double)> h) { sensorHook_ = std::move(h); }

void ViewDependentSystem::setViews(std::span<const ViewVolume> views) {
  frustumCount_ = 0;
  for (const ViewVolume &view : views.first(std::min(views.size(), kMaxViewVolumes))) {
    const Mat4 &matrix = view.worldToClip;
    if (!std::ranges::all_of(matrix.m, [](float v) { return std::isfinite(v); })) continue;
    auto &frustum = frusta_[frustumCount_++];
    // Gribb-Hartmann: the clip inequalities -w <= x,y,z <= w give
    // row 3 +/- rows 0, 1, 2. For z >= 0 use row 2 alone.
    // Infinite far gives a constant nonnegative inequality.
    for (std::size_t axis = 0; axis < 3; ++axis) {
      for (std::size_t col = 0; col < 4; ++col) {
        const double w = matrix.m[col * 4 + 3];
        const double value = matrix.m[col * 4 + axis];
        frustum[axis * 2][col] = axis == 2 && view.depth == ClipDepth::ZeroToOne ? value : w + value;
        frustum[axis * 2 + 1][col] = w - value;
      }
    }
  }
}

void ViewDependentSystem::update(double now, X3DExecutionContext &ctx) {
  (void)now;
  // Nodes of one layer share a viewer; nothing writes it during this loop.
  const bool screenNodes = !lodLevel_.empty() && ctx.layerIndex().hasScreenNodes();
  std::optional<std::pair<const X3DNode *, SFVec3f>> viewer;
  for (auto &[node, state] : lodLevel_) {
    int &last = state.level;
    const auto kind = nodeKind(node);
    if (kind & kKindGeoLOD) {
      // URL-backed GeoLODs are driven by InlineRuntimeSystem, which waits for
      // the requested tile set before changing the displayed level.
      if (!geombounds::getField<MFString>(*node, "rootUrl", {}).empty() ||
          !geombounds::getField<MFString>(*node, "child1Url", {}).empty() ||
          !geombounds::getField<MFString>(*node, "child2Url", {}).empty() ||
          !geombounds::getField<MFString>(*node, "child3Url", {}).empty() ||
          !geombounds::getField<MFString>(*node, "child4Url", {}).empty()) continue;
      const int lvl = 0; // no child URLs: the authored root remains displayed
      if (lvl != last) {
        last = lvl;
        const auto root = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
            *node, "rootNode", {});
        const auto &children = root;
        ctx.postPhysicalEvent(node, "children", std::any(children));
        ctx.postPhysicalEvent(node, "level_changed", std::any(static_cast<SFInt32>(lvl)));
        ctx.markActiveChildChanged(node);
        if (levelHook_) levelHook_(node, lvl);
      }
      continue;
    }
    if (!(kind & kKindLOD)) continue;
    const auto *lod = &x3d::core::nodeCast<const x3d::nodes::LOD>(*node);
    if (lod->getForceTransitions()) continue;
    // The node announces its primary placement. Read the current ancestor
    // fields during the cascade, before the cached world matrices propagate.
    const Mat4 world = screenNodes ? ctx.frameOf(node) : ctx.worldTransformTracked(node);
    const X3DNode *layer = ctx.layerOf(node);
    if (!viewer || viewer->first != layer) viewer.emplace(layer, ctx.cameraWorldPosition(layer));
    if (!state.framed || state.world.m != world.m) {
      state.world = world;
      state.inverse = world.inverse();
      state.framed = true;
    }
    const int lvl = lod->getChildren().empty()
        ? -1 : lodChildAtLocalEye(*lod, state.inverse.transformPoint(viewer->second));
    if (lvl < 0) {
      last = -1; // No child is activated.
      continue;
    }
    announceLevel(node, lvl, last, ctx);
  }
  if (sensors_.empty()) { budgetExceeded_ = false; return; }
  // ADR-0034: a sensor reachable only through a
  // non-selected Switch child or inactive LOD level is treated as removed from
  // the transformation hierarchy. Compute the active set once (roots -> active
  // children only) and deactivate any attached sensor not in it; re-enabling a
  // branch lets the per-sensor update re-fire enter on the next tick.
  sensorPaths_.clear();
  const bool gate = !ctx.sceneRoots().empty();
  budgetExceeded_ = false;
  if (gate) {
    refresh(sensorBelow_, ctx,
            [&](const X3DNode *n) { return sensorIndex_.contains(n); });
    collectActive(ctx);
  }
  else for (const auto &[node, active] : sensors_)
    sensorPaths_[node].push_back({ctx.worldTransformAny(node), {}});
  for (auto &[node, active] : sensors_) {
    if (gate && !sensorPaths_.count(node)) {
      if (!budgetExceeded_) leaveHierarchy(node, active, now, ctx);
      continue;
    }
    if (dynamic_cast<const x3d::nodes::ProximitySensor *>(node) != nullptr ||
        dynamic_cast<const x3d::nodes::GeoProximitySensor *>(node) != nullptr) updateProximity(node, active, now, ctx);
    else if (dynamic_cast<const x3d::nodes::VisibilitySensor *>(node) != nullptr) updateVisibility(node, active, now, ctx);
    else if (dynamic_cast<const x3d::nodes::TransformSensor *>(node) != nullptr) updateTransform(node, active, now, ctx);
  }
}

void ViewDependentSystem::endTick(double, X3DExecutionContext &ctx) {
  if (forcedLodCount_ == 0) {
    if (!ctx.forcedLodLevels().empty()) ctx.publishForcedLodLevels({});
    for (std::size_t i = 0; i < ctx.viewCount(); ++i)
      if (!ctx.forcedLodLevels(i).empty()) ctx.publishForcedLodLevels({}, i);
    return;
  }
  // One step per SDK tick. The event cascade can call update() several
  // times at one timestamp, and consumers can read a frame repeatedly.
  // The walk below enters only the paths that lead to a forced LOD.
  refresh(forcedBelow_, ctx, [](const X3DNode *n) {
    const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(n);
    return lod && lod->getForceTransitions();
  });
  advanceLevels(ctx, std::nullopt);
  for (std::size_t i = 0; i < ctx.viewCount(); ++i)
    if (ctx.viewEye(i)) advanceLevels(ctx, i);
}

void ViewDependentSystem::advanceLevels(X3DExecutionContext &ctx, std::optional<std::size_t> view) {
  ForcedLodLevels next;
  const auto &previous = ctx.forcedLodLevels(view);
  const auto *overrideEye = view ? ctx.viewEye(*view) : nullptr;
  const auto *activeLayer = ctx.activeLayer();
  std::unordered_set<const X3DNode *> announced;
  std::unordered_map<const X3DNode *, std::pair<SFVec3f, SFVec3f>> viewers;
  const auto viewOf = [&](const X3DNode *layer) -> const auto & {
    auto [entry, inserted] = viewers.try_emplace(layer);
    if (inserted) {
      if (overrideEye && layer == activeLayer)
        entry->second = {overrideEye->position, overrideEye->up};
      else
        entry->second = {ctx.cameraWorldPosition(layer), ctx.cameraWorldUp(layer)};
    }
    return entry->second;
  };
  extract::PathKey path;
  WalkBudget budget(kMaxGraphWalkVisits);
  const X3DNode *layerSet = ctx.layerIndex().layerSet();
  const auto visit = [&](auto &self, const X3DNode *node, Mat4 world,
                         const X3DNode *layer, bool layoutAbove) -> void {
    if (!node || !forcedBelow_.nodes.contains(node) || !budget.spend() ||
        path.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end())
      return;
    path.push_back(node);
    const bool layoutHere = layoutAbove || layout::isLayoutFrame(node);
    if (TransformSystem::isTransform(node))
      world = world * TransformSystem::localMatrix(node, ctx.geoProjection());
    if (layoutHere) {
      world = ctx.layoutPathFrame(path, node, layer == activeLayer ? overrideEye : nullptr);
    } else if (dynamic_cast<const x3d::nodes::Billboard *>(node)) {
      const auto &[eye, up] = viewOf(layer);
      world = world * billboardLocalMatrix(world, eye, up,
          geombounds::getField<SFVec3f>(*node, "axisOfRotation", {0, 1, 0}));
    }
    const auto descend = [&](const X3DNode *child) {
      self(self, child, world, layer, layoutHere);
    };

    if (const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(node)) {
      int level = lodChildIndex(*lod, world, viewOf(layer).first);
      if (level >= 0 && lod->getForceTransitions()) {
        const auto last = previous.find(path);
        if (view && layer != activeLayer) {
          // A newly added view must join other layers mid-transition.
          if (auto current = ctx.forcedLodLevels().find(path); current != ctx.forcedLodLevels().end())
            level = current->second;
        } else if (last != previous.end()) {
          const int prior = std::min(last->second, static_cast<int>(lod->getChildren().size()) - 1);
          level = std::clamp(level, prior - 1, prior + 1);
        }
        if (next.try_emplace(path, level).second && !view) {
          auto *live = const_cast<X3DNode *>(node);
          if (last == previous.end() || last->second != level)
            ctx.markActiveChildChanged(live);
          if (const auto state = lodLevel_.find(live);
              state != lodLevel_.end() && announced.insert(node).second)
            announceLevel(live, level, state->second.level, ctx);
        }
      }
      if (level >= 0) descend(lod->getChildren()[static_cast<std::size_t>(level)].get());
    } else if (const auto *sw = dynamic_cast<const x3d::nodes::Switch *>(node)) {
      const int choice = sw->getWhichChoice();
      if (choice >= 0 && static_cast<std::size_t>(choice) < sw->getChildren().size())
        descend(sw->getChildren()[static_cast<std::size_t>(choice)].get());
    } else if (node == layerSet) {
      for (const auto &child : layering::read<MFNode>(*node, "layers", {}))
        if (child && layering::listed(layerSet, child.get()))
          self(self, child.get(), world, child.get(), layoutHere);
    } else {
      std::unordered_set<const X3DNode *> children;
      forEachSceneChild(ctx.inlineScenes(), *node, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
        if (sceneEdge(*node, field) == SceneEdge::Placed && children.insert(child.get()).second)
          descend(child.get());
      });
    }
    path.pop_back();
  };
  for (const X3DNode *root : ctx.sceneRoots())
    if (root == layerSet || layering::listed(layerSet, nullptr))
      visit(visit, root, Mat4::identity(), nullptr, false);
  if (view) {
    ctx.publishForcedLodLevels(std::move(next), view);
    return;
  }
  for (auto &[node, state] : lodLevel_)
    if (const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(node);
        lod && lod->getForceTransitions() && !announced.contains(node))
      state.level = -1;
  ctx.publishForcedLodLevels(std::move(next));
}

void ViewDependentSystem::announceLevel(X3DNode *node, int level, int &last, X3DExecutionContext &ctx) {
  if (level == last) return;
  last = level;
  ctx.postPhysicalEvent(node, "level_changed", std::any(static_cast<SFInt32>(level)));
  ctx.markActiveChildChanged(node);
  if (levelHook_) levelHook_(node, level);
}

template <class IsTarget>
void ViewDependentSystem::refresh(AncestorCache &cache, X3DExecutionContext &ctx,
                                  IsTarget &&isTarget) {
  // Node-valued writes, attach/detach and GeoLOD swaps move the topology
  // revision. DirtyChildren also covers `visible` and LayerSet.order. An
  // animated transform or a Switch/LOD selection keeps the cache.
  bool stale = !cache.valid || cache.ctx != &ctx ||
               cache.topology != ctx.sceneTopologyRevision() ||
               cache.structure != ctx.transformStructureRevision();
  if (!stale)
    for (const X3DNode *changed : ctx.dirtyTracker().changedNodes())
      if (ctx.dirtyTracker().flags(changed) & DirtyChildren) { stale = true; break; }
  if (!stale) return;
  cache.valid = false;
  cache.nodes.clear();
  std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> parents;
  std::unordered_set<const X3DNode *> seen;
  const bool authorNodes = ctx.authorFields().hasNodeFields();
  std::vector<const X3DNode *> pending(ctx.sceneRoots().begin(), ctx.sceneRoots().end());
  while (!pending.empty()) {
    const X3DNode *n = pending.back(); pending.pop_back();
    if (!n || !seen.insert(n).second) continue;
    forEachSceneChild(ctx.inlineScenes(), *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
      parents[c.get()].push_back(n);
      pending.push_back(c.get());
    });
    if (authorNodes)
      forEachShaderFieldNode(ctx.authorFields(), *n, [&](const std::shared_ptr<X3DNode> &c) {
        parents[c.get()].push_back(n);
        pending.push_back(c.get());
      });
  }
  pending.clear();
  for (const X3DNode *n : seen)
    if (isTarget(n) && cache.nodes.insert(n).second)
      pending.push_back(n);
  while (!pending.empty()) {
    const X3DNode *n = pending.back(); pending.pop_back();
    for (const X3DNode *parent : parents[n])
      if (cache.nodes.insert(parent).second) pending.push_back(parent);
  }
  cache.ctx = &ctx;
  cache.topology = ctx.sceneTopologyRevision();
  cache.structure = ctx.transformStructureRevision();
  cache.valid = true;
}

// §22.4.1: "exitTime events are generated whenever an isActive FALSE event
// is generated", so disabling an active sensor and removing its path
// (ADR-0034) both report the exit edge.
void ViewDependentSystem::deactivateIfActive(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
  if (!last) return;
  last = false;
  motion_.erase(node); // stale viewer motion; next enter reports its own tick
  ctx.postPhysicalEvent(node, "isActive", std::any(false));
  ctx.postPhysicalEvent(node, "exitTime", std::any(static_cast<SFTime>(now)));
  if (sensorHook_) sensorHook_(node, false, now);
}

void ViewDependentSystem::leaveHierarchy(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
  if (!last) return;
  if (geombounds::getField<bool>(*node, "enabled", true)) {
    // The removal has already invalidated the hierarchy path. Use the pose
    // from its last occupied frame and send both fields even when unchanged.
    if (const auto prox = proxState_.find(node);
        prox != proxState_.end() && prox->second.has &&
        dynamic_cast<const x3d::nodes::ProximitySensor *>(node) != nullptr) {
      ctx.postPhysicalEvent(node, "position_changed", std::any(prox->second.pos));
      ctx.postPhysicalEvent(node, "orientation_changed", std::any(prox->second.ori));
    }
    if (const auto transform = trSensorState_.find(node);
        transform != trSensorState_.end() && transform->second.has) {
      ctx.postPhysicalEvent(node, "position_changed", std::any(transform->second.pos));
      ctx.postPhysicalEvent(node, "orientation_changed", std::any(transform->second.ori));
    }
  }
  deactivateIfActive(node, last, now, ctx);
}

// The `children` MFNode slot of a grouping node (empty if absent).
const std::vector<std::shared_ptr<X3DNode>> &ViewDependentSystem::childrenOf(const X3DNode &n) {
  static const std::vector<std::shared_ptr<X3DNode>> kNone;
  for (const auto &f : n.fields())
    if (f.x3dName == "children" && f.type == X3DFieldType::MFNode)
      if (const auto *c = fieldPtr<std::vector<std::shared_ptr<X3DNode>>>(n, f))
        return *c;
  return kNone;
}

// collect every node on an active transformation path
// from the scene roots, mirroring the extractor's render-time cull — a Switch
// descends only children[whichChoice], a LOD only the level the extractor would
// choose (camera distance in the LOD's local frame). Union over DEF/USE.
void ViewDependentSystem::collectActive(X3DExecutionContext &ctx) {
  std::unordered_set<const X3DNode *> seen;
  // Sensor walks can run more than once per tick during a route cascade.
  WalkBudget budget(100'000);
  for (const X3DNode *r : ctx.sceneRoots())
    collectActiveFrom(r, ctx, Mat4::identity(), seen, budget);
  budgetExceeded_ = budget.tripped;
}

void ViewDependentSystem::collectActiveFrom(const X3DNode *n, X3DExecutionContext &ctx,
                                            Mat4 world, std::unordered_set<const X3DNode *> &seen,
                                            WalkBudget &budget) {
  if (!n || !sensorBelow_.nodes.count(n) || !budget.spend()) return;
  if (seen.size() >= kMaxNestingDepth || !seen.insert(n).second) return;
  if (TransformSystem::isTransform(n)) world = world * TransformSystem::localMatrix(n, ctx.geoProjection());
  walkPath_.push_back(n);
  // Under a §36 layout the sensor box sits in the screen-relative frame.
  const bool sensor = sensorIndex_.contains(n);
  if (layoutDepth_ > 0 && sensor)
    world = ctx.layoutPathFrame(walkPath_, n);
  const bool layoutHere = ctx.layerIndex().hasScreenNodes() && layout::isLayoutFrame(n);
  if (layoutHere) ++layoutDepth_;
  if (sensor) {
    auto &paths = sensorPaths_[n];
    if (!dynamic_cast<const x3d::nodes::VisibilitySensor *>(n))
      paths.push_back({world, walkPath_});
    else if (paths.empty() || paths.back().world.m != world.m)
      paths.push_back({world, {}});
  }
  const std::string t = n->nodeTypeName();
  if (t == "Switch") {
    const int which = geombounds::getField<int>(*n, "whichChoice", -1);
    const auto &kids = childrenOf(*n);
    if (which >= 0 && which < static_cast<int>(kids.size()) && kids[which])
      collectActiveFrom(kids[which].get(), ctx, world, seen, budget);
  } else if (const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(n)) {
    const X3DNode *layer = layering::layerOfPath(walkPath_);
    const Mat4 frame = layoutDepth_ > 0 ? ctx.layoutPathFrame(walkPath_, n) : world;
    const int level = activeLodChildIndex(*lod, frame, ctx.cameraWorldPosition(layer),
                                          &ctx.forcedLodLevels(), walkPath_);
    if (level >= 0)
      collectActiveFrom(lod->getChildren()[static_cast<std::size_t>(level)].get(),
                        ctx, world, seen, budget);
  } else {
    forEachSceneChild(ctx.inlineScenes(), *n, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &c) {
      // Sensors also work inside a proxy and a RenderedTexture's scene.
      const SceneEdge edge = sceneEdge(*n, field);
      if (edge == SceneEdge::Placed || edge == SceneEdge::Proxy || edge == SceneEdge::OwnScene)
        collectActiveFrom(c.get(), ctx, world, seen, budget);
    });
    // The scene of a RenderedTexture that only a shader samples.
    forEachShaderFieldNode(ctx.authorFields(), *n, [&](const std::shared_ptr<X3DNode> &c) {
      collectActiveFrom(c.get(), ctx, world, seen, budget);
    });
  }
  if (layoutHere) --layoutDepth_;
  walkPath_.pop_back();
  seen.erase(n);
}

// Fraction (0..1) along the straight world-space segment p0->p1 at
// which the viewer crosses into (entering) or out of (exiting) the sensor box
// [center ± size/2] in the sensor's local frame. Falls back to 1 (=> edge at
// `now`) when the viewer did not move (the box moved onto or off it this
// tick) or the segment misses the box (the box or its frame changed).
float ViewDependentSystem::segmentBoxFraction(const SFVec3f &p0w, const SFVec3f &p1w,
                                              const Mat4 &inv, const SFVec3f &center,
                                              const SFVec3f &size, bool entering) {
  const SFVec3f p0 = inv.transformPoint(p0w);
  const SFVec3f p1 = inv.transformPoint(p1w);
  const SFVec3f lo{center.x - size.x * 0.5f, center.y - size.y * 0.5f,
                   center.z - size.z * 0.5f};
  const SFVec3f hi{center.x + size.x * 0.5f, center.y + size.y * 0.5f,
                   center.z + size.z * 0.5f};
  const float o[3] = {p0.x, p0.y, p0.z};
  const float e[3] = {p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
  const float mn[3] = {lo.x, lo.y, lo.z};
  const float mx[3] = {hi.x, hi.y, hi.z};
  if (std::fabs(e[0]) < 1e-9f && std::fabs(e[1]) < 1e-9f && std::fabs(e[2]) < 1e-9f)
    return 1.0f;
  float tmin = 0.0f, tmax = 1.0f;
  for (int a = 0; a < 3; ++a) {
    if (std::fabs(e[a]) < 1e-9f) {
      if (o[a] < mn[a] || o[a] > mx[a]) return 1.0f; // parallel & outside slab
      continue;
    }
    float ta = (mn[a] - o[a]) / e[a];
    float tb = (mx[a] - o[a]) / e[a];
    if (ta > tb) std::swap(ta, tb);
    tmin = std::max(tmin, ta);
    tmax = std::min(tmax, tb);
    if (tmin > tmax) return 1.0f;
  }
  const float t = entering ? tmin : tmax;
  return (t < 0.0f) ? 0.0f : (t > 1.0f ? 1.0f : t);
}

// §22.4.3: a box may meet a frustum if no plane excludes all eight corners.
bool ViewDependentSystem::boxInFrustum(const Mat4 &w, const SFVec3f &center, const SFVec3f &size,
                                       X3DExecutionContext &ctx, const X3DNode *layer) const {
  const SFVec3f h{size.x * 0.5f, size.y * 0.5f, size.z * 0.5f};
  std::array<SFVec3f, 8> corners;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const SFVec3f local{center.x + ((i & 1) ? h.x : -h.x),
                        center.y + ((i & 2) ? h.y : -h.y),
                        center.z + ((i & 4) ? h.z : -h.z)};
    corners[i] = w.transformPoint(local);
  }

  if (frustumCount_ != 0) {
    const auto frusta = std::span{frusta_}.first(frustumCount_);
    return std::ranges::any_of(frusta, [&](const Frustum &frustum) {
      return std::ranges::none_of(frustum, [&](const auto &plane) {
        return std::ranges::all_of(corners, [&](const SFVec3f &corner) {
          return plane[0] * corner.x + plane[1] * corner.y + plane[2] * corner.z +
                     plane[3] < 0.0;
        });
      });
    });
  }

  // §35: by default use the symmetric frustum of the sensor's own layer.
  const SFVec3f eye = ctx.cameraWorldPosition(layer);
  const Mat4 cam = ctx.cameraPose(layer);
  const SFVec3f f = vec3::normalizeOrZero(cam.transformDirection(SFVec3f{0, 0, -1}), 1e-9f);
  const SFVec3f u = vec3::normalizeOrZero(ctx.cameraWorldUp(layer), 1e-9f);
  SFVec3f r = vec3::normalizeOrZero(vec3::cross(f, u), 1e-9f);
  if (vec3::length(r) < 1e-6f) r = vec3::normalizeOrZero(vec3::cross(f, SFVec3f{0, 0, 1}), 1e-9f);
  const auto &surface = ctx.surface();
  const float aspect = surface.width > 0 && surface.height > 0
      ? static_cast<float>(surface.width) / static_cast<float>(surface.height) : 1.0f;
  const auto camera = ctx.cameraOf(layer);
  if (camera.ortho) {
    // §23.4.5: the volume is a box along the view direction.
    const auto view = extract::orthoExtents(camera, aspect);
    const auto outside = [&](const SFVec3f &axis, double low, double high) {
      const auto along = [&](const SFVec3f &corner) { return vec3::dot(vec3::sub(corner, eye), axis); };
      return std::ranges::all_of(corners, [&](const SFVec3f &corner) { return along(corner) < low; }) ||
             std::ranges::all_of(corners, [&](const SFVec3f &corner) { return along(corner) > high; });
    };
    return !outside(f, 0.0, std::numeric_limits<double>::infinity()) &&
           !outside(r, view.centerX - view.halfWidth, view.centerX + view.halfWidth) &&
           !outside(u, view.centerY - view.halfHeight, view.centerY + view.halfHeight);
  }
  // Viewpoint.fieldOfView spans the smaller viewport dimension.
  const float fov = camera.fieldOfView;
  const float slope = std::tan(fov * 0.5f);
  const float slopeX = aspect >= 1.0f ? slope * aspect : slope;
  const float slopeY = aspect >= 1.0f ? slope : slope / aspect;
  // Four side planes and a near plane through the eye.
  const SFVec3f planes[5] = {
      f,
      {f.x * slopeX - r.x, f.y * slopeX - r.y, f.z * slopeX - r.z}, // right
      {f.x * slopeX + r.x, f.y * slopeX + r.y, f.z * slopeX + r.z}, // left
      {f.x * slopeY - u.x, f.y * slopeY - u.y, f.z * slopeY - u.z}, // top
      {f.x * slopeY + u.x, f.y * slopeY + u.y, f.z * slopeY + u.z}, // bottom
  };
  for (const SFVec3f &p : planes) {
    if (std::ranges::none_of(corners, [&](const SFVec3f &corner) {
      return vec3::dot(vec3::sub(corner, eye), p) >= 0.0f;
    })) return false;
  }
  return true;
}

bool ViewDependentSystem::vecEq(const SFVec3f &a, const SFVec3f &b) {
  return std::fabs(a.x - b.x) < 1e-6f && std::fabs(a.y - b.y) < 1e-6f &&
         std::fabs(a.z - b.z) < 1e-6f;
}

bool ViewDependentSystem::rotEq(const SFRotation &a, const SFRotation &b) {
  return std::fabs(a.x - b.x) < 1e-6f && std::fabs(a.y - b.y) < 1e-6f &&
         std::fabs(a.z - b.z) < 1e-6f && std::fabs(a.angle - b.angle) < 1e-6f;
}

// X3D 4.1 §22.3.1: a sensor size of -1 -1 -1 is an unbounded region.
bool ViewDependentSystem::unboundedSize(const SFVec3f &size) {
  return size.x == -1.0f && size.y == -1.0f && size.z == -1.0f;
}

bool ViewDependentSystem::insideBox(const SFVec3f &p, const SFVec3f &center, const SFVec3f &size) {
  if (unboundedSize(size)) return true;
  if (size.x <= 0 || size.y <= 0 || size.z <= 0) return false; // zero-volume => inert (§22.4.1)
  return std::fabs(p.x - center.x) <= size.x * 0.5f &&
         std::fabs(p.y - center.y) <= size.y * 0.5f &&
         std::fabs(p.z - center.z) <= size.z * 0.5f;
}

// §22.4.1 orientation_changed: axis-angle that orients local -Z along `fwd`
// and local +Y along `up`, in the sensor's coordinate system.
SFRotation ViewDependentSystem::lookAtRotation(const SFVec3f &fwd, const SFVec3f &up) {
  const SFVec3f f = vec3::normalizeOrZero(fwd, 1e-9f);
  if (vec3::length(f) < 1e-9f) return SFRotation{0, 0, 1, 0};
  const SFVec3f zAxis = {-f.x, -f.y, -f.z}; // camera looks down -Z, so +Z = -fwd
  SFVec3f xAxis = vec3::cross(up, zAxis);
  if (vec3::length(xAxis) < 1e-9f) xAxis = vec3::cross(SFVec3f{0, 1, 0}, zAxis);
  if (vec3::length(xAxis) < 1e-9f) xAxis = vec3::cross(SFVec3f{0, 0, 1}, zAxis); // fwd along Y
  xAxis = vec3::normalizeOrZero(xAxis, 1e-9f);
  const SFVec3f yAxis = vec3::cross(zAxis, xAxis);
  Mat4 m = Mat4::identity();
  m.m[0] = xAxis.x; m.m[1] = xAxis.y; m.m[2] = xAxis.z;
  m.m[4] = yAxis.x; m.m[5] = yAxis.y; m.m[6] = yAxis.z;
  m.m[8] = zAxis.x; m.m[9] = zAxis.y; m.m[10] = zAxis.z;
  const SFRotation rotation = rotationFromMatrix(m);
  return rotation.angle < 1e-6f ? SFRotation{0, 0, 1, 0} : rotation;
}

void ViewDependentSystem::updateProximity(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
  if (!geombounds::getField<bool>(*node, "enabled", true)) {
    deactivateIfActive(node, last, now, ctx);
    // §22.4.1: enabling with the viewer inside enters "as soon as the
    // ProximitySensor is enabled", not along motion made while disabled.
    motion_.erase(node);
    return;
  }
  // §35: a ProximitySensor tracks the viewer of its own layer.
  const X3DNode *layer = ctx.layerOf(node);
  if (ctx.viewpointMarks().framed(layer, ctx.tickGeneration())) {
    // viewAll does not sense along its move. Resume from the new position
    // at the next sensing tick without interpolating across the jump.
    motion_.erase(node);
    return;
  }
  const SFVec3f eyeWorld = ctx.cameraWorldPosition(layer);
  const bool geographic = dynamic_cast<const x3d::nodes::GeoProximitySensor *>(node) != nullptr;
  Mat4 tangent = Mat4::identity();
  if (geographic) {
    // §25.3.8: the sensor box is tangent to the ellipsoid at its centre.
    // X3D 3.3 renamed geoCenter to center; an authored (non-zero) center
    // wins, and geoCenter keeps older content working.
    const SFVec3d renamed = geombounds::getField<SFVec3d>(*node, "center", {0, 0, 0});
    const SFVec3d geoCenter = renamed.x != 0 || renamed.y != 0 || renamed.z != 0
        ? renamed : geombounds::getField<SFVec3d>(*node, "geoCenter", {0, 0, 0});
    if (!geo::tangentFrameOf(*node, geoCenter, tangent, ctx.geoProjection())) {
      deactivateIfActive(node, last, now, ctx);
      return;
    }
  }
  const SFVec3f center = geographic ? SFVec3f{0, 0, 0} :
      geombounds::getField<SFVec3f>(*node, "center", {0, 0, 0});
  const SFVec3f size = geombounds::getField<SFVec3f>(*node, "size", {0, 0, 0});
  auto &pst = proxState_[node];
  // §22.4.1: DEF/USE boxes form a union; ADR-0034 limits it to active paths.
  bool inside = false;
  bool occupiedPathPresent = false;
  Mat4 sensor = Mat4::identity(); // the sensor's coordinate system
  Mat4 box = Mat4::identity();    // the frame its box is aligned with
  for (const auto &placement : sensorPaths_[node]) {
    const Mat4 path = geographic ? placement.world * tangent : placement.world;
    if (last && placement.nodes == pst.path) {
      sensor = placement.world;
      box = path;
      occupiedPathPresent = true;
    }
    if (insideBox(path.inverse().transformPoint(eyeWorld), center, size)) {
      sensor = placement.world;
      box = path;
      pst.path = placement.nodes;
      inside = true;
      break;
    }
  }
  if (!inside && last && !occupiedPathPresent) {
    // Losing the occupied placement is a hierarchy exit even when
    // another instance keeps the sensor node attached.
    if (!budgetExceeded_) leaveHierarchy(node, last, now, ctx);
    return;
  }
  if (inside || last) {
    // §22.4.1: poses are in the sensor's coordinate system. The tangent
    // frame of a GeoProximitySensor (§25.3.8) places its box alone; its
    // geographic coordinates live in the sensor's own system (ADR-0053).
    const Mat4 inv = sensor.inverse();
    const SFVec3f eyeLocal = inv.transformPoint(eyeWorld);
    // §22.4.1: pose outputs include the exit instant. Every entry (load,
    // enable, insertion, motion, a moved box) sends both, whatever was last
    // sent; between entry and exit each is sent when it changes (ENV-04).
    if (inside && !last) pst.has = false;
    const SFVec3f fwdWorld = ctx.cameraPose(layer).transformDirection(SFVec3f{0, 0, -1});
    const SFVec3f fwdLocal = vec3::normalizeOrZero(inv.transformDirection(fwdWorld), 1e-9f);
    const SFVec3f upLocal = vec3::normalizeOrZero(inv.transformDirection(ctx.cameraWorldUp(layer)), 1e-9f);
    const SFRotation ori = lookAtRotation(fwdLocal, upLocal);
    // Emit only when the viewer pose actually changes, not every tick.
    if (!pst.has || !vecEq(eyeLocal, pst.pos)) {
      ctx.postPhysicalEvent(node, "position_changed", std::any(eyeLocal));
      if (geographic) {
        // §25.3.8: pair each position_changed with its geoSystem coordinate.
        SFVec3d coords;
        if (geo::fromWorld(*node, eyeLocal, coords, ctx.geoProjection()))
          ctx.postPhysicalEvent(node, "geoCoord_changed", std::any(coords));
      }
    }
    if (!pst.has || !rotEq(ori, pst.ori))
      ctx.postPhysicalEvent(node, "orientation_changed", std::any(ori));
    pst.has = true;
    pst.pos = eyeLocal;
    pst.ori = ori;
    // §22.4.1: centerOfRotation_changed is available only with LOOKAT navigation.
    X3DNode *nav = ctx.boundNavigationInfo(layer);
    const auto types = nav ? geombounds::getField<std::vector<std::string>>(*nav, "type", {})
                           : std::vector<std::string>{};
    if (std::find(types.begin(), types.end(), "LOOKAT") != types.end()) {
      X3DNode *vp = ctx.boundViewpoint(layer);
      SFVec3f cor{0, 0, 0};
      if (vp && dynamic_cast<const x3d::nodes::GeoViewpoint *>(vp) != nullptr)
        geo::toWorld(*vp, geo::fieldOf<SFVec3d>(*vp, "centerOfRotation", {0, 0, 0}), cor, ctx.geoProjection());
      else if (vp)
        cor = geombounds::getField<SFVec3f>(*vp, "centerOfRotation", {0, 0, 0});
      const SFVec3f corWorld = vp ? ctx.worldOf(vp).transformPoint(cor) : cor;
      const SFVec3f corLocal = inv.transformPoint(corWorld);
      if (!pst.corHas || !vecEq(corLocal, pst.cor))
        ctx.postPhysicalEvent(node, "centerOfRotation_changed", std::any(corLocal));
      pst.corHas = true;
      pst.cor = corLocal;
    } else pst.corHas = false;
  }
  // (§22.4.1): report the boundary-crossing time of the viewer's
  // straight-line motion between the two ticks, not merely the tick `now`.
  auto &ms = motion_[node];
  if (inside != last) {
    double edge = now;
    const bool jumped = ctx.viewpointMarks().jumped(layer, ctx.tickGeneration());
    if (ms.has && now > ms.t && !jumped && !unboundedSize(size))
      edge = ms.t + segmentBoxFraction(ms.eyeWorld, eyeWorld, box.inverse(), center, size, inside) *
                        (now - ms.t);
    last = inside;
    ctx.postPhysicalEvent(node, "isActive", std::any(inside));
    ctx.postPhysicalEvent(node, inside ? "enterTime" : "exitTime", std::any(static_cast<SFTime>(edge)));
    if (sensorHook_) sensorHook_(node, inside, edge);
  }
  ms.has = true;
  ms.eyeWorld = eyeWorld;
  ms.t = now;
}

// §22.4.3 VisibilitySensor: visible iff the size-box (in the sensor's frame)
// may intersect a viewing volume. Use the full world matrix so ancestor
// scale counts. enter/exitTime use
// the tick `now` — a visibility region has no single geometric boundary the
// viewer crosses, unlike ProximitySensor's box.
void ViewDependentSystem::updateVisibility(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
  if (!geombounds::getField<bool>(*node, "enabled", true)) {
    deactivateIfActive(node, last, now, ctx);
    return;
  }
  const SFVec3f size = geombounds::getField<SFVec3f>(*node, "size", {0, 0, 0});
  // Every view sees part of an unbounded region.
  bool visible = unboundedSize(size) && !sensorPaths_[node].empty();
  // A flat box is a rectangle, line or point that can be in view. The zero volume
  // rule is stated for ProximitySensor and TransformSensor only (§22.4.1, §22.4.2).
  if (size.x >= 0 && size.y >= 0 && size.z >= 0) {
    const SFVec3f center = geombounds::getField<SFVec3f>(*node, "center", {0, 0, 0});
    // §22.4.3: visibility is the union of active DEF/USE instances.
    for (const auto &path : sensorPaths_[node])
      if (boxInFrustum(path.world, center, size, ctx, ctx.layerOf(node))) { visible = true; break; }
  }
  if (visible != last) {
    last = visible;
    ctx.postPhysicalEvent(node, "isActive", std::any(visible));
    ctx.postPhysicalEvent(node, visible ? "enterTime" : "exitTime", std::any(static_cast<SFTime>(now)));
    if (sensorHook_) sensorHook_(node, visible, now);
  }
}

// §22.4.2: test the union of active boxes and report pose in the matching box's frame.
void ViewDependentSystem::updateTransform(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
  if (!geombounds::getField<bool>(*node, "enabled", true)) {
    deactivateIfActive(node, last, now, ctx);
    return;
  }
  SFNode target = geombounds::getField<SFNode>(*node, "targetObject", nullptr);
  if (!target || !isTransformSensorTarget(*target)) {
    deactivateIfActive(node, last, now, ctx);
    return;
  }
  const SFVec3f center = geombounds::getField<SFVec3f>(*node, "center", {0, 0, 0});
  const SFVec3f size = geombounds::getField<SFVec3f>(*node, "size", {0, 0, 0});
  const bool unbounded = unboundedSize(size);
  if (!unbounded && (size.x <= 0 || size.y <= 0 || size.z <= 0)) {
    deactivateIfActive(node, last, now, ctx); // zero-volume box -> inert
    return;
  }
  // worldTransformAny walks up via TransformSystem's parent index, so a target
  // shared between targetObject (non-Transform path) and a Transform ancestor
  // (Transform-children path) still resolves through the Transform ancestor.
  const Mat4 tw = ctx.worldTransformAny(target.get());
  // The target in the sensor's coordinate system, where the region is an
  // axis-aligned box: its bounds there, or the point at its own origin when
  // it has no geometry yet (an empty Transform).
  auto &st = trSensorState_[node];
  const Aabb targetBounds = ctx.localBounds(target.get());
  auto boundsInSensor = [&](const Mat4 &relative) {
    Aabb bounds = targetBounds.transformed(relative);
    if (bounds.empty) bounds.expand(relative.transformPoint({0, 0, 0}));
    return bounds;
  };
  Mat4 rel = Mat4::identity();
  Aabb tb;
  bool inside = false;
  bool occupiedPathPresent = false;
  for (const auto &path : sensorPaths_[node]) {
    const Mat4 relative = path.world.inverse() * tw;
    const Aabb bounds = boundsInSensor(relative);
    // On exit, sample the previously occupied placement if it is still present.
    if (last && path.nodes == st.path) {
      rel = relative;
      occupiedPathPresent = true;
    }
    if (unbounded ||
        (bounds.min.x <= center.x + size.x * 0.5f && bounds.max.x >= center.x - size.x * 0.5f &&
         bounds.min.y <= center.y + size.y * 0.5f && bounds.max.y >= center.y - size.y * 0.5f &&
         bounds.min.z <= center.z + size.z * 0.5f && bounds.max.z >= center.z - size.z * 0.5f)) {
      rel = relative;
      tb = bounds;
      st.path = path.nodes;
      inside = true;
      break;
    }
  }
  if (!inside && last && !occupiedPathPresent) {
    if (!budgetExceeded_) leaveHierarchy(node, last, now, ctx);
    return;
  }
  if (inside || last) {
    // §22.4.2: pose outputs are in the sensor's coordinate system, at enter
    // and exit times too. Every entry sends both; between entry and exit
    // each is sent when it changes (ENV-04); the exit sends the ones that
    // changed.
    if (inside && !last) st.has = false;
    if (!inside) tb = boundsInSensor(rel);
    // Position: the centre of the target's bounds.
    const SFVec3f posLocal = tb.center();
    // The relative basis can contain scale and shear from either hierarchy.
    // A degenerate basis has no defined orientation, so preserve the last
    // valid value (identity before the first valid sample).
    Mat4 basis = rel;
    const SFRotation oriLocal = orthonormalizeRotation(basis)
        ? rotationFromMatrix(basis) : (st.has ? st.ori : SFRotation{0, 0, 1, 0});
    if (!st.has || !vecEq(posLocal, st.pos))
      ctx.postPhysicalEvent(node, "position_changed", std::any(posLocal));
    if (!st.has || !rotEq(oriLocal, st.ori))
      ctx.postPhysicalEvent(node, "orientation_changed", std::any(oriLocal));
    st.has = true;
    st.pos = posLocal;
    st.ori = oriLocal;
  }
  if (inside != last) {
    last = inside;
    ctx.postPhysicalEvent(node, "isActive", std::any(inside));
    ctx.postPhysicalEvent(node, inside ? "enterTime" : "exitTime", std::any(static_cast<SFTime>(now)));
    if (sensorHook_) sensorHook_(node, inside, now);
  }
}

} // namespace x3d::runtime
