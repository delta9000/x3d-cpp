#include "PointingSensorSystem.hpp"

#include "CoreTypes.hpp"
#include "DrawnRegion.hpp"
#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "Layering.hpp"
#include "Mat4.hpp"
#include "NodeKind.hpp"
#include "PickSystem.hpp"
#include "PointerState.hpp"
#include "Ray.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "drag/CylinderDrag.hpp"
#include "drag/PlaneDrag.hpp"
#include "drag/SphereDrag.hpp"
#include "x3d/nodes/CylinderSensor.hpp"
#include "x3d/nodes/GeoTouchSensor.hpp"
#include "x3d/nodes/PlaneSensor.hpp"
#include "x3d/nodes/SphereSensor.hpp"
#include "x3d/nodes/TouchSensor.hpp"
#include "x3d/nodes/X3DSensorNode.hpp"

#include <algorithm>
#include <any>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

namespace x3d::runtime {
namespace {

bool contains(const std::vector<X3DNode *> &nodes, X3DNode *node) {
  return std::find(nodes.begin(), nodes.end(), node) != nodes.end();
}
void erase(std::vector<X3DNode *> &nodes, X3DNode *node) {
  nodes.erase(std::remove(nodes.begin(), nodes.end(), node), nodes.end());
}

bool isTouchSensor(const X3DNode *n) {
  return n && (dynamic_cast<const x3d::nodes::TouchSensor *>(n) != nullptr ||
               dynamic_cast<const x3d::nodes::GeoTouchSensor *>(n) != nullptr);
}
bool isDragSensor(const X3DNode *n) {
  if (!n)
    return false;
  const std::string &t = n->nodeTypeName();
  return t == "PlaneSensor" || t == "SphereSensor" || t == "CylinderSensor";
}
bool isPointingSensor(const X3DNode *n) {
  return isTouchSensor(n) || isDragSensor(n);
}

// Is `n` an enabled pointing-device sensor (TouchSensor or a drag sensor)? A
// disabled sensor tracks nothing; enabling mid-drag must not activate it
// (§20.2.1) — that latter rule is enforced structurally by the grab branch
// (it never re-resolves enablement). enabled is read generically through the
// X3DSensorNode base (shared by every pointing sensor).
X3DNode *asEnabledPointingSensor(const X3DNode *n) {
  if (!isPointingSensor(n))
    return nullptr;
  auto *sensor =
      dynamic_cast<x3d::nodes::X3DSensorNode *>(const_cast<X3DNode *>(n));
  if (!sensor || !sensor->getEnabled())
    return nullptr;
  return const_cast<X3DNode *>(n);
}

std::vector<X3DNode *> enabledSensorChildrenOf(const Scene::InlineScenes &inlines,
                                               const X3DNode *group) {
  std::vector<X3DNode *> found;
  if (!group) return found;
  forEachSceneChild(inlines, *group, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
    if (X3DNode *s = asEnabledPointingSensor(c.get()); s && !contains(found, s))
      found.push_back(s);
  });
  return found;
}

// The cascade applies each output and delivers it to author ROUTEs at the current time.
void setOver(X3DExecutionContext &ctx, X3DNode *s, bool v) {
  ctx.postPhysicalEvent(s, "isOver", std::any(SFBool{v}));
}
void emitActive(X3DExecutionContext &ctx, X3DNode *s, bool v) {
  ctx.postPhysicalEvent(s, "isActive", std::any(SFBool{v}));
}
void emitTouch(X3DExecutionContext &ctx, X3DNode *ts, double now) {
  ctx.postPhysicalEvent(ts, "touchTime", std::any(SFTime{now}));
}

// Transpose of the upper-left 3x3 of m (used to carry a world surface normal
// into the sensor-local frame; see emitHit for the derivation). Column-major:
// m.m[c*4+row]; the transpose swaps c and row.
Mat4 upperTranspose(const Mat4 &m) {
  Mat4 r = Mat4::identity();
  for (int c = 0; c < 3; ++c)
    for (int row = 0; row < 3; ++row)
      r.m[c * 4 + row] = m.m[row * 4 + c];
  return r;
}

// hitPoint/hitNormal in the sensor's coordinate frame; hitTexCoord raw
// (surface attribute, not spatially transformed) — §5.1 of the design.
void emitHit(X3DExecutionContext &ctx, X3DNode *ts, const PickResult &pick) {
  const Mat4 M = ctx.worldOf(ts, pick.path);
  const Mat4 inv = M.inverse();
  const SFVec3f localPoint = inv.transformPoint(pick.point);
  // Normals transform by the inverse-transpose of the POINT transform. The
  // world→sensor-local point transform is inv(M); its inverse-transpose is
  // transpose(inv(inv(M))) = transpose(M). (PickSystem does the local→world
  // direction by transpose(inv(M)); this is the mirror for world→local.)
  const SFVec3f localNormal =
      vec3::normalize(upperTranspose(M).transformDirection(pick.normal));
  ctx.postPhysicalEvent(ts, "hitPoint_changed", std::any(SFVec3f{localPoint}));
  ctx.postPhysicalEvent(ts, "hitNormal_changed", std::any(SFVec3f{localNormal}));
  ctx.postPhysicalEvent(ts, "hitTexCoord_changed", std::any(SFVec2f{pick.texCoord}));
  // §25.3.9: the geo output is the picked world point in this sensor's geoSystem.
  if (dynamic_cast<const x3d::nodes::GeoTouchSensor *>(ts) != nullptr) {
    SFVec3d geoPoint;
    if (geo::fromWorld(*ts, localPoint, geoPoint, ctx.geoProjection()))  // sensor-local frame (ADR-0053)
      ctx.postPhysicalEvent(ts, "hitGeoCoord_changed", std::any(geoPoint));
  }
}

} // namespace

