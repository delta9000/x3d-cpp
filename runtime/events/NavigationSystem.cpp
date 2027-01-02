#include "NavigationSystem.hpp"

#include "AvatarSweep.hpp"
#include "GeoNodes.hpp"
#include "GeometryFields.hpp"
#include "Interpolation.hpp"
#include "PointerState.hpp"
#include "Ray.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"

#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/NavigationInfo.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace x3d::runtime {

void NavigationSystem::attach(X3DNode * /*node*/, X3DExecutionContext & /*ctx*/) {}

void NavigationSystem::detach(X3DNode *node, X3DExecutionContext &) {
  touched_.erase(std::remove(touched_.begin(), touched_.end(), node), touched_.end());
  colliding_.erase(std::remove(colliding_.begin(), colliding_.end(), node), colliding_.end());
  if (pivotVp_ == node || pivotLayer_ == node) {
    pivotVp_ = nullptr;
    pivotLayer_ = nullptr;
    panPivot_ = {0, 0, 0};
    browserPivot_.reset();
    sceneCentre_.reset();
  }
  if (previousEye_.viewpoint == node || previousEye_.layer == node) {
    previousEye_ = {};
  }
  if (geoNav_ == node) {
    if (geoScaled_) {
      geoNav_->setAvatarSize(baseAvatar_);
      geoNav_->setVisibilityLimit(baseVisibility_);
    }
    geoNav_ = nullptr; geoScaled_ = false;
  }
}

void NavigationSystem::setForcedMode(std::optional<Mode> m) { forcedMode_ = m; }

NavigationSystem::Mode NavigationSystem::activeMode() const { return lastMode_; }

NavigationSystem::Mode NavigationSystem::effectiveMode(const NavigationInfo *nav) const {
  return forcedMode_ ? *forcedMode_ : resolveNavigationMode(nav);
}

void NavigationSystem::zoom(float amount) { zoom_ += amount; }

void NavigationSystem::pan(float dx, float dy) { panX_ += dx; panY_ += dy; }

void NavigationSystem::setMove(float forward, float right, float up) {
  moveF_ = std::clamp(forward, -1.f, 1.f);
  moveR_ = std::clamp(right, -1.f, 1.f);
  moveU_ = std::clamp(up, -1.f, 1.f);
}

void NavigationSystem::lookDelta(float right, float up) {
  if (!std::isfinite(right) || !std::isfinite(up)) return;
  // Bound the per-update accumulation before adding to prevent overflow.
  constexpr float maxDelta = 6.2831853f;
  lookDeltaR_ = std::clamp(lookDeltaR_ + std::clamp(right, -maxDelta, maxDelta), -maxDelta, maxDelta);
  lookDeltaU_ = std::clamp(lookDeltaU_ + std::clamp(up, -maxDelta, maxDelta), -maxDelta, maxDelta);
}

void NavigationSystem::setLook(float right, float up) {
  lookR_ = std::clamp(right, -1.f, 1.f);
  lookU_ = std::clamp(up, -1.f, 1.f);
}

void NavigationSystem::viewAll() { viewAllRequested_ = true; }

void NavigationSystem::viewObject() { viewObjectRequested_ = true; }

void NavigationSystem::levelView() { levelRequested_ = true; }

void NavigationSystem::setSpeedScale(float scale) {
  if (std::isfinite(scale) && scale > 0.0f) speedScale_ = scale;
}

void NavigationSystem::setCollision(bool on) {
  if (collision_ != on) havePlaceRevision_ = false;
  collision_ = on;
}

void NavigationSystem::setOrbitScene(bool on) {
  orbitScene_ = on;
  sceneCentre_.reset();
}

void NavigationSystem::resetView() { resetRequested_ = true; }

const Mat4 &NavigationSystem::viewOffset() const { return viewOffset_; }

void NavigationSystem::setViewOffset(const Mat4 &local) { offsetRequested_ = local; }

void NavigationSystem::update(double now, X3DExecutionContext &ctx) {
  auto *nav = dynamic_cast<NavigationInfo *>(ctx.boundNavigationInfo());
  const auto *layer = ctx.activeLayer();
  auto *vp = ctx.navigationViewpoint();
  updateNavigation(now, ctx, vp, nav);
  viewOffset_ = ctx.viewpointOffset(vp).local;
  previousEye_ = {vp, layer, navigationWorldPose(ctx, vp),
                  ctx.viewerBasePose().transformPoint(SFVec3f{0, 0, 0})};
}

