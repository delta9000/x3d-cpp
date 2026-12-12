// ViewDependentSystem.hpp — viewer-dependent scene-graph evaluation.
// Run each tick() from the bound Viewpoint. Owns LOD level_changed tracking and
// ProximitySensor/VisibilitySensor enter/exit. Render-time selection (LOD child,
// Billboard rotation) lives in the per-path walk of SceneExtractor/PickSystem and
// uses the free helpers at the bottom of this header.
#ifndef X3D_RUNTIME_VIEW_DEPENDENT_SYSTEM_HPP
#define X3D_RUNTIME_VIEW_DEPENDENT_SYSTEM_HPP

#include "OrderedNodeMap.hpp"
#include "FieldRead.hpp"
#include "Billboard.hpp"
#include "Vec3.hpp"
#include "GeometryBounds.hpp"
#include "GeoNodes.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "LODSelection.hpp"
#include "Mat4.hpp"
#include "RecursionLimits.hpp"
#include "RenderedTextureScope.hpp"
#include "TransformSensorTarget.hpp"
#include "TransformSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"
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
#include <array>
#include <cmath>
#include <functional>
#include <list>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

class ViewDependentSystem : public System {
public:
  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    (void)ctx;
    const std::string t = node ? node->nodeTypeName() : "";
    if (t == "LOD" || t == "GeoLOD") {
      const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(node);
      if (lodLevel_.try_emplace(node, -1).second && lod && lod->getForceTransitions())
        ++forcedLodCount_;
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
        sensorBelowValid_ = false;
      }
    }
  }

  // §22.4.1–§22.4.3: removing an active sensor ends its activity.
  void beforeDetach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (auto it = sensorIndex_.find(node); it != sensorIndex_.end())
      leaveHierarchy(node, it->second->active, ctx.now(), ctx);
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(node);
    if (lodLevel_.erase(node) && lod && lod->getForceTransitions()) --forcedLodCount_;
    if (auto it = sensorIndex_.find(node); it != sensorIndex_.end()) {
      sensors_.erase(it->second);
      sensorIndex_.erase(it);
    }
    proxState_.erase(node);
    trSensorState_.erase(node);
    motion_.erase(node);
    sensorPaths_.erase(node);
    sensorBelow_.erase(node);
    sensorBelowValid_ = false;
  }

  // A capped path walk may leave some sensor instances unevaluated this tick.
  bool budgetExceeded() const { return budgetExceeded_; }

  // Test/observer seam: invoked when an LOD's announced level changes.
  void setLevelChangedHook(std::function<void(X3DNode *, int)> h) { levelHook_ = std::move(h); }

  // Test/observer seam: (sensor, isActive, eventTime) on each edge.
  void setSensorHook(std::function<void(X3DNode *, bool, double)> h) { sensorHook_ = std::move(h); }

  static constexpr std::size_t kMaxViewVolumes = 16;

  bool setViewVolumes(std::span<const Mat4> worldToClip) {
    if (worldToClip.size() > kMaxViewVolumes) return false;
    frustumCount_ = 0;
    for (const Mat4 &matrix : worldToClip) {
      if (!std::ranges::all_of(matrix.m, [](float v) { return std::isfinite(v); })) continue;
      auto &frustum = frusta_[frustumCount_++];
      // Gribb-Hartmann: the clip inequalities -w <= x,y,z <= w give
      // inward-facing planes as row 3 +/- rows 0, 1, 2.
      for (std::size_t axis = 0; axis < 3; ++axis) {
        for (std::size_t col = 0; col < 4; ++col) {
          const double w = matrix.m[col * 4 + 3];
          const double value = matrix.m[col * 4 + axis];
          frustum[axis * 2][col] = w + value;
          frustum[axis * 2 + 1][col] = w - value;
        }
      }
    }
    return true;
  }

  void update(double now, X3DExecutionContext &ctx) override {
    (void)now;
    for (auto &[node, last] : lodLevel_) {
      const std::uint32_t kind = nodeKind(node);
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
      const Mat4 world = ctx.layerIndex().hasScreenNodes() ? ctx.frameOf(node)
                                                         : ctx.worldTransformTracked(node);
      const int lvl = lodChildIndex(*lod, world, ctx.cameraWorldPosition(ctx.layerOf(node)));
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
      bool structureDirty = false;
      for (const X3DNode *changed : ctx.dirtyTracker().changedNodes())
        if (ctx.dirtyTracker().flags(changed) & (DirtyChildren | DirtyActiveChild)) { structureDirty = true; break; }
      if (!sensorBelowValid_ || cachedCtx_ != &ctx ||
          cachedStructureRevision_ != ctx.transformStructureRevision() || structureDirty)
        rebuildSensorBelow(ctx);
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

  void endTick(double, X3DExecutionContext &ctx) override {
    if (forcedLodCount_ == 0) {
      if (!ctx.forcedLodLevels().empty()) ctx.publishForcedLodLevels({});
      return;
    }
    // One step per SDK tick. The event cascade can call update() several
    // times at one timestamp, and consumers can read a frame repeatedly.
    ForcedLodLevels next;
    const auto &previous = ctx.forcedLodLevels();
    std::unordered_set<const X3DNode *> announced;
    std::unordered_map<const X3DNode *, std::pair<SFVec3f, SFVec3f>> viewers;
    const auto viewOf = [&](const X3DNode *layer) -> const auto & {
      auto [entry, inserted] = viewers.try_emplace(layer);
      if (inserted) entry->second = {ctx.cameraWorldPosition(layer), ctx.cameraWorldUp(layer)};
      return entry->second;
    };
    extract::PathKey path;
    WalkBudget budget(kMaxGraphWalkVisits);
    const X3DNode *layerSet = ctx.layerIndex().layerSet();
    const auto visit = [&](auto &self, const X3DNode *node, Mat4 world,
                           const X3DNode *layer, bool layoutAbove) -> void {
      if (!node || !budget.spend() || path.size() >= kMaxNestingDepth ||
          std::find(path.begin(), path.end(), node) != path.end())
        return;
      path.push_back(node);
      const bool layoutHere = layoutAbove || layout::isLayoutFrame(node);
      if (TransformSystem::isTransform(node))
        world = world * TransformSystem::localMatrix(node, ctx.geoProjection());
      if (layoutHere) {
        world = ctx.layoutPathFrame(path, node);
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
          if (last != previous.end()) {
            const int prior = std::min(last->second, static_cast<int>(lod->getChildren().size()) - 1);
            level = std::clamp(level, prior - 1, prior + 1);
          }
          if (next.try_emplace(path, level).second &&
              (last == previous.end() || last->second != level))
            ctx.markActiveChildChanged(const_cast<X3DNode *>(node));
          auto *live = const_cast<X3DNode *>(node);
          if (const auto state = lodLevel_.find(live);
              state != lodLevel_.end() && announced.insert(node).second)
            announceLevel(live, level, state->second, ctx);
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
      } else if (dynamic_cast<const x3d::nodes::GeoLOD *>(node)) {
        auto children = childrenOf(*node);
        if (children.empty()) children = geombounds::getField<MFNode>(*node, "rootNode", {});
        for (const auto &child : children) descend(child.get());
      } else {
        const std::string type = node->nodeTypeName();
        std::unordered_set<const X3DNode *> children;
        forEachSceneChild(ctx.inlineScenes(), *node, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
          if (reportsOnly(field) || field.x3dName == "metadata" ||
              rendered::isSceneField(*node, field) ||
              (type == "Collision" && field.x3dName == "proxy") ||
              (type == "TransformSensor" && field.x3dName == "targetObject") ||
              (type.ends_with("PickSensor") && field.x3dName == "pickTarget") ||
              (type == "LoadSensor" && field.x3dName == "children") ||
              (type == "HAnimHumanoid" && field.x3dName != "skeleton" && field.x3dName != "skin"))
            return;
          if (children.insert(child.get()).second) descend(child.get());
        });
      }
      path.pop_back();
    };
    for (const X3DNode *root : ctx.sceneRoots())
      if (root == layerSet || layering::listed(layerSet, nullptr))
        visit(visit, root, Mat4::identity(), nullptr, false);
    for (auto &[node, level] : lodLevel_)
      if (const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(node);
          lod && lod->getForceTransitions() && !announced.contains(node))
        level = -1;
    ctx.publishForcedLodLevels(std::move(next));
  }

private:
  std::function<void(X3DNode *, int)> levelHook_;
  std::function<void(X3DNode *, bool, double)> sensorHook_;

  void announceLevel(X3DNode *node, int level, int &last, X3DExecutionContext &ctx) {
    if (level == last) return;
    last = level;
    ctx.postPhysicalEvent(node, "level_changed", std::any(static_cast<SFInt32>(level)));
    ctx.markActiveChildChanged(node);
    if (levelHook_) levelHook_(node, level);
  }

  // Cache potential sensor descendants across ticks. Include unselected children:
  // Switch/LOD selection is applied only by the active per-path walk.
  void rebuildSensorBelow(X3DExecutionContext &ctx) {
    sensorBelow_.clear();
    std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> parents;
    std::unordered_set<const X3DNode *> seen;
    std::vector<const X3DNode *> pending(ctx.sceneRoots().begin(), ctx.sceneRoots().end());
    while (!pending.empty()) {
      const X3DNode *n = pending.back(); pending.pop_back();
      if (!n || !seen.insert(n).second) continue;
      forEachSceneChild(ctx.inlineScenes(), *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
        parents[c.get()].push_back(n);
        pending.push_back(c.get());
      });
    }
    pending.clear();
    for (const X3DNode *n : seen)
      if (sensorIndex_.contains(n) && sensorBelow_.insert(n).second)
        pending.push_back(n);
    while (!pending.empty()) {
      const X3DNode *n = pending.back(); pending.pop_back();
      for (const X3DNode *parent : parents[n])
        if (sensorBelow_.insert(parent).second) pending.push_back(parent);
    }
    cachedCtx_ = &ctx;
    // Only the hierarchy matters here: an animated transform keeps the cache.
    cachedStructureRevision_ = ctx.transformStructureRevision();
    sensorBelowValid_ = true;
  }

  // §22.4.1: "exitTime events are generated whenever an isActive FALSE event
  // is generated", so disabling an active sensor and removing its path
  // (ADR-0034) both report the exit edge.
  void deactivateIfActive(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
    if (!last) return;
    last = false;
    motion_.erase(node); // stale viewer motion; next enter reports its own tick
    ctx.postPhysicalEvent(node, "isActive", std::any(false));
    ctx.postPhysicalEvent(node, "exitTime", std::any(static_cast<SFTime>(now)));
    if (sensorHook_) sensorHook_(node, false, now);
  }

  void leaveHierarchy(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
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

  // The `children` MFNode slot of a grouping node (empty if absent). Matches the
  // extractor's child selection (SceneExtractor::childrenOf).
  static const std::vector<std::shared_ptr<X3DNode>> &childrenOf(const X3DNode &n) {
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
  void collectActive(X3DExecutionContext &ctx) {
    std::unordered_set<const X3DNode *> seen;
    // Sensor walks can run more than once per tick during a route cascade.
    WalkBudget budget(100'000);
    for (const X3DNode *r : ctx.sceneRoots())
      collectActiveFrom(r, ctx, Mat4::identity(), seen, budget);
    budgetExceeded_ = budget.tripped;
  }
  void collectActiveFrom(const X3DNode *n, X3DExecutionContext &ctx,
                         Mat4 world, std::unordered_set<const X3DNode *> &seen,
                         WalkBudget &budget) {
    if (!n || !sensorBelow_.count(n) || !budget.spend()) return;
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
    } else if (t == "GeoLOD") {
      auto kids = childrenOf(*n);
      if (kids.empty()) kids = geombounds::getField<MFNode>(*n, "rootNode", {});
      for (const auto &kid : kids)
        if (kid) collectActiveFrom(kid.get(), ctx, world, seen, budget);
    } else {
      forEachSceneChild(ctx.inlineScenes(), *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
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
  static float segmentBoxFraction(const SFVec3f &p0w, const SFVec3f &p1w,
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
  bool boxInFrustum(const Mat4 &w, const SFVec3f &center, const SFVec3f &size,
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
    X3DNode *vp = ctx.boundViewpoint(layer);
    const float fov = vp ? geombounds::getField<float>(*vp, "fieldOfView", 0.7854f) : 0.7854f;
    const float slope = std::tan(fov * 0.5f);
    // Four side planes and a near plane through the eye.
    const SFVec3f planes[5] = {
        f,
        {f.x * slope - r.x, f.y * slope - r.y, f.z * slope - r.z}, // right
        {f.x * slope + r.x, f.y * slope + r.y, f.z * slope + r.z}, // left
        {f.x * slope - u.x, f.y * slope - u.y, f.z * slope - u.z}, // top
        {f.x * slope + u.x, f.y * slope + u.y, f.z * slope + u.z}, // bottom
    };
    for (const SFVec3f &p : planes) {
      if (std::ranges::none_of(corners, [&](const SFVec3f &corner) {
        return vec3::dot(vec3::sub(corner, eye), p) >= 0.0f;
      })) return false;
    }
    return true;
  }

  static bool vecEq(const SFVec3f &a, const SFVec3f &b) {
    return std::fabs(a.x - b.x) < 1e-6f && std::fabs(a.y - b.y) < 1e-6f &&
           std::fabs(a.z - b.z) < 1e-6f;
  }
  static bool rotEq(const SFRotation &a, const SFRotation &b) {
    return std::fabs(a.x - b.x) < 1e-6f && std::fabs(a.y - b.y) < 1e-6f &&
           std::fabs(a.z - b.z) < 1e-6f && std::fabs(a.angle - b.angle) < 1e-6f;
  }

  static bool insideBox(const SFVec3f &p, const SFVec3f &center, const SFVec3f &size) {
    if (size.x <= 0 || size.y <= 0 || size.z <= 0) return false; // zero-volume => inert (§22.4.1)
    return std::fabs(p.x - center.x) <= size.x * 0.5f &&
           std::fabs(p.y - center.y) <= size.y * 0.5f &&
           std::fabs(p.z - center.z) <= size.z * 0.5f;
  }

  // §22.4.1 orientation_changed: axis-angle that orients local -Z along `fwd`
  // and local +Y along `up`, in the sensor's coordinate system.
  static SFRotation lookAtRotation(const SFVec3f &fwd, const SFVec3f &up) {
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

  void updateProximity(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
    if (!geombounds::getField<bool>(*node, "enabled", true)) {
      deactivateIfActive(node, last, now, ctx);
      // §22.4.1: enabling with the viewer inside enters "as soon as the
      // ProximitySensor is enabled", not along motion made while disabled.
      motion_.erase(node);
      return;
    }
    // §35: a ProximitySensor tracks the viewer of its own layer.
    const X3DNode *layer = ctx.layerOf(node);
    if (ctx.viewpointFramed(layer)) {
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
    Mat4 w = Mat4::identity();
    for (const auto &placement : sensorPaths_[node]) {
      const Mat4 path = geographic ? placement.world * tangent : placement.world;
      if (last && placement.nodes == pst.path) {
        w = path;
        occupiedPathPresent = true;
      }
      if (insideBox(path.inverse().transformPoint(eyeWorld), center, size)) {
        w = path;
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
    const Mat4 inv = w.inverse();
    const SFVec3f eyeLocal = inv.transformPoint(eyeWorld);
    if (inside || last) {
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
          // Geographic coordinates live in the sensor's local frame (ADR-0053):
          // ancestor transforms place the geo content, so undo them first.
          const Mat4 parent = w * tangent.inverse();
          if (geo::fromWorld(*node, parent.inverse().transformPoint(eyeWorld), coords, ctx.geoProjection()))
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
      if (ms.has && now > ms.t && !ctx.viewpointJumped(layer))
        edge = ms.t + segmentBoxFraction(ms.eyeWorld, eyeWorld, inv, center, size, inside) *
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
  void updateVisibility(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
    if (!geombounds::getField<bool>(*node, "enabled", true)) {
      deactivateIfActive(node, last, now, ctx);
      return;
    }
    const SFVec3f size = geombounds::getField<SFVec3f>(*node, "size", {0, 0, 0});
    bool visible = false;
    if (size.x > 0 && size.y > 0 && size.z > 0) {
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
  void updateTransform(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx) {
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
    if (size.x <= 0 || size.y <= 0 || size.z <= 0) {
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
      if (bounds.min.x <= center.x + size.x * 0.5f && bounds.max.x >= center.x - size.x * 0.5f &&
          bounds.min.y <= center.y + size.y * 0.5f && bounds.max.y >= center.y - size.y * 0.5f &&
          bounds.min.z <= center.z + size.z * 0.5f && bounds.max.z >= center.z - size.z * 0.5f) {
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

  // Last emitted ProximitySensor pose and centerOfRotation.
  struct ProxState {
    bool has = false; SFVec3f pos{}; SFRotation ori{};
    bool corHas = false; SFVec3f cor{};
    extract::PathKey path;
  };

  // Previous tick's viewer world position + time, for interpolating the
  // boundary-crossing enter/exit time.
  struct MotionState { bool has = false; SFVec3f eyeWorld{}; double t = 0.0; };

  // Last emitted TransformSensor pose, for change-gating.
  struct TransformSensorState {
    bool has = false;
    SFVec3f pos{};
    SFRotation ori{};
    extract::PathKey path;
  };

  struct SensorPath {
    Mat4 world;
    // Pose sensors follow the occupied placement across motion and branch selection.
    extract::PathKey nodes;
  };

  struct SensorState {
    X3DNode *node;
    bool active;
  };

  using Frustum = std::array<std::array<double, 4>, 6>;
  std::array<Frustum, kMaxViewVolumes> frusta_{};
  std::size_t frustumCount_ = 0;
  OrderedNodeMap<X3DNode, int> lodLevel_;      // last announced level
  std::size_t forcedLodCount_ = 0;
  // Deliver simultaneous updates in attachment order so unrelated nodes
  // cannot change the trace by changing a sensor's allocation address.
  std::list<SensorState> sensors_;
  std::unordered_map<const X3DNode *, std::list<SensorState>::iterator> sensorIndex_;
  std::unordered_map<X3DNode *, ProxState> proxState_;
  std::unordered_map<X3DNode *, TransformSensorState> trSensorState_;
  std::unordered_map<X3DNode *, MotionState> motion_;
  std::unordered_map<const X3DNode *, std::vector<SensorPath>> sensorPaths_;
  std::unordered_set<const X3DNode *> sensorBelow_;
  // The collectActive walk's current path and how many §36 layout frames it is under.
  extract::PathKey walkPath_;
  int layoutDepth_ = 0;
  const X3DExecutionContext *cachedCtx_ = nullptr;
  std::uint64_t cachedStructureRevision_ = 0;
  bool sensorBelowValid_ = false;
  bool budgetExceeded_ = false;
};

} // namespace x3d::runtime
#endif