struct PointingSensorSystem::ActiveSensor {
  X3DNode *node;
  Mat4 dragFrame = Mat4::identity();
  SFRotation dragAxis{0, 0, 1, 0};
  SFVec3f dragP0Local{0, 0, 0};
  SFVec3f dragBearingDirLocal{0, 0, -1};
  SFVec3f lastTranslation{0, 0, 0};
  SFRotation lastRotation{0, 1, 0, 0};
  float lastAngle = 0.0f;
  const X3DNode *layer = nullptr; // §35: the layer the grab started in
  DrawnRegion region{};           // where what was grabbed is drawn in it
  std::optional<std::size_t> view{}; // the indexed view the grab started in
};

PointingSensorSystem::PointingSensorSystem() = default;
PointingSensorSystem::~PointingSensorSystem() = default;

// All enabled pointing-device sensors tied lowest in the hit's hierarchy
// (§20.2.1). Returns borrowed nodes without changing input state; a miss
// returns empty. The pick path is root→hit-geometry; a sensor watches geometry
// that is a descendant of the sensor's parent group and is typically a sibling
// of that geometry. So we walk the path from the hit geometry upward and, at
// each grouping ancestor, inspect its children for enabled sensor siblings;
// the deepest such ancestor's sensors are the lowest ones and all activate. An
// Anchor ends the walk: the sensors above it are ignored.
// An Inline is the parent of its scene's root nodes. Root nodes outside a
// LayerSet are the content of layer 0 (§35.4.2), so they are siblings too.
std::vector<X3DNode *> PointingSensorSystem::resolve(const X3DExecutionContext &ctx,
                                                     const PickResult &pick) {
  if (!pick.hit) return {};
  const extract::PathKey &path = pick.path;
  // path.back() is the hit geometry-bearing node; its parent is path[n-2].
  for (std::size_t i = path.size(); i-- > 1;) {
    const X3DNode *parent = path[i - 1];
    auto siblings = enabledSensorChildrenOf(ctx.inlineScenes(), parent);
    if (!siblings.empty()) return siblings;
    // An Anchor is a pointing device sensor too, and its own parent group, so
    // it is lower than every sensor above it.
    if (hasNodeKind(parent, kKindAnchor)) return {};
  }
  std::vector<X3DNode *> found;
  if (path.empty() || layering::isLayerSet(path[0])) return found;
  for (const X3DNode *root : ctx.sceneRoots())
    if (X3DNode *s = asEnabledPointingSensor(root); s && !contains(found, s))
      found.push_back(s);
  return found;
}

// Clause 20.2.1 makes an Anchor its own parent group, which is also the parent
// group of the sensors directly in it.
X3DNode *PointingSensorSystem::tiedAnchor(const X3DExecutionContext &ctx, const PickResult &pick) {
  if (!pick.hit) return nullptr;
  for (std::size_t i = pick.path.size(); i-- > 1;) {
    const X3DNode *parent = pick.path[i - 1];
    const bool sensors = !enabledSensorChildrenOf(ctx.inlineScenes(), parent).empty();
    if (hasNodeKind(parent, kKindAnchor)) return sensors ? const_cast<X3DNode *>(parent) : nullptr;
    if (sensors) return nullptr;
  }
  return nullptr;
}