void NavigationSystem::updateNavigation(double now, X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav) {
  if (ctx.viewpointMarks().framed(ctx.activeLayer(), ctx.tickGeneration())) return; // later passes at this timestamp
  scaleGeoNavigation(vp, nav, ctx);

  // The user's movement runs on while the host holds the scene's time.
  const double viewerNow = now + ctx.viewerLead();
  const double dt = haveTime_ ? (viewerNow - lastNow_) : 0.0;
  lastNow_ = viewerNow;
  haveTime_ = true;

  // Gesture input accumulated since the last update.
  const float zoomIn = zoom_, panXIn = panX_, panYIn = panY_;
  zoom_ = panX_ = panY_ = 0.0f;
  const float lookDeltaR = lookDeltaR_, lookDeltaU = lookDeltaU_;
  lookDeltaR_ = lookDeltaU_ = 0.0f;

  // A new viewpoint starts without a pan pivot. §23.4.6: binding a viewpoint
  // whose viewAll is TRUE, or setting viewAll TRUE, frames the scene.
  const bool viewAllField = geombounds::getField<bool>(*vp, "viewAll", false);
  if (vp != pivotVp_) {
    fallSpeed_ = 0.0; // a fall belongs to the view that was falling
    pivotVp_ = vp;
    pivotLayer_ = ctx.activeLayer();
    lookat_.active = false;
    panPivot_ = {0, 0, 0};
    browserPivot_.reset();
    sceneCentre_.reset();
    if (viewAllField) viewAllRequested_ = true;
  } else if (viewAllField && !lastViewAllField_) {
    viewAllRequested_ = true;
  }
  lastViewAllField_ = viewAllField;
  if (resetRequested_) {
    resetRequested_ = false;
    previousEye_ = {};
    ctx.setViewpointOffset(vp, ViewpointOffset{});
    lookat_.active = false;
    panPivot_ = {0, 0, 0};
    browserPivot_.reset();
    sceneCentre_.reset();
    fallSpeed_ = 0.0;
  }
  if (offsetRequested_) {
    ViewpointOffset restored;
    restored.local = *offsetRequested_;
    offsetRequested_.reset();
    ctx.setViewpointOffset(vp, restored);
    lookat_.active = false;
    fallSpeed_ = 0.0;
  }
  if (levelRequested_) {
    levelRequested_ = false;
    const Quat q = quatFromRotation(effOri(ctx, vp));
    commitEye(ctx, vp, effPos(ctx, vp), lookRotation(levelHeading(q), q));
    lookat_.active = false;
  }
  if (viewObjectRequested_) {
    viewObjectRequested_ = false;
    if (!beginLookat(viewerNow, ctx, vp, nav, ctx.pointerState())) viewAllRequested_ = true;
  }
  if (viewAllRequested_) {
    viewAllRequested_ = false;
    lookat_.active = false;
    if (frameScene(ctx, vp, nav)) {
      lastLandingRevision_ = ctx.viewpointMarks().landings();
      ctx.viewpointMarks().markFramed(ctx.activeLayer(), ctx.tickGeneration());
      havePlaceRevision_ = false;
      fallSpeed_ = 0.0;
      dragActive_ = false;
      buttonWasDown_ = ctx.pointerState().buttonDown;
      return;
    }
  }

  const Mode mode = effectiveMode(nav);
  if (mode != lastMode_) fallSpeed_ = 0.0;
  const auto landing = ctx.viewpointMarks().landings();
  if (!previousEye_.viewpoint || previousEye_.layer != ctx.activeLayer() ||
      landing != lastLandingRevision_) {
    lastLandingRevision_ = landing;
    fallSpeed_ = 0.0;
    if (collision_ && (mode == Mode::Walk || mode == Mode::Fly))
      adjustBindingDestination(ctx, vp, nav, mode == Mode::Walk);
  }
  const float speed = navigationSpeed(nav);
  // The scene's own viewpoint motion passes through geometry: collision limits
  // the user's movement (§23.2.4). Contact is sampled again where it arrives.
  if (mode != lastMode_ || navigationWorldPose(ctx, vp).m != previousEye_.authored.m)
    havePlaceRevision_ = false;
  lastMode_ = mode;

  // Use screen deltas; camera-derived rays would feed camera motion back into navigation.
  const PointerState &ps = ctx.pointerState();
  float dx = 0.0f, dy = 0.0f;
  // Arbitration: a pointing-device sensor grab owns the pointer (§20.2.1);
  // do not also drag-navigate this tick.
  const bool dragging = ps.present && ps.buttonDown && !ctx.pointerConsumedBySensor();
  if (dragging) {
    if (dragActive_) { dx = ps.screenX - lastPx_; dy = ps.screenY - lastPy_; }
    lastPx_ = ps.screenX;
    lastPy_ = ps.screenY;
    dragActive_ = true;
  } else {
    dragActive_ = false;
  }

  // An in-flight `LOOKAT` transition takes precedence (it owns the pose until
  // it completes), regardless of the current mode — it was committed at click.
  if (lookat_.active) {
    finishContacts(now, ctx);
    advanceLookat(viewerNow, ctx, vp, nav);
    return;
  }

  switch (mode) {
  case Mode::None:
    updateRestingContacts(now, ctx, vp, nav, false);
    buttonWasDown_ = ps.buttonDown;
    return; // §23.4.4: NONE disables browser navigation controls.
  case Mode::Examine:
  case Mode::Explore: {
    const auto before = ctx.viewpointOffset(vp).local.m;
    // EXPLORE (§23.4.4): Shift-click sets the point of rotation and zooms
    // about twenty percent toward it.
    if (mode == Mode::Explore && (ps.modifiers & kModifierShift) && ps.present &&
        ps.buttonDown && !buttonWasDown_)
      setPointOfRotation(ctx, vp, ps);
    buttonWasDown_ = ps.buttonDown;
    // Ctrl drag zooms toward the point of rotation, Alt drag pans, any other
    // drag orbits. EXAMINE takes the same modifiers (browser-defined UI).
    if (dragging && (dx != 0.0f || dy != 0.0f)) {
      if (ps.modifiers & kModifierCtrl) examineZoom(ctx, vp, dy * kDragZoom * speed);
      else if (ps.modifiers & kModifierAlt) examinePan(ctx, vp, dx * speed, dy * speed);
      else examineOrbit(ctx, vp, dx, dy);
    }
    examineGestures(ctx, vp, zoomIn, panXIn, panYIn, dt, speed);
    // §23.2.4 permits suspension during navigation gestures. Refresh
    // the stationary contact as soon as the camera stops moving.
    if (before == ctx.viewpointOffset(vp).local.m) {
      if (!dragging) sceneCentre_.reset();
      updateRestingContacts(now, ctx, vp, nav, false);
    } else {
      havePlaceRevision_ = false;
      finishContacts(now, ctx);
    }
    return;
  }
  case Mode::Fly:
  case Mode::Walk: {
    const bool walk = mode == Mode::Walk;
    // Gestures become one-off displacements, in seconds of travel at speed.
    const float fwd = zoomIn * kZoomTravel + (walk ? -panYIn * kPanTravel : 0.0f);
    const float right = -panXIn * kPanTravel;
    const float up = walk ? 0.0f : -panYIn * kPanTravel;
    if (dt > 0.0) { // held look turns the view as a drag does
      dx += lookR_ * kLookRate * static_cast<float>(dt) / kRotScale;
      dy -= lookU_ * kLookRate * static_cast<float>(dt) / kRotScale;
    }
    dx += lookDeltaR / kRotScale;
    dy -= lookDeltaU / kRotScale;
    flyUpdate(ctx, vp, nav, dx, dy, dt, walk, SFVec3f{right, up, fwd});
    updateRestingContacts(now, ctx, vp, nav, walk);
    buttonWasDown_ = ps.buttonDown;
    return;
  }
  case Mode::Lookat:
    finishContacts(now, ctx);
    sceneCentre_.reset();
    examineGestures(ctx, vp, zoomIn, panXIn, panYIn, 0.0, speed);
    // `LOOKAT` triggers on a button-down edge over a picked object.
    if (ps.present && ps.buttonDown && !buttonWasDown_ && !ctx.pointerConsumedBySensor())
      beginLookat(viewerNow, ctx, vp, nav, ps);
    buttonWasDown_ = ps.buttonDown;
    return;
  }
  buttonWasDown_ = ps.buttonDown;
}

float NavigationSystem::navigationSpeed(const NavigationInfo *nav) const {
  const float speed = nav ? nav->getSpeed() : 1.0f;
  return std::isfinite(speed) && speed > 0.0f ? speed * speedScale_ : 0.0f;
}

// The private default viewpoint has no parent or ROUTEs.
Mat4 NavigationSystem::navigationParentFrame(X3DExecutionContext &ctx, X3DNode *vp) {
  return vp == ctx.boundViewpoint() ? ctx.worldOf(vp) : Mat4::identity();
}

Mat4 NavigationSystem::navigationWorldPose(X3DExecutionContext &ctx, X3DNode *vp) {
  return vp == ctx.boundViewpoint() ? ctx.boundViewpointWorldPose() : ctx.viewpointLocalPose(*vp);
}

void NavigationSystem::writeViewpointField(X3DExecutionContext &ctx, X3DNode *vp,
                                           const char *field, std::any value) {
  if (vp == ctx.boundViewpoint()) {
    (void)ctx.writePhysicalField(vp, field, std::move(value));
  } else {
    findField(*vp, field)->set(*vp, value);
  }
}

// user-offset I/O
// Navigation gestures read the effective eye (authored pose ∘ offset) and
// write a new offset. Authored viewAll can also change orientation (§23.4.5–6).
Mat4 NavigationSystem::poseOf(X3DNode *vp, const geo::GeoProjection &projection) {
  // GeoViewpoint.position is SFVec3d; read leniently so a bound GeoViewpoint
  // isn't pinned to the origin.
  if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(vp) != nullptr) {
    Mat4 frame;
    if (geo::tangentFrameOf(*vp, geo::fieldOf<SFVec3d>(*vp, "position", {0,0,0}), frame, projection))
      return frame * Mat4::rotation(geombounds::getField<SFRotation>(*vp, "orientation", {0,0,1,0}));
  }
  return Mat4::translation(geombounds::getVec3fLenient(*vp, "position", {0,0,0})) *
         Mat4::rotation(geombounds::getField<SFRotation>(*vp, "orientation", {0,0,1,0}));
}

SFVec3f NavigationSystem::effPos(X3DExecutionContext &ctx, X3DNode *vp) {
  return (poseOf(vp, ctx.geoProjection()) * ctx.viewpointOffset(vp).local).transformPoint(SFVec3f{0,0,0});
}

SFRotation NavigationSystem::effOri(X3DExecutionContext &ctx, X3DNode *vp) {
  return rotationFromMatrix(poseOf(vp, ctx.geoProjection()) * ctx.viewpointOffset(vp).local);
}

SFVec3f NavigationSystem::cor(X3DNode *vp, const geo::GeoProjection &projection) {
  // GeoViewpoint.centerOfRotation is SFVec3d; read leniently.
  if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(vp) != nullptr) {
    SFVec3f world;
    if (geo::toWorld(*vp, geo::fieldOf<SFVec3d>(*vp, "centerOfRotation", {0,0,0}), world, projection))
      return world;
  }
  return geombounds::getVec3fLenient(*vp, "centerOfRotation", {0,0,0});
}