// Pointing sensors are resolved live from the pick path each tick, so attach()
// does no per-node enrollment — but it does take a one-time inventory: a scene
// with zero pointing-device sensors can never resolve a pick to one, so the
// per-motion whole-scene pick (the dominant per-tick cost on large static
// scenes) is pure waste there and is skipped in update(). The inventory only
// suppresses the pick when the bridge actually ran the per-node pass; if attach
// was never called (a test that registers the system directly), inventoried_
// stays false and the system picks exactly as before — conservative by default.
void PointingSensorSystem::attach(X3DNode *node, X3DExecutionContext & /*ctx*/) {
  inventoried_ = true;
  if (hasNodeKind(node, kKindTouchSensor) || isDragSensor(node))
    ++sensorCount_;
}

// §22.4.3: a removed sensor that is active reports isActive FALSE (and a
// drag sensor's autoOffset applies, as on release); a removed sensor under
// the pointer reports isOver FALSE.
void PointingSensorSystem::beforeDetach(X3DNode *node, X3DExecutionContext &ctx) {
  for (const ActiveSensor &a : active_) {
    if (a.node != node) continue;
    emitActive(ctx, node, false);
    if (!isTouchSensor(node)) emitDragDeactivate(ctx, a);
  }
  if (contains(over_, node)) setOver(ctx, node, false);
}

void PointingSensorSystem::detach(X3DNode *node, X3DExecutionContext &) {
  if (isPointingSensor(node) && sensorCount_) --sensorCount_;
  erase(over_, node);
  active_.erase(std::remove_if(active_.begin(), active_.end(),
      [node](const ActiveSensor &a) { return a.node == node; }), active_.end());
}

void PointingSensorSystem::update(double now, X3DExecutionContext &ctx) {
  const PointerState &ps = ctx.pointerState();

  // 0. A fully-inventoried scene with no pointing-device sensors can never
  //    resolve a pick to a sensor — skip the whole-scene pick entirely (the
  //    §20 resolution below is a no-op there, but the pick is not).
  if (inventoried_ && sensorCount_ == 0)
    return;

  // 1. No events when the pointer state is unchanged since the last tick
  //    (§20.4.4 — over/hit events are generated only on pointer motion, not
  //    when geometry animates under a still pointer).
  // §20.4.2: enabled=`FALSE` deactivates an active sensor even without motion.
  const bool hadGrab = !active_.empty();
  for (auto it = active_.begin(); it != active_.end();) {
    auto *sensor = dynamic_cast<x3d::nodes::X3DSensorNode *>(it->node);
    if (sensor && !sensor->getEnabled()) {
      emitActive(ctx, it->node, false);
      if (contains(over_, it->node)) {
        setOver(ctx, it->node, false);
        erase(over_, it->node);
      }
      it = active_.erase(it);
    } else {
      ++it;
    }
  }
  // §20.4.4: a disabled sensor sends no events, so one the pointer is over
  // reports isOver FALSE in the tick it is disabled, not at the next motion.
  for (auto it = over_.begin(); it != over_.end();) {
    auto *sensor = dynamic_cast<x3d::nodes::X3DSensorNode *>(*it);
    if (sensor && !sensor->getEnabled()) {
      setOver(ctx, *it, false);
      it = over_.erase(it);
    } else {
      ++it;
    }
  }
  if (hadGrab && active_.empty() && ps.buttonDown) {
    lastRevision_ = ps.revision;
    lastMotion_ = ps.motion;
    buttonWasDown_ = true;
    return;
  }
  if (ps.revision == lastRevision_) {
    if (!active_.empty()) ctx.setPointerConsumedBySensor(true);
    return;
  }
  lastRevision_ = ps.revision;
  // §20.4: hit and drag outputs follow movements of the bearing; a press or
  // release where the pointer stands still sends none.
  const bool moved = ps.motion != lastMotion_;
  lastMotion_ = ps.motion;

  // 2. GRABBED: an active sensor owns all motion until release. No other
  //    pointing-device sensor receives events during the grab (§20.2.1).
  if (!active_.empty()) {
    // Re-pick to know whether the pointer is still over the grabbed sensor's
    // geometry (touchTime + isOver depend on it). present==false ⇒ not over.
    PickResult pick;
    std::vector<X3DNode *> resolved;
    if (ps.present) {
      pick = ctx.pickPointer();
      if (pick.hit) resolved = resolve(ctx, pick);
    }
    // Per-motion behavior is type-specific. TouchSensor emits hit outputs
    // only while over; drag sensors track the bearing regardless of whether
    // it is still over the sensor geometry (the grab follows the pointer onto
    // the virtual geometry — §20.2.2).
    for (auto &a : active_) {
      const bool stillOver = contains(resolved, a.node);
      const bool wasOver = contains(over_, a.node);
      if (isTouchSensor(a.node)) {
        if (stillOver && (moved || !wasOver)) emitHit(ctx, a.node, pick);
      } else if (moved) {
        // §35: a drag follows the pointer in the grabbed sensor's layer.
        // Without a ray there the drag stays where it is.
        if (const auto ray = ctx.pointerRay(a.layer, a.region, a.view)) emitDragMotion(ctx, a, *ray);
      }
      if (stillOver != wasOver) {
        setOver(ctx, a.node, stillOver);
        if (stillOver) over_.push_back(a.node);
        else erase(over_, a.node);
      }
      if (!ps.buttonDown) {
        emitActive(ctx, a.node, false);
        if (isTouchSensor(a.node)) {
          if (stillOver) emitTouch(ctx, a.node, now);
        } else {
          emitDragDeactivate(ctx, a);
        }
      }
    }
    if (!ps.buttonDown) active_.clear();
    // Keep the button-edge detector current even while grabbed, so that after
    // this grab releases (button-up) a new button-down press on the following
    // tick is seen as an edge and can re-activate the sensor (§20.4.4: after
    // deactivation the sensor may be re-activated by a new press). Without
    // this, buttonWasDown_ stays stale-`TRUE` across the whole grab and the next
    // press is missed.
    buttonWasDown_ = ps.buttonDown;
    // Arbitration (§20.2.1): while this system holds a grab, the pointer is
    // exclusively ours — tell NavigationSystem (which runs after us) to skip
    // pointer-drag this tick. Reset each tick by X3DExecutionContext::tick.
    if (!active_.empty()) ctx.setPointerConsumedBySensor(true);
    return;
  }

  // 3. not grabbed: resolve the lowest enabled sensor under the pointer.
  //    EXPLORE with Shift held gives the pointer to navigation (§23.4.4), so
  //    no sensor is over or activated.
  std::vector<X3DNode *> resolved;
  PickResult pick;
  if (ps.present && !ctx.pointerReservedForNavigation()) {
    pick = ctx.pickPointer();
    if (pick.hit)
      resolved = resolve(ctx, pick);
  }

  // §20.2.1: every tied lowest sensor receives the same hover and press.
  const std::vector<X3DNode *> wasOver = std::move(over_);
  for (X3DNode *s : wasOver)
    if (!contains(resolved, s)) setOver(ctx, s, false);
  for (X3DNode *s : resolved)
    if (!contains(wasOver, s)) setOver(ctx, s, true);
  over_ = resolved;

  // d. Hit outputs (only while over a resolved TouchSensor), for a movement
  //    or for a sensor the pointer has just come over. Drag sensors do not
  //    emit any tracking output until activated (§20.2.2).
  for (X3DNode *s : resolved)
    if (isTouchSensor(s) && (moved || !contains(wasOver, s))) emitHit(ctx, s, pick);

  // e. Activation: button-down edge while over ⇒ grab begins (§20.2.1).
  if (!resolved.empty() && ps.buttonDown && !buttonWasDown_) {
    for (X3DNode *s : resolved) {
      emitActive(ctx, s, true);
      active_.push_back(ActiveSensor{s});
      active_.back().layer = pick.layer;
      if (isTouchSensor(s)) continue;
      active_.back().region = ctx.pointerRegion(pick.layer, pick.path);
      if (const auto *picture = ps.pictureFor(pick.layer)) active_.back().view = picture->view;
      auto ray = ctx.pointerRay(pick.layer, active_.back().region);
      if (!ray) { // a tracked wand meets the content where it stands in the world
        active_.back().region = {};
        ray = ps.rayFor(pick.layer);
      }
      beginDrag(ctx, active_.back(), pick, *ray);
    }
  }
  buttonWasDown_ = ps.buttonDown;
  // Arbitration (§20.2.1): if activation just began this tick, claim the
  // pointer so NavigationSystem yields it (covers the activation-tick case;
  // the already-grabbed case is handled in the GRABBED branch above).
  if (!active_.empty()) ctx.setPointerConsumedBySensor(true);
}