// Set the offset so the effective local eye becomes T(pos)·R(ori).
void NavigationSystem::commitEye(X3DExecutionContext &ctx, X3DNode *vp,
                                 const SFVec3f &pos, const SFRotation &ori) {
  ViewpointOffset off;
  off.local = poseOf(vp, ctx.geoProjection()).inverse() * Mat4::translation(pos) * Mat4::rotation(ori);
  ctx.setViewpointOffset(vp, off);
}

Quat NavigationSystem::axisAngleQuat(const SFVec3f &axis, float angle) {
  return quatFromRotation(SFRotation{axis.x, axis.y, axis.z, angle});
}

SFVec3f NavigationSystem::rotateByQuat(const Quat &q, const SFVec3f &v) {
  // v' = q * (0,v) * q^-1, expanded.
  Quat p{v.x, v.y, v.z, 0.0};
  Quat qi{-q.x, -q.y, -q.z, q.w};
  Quat r = quatMul(quatMul(q, p), qi);
  return SFVec3f{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.z)};
}

// The unit horizontal direction the view faces. Within about half a degree of
// straight up or down the view direction has no usable heading, and rounding
// (an authored angle of 1.5708) can even turn it round, so the camera's right
// axis gives it instead.
SFVec3f NavigationSystem::levelHeading(const Quat &q) {
  const SFVec3f f = vec3::normalize(rotateByQuat(q, SFVec3f{0, 0, -1}));
  if (std::hypot(f.x, f.z) < 0.01f) {
    const SFVec3f r = rotateByQuat(q, SFVec3f{1, 0, 0});
    if (std::hypot(r.x, r.z) > 0.01f) return vec3::normalize(SFVec3f{r.z, 0, -r.x});
  }
  return vec3::normalize(SFVec3f{f.x, 0, f.z});
}

// decompose an orientation into yaw (about world up +Y) and
// pitch (about the yawed camera-local right), such that Rpitch * Ryaw ≈ q.
// Roll-free by construction: Ryaw is about viewpoint-frame up; Rpitch is
// about the yawed right (horizontal, no y-component).
void NavigationSystem::decomposeLookRotation(const Quat &q, float &yaw, float &pitch) {
  SFVec3f f = vec3::normalize(rotateByQuat(q, SFVec3f{0,0,-1})); // camera forward
  const SFVec3f level = levelHeading(q);
  yaw = std::atan2(-level.x, -level.z);                // angle about world Y
  float fy = f.y;
  if (fy > 1.0f) fy = 1.0f;
  if (fy < -1.0f) fy = -1.0f;
  pitch = std::asin(fy);                               // +pitch looks up
}

// Build an orientation (SFRotation, rotation from default -Z look) so that the
// camera looks along view_dir with the viewpoint's +Y up (Gram-Schmidt). §5.3.13.
// Straight up or down any roll fits; keep the current camera's right axis.
SFRotation NavigationSystem::lookRotation(const SFVec3f &viewDir, const Quat &current) {
  SFVec3f f = vec3::normalize(viewDir);                 // forward = -Z of camera
  SFVec3f r = vec3::cross(f, SFVec3f{0,1,0});      // f x up = +X
  if (vec3::length(r) < 1e-5f) {
    r = rotateByQuat(current, SFVec3f{1,0,0});
    r = vec3::sub(r, vec3::scale(f, vec3::dot(r, f)));
    if (vec3::length(r) < 1e-5f) r = SFVec3f{1,0,0};
  }
  r = vec3::normalize(r);
  SFVec3f u = vec3::normalize(vec3::cross(r, f));             // reorthogonalize up
  // Camera basis columns: X=r, Y=u, Z=-f (camera looks down -Z).
  Mat4 m = Mat4::identity();
  m.m[0]=r.x;  m.m[1]=r.y;  m.m[2]=r.z;
  m.m[4]=u.x;  m.m[5]=u.y;  m.m[6]=u.z;
  m.m[8]=-f.x; m.m[9]=-f.y; m.m[10]=-f.z;
  return rotationFromMatrix(m);
}

// `EXAMINE` (orbit/turntable)
// Orbit the eye about centerOfRotation; re-aim the camera at the pivot.
// up = (0,1,0) in viewpoint-local coords (§23.3.1).
void NavigationSystem::examineOrbit(X3DExecutionContext &ctx, X3DNode *vp, float dx, float dy) {
  const SFVec3f C = pivot(ctx, vp);
  SFVec3f P = effPos(ctx, vp);
  SFVec3f arm = vec3::sub(P, C);
  const float distance = vec3::length(arm);
  if (distance < 1e-4f) return; // eye at pivot: singular, skip.
  const Quat q = quatFromRotation(effOri(ctx, vp));

  // Straight above or below the pivot the arm has no azimuth: the eye is
  // behind its heading there. Elevation stops short of the poles, as FLY's
  // pitch does, so a drag never carries the eye over one and flips the view.
  const SFVec3f unit = vec3::scale(arm, 1.0f / distance);
  const SFVec3f side = std::hypot(unit.x, unit.z) < 0.01f ? vec3::scale(levelHeading(q), -1.0f) : unit;
  const float azimuth = std::atan2(side.x, side.z) - dx * kRotScale;
  const float elevation = std::clamp(std::asin(std::clamp(unit.y, -1.0f, 1.0f)) - dy * kRotScale,
                                     -kPitchLimit, kPitchLimit);
  const SFVec3f armNew = vec3::scale(SFVec3f{std::cos(elevation) * std::sin(azimuth), std::sin(elevation),
                                             std::cos(elevation) * std::cos(azimuth)}, distance);
  SFVec3f Pnew = vec3::add(C, armNew);
  SFRotation Onew = lookRotation(vec3::scale(armNew, -1.0f), q);

  commitEye(ctx, vp, Pnew, Onew); // accumulate into the offset (not the fields)
}

// §23.3.1: ignore the authored field when LOOKAT is unavailable. EXPLORE
// can still pick a point of rotation and viewAll can still frame the scene.
SFVec3f NavigationSystem::pivot(X3DExecutionContext &ctx, X3DNode *vp) {
  const auto *nav = dynamic_cast<const NavigationInfo *>(ctx.boundNavigationInfo());
  const bool useAuthored = (offeredNavigationModes(nav) & navigationModeBit(Mode::Lookat)) != 0;
  const bool isSet = useAuthored ? geo::fieldOf<SFVec3d>(*vp, "centerOfRotation", {0, 0, 0}) != SFVec3d{0, 0, 0} ||
                                       geombounds::getVec3fLenient(*vp, "centerOfRotation", {0, 0, 0}) != SFVec3f{0, 0, 0}
                                 : browserPivot_.has_value();
  const SFVec3f center = orbitScene_ && !isSet ? sceneCentre(ctx, vp)
                         : useAuthored         ? cor(vp, ctx.geoProjection())
                                               : browserPivot_.value_or(SFVec3f{});
  return vec3::add(center, panPivot_);
}

// The centre of what viewAll would frame, in the viewpoint's frame. Without
// bounds it is the origin.
SFVec3f NavigationSystem::sceneCentre(X3DExecutionContext &ctx, X3DNode *vp) {
  if (sceneCentre_) return *sceneCentre_;
  sceneCentre_ = SFVec3f{};
  const Aabb box = ctx.visibleSceneBounds();
  if (const auto inverse = navigationParentFrame(ctx, vp).tryInverse(); inverse && !box.empty)
    if (const Aabb local = box.transformed(*inverse); !local.empty && finitePosition(local.center()))
      sceneCentre_ = local.center();
  return *sceneCentre_;
}

// Dolly toward (amount > 0) or away from the pivot; the distance scales by
// exp(-amount), so the eye never reaches or passes the pivot.
void NavigationSystem::examineZoom(X3DExecutionContext &ctx, X3DNode *vp, float amount) {
  if (amount == 0.0f || !std::isfinite(amount)) return;
  const SFVec3f C = pivot(ctx, vp);
  const SFVec3f P = effPos(ctx, vp);
  const SFVec3f arm = vec3::sub(P, C);
  const float d = vec3::length(arm);
  if (d < 1e-6f) return;
  const float nd = std::max(d * std::exp(-amount), 1e-5f);
  const SFVec3f eye = vec3::add(C, vec3::scale(arm, nd / d));
  // A zoom-out past float range leaves the eye where it is.
  if (!std::isfinite(eye.x) || !std::isfinite(eye.y) || !std::isfinite(eye.z)) return;
  commitEye(ctx, vp, eye, effOri(ctx, vp));
}

// Each corner projects to a line x or y = intercept + slope * depth in
// the navigation camera frame. For pan return the union width and height.
// For framing inset each side by the sphere radius along its normal and
// find the first depth where the opposing sides leave room for the centre.
std::optional<SFVec3f> NavigationSystem::hostFrame(X3DExecutionContext &ctx, X3DNode *vp,
                                                  float depth, float radius) {
  if (ctx.viewCount() == 0) return {};
  const auto inverse = (navigationParentFrame(ctx, vp) * Mat4::translation(effPos(ctx, vp)) *
                        Mat4::rotation(effOri(ctx, vp))).tryInverse();
  if (!inverse) return {};
  struct Line { float slope, intercept, inset; };
  std::vector<Line> axes[2];
  for (std::size_t i = 0; i < ctx.viewCount(); ++i) {
    const auto *projection = ctx.viewProjection(i);
    if (!projection) continue;
    for (float x : {-1.f, 1.f}) for (float y : {-1.f, 1.f}) {
      const auto ray = projection->ray(x, y);
      if (!ray) continue;
      const auto p = inverse->transformPoint(ray->origin);
      const auto d = inverse->transformDirection(ray->direction);
      if (!(d.z < 0)) continue;
      const auto line = [&](float origin, float direction) {
        const float slope = -direction / d.z;
        return Line{slope, origin + slope * p.z, radius * std::hypot(1.f, slope)};
      };
      axes[0].push_back(line(p.x, d.x));
      axes[1].push_back(line(p.y, d.y));
    }
  }
  constexpr float infinity = std::numeric_limits<float>::infinity();
  if (radius > 0) {
    depth = radius;
    for (const auto &axis : axes) {
      float fit = infinity;
      for (const auto &a : axis) for (const auto &b : axis) {
        const float gap = a.intercept - b.intercept + a.inset + b.inset;
        if (b.slope > a.slope) fit = std::min(fit, gap / (b.slope - a.slope));
        else if (b.slope == a.slope && gap <= 0) fit = std::min(fit, radius * 2);
      }
      if (!std::isfinite(fit)) return {};
      depth = std::max(depth, fit);
    }
  }
  const auto extent = [&](const auto &axis) {
    float lo = infinity, hi = -infinity;
    for (const auto &line : axis) {
      const float v = line.intercept + line.slope * depth;
      lo = std::min(lo, v + line.inset);
      hi = std::max(hi, v - line.inset);
    }
    return radius > 0 ? (lo + hi) / 2 : hi - lo;
  };
  SFVec3f result{extent(axes[0]), extent(axes[1]), depth};
  if (!finitePosition(result) || (!radius && (result.x <= 0 || result.y <= 0))) return {};
  return result;
}

SFVec2f NavigationSystem::viewSpanAtPivot(X3DExecutionContext &ctx, X3DNode *vp) {
  const auto toEye = vec3::sub(effPos(ctx, vp), pivot(ctx, vp));
  if (ctx.viewCount() != 0) {
    const auto back = rotateByQuat(quatFromRotation(effOri(ctx, vp)), {0, 0, 1});
    if (auto span = hostFrame(ctx, vp, vec3::dot(toEye, back), 0)) return {span->x, span->y};
  }
  float span = 2.0f;
  if (vp->nodeTypeName() == "OrthoViewpoint") {
    const auto fov = geombounds::getField<MFFloat>(*vp, "fieldOfView", MFFloat{});
    if (fov.size() == 4 && fov[3] > fov[1]) span = fov[3] - fov[1];
  } else {
    float fov = geombounds::getField<float>(*vp, "fieldOfView", kPi * 0.25f);
    if (fov <= 0.0f || fov >= kPi) fov = kPi * 0.25f;
    span = 2.0f * vec3::length(toEye) * std::tan(fov * 0.5f);
  }
  return {span, span};
}

// Grab-the-world pan: the eye and the pivot move together across the view.
void NavigationSystem::examinePan(X3DExecutionContext &ctx, X3DNode *vp, float dx, float dy) {
  if (dx == 0.0f && dy == 0.0f) return;
  const SFRotation ori = effOri(ctx, vp);
  const Quat q = quatFromRotation(ori);
  const auto span = viewSpanAtPivot(ctx, vp);
  const SFVec3f t = vec3::add(vec3::scale(rotateByQuat(q, SFVec3f{1, 0, 0}), -dx * span.x),
                              vec3::scale(rotateByQuat(q, SFVec3f{0, 1, 0}), -dy * span.y));
  const SFVec3f eye = vec3::add(effPos(ctx, vp), t);
  const SFVec3f pivotOffset = vec3::add(panPivot_, t);
  if (!finitePosition(eye) || !finitePosition(pivotOffset)) return;
  panPivot_ = pivotOffset;
  commitEye(ctx, vp, eye, ori);
}

bool NavigationSystem::finitePosition(const SFVec3f &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Gestures and held movement for the pivot-based modes.
void NavigationSystem::examineGestures(X3DExecutionContext &ctx, X3DNode *vp, float zoom, float panX,
                                       float panY, double dt, float speed) {
  // The host passes a zoom factor and pointer displacement, not travel
  // duration. Keep that mapping as long as translation is enabled.
  if (speed > 0.0f) {
    examineZoom(ctx, vp, zoom);
    examinePan(ctx, vp, panX, panY);
  }
  if (dt <= 0.0) return;
  const KeyState &ks = ctx.keys();
  const float fwd = std::clamp((ks.isHeld(kKeyForward) ? 1.0f : 0.0f) -
                                   (ks.isHeld(kKeyBack) ? 1.0f : 0.0f) + moveF_, -1.0f, 1.0f);
  const float right = std::clamp((ks.isHeld(kKeyRight) ? 1.0f : 0.0f) -
                                     (ks.isHeld(kKeyLeft) ? 1.0f : 0.0f) + moveR_, -1.0f, 1.0f);
  const float up = std::clamp(moveU_, -1.0f, 1.0f);
  const float t = static_cast<float>(dt);
  if (fwd != 0.0f) examineZoom(ctx, vp, fwd * kKeyZoomRate * t * speed);
  // Orbit as a drag would: right turns the eye rightward around the pivot.
  const float around = right * kKeyOrbitRate + lookR_ * kLookRate;
  const float over = up * kKeyOrbitRate + lookU_ * kLookRate;
  if (around != 0.0f || over != 0.0f)
    examineOrbit(ctx, vp, -around * t / kRotScale, -over * t / kRotScale);
}

// Pivot written as centerOfRotation in the viewpoint's own frame (SFVec3d
// for a GeoViewpoint), as LOOKAT does; the pan pivot restarts from it.
void NavigationSystem::writeCenterOfRotation(X3DExecutionContext &ctx, X3DNode *vp, const SFVec3f &centerLocal) {
  if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(vp) != nullptr) {
    SFVec3d geoCenter;
    if (geo::fromWorld(*vp, centerLocal, geoCenter, ctx.geoProjection()))
      writeViewpointField(ctx, vp, "centerOfRotation", std::any(geoCenter));
  } else {
    writeViewpointField(ctx, vp, "centerOfRotation", std::any(centerLocal));
  }
  browserPivot_ = centerLocal;
  panPivot_ = {0, 0, 0};
}