// Freeze the activation state: the sensor's own frame (its parent group's
// world matrix; a pointing sensor carries no transform of its own), the
// activation hit and bearing direction in that frame, and the axisRotation
// of a PlaneSensor or CylinderSensor. The drag math turns into the tracking
// frame itself and answers in the sensor's own frame.
void PointingSensorSystem::beginDrag(X3DExecutionContext &ctx, ActiveSensor &a,
                                     const PickResult &pick, const Ray &activationRay) {
  X3DNode *s = a.node;
  const Mat4 M_world = ctx.worldOf(s, pick.path);
  if (auto *p = dynamic_cast<x3d::nodes::PlaneSensor *>(s))
    a.dragAxis = p->getAxisRotation();
  else if (auto *c = dynamic_cast<x3d::nodes::CylinderSensor *>(s))
    a.dragAxis = c->getAxisRotation();
  // SphereSensor has no axisRotation.

  const Mat4 inv = M_world.inverse();
  a.dragFrame = M_world;
  a.dragP0Local = inv.transformPoint(pick.point);
  a.dragBearingDirLocal = inv.transformDirection(activationRay.direction);
  // Initialize the held last-value to the sensor's current offset so that a
  // deactivation with no intervening motion (autoOffset) is a no-op.
  if (auto *p = dynamic_cast<x3d::nodes::PlaneSensor *>(s))
    a.lastTranslation = p->getOffset();
  else if (auto *sp = dynamic_cast<x3d::nodes::SphereSensor *>(s))
    a.lastRotation = sp->getOffset();
  else if (auto *c = dynamic_cast<x3d::nodes::CylinderSensor *>(s))
    a.lastAngle = c->getOffset();
}

// One grabbed pointer motion: dispatch to the matching pure drag math and
// emit trackPoint_changed + the sensor's <value>_changed. On an invalid
// result (bearing parallel to or missing the virtual geometry; §20.4 leaves
// it to the browser) nothing is emitted and the last valid value is held.
// The drag math returns the offset field on a miss, which is not the held
// value: posting it would snap the output back and, with autoOffset, make
// deactivation store it.
void PointingSensorSystem::emitDragMotion(X3DExecutionContext &ctx, ActiveSensor &a, const Ray &ray) {
  X3DNode *s = a.node;
  if (auto *p = dynamic_cast<x3d::nodes::PlaneSensor *>(s)) {
    PlaneDragResult res =
        planeDrag(a.dragFrame, a.dragAxis, a.dragP0Local, ray, p->getOffset(),
                  p->getMinPosition(), p->getMaxPosition());
    if (!res.valid) return;
    ctx.postPhysicalEvent(s, "trackPoint_changed", std::any(SFVec3f{res.trackPoint}));
    ctx.postPhysicalEvent(s, "translation_changed",
                  std::any(SFVec3f{res.translation}));
    a.lastTranslation = res.translation;
  } else if (auto *sp = dynamic_cast<x3d::nodes::SphereSensor *>(s)) {
    SphereDragResult res =
        sphereDrag(a.dragFrame, a.dragP0Local, ray, sp->getOffset());
    if (!res.valid) return;
    ctx.postPhysicalEvent(s, "trackPoint_changed", std::any(SFVec3f{res.trackPoint}));
    ctx.postPhysicalEvent(s, "rotation_changed", std::any(SFRotation{res.rotation}));
    a.lastRotation = res.rotation;
  } else if (auto *c = dynamic_cast<x3d::nodes::CylinderSensor *>(s)) {
    CylinderDragResult res =
        cylinderDrag(a.dragFrame, a.dragAxis, a.dragP0Local, a.dragBearingDirLocal, ray,
                     c->getDiskAngle(), c->getOffset(), c->getMinAngle(),
                     c->getMaxAngle());
    if (!res.valid) return;
    ctx.postPhysicalEvent(s, "trackPoint_changed", std::any(SFVec3f{res.trackPoint}));
    ctx.postPhysicalEvent(s, "rotation_changed", std::any(SFRotation{res.rotation}));
    a.lastAngle = res.rotation.angle;
  }
}

// Deactivation: if autoOffset `TRUE`, offset ← last <value>_changed and emit
// offset_changed (posting to the inputOutput `offset` field updates the
// stored value and fans out the implicit offset_changed ROUTEs). §20.2.2.
void PointingSensorSystem::emitDragDeactivate(X3DExecutionContext &ctx, const ActiveSensor &a) {
  X3DNode *s = a.node;
  if (auto *p = dynamic_cast<x3d::nodes::PlaneSensor *>(s)) {
    if (p->getAutoOffset())
      ctx.postPhysicalEvent(s, "offset", std::any(SFVec3f{a.lastTranslation}));
  } else if (auto *sp = dynamic_cast<x3d::nodes::SphereSensor *>(s)) {
    if (sp->getAutoOffset())
      ctx.postPhysicalEvent(s, "offset", std::any(SFRotation{a.lastRotation}));
  } else if (auto *c = dynamic_cast<x3d::nodes::CylinderSensor *>(s)) {
    if (c->getAutoOffset())
      ctx.postPhysicalEvent(s, "offset", std::any(SFFloat{a.lastAngle}));
  }
}

} // namespace x3d::runtime