// EXPLORE Shift-click (§23.4.4): the picked point becomes the point of
// rotation; the eye turns to it and closes kExploreApproach of the distance.
void NavigationSystem::setPointOfRotation(X3DExecutionContext &ctx, X3DNode *vp, const PointerState &ps) {
  const auto *layer = ctx.activeLayer();
  PickResult pick;
  if (ps.layerRays.empty()) {
    pick = ctx.pick(ps.ray, layer, ps.pictureFor(layer));
  } else {
    for (const auto &bearing : ps.layerRays)
      if (bearing.layer == layer) { pick = ctx.pickPointerLayer(bearing); break; }
  }
  if (!pick.hit) return;
  const Mat4 parentInv = navigationParentFrame(ctx, vp).inverse();
  const SFVec3f C = parentInv.transformPoint(pick.point);
  writeCenterOfRotation(ctx, vp, C);
  const SFVec3f P = effPos(ctx, vp);
  const SFVec3f toC = vec3::sub(C, P);
  if (vec3::length(toC) < 1e-6f) return;
  commitEye(ctx, vp, vec3::add(P, vec3::scale(toC, kExploreApproach)),
            lookRotation(toC, quatFromRotation(effOri(ctx, vp))));
}

// §23.4.6 viewAll: centerOfRotation becomes the centre of the scene's
// bounding box, the view turns to it, and the eye moves along the view
// direction until the box's bounding sphere fits the smaller view side. An
// OrthoViewpoint keeps its distance outside the box and widens fieldOfView.
// No collision is checked. Returns false when the scene has no bounds.
bool NavigationSystem::frameScene(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav) {
  const Aabb box = ctx.visibleSceneBounds();
  if (box.empty) return false;
  const auto parentInv = navigationParentFrame(ctx, vp).tryInverse();
  if (!parentInv) return false;
  const Aabb local = box.transformed(*parentInv);
  if (local.empty) return false;
  const SFVec3f C = local.center();
  const SFVec3f size = local.size();
  float radius = 0.5f * std::hypot(size.x, size.y, size.z);
  if (radius < 1e-6f) radius = 1.0f;
  const Quat current = quatFromRotation(effOri(ctx, vp));
  SFVec3f fwd = rotateByQuat(current, SFVec3f{0, 0, -1});
  // Keep the current heading; aim at the centre from straight overhead only
  // when already looking straight down.
  fwd = vec3::normalize(fwd);
  float distance;
  const auto frame = hostFrame(ctx, vp, 0, radius);
  if (frame) distance = frame->z;
  else if (vp->nodeTypeName() == "OrthoViewpoint") {
    distance = 2.0f * radius;
    writeViewpointField(ctx, vp, "fieldOfView", std::any(MFFloat{-radius, -radius, radius, radius}));
  } else {
    float fov = geombounds::getField<float>(*vp, "fieldOfView", kPi * 0.25f);
    if (fov <= 0.0f || fov >= kPi) fov = kPi * 0.25f;
    distance = radius / std::sin(fov * 0.5f);
  }
  writeCenterOfRotation(ctx, vp, C);
  const SFRotation orientation = lookRotation(fwd, current);
  if (geombounds::getField<bool>(*vp, "viewAll", false) &&
      (vp->nodeTypeName() == "Viewpoint" || vp->nodeTypeName() == "OrthoViewpoint"))
    writeViewpointField(ctx, vp, "orientation", std::any(orientation));
  SFVec3f offset = vec3::scale(fwd, distance);
  if (frame) offset = rotateByQuat(quatFromRotation(orientation), {frame->x, frame->y, -distance});
  commitEye(ctx, vp, vec3::sub(C, offset), orientation);
  scaleGeoNavigation(vp, nav, ctx); // the near plane follows the new elevation
  const auto camera = ctx.cameraOf(ctx.activeLayer());
  const Aabb viewBox = box.transformed(camera.viewMatrix);
  if (!viewBox.empty) {
    const float front = -viewBox.max.z;
    const float back = -viewBox.min.z;
    if (front > 0.0f && front <= camera.nearPlane)
      writeViewpointField(ctx, vp, "nearDistance", std::any(front * 0.5f));
    if (camera.farLimited && back >= camera.farPlane) {
      const float padded = back * 1.01f;
      const float far = std::isfinite(padded) ? padded : std::numeric_limits<float>::max();
      writeViewpointField(ctx, vp, "farDistance", std::any(far));
    }
  }
  return true;
}

// `FLY` (free flight)
// `FLY` moves along the view direction; `WALK` (walk=true) moves horizontally —
// the view direction projected onto the viewpoint-local horizontal plane —
// then applies gravity and terrain following. Both are collision-checked.
// `impulse` is a one-off move (right, up, forward) in seconds of travel at
// speed, from the zoom and pan gestures.
void NavigationSystem::flyUpdate(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                                 float dx, float dy, double dt, bool walk,
                                 const SFVec3f &impulse) {
  const SFVec3f up{0,1,0};
  Quat q = quatFromRotation(effOri(ctx, vp));
  SFVec3f P = effPos(ctx, vp);
  bool changed = false;

  if (dx != 0.0f || dy != 0.0f) {
    // Each drag increment starts from the live effective orientation.
    // An authored rotation or another viewer control can change it between
    // increments without a new Viewpoint binding.
    float yaw, pitch;
    decomposeLookRotation(q, yaw, pitch);
    yaw -= dx * kRotScale;
    pitch = std::clamp(pitch - dy * kRotScale, -kPitchLimit, kPitchLimit);
    const Quat yawRotation = axisAngleQuat(up, yaw);
    const auto right = vec3::normalize(rotateByQuat(yawRotation, SFVec3f{1, 0, 0}));
    q = quatMul(axisAngleQuat(right, pitch), yawRotation);
    changed = true;
  }

  // Keys -> translate along view dir / strafe, scaled by speed*dt (§23.4.4).
  float speed = navigationSpeed(nav);
  if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(vp) != nullptr) {
    // §25.3.11: refresh elevation-based velocity as the eye moves. The formula
    // gives no speed at the ellipsoid, so below 10 m it stays at 1 m/s.
    SFVec3d authored;
    double lat, lon, elevation;
    if (geo::fromWorld(*vp, P, authored, ctx.geoProjection()) &&
        geo::toGeodetic(geo::systemOf(*vp), authored, lat, lon, elevation, ctx.geoProjection()))
      speed = static_cast<float>(std::max(1.0, elevation / 10.0)) *
              geo::fieldOf<float>(*vp, "speedFactor", 1.0f) * speedScale_;
  }
  // Held keys plus the host's analog move, in [-1, 1] per axis; WALK has no
  // vertical travel.
  const KeyState &ks = ctx.keys();
  const float fwdIn = std::clamp((ks.isHeld(kKeyForward) ? 1.0f : 0.0f) -
                                     (ks.isHeld(kKeyBack) ? 1.0f : 0.0f) + moveF_, -1.0f, 1.0f);
  const float strIn = std::clamp((ks.isHeld(kKeyRight) ? 1.0f : 0.0f) -
                                     (ks.isHeld(kKeyLeft) ? 1.0f : 0.0f) + moveR_, -1.0f, 1.0f);
  const float upIn = walk ? 0.0f : std::clamp(moveU_, -1.0f, 1.0f);
  const float held = dt > 0.0 ? static_cast<float>(dt) : 0.0f;
  const float f = fwdIn * held + impulse.z, r = strIn * held + impulse.x,
              u = upIn * held + (walk ? 0.0f : impulse.y);
  if ((f != 0.0f || r != 0.0f || u != 0.0f) && speed > 0.0f) {
    SFVec3f fwd = vec3::normalize(rotateByQuat(q, SFVec3f{0,0,-1}));
    SFVec3f right = vec3::normalize(rotateByQuat(q, SFVec3f{1,0,0}));
    // §23.3.1: up is +Y of the viewpoint's coordinate system; the view's
    // pitch does not tilt it.
    const SFVec3f upDir = up;
    if (walk) { // stay on the ground plane: drop the local-up component
      fwd = levelHeading(q);
      right = vec3::normalize(SFVec3f{right.x, 0.0f, right.z});
    }
    SFVec3f step = vec3::add(vec3::add(vec3::scale(fwd, f), vec3::scale(right, r)),
                             vec3::scale(upDir, u));
    const SFVec3f target = vec3::add(P, vec3::scale(step, speed));
    // A blocked eye is not written back: the matrix round trip would creep.
    const SFVec3f moved = resolveMove(ctx, vp, nav, P, target, walk);
    changed = changed || !(moved == P);
    P = moved;
  }
  if (walk && dt > 0.0) changed = followTerrain(ctx, vp, nav, P, dt) || changed;
  if (changed) commitEye(ctx, vp, P, rotationFromQuat(q));
}

void NavigationSystem::scaleGeoNavigation(X3DNode *vp, NavigationInfo *nav,
                                          X3DExecutionContext &ctx) {
  geoAvatarFactor_ = 1.0f;
  if (nav != geoNav_) {
    if (geoNav_ && geoScaled_) {
      geoNav_->setAvatarSize(baseAvatar_);
      geoNav_->setVisibilityLimit(baseVisibility_);
    }
    geoNav_ = nav;
    geoScaled_ = false;
    if (nav) {
      baseAvatar_ = nav->getAvatarSize();
      baseVisibility_ = nav->getVisibilityLimit();
    }
  }
  if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(vp) != nullptr) {
    SFVec3d authored;
    double lat, lon, elevation;
    if (geo::fromWorld(*vp, ctx.cameraWorldPosition(), authored, ctx.geoProjection()) &&
        geo::toGeodetic(geo::systemOf(*vp), authored, lat, lon, elevation, ctx.geoProjection())) {
      // §25.3.11 gives only the speed formula (elevation / 10); for avatarSize
      // and visibilityLimit it asks for "an appropriate value". Grow them with
      // altitude but never shrink below the authored values: avatarSize also
      // sets collision distance and the near clip, so a tiny avatar near the
      // ground would break both (ADR-0054).
      geoAvatarFactor_ = static_cast<float>(std::max(1.0, elevation / 10.0));
    }
  }
  if (!nav) return;
  // A field the author has written since replaces its own base only: the other
  // still holds the scaled value.
  if (geoScaled_ && nav->getAvatarSize() != scaledAvatar_) baseAvatar_ = nav->getAvatarSize();
  if (geoScaled_ && nav->getVisibilityLimit() != scaledVisibility_)
    baseVisibility_ = nav->getVisibilityLimit();
  if (vp->nodeTypeName() != "GeoViewpoint") {
    if (geoScaled_) {
      nav->setAvatarSize(baseAvatar_);
      nav->setVisibilityLimit(baseVisibility_);
      geoScaled_ = false;
    }
    return;
  }
  const float factor = geoAvatarFactor_;
  MFFloat avatar = baseAvatar_;
  for (float &v : avatar) v *= factor;
  nav->setAvatarSize(avatar);
  // visibilityLimit 0 means unlimited (§23.4.4) and stays unlimited; only an
  // authored finite limit scales.
  nav->setVisibilityLimit(baseVisibility_ > 0 ? baseVisibility_ * factor : baseVisibility_);
  scaledAvatar_ = nav->getAvatarSize();
  scaledVisibility_ = nav->getVisibilityLimit();
  geoScaled_ = true;
}

NavigationSystem::Frame NavigationSystem::frameOf(X3DExecutionContext &ctx, X3DNode *vp) {
  Frame f;
  f.world = navigationParentFrame(ctx, vp);
  f.scale = vec3::length(f.world.transformDirection(SFVec3f{1, 0, 0}));
  if (f.scale < 1e-12f) f.scale = 1.0f;
  f.up = vec3::normalize(f.world.transformDirection(SFVec3f{0, 1, 0}));
  return f;
}

// avatarSize is scaled by the bound viewpoint's transform hierarchy, so the
// world-space avatar is the authored one times the frame's scale.
NavigationSystem::Avatar NavigationSystem::avatarOf(NavigationInfo *nav, float scale, float geoFactor) {
  Avatar a;
  if (nav) {
    const MFFloat &s = nav->getAvatarSize();
    if (s.size() > 0) a.radius = s[0];
    if (s.size() > 1) a.height = s[1];
    if (s.size() > 2) a.step = s[2];
  } else {
    a.radius *= geoFactor; a.height *= geoFactor; a.step *= geoFactor;
  }
  a.radius *= scale; a.height *= scale; a.step *= scale;
  return a;
}

void NavigationSystem::touch(const std::vector<X3DNode *> &groups) {
  for (X3DNode *g : groups)
    if (std::find(touched_.begin(), touched_.end(), g) == touched_.end())
      touched_.push_back(g);
}

// Travel up to the first surface the avatar's radius touches, then along it:
// what is left of the move goes on in the surface's plane, and in a corner
// along the line where two surfaces meet. WALK stays level and also tests the
// lower body above the climbable step height.
SFVec3f NavigationSystem::resolveMove(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                                      const SFVec3f &fromL, const SFVec3f &toL, bool walk) {
  if (!collision_) return toL;
  const Frame f = frameOf(ctx, vp);
  const Avatar a = avatarOf(nav, f.scale, geoAvatarFactor_);
  const SFVec3f from = f.world.transformPoint(fromL);
  const SFVec3f to = f.world.transformPoint(toL);
  SFVec3f at = from, move = vec3::sub(to, from);
  std::optional<SFVec3f> last;
  for (int surface = 0; surface < kMaxSlides; ++surface) {
    std::optional<SFVec3f> normal;
    const SFVec3f stop = stopAtCollision(ctx, f, a, at, vec3::add(at, move), walk, normal);
    if (!normal && surface == 0) return stop == from ? fromL : toL;
    const SFVec3f rest = vec3::sub(move, vec3::sub(stop, at));
    at = stop;
    if (!normal) break;
    SFVec3f n = *normal;
    if (walk) n = vec3::normalizeOrZero(vec3::sub(n, vec3::scale(f.up, vec3::dot(n, f.up))));
    if (n == SFVec3f{}) break;
    move = vec3::sub(rest, vec3::scale(n, std::min(0.0f, vec3::dot(rest, n))));
    if (last && vec3::dot(move, *last) < 0.0f) {
      const SFVec3f crease = vec3::normalizeOrZero(vec3::cross(*last, n));
      move = vec3::scale(crease, vec3::dot(rest, crease));
      if (walk) move = vec3::sub(move, vec3::scale(f.up, vec3::dot(move, f.up)));
    }
    // Straight into a surface the avatar stops; rounding would creep along it.
    if (!(vec3::length(move) > kMinSlide * vec3::length(rest))) break;
    last = n;
  }
  return at == from ? fromL : f.world.inverse().transformPoint(at);
}

SFVec3f NavigationSystem::stopAtCollision(X3DExecutionContext &ctx, const Frame &f, const Avatar &a,
                                          const SFVec3f &from, const SFVec3f &to, bool walk,
                                          std::optional<SFVec3f> &normal) {
  const SFVec3f mv = vec3::sub(to, from);
  const float d = std::hypot(mv.x, mv.y, mv.z);
  if (!std::isfinite(d)) return from;
  if (d < 1e-7f) return to;
  const SFVec3f dir = vec3::scale(mv, 1.0f / d);
  // Stop short of the contact by the rounding of these coordinates, measured
  // across the surface. An eye stopped at the exact distance can round to
  // either side of it, and the next move then starts beyond the surface.
  const float gap = 2.0f * std::max(avatarTolerance(from), avatarTolerance(to));
  float allowed = d;
  for (const auto &volume : avatarVolumes(f, a, from, dir, d + gap, walk)) {
    std::vector<X3DNode *> groups;
    const auto hit = a.radius > 0.0f ? ctx.collideAvatar(volume, &groups)
                                    : ctx.collide(volume.centerPath, volume.travel, &groups);
    if (!hit.hit) continue;
    const auto across = a.radius > 0.0f
        ? vec3::normalizeOrZero(vec3::sub(volume.centerPath.pointAt(hit.distance), hit.point))
        : hit.normal;
    const float facing = std::clamp(std::fabs(vec3::dot(dir, across)), 0.01f, 1.0f);
    const float stop = std::max(0.0f, hit.distance - gap / facing);
    if (stop >= d) continue;
    if (!normal || stop < allowed)
      normal = vec3::dot(dir, across) > 0.0f ? vec3::scale(across, -1.0f) : across;
    allowed = std::min(allowed, stop);
    touch(groups);
  }
  if (allowed >= d) return to;
  return vec3::add(from, vec3::scale(dir, allowed));
}

// §7.2.2: resolve contact at the bound pose as if the user had navigated there,
// so only in the modes that stop the user at geometry. These are resting queries
// around the endpoint, so obstacles traversed by a jump are skipped.
void NavigationSystem::adjustBindingDestination(X3DExecutionContext &ctx, X3DNode *vp,
                                                NavigationInfo *nav, bool walk) {
  const Frame frame = frameOf(ctx, vp);
  const Avatar avatar = avatarOf(nav, frame.scale, geoAvatarFactor_);
  const Mat4 authored = navigationWorldPose(ctx, vp);
  const auto inverse = authored.tryInverse();
  if (!inverse) return;
  auto offset = ctx.viewpointOffset(vp);
  const auto destination = offset.worldEye(authored).transformPoint({0, 0, 0});
  auto position = destination;
  const auto preferred = previousEye_.viewpoint && previousEye_.position != destination
      ? vec3::normalizeOrZero(vec3::sub(previousEye_.position, destination)) : frame.up;

  // A correction against one surface can leave the avatar in contact with
  // another. Recheck at the corrected position, with bounded work in tight gaps.
  for (int pass = 0; pass < 8; ++pass) {
    SFVec3f correction{};
    float closest = std::numeric_limits<float>::infinity();
    std::vector<X3DNode *> selectedGroups;
    for (auto volume : avatarVolumes(frame, avatar, position, preferred, 0.0f, walk)) {
      volume.landing = true;
      std::vector<X3DNode *> groups;
      const auto hit = ctx.collideAvatar(volume, &groups);
      if (hit.hit && hit.distance < closest) {
        closest = hit.distance;
        correction = vec3::sub(hit.point, volume.centerPath.origin);
        selectedGroups = std::move(groups);
      }
    }
    const auto corrected = vec3::add(position, correction);
    if (corrected == position) break;
    touch(selectedGroups);
    position = corrected;
  }
  if (position == destination) return;
  const auto localEye = inverse->transformPoint(position);
  offset.continuousBind.reset();
  offset.local.m[12] = localEye.x;
  offset.local.m[13] = localEye.y;
  offset.local.m[14] = localEye.z;
  ctx.setViewpointOffset(vp, offset);
}

// `WALK`: keep the eye avatarSize[1] above the ground below it. Rising ground
// (a step no taller than avatarSize[2] — taller ones were blocked by
// resolveMove) lifts the eye at once; falling integrates gravity until the
// eye is back at its height. With no ground below, the avatar hovers.
bool NavigationSystem::followTerrain(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                                     SFVec3f &P, double dt) {
  const Frame f = frameOf(ctx, vp);
  const Avatar a = avatarOf(nav, f.scale, geoAvatarFactor_);
  const SFVec3f eye = f.world.transformPoint(P);
  const SFVec3f down = vec3::scale(f.up, -1.0f);
  PickResult g = ctx.collide(Ray{eye, down}, a.height * kGroundSearch);
  if (!g.hit) { fallSpeed_ = 0.0; return false; }
  float shift = 0.0f;
  if (g.distance < a.height) {
    shift = a.height - g.distance; // climb onto the step / rising terrain
    fallSpeed_ = 0.0;
  } else if (g.distance > a.height) {
    fallSpeed_ += kGravity * f.scale * dt;
    shift = -std::min(g.distance - a.height, static_cast<float>(fallSpeed_ * dt));
    if (-shift >= g.distance - a.height) fallSpeed_ = 0.0; // landed
  } else {
    fallSpeed_ = 0.0;
  }
  if (shift == 0.0f) return false;
  P = f.world.inverse().transformPoint(vec3::add(eye, vec3::scale(f.up, shift)));
  return true;
}

auto NavigationSystem::avatarVolumes(const Frame &f, const Avatar &avatar, const SFVec3f &eye,
                                     const SFVec3f &direction, float travel, bool walk)
    -> std::vector<AvatarSweep> {
  std::vector<AvatarSweep> volumes{{Ray{eye, direction}, travel, avatar.radius, std::nullopt}};
  if (walk && avatar.height > avatar.step) {
    const auto lower = vec3::sub(eye, vec3::scale(f.up, avatar.height - avatar.step));
    const AvatarStepPlane step{f.up, vec3::dot(lower, f.up)};
    volumes.push_back({Ray{lower, direction}, travel, avatar.radius, step});
  }
  return volumes;
}

void NavigationSystem::updateRestingContacts(double now, X3DExecutionContext &ctx, X3DNode *vp,
                                             NavigationInfo *nav, bool walk) {
  const auto revision = std::make_tuple(vp, ctx.transformRevision(), ctx.sceneTopologyRevision());
  const auto surfaceChanged = [&] {
    const auto &dirty = ctx.dirtyTracker();
    return std::ranges::any_of(dirty.changedNodes(), [&](const auto *node) {
      return (dirty.flags(node) & (DirtyBounds | DirtyActiveChild)) != 0 ||
             node == nav || node->nodeTypeName() == "Collision";
    });
  };
  // Once in contact, recheck each tick to clear the event on departure. The
  // zero-travel query only reports contacts with Collision groups, so a scene
  // without one skips it; movement sweeps (stopAtCollision) do not.
  if (collision_ && touched_.empty() && sceneHasCollision(ctx) &&
      (!havePlaceRevision_ || revision != placeRevision_ || !colliding_.empty() ||
       surfaceChanged())) {
    const Frame frame = frameOf(ctx, vp);
    auto avatar = avatarOf(nav, frame.scale, geoAvatarFactor_);
    if (avatar.radius > 0.0f) {
      const auto eye = frame.world.transformPoint(effPos(ctx, vp));
      // Travel stops just short of the surface (stopAtCollision). Keep an
      // existing contact across that gap, without changing the radius used to
      // stop travel.
      if (!colliding_.empty()) avatar.radius += 4.0f * avatarTolerance(eye);
      for (const auto &volume : avatarVolumes(frame, avatar, eye, {0, 0, 0}, 0.0f, walk)) {
        std::vector<X3DNode *> groups;
        if (ctx.collideAvatar(volume, &groups).hit) touch(groups);
      }
    }
  }
  placeRevision_ = revision;
  havePlaceRevision_ = true;
  finishContacts(now, ctx);
}

bool NavigationSystem::sceneHasCollision(const X3DExecutionContext &ctx) {
  const auto &nodes = ctx.sceneNodes();
  const std::pair census{ctx.sceneTopologyRevision(), nodes.size()};
  if (collisionCensus_ != census) {
    sceneHasCollision_ = std::ranges::any_of(
        nodes, [](const X3DNode *node) { return node->nodeTypeName() == "Collision"; });
    collisionCensus_ = census;
  }
  return sceneHasCollision_;
}

// §23.4.2: isActive `TRUE` + collideTime when a Collision group's collision
// starts, isActive `FALSE` when it no longer occurs.
void NavigationSystem::finishContacts(double now, X3DExecutionContext &ctx) {
  for (X3DNode *g : touched_)
    if (std::find(colliding_.begin(), colliding_.end(), g) == colliding_.end()) {
      ctx.postPhysicalEvent(g, "isActive", std::any(SFBool{true}));
      ctx.postPhysicalEvent(g, "collideTime", std::any(SFTime{now}));
    }
  for (X3DNode *g : colliding_)
    if (std::find(touched_.begin(), touched_.end(), g) == touched_.end())
      ctx.postPhysicalEvent(g, "isActive", std::any(SFBool{false}));
  colliding_ = touched_;
  touched_.clear();
}

// `LOOKAT` (frame + animate to a picked object)
bool NavigationSystem::beginLookat(double now, X3DExecutionContext &ctx, X3DNode *vp,
                                   NavigationInfo *nav, const PointerState &ps) {
  // §35: LOOKAT targets an object in the navigation layer, seen through its camera.
  const auto *layer = ctx.activeLayer();
  PickResult pick;
  if (!ps.present) return false;
  if (ps.layerRays.empty()) {
    pick = ctx.pick(ps.ray, layer, ps.pictureFor(layer));
  } else {
    for (const auto &bearing : ps.layerRays)
      if (bearing.layer == layer) {
        pick = ctx.pickPointerLayer(bearing);
        break;
      }
  }
  if (!pick.hit || !pick.node) { buttonWasDown_ = ps.buttonDown; return false; }

  // World bbox of the picked node; center + half-diagonal.
  Aabb wb = ctx.worldBounds(pick.node);
  SFVec3f center{(wb.min.x+wb.max.x)*0.5f, (wb.min.y+wb.max.y)*0.5f, (wb.min.z+wb.max.z)*0.5f};
  SFVec3f half{(wb.max.x-wb.min.x)*0.5f, (wb.max.y-wb.min.y)*0.5f, (wb.max.z-wb.min.z)*0.5f};
  float radius = vec3::length(half);
  if (radius < 1e-4f) radius = 1.0f; // degenerate bbox fallback.

  SFVec3f camWorld = ctx.cameraWorldPosition();
  SFVec3f dir = vec3::sub(center, camWorld);
  if (vec3::length(dir) < 1e-5f) {
    // Camera at center: keep current look direction.
    Quat q = quatFromRotation(effOri(ctx, vp));
    dir = rotateByQuat(q, SFVec3f{0,0,-1});
  }
  dir = vec3::normalize(dir);

  // An OrthoViewpoint's fieldOfView holds extents, fitted below.
  const bool ortho = vp->nodeTypeName() == "OrthoViewpoint";
  float fov = ortho ? kPi * 0.25f : geombounds::getField<float>(*vp, "fieldOfView", kPi * 0.25f);
  if (fov <= 0.0f || fov >= kPi) fov = kPi * 0.25f;
  float d = radius / std::tan(fov * 0.5f);
  SFVec3f targetWorld = vec3::sub(center, vec3::scale(dir, d));

  // World -> viewpoint-local (parent) frame.
  Mat4 parentInv = navigationParentFrame(ctx, vp).inverse();
  SFVec3f targetLocal = parentInv.transformPoint(targetWorld);
  SFVec3f centerLocal = parentInv.transformPoint(center);
  // Local look dir from the target toward the center, in local frame.
  SFVec3f dirLocal = vec3::normalize(vec3::sub(centerLocal, targetLocal));
  SFRotation targetOri = lookRotation(dirLocal, quatFromRotation(effOri(ctx, vp)));

  if (ctx.viewCount() != 0) {
    const auto size = wb.transformed(parentInv).size();
    float localRadius = 0.5f * std::hypot(size.x, size.y, size.z);
    if (localRadius < 1e-4f) localRadius = 1.0f;
    if (auto frame = hostFrame(ctx, vp, 0, localRadius)) {
      const auto offset = rotateByQuat(quatFromRotation(targetOri), {frame->x, frame->y, -frame->z});
      targetLocal = vec3::sub(centerLocal, offset);
    }
  }
  // An orthographic view does not grow with distance: stand clear of the object
  // and fit it with fieldOfView, as viewAll does.
  lookat_.startExtents.clear();
  lookat_.endExtents.clear();
  if (ortho && ctx.viewCount() == 0) {
    const auto size = wb.transformed(parentInv).size();
    const float r = std::max(0.5f * std::hypot(size.x, size.y, size.z), 1e-4f);
    targetLocal = vec3::sub(centerLocal, vec3::scale(dirLocal, 2.0f * r));
    lookat_.endExtents = {-r, -r, r, r};
    lookat_.startExtents = geombounds::getField<MFFloat>(*vp, "fieldOfView", MFFloat{});
    if (lookat_.startExtents.size() != 4) lookat_.startExtents = lookat_.endExtents;
  }
  writeCenterOfRotation(ctx, vp, centerLocal);

  // Begin transition from the current effective eye (offset-aware).
  lookat_.start = effPos(ctx, vp);
  lookat_.startOri = effOri(ctx, vp);
  lookat_.endPos = targetLocal;
  lookat_.endOri = targetOri;
  lookat_.t0 = now;
  lookat_.duration = nav ? nav->getTransitionTime() : 1.0;
  lookat_.teleport = isTeleport(nav) || lookat_.duration <= 0.0;
  lookat_.active = true;
  buttonWasDown_ = ps.buttonDown;

  if (lookat_.teleport) advanceLookat(now, ctx, vp, nav); // completes same tick.
  return true;
}

void NavigationSystem::advanceLookat(double now, X3DExecutionContext &ctx, X3DNode *vp,
                                     NavigationInfo *nav) {
  float t = 1.0f;
  if (!lookat_.teleport && lookat_.duration > 0.0)
    t = static_cast<float>((now - lookat_.t0) / lookat_.duration);
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;

  SFVec3f pos{
    lookat_.start.x + (lookat_.endPos.x - lookat_.start.x) * t,
    lookat_.start.y + (lookat_.endPos.y - lookat_.start.y) * t,
    lookat_.start.z + (lookat_.endPos.z - lookat_.start.z) * t};
  SFRotation ori = slerpRotation(lookat_.startOri, lookat_.endOri, t);

  commitEye(ctx, vp, pos, ori); // animate the offset, not the authored fields
  if (!lookat_.endExtents.empty()) {
    MFFloat extents = lookat_.endExtents;
    for (std::size_t i = 0; t < 1.0f && i < extents.size(); ++i)
      extents[i] = lookat_.startExtents[i] + (extents[i] - lookat_.startExtents[i]) * t;
    writeViewpointField(ctx, vp, "fieldOfView", std::any(std::move(extents)));
  }

  if (t >= 1.0f) {
    lookat_.active = false;
    if (nav) ctx.postPhysicalEvent(nav, "transitionComplete", std::any(SFBool{true}));
  }
}

// First recognized transitionType wins; default `LINEAR` (§23.4.4).
// transitionType is an open MFString vocabulary — match tokens, skip unknown.
bool NavigationSystem::isTeleport(NavigationInfo *nav) {
  if (!nav) return false;
  for (const std::string &tt : nav->getTransitionType()) {
    if (tt == "TELEPORT") return true;
    if (tt == "LINEAR") return false;
    if (tt == "ANIMATE") return false; // treat as `LINEAR`
  }
  return false;
}

} // namespace x3d::runtime
