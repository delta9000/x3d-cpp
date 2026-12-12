// NavigationSystem.hpp — the interactive navigation driver for the
// interaction layer. A System (update(now,ctx)) that reads the input seam
// (PointerState drag deltas + KeyState) and the bound NavigationInfo, and
// mutates the bound Viewpoint per the active navigation mode: `EXAMINE` / `EXPLORE` /
// `FLY` / `WALK` / `LOOKAT` / `NONE` (and `ANY` -> `EXAMINE`). Hosts add browser
// gestures through zoom / pan / setMove and the viewAll / resetView requests. `FLY` and `WALK` moves are collision-
// checked against the scene (§23.4.2 Collision: the avatar may not enter
// geometry; enabled `FALSE` turns collision off for a subtree; a proxy stands in
// for its group's children), with isActive/collideTime fired on the enclosing
// Collision nodes. `WALK` adds gravity and terrain following at avatarSize[1]
// above the ground, stepping onto obstacles up to avatarSize[2] high. `EXAMINE`
// and `LOOKAT` transitions are not collision-checked. `NONE` and idle
// pivot-based navigation still detect contact with geometry.
// Spec grounding (ISO/IEC 19775-1:2023):
//   §23.2.3  Navigation is performed relative to the viewpoint's location.
//   §23.3.1  centerOfRotation in the same local frame as position/orientation;
//            the up vector is +Y of the viewpoint-local coord system (not the
//            orientation field); default pose: on +Z looking down -Z.
//   §23.4.4  NavigationInfo type list (first recognized type wins), speed,
//            transitionType/transitionTime; `EXAMINE` orbit; `FLY` free-flight;
//            `LOOKAT` frame-and-animate to a picked object's bbox center.
//   §23.4.6  Viewpoint position/orientation/centerOfRotation/fieldOfView.
//   §23.4.2  Collision; §23.4.4 avatarSize (radius, eye height, step height),
//            scaled — like speed — by the bound Viewpoint's transform hierarchy.
// Pointer drag uses normalized screen deltas to avoid feeding camera motion
// back into navigation. The world ray is used for picking. Consumers map native
// keys to the opaque kKey* values (Annex G.3).
#ifndef X3D_RUNTIME_NAVIGATION_SYSTEM_HPP
#define X3D_RUNTIME_NAVIGATION_SYSTEM_HPP

#include "GeometryBounds.hpp" // geombounds::getField (generic viewpoint field read)
#include "Interpolation.hpp" // Quat, quatFromRotation, rotationFromQuat, slerp
#include "Mat4.hpp"          // rotationFromMatrix
#include "NavigationMode.hpp"
#include "PickSystem.hpp"
#include "PointerState.hpp"
#include "Ray.hpp"
#include "ViewpointOffset.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/NavigationInfo.hpp" // getType/getSpeed/getTransition*; emitTransitionComplete
#include "x3d/nodes/GeoViewpoint.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <tuple>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {
using x3d::nodes::NavigationInfo;

/**
 * @brief Interactive navigation: mutate the bound Viewpoint from the input seam.
 * @details Registered as a System; its update(now,ctx) runs each tick before
 *          the cascade drains. The active mode is the first recognized value of
 *          the bound NavigationInfo.type (§23.4.4). Cross-tick state holds the
 *          last pointer position (for drag deltas), the last tick time (for dt),
 *          and the in-flight `LOOKAT` transition.
 */
class NavigationSystem : public System {
public:
  // Navigation modes (public so consumers can call setForcedMode).
  using Mode = NavigationMode;

  // Opaque key codes this System understands. The consumer maps its native key
  // constants onto these via ctx.setKey (Annex G.3 informative arrow mapping).
  static constexpr int kKeyForward = 1; // up    arrow / W
  static constexpr int kKeyBack    = 2; // down  arrow / S
  static constexpr int kKeyLeft    = 3; // LEFT  arrow / A
  static constexpr int kKeyRight   = 4; // RIGHT arrow / D

  void attach(X3DNode * /*node*/, X3DExecutionContext & /*ctx*/) override {}
  void detach(X3DNode *node, X3DExecutionContext &) override {
    touched_.erase(std::remove(touched_.begin(), touched_.end(), node), touched_.end());
    colliding_.erase(std::remove(colliding_.begin(), colliding_.end(), node), colliding_.end());
    if (pivotVp_ == node || pivotLayer_ == node) {
      pivotVp_ = nullptr;
      pivotLayer_ = nullptr;
      panPivot_ = {0, 0, 0};
      browserPivot_.reset();
    }
    if (previousEye_.viewpoint == node || previousEye_.layer == node) {
      previousEye_ = {};
      sceneMotionCorrection_.reset();
    }
    if (geoNav_ == node) {
      if (geoScaled_) {
        geoNav_->setAvatarSize(baseAvatar_);
        geoNav_->setVisibilityLimit(baseVisibility_);
      }
      geoNav_ = nullptr; geoScaled_ = false;
    }
  }

  // Override the scene's NavigationInfo.type (dev affordance: the consumer's
  // mode-cycle key). std::nullopt = scene-driven (default).
  void setForcedMode(std::optional<Mode> m) { forcedMode_ = m; }

  /// The mode the last update used (forced or scene-driven); None before the
  /// first update.
  Mode activeMode() const { return lastMode_; }
  /// Resolve the pending host override and live scene value for this tick.
  Mode effectiveMode(const NavigationInfo *nav) const {
    return forcedMode_ ? *forcedMode_ : resolveNavigationMode(nav);
  }

  // Browser gestures (§23.2.1: the user interface is browser-defined). Each
  // accumulates until the next update consumes it.
  /// Zoom: positive moves toward the point of rotation (EXAMINE, EXPLORE,
  /// LOOKAT: the distance shrinks by exp(-amount)) or forward (FLY, WALK:
  /// amount * kZoomTravel seconds of travel at NavigationInfo.speed).
  void zoom(float amount) { zoom_ += amount; }
  /// Pan by a normalized screen drag (x right, y up), grabbing the world:
  /// EXAMINE/EXPLORE/LOOKAT translate the eye and pivot across the view; FLY
  /// strafes and rises, WALK strafes and moves forward (dy) on the ground.
  void pan(float dx, float dy) { panX_ += dx; panY_ += dy; }
  /// Analog movement held until changed, each in [-1, 1], added to the arrow
  /// keys: FLY/WALK travel at speed (up is FLY only); EXAMINE/EXPLORE zoom
  /// with forward and orbit with right and up.
  void setMove(float forward, float right, float up) {
    moveF_ = forward; moveR_ = right; moveU_ = up;
  }
  /// Frame the whole scene on the next update (§23.4.6 viewAll behaviour).
  void viewAll() { viewAllRequested_ = true; }
  /// Return to the bound viewpoint's authored pose on the next update: clears
  /// the user offset, the pan pivot and any LOOKAT transition (§23.2.5).
  void resetView() { resetRequested_ = true; }

  /// The user offset from the navigation viewpoint as of the last update
  /// (identity before one): what `setViewOffset` takes back.
  const Mat4 &viewOffset() const { return viewOffset_; }
  /// Replace the user offset on the next update, the way a host carries the
  /// view across a reload of the same world.
  void setViewOffset(const Mat4 &local) { offsetRequested_ = local; }

  void update(double now, X3DExecutionContext &ctx) override {
    auto *nav = dynamic_cast<NavigationInfo *>(ctx.boundNavigationInfo());
    const auto *layer = ctx.activeLayer();
    auto *vp = ctx.navigationViewpoint();
    updateNavigation(now, ctx, vp, nav);
    viewOffset_ = ctx.viewpointOffset(vp).local;
    previousEye_ = {vp, layer, navigationWorldPose(ctx, vp),
                    ctx.viewerBasePose().transformPoint(SFVec3f{0, 0, 0})};
  }

private:
  void updateNavigation(double now, X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav) {
    if (ctx.viewpointFramed(ctx.activeLayer())) return; // later passes at this timestamp
    scaleGeoNavigation(vp, nav, ctx);

    const double dt = haveTime_ ? (now - lastNow_) : 0.0;
    lastNow_ = now;
    haveTime_ = true;

    // Gesture input accumulated since the last update.
    const float zoomIn = zoom_, panXIn = panX_, panYIn = panY_;
    zoom_ = panX_ = panY_ = 0.0f;

    // A new viewpoint starts without a pan pivot. §23.4.6: binding a viewpoint
    // whose viewAll is TRUE, or setting viewAll TRUE, frames the scene.
    const bool viewAllField = geombounds::getField<bool>(*vp, "viewAll", false);
    if (vp != pivotVp_) {
      pivotVp_ = vp;
      pivotLayer_ = ctx.activeLayer();
      lookat_.active = false;
      panPivot_ = {0, 0, 0};
      browserPivot_.reset();
      if (viewAllField) viewAllRequested_ = true;
    } else if (viewAllField && !lastViewAllField_) {
      viewAllRequested_ = true;
    }
    lastViewAllField_ = viewAllField;
    if (resetRequested_) {
      resetRequested_ = false;
      previousEye_ = {};
      sceneMotionCorrection_.reset();
      ctx.setViewpointOffset(vp, ViewpointOffset{});
      lookat_.active = false;
      panPivot_ = {0, 0, 0};
      browserPivot_.reset();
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
    if (viewAllRequested_) {
      viewAllRequested_ = false;
      lookat_.active = false;
      if (frameScene(ctx, vp)) {
        sceneMotionCorrection_.reset();
        lastLandingRevision_ = ctx.viewpointLandingRevision();
        ctx.markViewpointFramed();
        havePlaceRevision_ = false;
        fallSpeed_ = 0.0;
        dragActive_ = false;
        buttonWasDown_ = ctx.pointerState().buttonDown;
        return;
      }
    }

    const Mode mode = effectiveMode(nav);
    const auto landing = ctx.viewpointLandingRevision();
    if (!previousEye_.viewpoint || landing != lastLandingRevision_) {
      lastLandingRevision_ = landing;
      adjustBindingDestination(ctx, vp, nav, mode == Mode::Walk);
    }
    const float speed = navigationSpeed(nav);
    if (mode != lastMode_) havePlaceRevision_ = false;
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
      advanceLookat(now, ctx, vp, nav);
      return;
    }

    if (mode != Mode::Lookat && mode != Mode::Explore)
      constrainSceneMotion(ctx, vp, nav, mode == Mode::Walk);
    else
      sceneMotionCorrection_.reset();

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
      flyUpdate(ctx, vp, nav, dx, dy, dragging, dt, walk, SFVec3f{right, up, fwd});
      updateRestingContacts(now, ctx, vp, nav, walk);
      buttonWasDown_ = ps.buttonDown;
      return;
    }
    case Mode::Lookat:
      finishContacts(now, ctx);
      examineGestures(ctx, vp, zoomIn, panXIn, panYIn, 0.0, speed);
      // `LOOKAT` triggers on a button-down edge over a picked object.
      if (ps.present && ps.buttonDown && !buttonWasDown_ && !ctx.pointerConsumedBySensor())
        beginLookat(now, ctx, vp, nav, ps);
      buttonWasDown_ = ps.buttonDown;
      return;
    }
    buttonWasDown_ = ps.buttonDown;
  }

  static constexpr float kPi = 3.14159265358979323846f;
  // Angular sensitivity: dragging a full normalized screen unit (the whole
  // viewport width/height) orbits kPi radians. Browser-defined; the spec only
  // mandates "tied to pointer, no damping" (§23.4.4).
  static constexpr float kRotScale = kPi; // radians per unit of normalized screen drag
  // clamp pitch just shy of +/-90 deg so asin() stays defined
  // and the camera never flips through the pole.
  static constexpr float kPitchLimit = kPi * 0.5f - 0.001f;
  // `WALK`: gravity (m/s², scaled into the viewpoint's frame) and how far below
  // the eye, in avatar heights, to look for ground before hovering.
  static constexpr double kGravity = 9.81;
  static constexpr float kGroundSearch = 1000.0f;
  // Browser gesture scales (§23.2.1 leaves the user interface to the browser).
  // EXPLORE Ctrl drag: a full-height drag changes the pivot distance by e^3.
  static constexpr float kDragZoom = 3.0f;
  // FLY/WALK: one unit of zoom travels this many seconds at speed; a
  // full-screen pan travels kPanTravel seconds.
  static constexpr float kZoomTravel = 10.0f;
  static constexpr float kPanTravel = 2.0f;
  // EXAMINE keys/analog move: e-folds of pivot distance and radians of orbit
  // per second at full deflection.
  static constexpr float kKeyZoomRate = 1.0f;
  static constexpr float kKeyOrbitRate = 1.0f;
  // EXPLORE Shift-click moves the eye this fraction of the way to the new pivot.
  static constexpr float kExploreApproach = 0.2f;

  static float navigationSpeed(const NavigationInfo *nav) {
    const float speed = nav ? nav->getSpeed() : 1.0f;
    return std::isfinite(speed) && speed > 0.0f ? speed : 0.0f;
  }


  // The private default viewpoint has no parent or ROUTEs.
  static Mat4 navigationParentFrame(X3DExecutionContext &ctx, X3DNode *vp) {
    return vp == ctx.boundViewpoint() ? ctx.worldOf(vp) : Mat4::identity();
  }

  static Mat4 navigationWorldPose(X3DExecutionContext &ctx, X3DNode *vp) {
    return vp == ctx.boundViewpoint() ? ctx.boundViewpointWorldPose() : ctx.viewpointLocalPose(*vp);
  }

  static void writeViewpointField(X3DExecutionContext &ctx, X3DNode *vp,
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
  static Mat4 poseOf(X3DNode *vp, const geo::GeoProjection &projection) {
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
  static SFVec3f effPos(X3DExecutionContext &ctx, X3DNode *vp) {
    return (poseOf(vp, ctx.geoProjection()) * ctx.viewpointOffset(vp).local).transformPoint(SFVec3f{0,0,0});
  }
  static SFRotation effOri(X3DExecutionContext &ctx, X3DNode *vp) {
    return rotationFromMatrix(poseOf(vp, ctx.geoProjection()) * ctx.viewpointOffset(vp).local);
  }
  static SFVec3f cor(X3DNode *vp, const geo::GeoProjection &projection) {
    // GeoViewpoint.centerOfRotation is SFVec3d; read leniently.
    if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(vp) != nullptr) {
      SFVec3f world;
      if (geo::toWorld(*vp, geo::fieldOf<SFVec3d>(*vp, "centerOfRotation", {0,0,0}), world, projection))
        return world;
    }
    return geombounds::getVec3fLenient(*vp, "centerOfRotation", {0,0,0});
  }
  // Set the offset so the effective local eye becomes T(pos)·R(ori).
  static void commitEye(X3DExecutionContext &ctx, X3DNode *vp,
                        const SFVec3f &pos, const SFRotation &ori) {
    ViewpointOffset off;
    off.local = poseOf(vp, ctx.geoProjection()).inverse() * Mat4::translation(pos) * Mat4::rotation(ori);
    ctx.setViewpointOffset(vp, off);
  }

  static Quat axisAngleQuat(const SFVec3f &axis, float angle) {
    return quatFromRotation(SFRotation{axis.x, axis.y, axis.z, angle});
  }
  static SFVec3f rotateByQuat(const Quat &q, const SFVec3f &v) {
    // v' = q * (0,v) * q^-1, expanded.
    Quat p{v.x, v.y, v.z, 0.0};
    Quat qi{-q.x, -q.y, -q.z, q.w};
    Quat r = quatMul(quatMul(q, p), qi);
    return SFVec3f{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.z)};
  }

  // decompose an orientation into yaw (about world up +Y) and
  // pitch (about the yawed camera-local right), such that Rpitch * Ryaw ≈ q.
  // Roll-free by construction: Ryaw is about viewpoint-frame up; Rpitch is
  // about the yawed right (horizontal, no y-component).
  static void decomposeLookRotation(const Quat &q, float &yaw, float &pitch) {
    SFVec3f f = vec3::normalize(rotateByQuat(q, SFVec3f{0,0,-1})); // camera forward
    yaw = std::atan2(-f.x, -f.z);                        // angle about world Y
    float fy = f.y;
    if (fy > 1.0f) fy = 1.0f;
    if (fy < -1.0f) fy = -1.0f;
    pitch = std::asin(fy);                               // +pitch looks up
  }

  // Build an orientation (SFRotation, rotation from default -Z look) so that the
  // camera looks along view_dir with +Y up (Gram-Schmidt). §5.3.13.
  static SFRotation lookRotation(const SFVec3f &viewDir, const SFVec3f &upHint) {
    SFVec3f f = vec3::normalize(viewDir);                 // forward = -Z of camera
    SFVec3f r = vec3::cross(f, upHint);              // f x up = +X
    if (vec3::length(r) < 1e-5f) r = vec3::cross(f, SFVec3f{1,0,0}); // gimbal fallback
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
  void examineOrbit(X3DExecutionContext &ctx, X3DNode *vp, float dx, float dy) {
    const SFVec3f C = pivot(ctx, vp);
    SFVec3f P = effPos(ctx, vp);
    SFVec3f arm = vec3::sub(P, C);
    if (vec3::length(arm) < 1e-4f) return; // eye at pivot: singular, skip.
    const SFVec3f up{0,1,0};

    Quat Ryaw = axisAngleQuat(up, -dx * kRotScale);
    SFVec3f right = vec3::normalize(vec3::cross(arm, up));
    Quat R = Ryaw;
    // Skip pitch near the pole (arm ~ parallel to up).
    if (std::fabs(vec3::dot(vec3::normalize(arm), up)) < 0.999f && (dy != 0.0f)) {
      Quat Rpitch = axisAngleQuat(right, -dy * kRotScale);
      R = quatMul(Ryaw, Rpitch);
    }
    SFVec3f armNew = rotateByQuat(R, arm);
    SFVec3f Pnew = vec3::add(C, armNew);
    SFRotation Onew = lookRotation(vec3::sub(C, Pnew), up);

    commitEye(ctx, vp, Pnew, Onew); // accumulate into the offset (not the fields)
  }

  // §23.3.1: ignore the authored field when LOOKAT is unavailable. EXPLORE
  // can still pick a point of rotation and viewAll can still frame the scene.
  SFVec3f pivot(X3DExecutionContext &ctx, X3DNode *vp) const {
    const auto *nav = dynamic_cast<const NavigationInfo *>(ctx.boundNavigationInfo());
    const bool useAuthored = (offeredNavigationModes(nav) & navigationModeBit(Mode::Lookat)) != 0;
    const auto center = useAuthored ? cor(vp, ctx.geoProjection())
                                    : browserPivot_.value_or(SFVec3f{});
    return vec3::add(center, panPivot_);
  }

  // Dolly toward (amount > 0) or away from the pivot; the distance scales by
  // exp(-amount), so the eye never reaches or passes the pivot.
  void examineZoom(X3DExecutionContext &ctx, X3DNode *vp, float amount) {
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

  // Height of the view at the pivot, in viewpoint-local units: what a
  // full-screen pan moves.
  float viewSpanAtPivot(X3DExecutionContext &ctx, X3DNode *vp) const {
    if (vp->nodeTypeName() == "OrthoViewpoint") {
      const auto fov = geombounds::getField<MFFloat>(*vp, "fieldOfView", MFFloat{});
      if (fov.size() == 4 && fov[3] > fov[1]) return fov[3] - fov[1];
      return 2.0f;
    }
    float fov = geombounds::getField<float>(*vp, "fieldOfView", kPi * 0.25f);
    if (fov <= 0.0f || fov >= kPi) fov = kPi * 0.25f;
    const float d = vec3::length(vec3::sub(effPos(ctx, vp), pivot(ctx, vp)));
    return 2.0f * d * std::tan(fov * 0.5f);
  }

  // Grab-the-world pan: the eye and the pivot move together across the view.
  void examinePan(X3DExecutionContext &ctx, X3DNode *vp, float dx, float dy) {
    if (dx == 0.0f && dy == 0.0f) return;
    const SFRotation ori = effOri(ctx, vp);
    const Quat q = quatFromRotation(ori);
    const float span = viewSpanAtPivot(ctx, vp);
    const SFVec3f t = vec3::add(vec3::scale(rotateByQuat(q, SFVec3f{1, 0, 0}), -dx * span),
                                vec3::scale(rotateByQuat(q, SFVec3f{0, 1, 0}), -dy * span));
    const SFVec3f eye = vec3::add(effPos(ctx, vp), t);
    const SFVec3f pivotOffset = vec3::add(panPivot_, t);
    if (!finitePosition(eye) || !finitePosition(pivotOffset)) return;
    panPivot_ = pivotOffset;
    commitEye(ctx, vp, eye, ori);
  }

  static bool finitePosition(const SFVec3f &v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
  }

  // Gestures and held movement for the pivot-based modes.
  void examineGestures(X3DExecutionContext &ctx, X3DNode *vp, float zoom, float panX,
                       float panY, double dt, float speed) {
    // The host passes a zoom factor and pointer displacement, not travel
    // duration. Keep that mapping as long as translation is enabled.
    if (speed > 0.0f) {
      examineZoom(ctx, vp, zoom);
      examinePan(ctx, vp, panX, panY);
    }
    if (dt <= 0.0) return;
    const KeyState &ks = ctx.keyState();
    const float fwd = std::clamp((ks.isHeld(kKeyForward) ? 1.0f : 0.0f) -
                                     (ks.isHeld(kKeyBack) ? 1.0f : 0.0f) + moveF_, -1.0f, 1.0f);
    const float right = std::clamp((ks.isHeld(kKeyRight) ? 1.0f : 0.0f) -
                                       (ks.isHeld(kKeyLeft) ? 1.0f : 0.0f) + moveR_, -1.0f, 1.0f);
    const float up = std::clamp(moveU_, -1.0f, 1.0f);
    const float t = static_cast<float>(dt);
    if (fwd != 0.0f) examineZoom(ctx, vp, fwd * kKeyZoomRate * t * speed);
    // Orbit as a drag would: right turns the eye rightward around the pivot.
    if (right != 0.0f || up != 0.0f)
      examineOrbit(ctx, vp, -right * kKeyOrbitRate * t / kRotScale,
                   -up * kKeyOrbitRate * t / kRotScale);
  }

  // Pivot written as centerOfRotation in the viewpoint's own frame (SFVec3d
  // for a GeoViewpoint), as LOOKAT does; the pan pivot restarts from it.
  void writeCenterOfRotation(X3DExecutionContext &ctx, X3DNode *vp, const SFVec3f &centerLocal) {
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
  void setPointOfRotation(X3DExecutionContext &ctx, X3DNode *vp, const PointerState &ps) {
    const auto *layer = ctx.activeLayer();
    PickResult pick;
    if (ps.layerRays.empty()) {
      pick = ctx.pick(ps.ray, layer);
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
              lookRotation(toC, SFVec3f{0, 1, 0}));
  }

  // §23.4.6 viewAll: centerOfRotation becomes the centre of the scene's
  // bounding box, the view turns to it, and the eye moves along the view
  // direction until the box's bounding sphere fits the smaller view side. An
  // OrthoViewpoint keeps its distance outside the box and widens fieldOfView.
  // No collision is checked. Returns false when the scene has no bounds.
  bool frameScene(X3DExecutionContext &ctx, X3DNode *vp) {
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
    SFVec3f fwd = rotateByQuat(quatFromRotation(effOri(ctx, vp)), SFVec3f{0, 0, -1});
    // Keep the current heading; aim at the centre from straight overhead only
    // when already looking straight down.
    fwd = vec3::normalize(fwd);
    float distance;
    if (vp->nodeTypeName() == "OrthoViewpoint") {
      distance = 2.0f * radius;
      writeViewpointField(ctx, vp, "fieldOfView", std::any(MFFloat{-radius, -radius, radius, radius}));
    } else {
      float fov = geombounds::getField<float>(*vp, "fieldOfView", kPi * 0.25f);
      if (fov <= 0.0f || fov >= kPi) fov = kPi * 0.25f;
      distance = radius / std::sin(fov * 0.5f);
    }
    writeCenterOfRotation(ctx, vp, C);
    const SFRotation orientation = lookRotation(fwd, SFVec3f{0, 1, 0});
    if (geombounds::getField<bool>(*vp, "viewAll", false) &&
        (vp->nodeTypeName() == "Viewpoint" || vp->nodeTypeName() == "OrthoViewpoint"))
      writeViewpointField(ctx, vp, "orientation", std::any(orientation));
    commitEye(ctx, vp, vec3::sub(C, vec3::scale(fwd, distance)), orientation);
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
  void flyUpdate(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                 float dx, float dy, bool dragging, double dt, bool walk,
                 const SFVec3f &impulse) {
    const SFVec3f up{0,1,0};
    Quat q = quatFromRotation(effOri(ctx, vp));
    SFVec3f P = effPos(ctx, vp);
    bool changed = false;

    if (dragging && (dx != 0.0f || dy != 0.0f)) {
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
      // §25.3.11: refresh elevation-based velocity as the eye moves.
      SFVec3d authored;
      double lat, lon, elevation;
      if (geo::fromWorld(*vp, P, authored, ctx.geoProjection()) &&
          geo::toGeodetic(geo::systemOf(*vp), authored, lat, lon, elevation, ctx.geoProjection()))
        speed = static_cast<float>(std::max(0.0, elevation / 10.0)) *
                geo::fieldOf<float>(*vp, "speedFactor", 1.0f);
    }
    // Held keys plus the host's analog move, in [-1, 1] per axis; WALK has no
    // vertical travel.
    const KeyState &ks = ctx.keyState();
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
        fwd = vec3::normalize(SFVec3f{fwd.x, 0.0f, fwd.z});
        right = vec3::normalize(SFVec3f{right.x, 0.0f, right.z});
      }
      SFVec3f step = vec3::add(vec3::add(vec3::scale(fwd, f), vec3::scale(right, r)),
                               vec3::scale(upDir, u));
      const SFVec3f target = vec3::add(P, vec3::scale(step, speed));
      P = resolveMove(ctx, vp, nav, P, target, walk);
      changed = true;
    }
    if (walk && dt > 0.0) changed = followTerrain(ctx, vp, nav, P, dt) || changed;
    if (changed) commitEye(ctx, vp, P, rotationFromQuat(q));
  }

  // collision + terrain following (§23.4.2, §23.4.4)
  struct Avatar {
    float radius = 0.25f, height = 1.6f, step = 0.75f; // §23.4.4 defaults
  };
  void scaleGeoNavigation(X3DNode *vp, NavigationInfo *nav,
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
    if (geoScaled_ && (nav->getAvatarSize() != scaledAvatar_ ||
                       nav->getVisibilityLimit() != scaledVisibility_)) {
      baseAvatar_ = nav->getAvatarSize();
      baseVisibility_ = nav->getVisibilityLimit();
    }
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
  // World frame of the bound viewpoint's parent, its uniform scale and world up.
  struct Frame {
    Mat4 world;
    float scale = 1.0f;
    SFVec3f up{0, 1, 0};
  };
  static Frame frameOf(X3DExecutionContext &ctx, X3DNode *vp) {
    Frame f;
    f.world = navigationParentFrame(ctx, vp);
    f.scale = vec3::length(f.world.transformDirection(SFVec3f{1, 0, 0}));
    if (f.scale < 1e-12f) f.scale = 1.0f;
    f.up = vec3::normalize(f.world.transformDirection(SFVec3f{0, 1, 0}));
    return f;
  }
  // avatarSize is scaled by the bound viewpoint's transform hierarchy, so the
  // world-space avatar is the authored one times the frame's scale.
  static Avatar avatarOf(NavigationInfo *nav, float scale, float geoFactor) {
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
  void touch(const std::vector<X3DNode *> &groups) {
    for (X3DNode *g : groups)
      if (std::find(touched_.begin(), touched_.end(), g) == touched_.end())
        touched_.push_back(g);
  }

  // Clamp travel at the first surface touched by the avatar's radius.
  // WALK also tests the lower body above the climbable step height.
  SFVec3f resolveMove(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                      const SFVec3f &fromL, const SFVec3f &toL, bool walk) {
    const Frame f = frameOf(ctx, vp);
    const Avatar a = avatarOf(nav, f.scale, geoAvatarFactor_);
    const SFVec3f from = f.world.transformPoint(fromL);
    const SFVec3f to = f.world.transformPoint(toL);
    const SFVec3f stop = stopAtCollision(ctx, f, a, from, to, walk);
    return stop == to ? toL : f.world.inverse().transformPoint(stop);
  }

  SFVec3f stopAtCollision(X3DExecutionContext &ctx, const Frame &f, const Avatar &a,
                          const SFVec3f &from, const SFVec3f &to, bool walk) {
    const SFVec3f mv = vec3::sub(to, from);
    const float d = std::hypot(mv.x, mv.y, mv.z);
    if (!std::isfinite(d)) return from;
    if (d < 1e-7f) return to;
    const SFVec3f dir = vec3::scale(mv, 1.0f / d);
    float allowed = d;
    for (const auto &volume : avatarVolumes(f, a, from, dir, d, walk)) {
      std::vector<X3DNode *> groups;
      const auto hit = a.radius > 0.0f ? ctx.collideAvatar(volume, &groups)
                                      : ctx.collide(volume.centerPath, d, &groups);
      if (!hit.hit) continue;
      allowed = std::min(allowed, hit.distance);
      touch(groups);
    }
    if (allowed >= d) return to;
    return vec3::add(from, vec3::scale(dir, allowed));
  }

  // §7.2.2: resolve contact at the bound pose. These are resting queries
  // around the endpoint, so obstacles traversed by a jump are skipped.
  void adjustBindingDestination(X3DExecutionContext &ctx, X3DNode *vp,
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

  // Sweep ordinary changes to the bound viewpoint's authored frame, even in
  // NONE. EXAMINE gestures occur after this check and may suspend collision.
  void constrainSceneMotion(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                            bool walk) {
    const auto *layer = ctx.activeLayer();
    if (previousEye_.viewpoint != vp || previousEye_.layer != layer || ctx.viewpointJumped(layer)) {
      sceneMotionCorrection_.reset();
      havePlaceRevision_ = false;
      return;
    }
    const Mat4 authored = navigationWorldPose(ctx, vp);
    if (authored.m == previousEye_.authored.m && !sceneMotionCorrection_) return;
    const ViewpointOffset current = ctx.viewpointOffset(vp);
    const ViewpointOffset desired =
        sceneMotionCorrection_ && current.local.m == sceneMotionCorrection_->applied.local.m
            ? sceneMotionCorrection_->desired : current;
    const SFVec3f target = desired.worldEye(authored).transformPoint(SFVec3f{0, 0, 0});
    const Frame f = frameOf(ctx, vp);
    const Avatar avatar = avatarOf(nav, f.scale, geoAvatarFactor_);
    const SFVec3f stop = stopAtCollision(ctx, f, avatar, previousEye_.position, target, walk);
    havePlaceRevision_ = false;
    sceneMotionCorrection_.reset();
    ViewpointOffset applied = desired;
    if (stop != target) {
      const auto inverse = authored.tryInverse();
      if (!inverse) return;
      const auto localEye = inverse->transformPoint(stop);
      applied.continuousBind.reset();
      applied.local.m[12] = localEye.x;
      applied.local.m[13] = localEye.y;
      applied.local.m[14] = localEye.z;
      sceneMotionCorrection_ = SceneMotionCorrection{desired, applied};
    }
    if (applied.local.m != current.local.m) ctx.setViewpointOffset(vp, applied);
  }

  // `WALK`: keep the eye avatarSize[1] above the ground below it. Rising ground
  // (a step no taller than avatarSize[2] — taller ones were blocked by
  // resolveMove) lifts the eye at once; falling integrates gravity until the
  // eye is back at its height. With no ground below, the avatar hovers.
  bool followTerrain(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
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

  static auto avatarVolumes(const Frame &f, const Avatar &avatar, const SFVec3f &eye,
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

  void updateRestingContacts(double now, X3DExecutionContext &ctx, X3DNode *vp,
                             NavigationInfo *nav, bool walk) {
    const auto revision = std::make_tuple(vp, ctx.transformRevision(), ctx.sceneTopologyRevision());
    const auto &dirty = ctx.dirtyTracker();
    const bool surfaceChanged = std::ranges::any_of(dirty.changedNodes(), [&](const auto *node) {
      return (dirty.flags(node) & (DirtyBounds | DirtyActiveChild)) != 0 ||
             node == nav || node->nodeTypeName() == "Collision";
    });
    // Once in contact, recheck each tick to clear the event on departure.
    if (touched_.empty() && (!havePlaceRevision_ || revision != placeRevision_ ||
                             surfaceChanged || !colliding_.empty())) {
      const Frame frame = frameOf(ctx, vp);
      auto avatar = avatarOf(nav, frame.scale, geoAvatarFactor_);
      if (avatar.radius > 0.0f) {
        const auto eye = frame.world.transformPoint(effPos(ctx, vp));
        // World/local round trips can move the stopped eye slightly outward.
        // Keep an existing contact through that roundoff, without changing
        // the radius used to stop travel.
        if (!colliding_.empty()) {
          const float positionScale = std::max({1.0f, std::abs(eye.x), std::abs(eye.y), std::abs(eye.z)});
          avatar.radius += 8.0f * std::numeric_limits<float>::epsilon() * positionScale;
        }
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

  // §23.4.2: isActive `TRUE` + collideTime when a Collision group's collision
  // starts, isActive `FALSE` when it no longer occurs.
  void finishContacts(double now, X3DExecutionContext &ctx) {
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
  void beginLookat(double now, X3DExecutionContext &ctx, X3DNode *vp,
                   NavigationInfo *nav, const PointerState &ps) {
    // §35: LOOKAT targets an object in the navigation layer, seen through its camera.
    const auto *layer = ctx.activeLayer();
    PickResult pick;
    if (ps.layerRays.empty()) {
      pick = ctx.pick(ps.ray, layer);
    } else {
      for (const auto &bearing : ps.layerRays)
        if (bearing.layer == layer) {
          pick = ctx.pickPointerLayer(bearing);
          break;
        }
    }
    if (!pick.hit || !pick.node) { buttonWasDown_ = ps.buttonDown; return; }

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

    float fov = geombounds::getField<float>(*vp, "fieldOfView", kPi * 0.25f);
    if (fov <= 0.0f || fov >= kPi) fov = kPi * 0.25f;
    float d = radius / std::tan(fov * 0.5f);
    SFVec3f targetWorld = vec3::sub(center, vec3::scale(dir, d));

    // World -> viewpoint-local (parent) frame.
    Mat4 parentInv = navigationParentFrame(ctx, vp).inverse();
    SFVec3f targetLocal = parentInv.transformPoint(targetWorld);
    SFVec3f centerLocal = parentInv.transformPoint(center);
    // Local look dir from the target toward the center, in local frame.
    SFVec3f dirLocal = vec3::normalize(vec3::sub(centerLocal, targetLocal));
    SFVec3f upLocal = vec3::normalize(parentInv.transformDirection(SFVec3f{0,1,0}));
    SFRotation targetOri = lookRotation(dirLocal, upLocal);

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
  }

  void advanceLookat(double now, X3DExecutionContext &ctx, X3DNode *vp,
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

    if (t >= 1.0f) {
      lookat_.active = false;
      if (nav) ctx.postPhysicalEvent(nav, "transitionComplete", std::any(SFBool{true}));
    }
  }

  // First recognized transitionType wins; default `LINEAR` (§23.4.4).
  // transitionType is an open MFString vocabulary — match tokens, skip unknown.
  static bool isTeleport(NavigationInfo *nav) {
    if (!nav) return false;
    for (const std::string &tt : nav->getTransitionType()) {
      if (tt == "TELEPORT") return true;
      if (tt == "LINEAR") return false;
      if (tt == "ANIMATE") return false; // treat as `LINEAR`
    }
    return false;
  }

  // cross-tick state
  double lastNow_ = 0.0;
  NavigationInfo *geoNav_ = nullptr;
  MFFloat baseAvatar_;
  MFFloat scaledAvatar_;
  float baseVisibility_ = 0.0f;
  float scaledVisibility_ = 0.0f;
  bool geoScaled_ = false;
  float geoAvatarFactor_ = 1.0f;
  bool haveTime_ = false;
  bool dragActive_ = false;
  float lastPx_ = 0.0f, lastPy_ = 0.0f;
  bool buttonWasDown_ = false;

  // Host gestures (zoom/pan accumulate until consumed; move is held) and
  // pending viewAll / reset requests.
  float zoom_ = 0.0f, panX_ = 0.0f, panY_ = 0.0f;
  float moveF_ = 0.0f, moveR_ = 0.0f, moveU_ = 0.0f;
  bool viewAllRequested_ = false, resetRequested_ = false;
  std::optional<Mat4> offsetRequested_;
  Mat4 viewOffset_ = Mat4::identity();
  // Pan offset added to centerOfRotation for the bound viewpoint `pivotVp_`,
  // and the last seen viewAll field (a FALSE -> TRUE change frames the scene).
  SFVec3f panPivot_{0, 0, 0};
  std::optional<SFVec3f> browserPivot_; // point chosen by navigation when the field is ignored
  X3DNode *pivotVp_ = nullptr;
  const X3DNode *pivotLayer_ = nullptr;
  bool lastViewAllField_ = false;

  // Consumer mode override: when set, ignores NavigationInfo.type.
  std::optional<Mode> forcedMode_; // consumer mode override (dev mode-cycle key)

  Mode lastMode_ = Mode::None;

  // Collision (§23.4.2): groups in contact this tick and the previous tick.
  std::vector<X3DNode *> touched_;
  std::vector<X3DNode *> colliding_;
  // Scene state at the last overlap test.
  std::tuple<X3DNode *, std::uint64_t, std::uint64_t> placeRevision_{};
  bool havePlaceRevision_ = false;
  double fallSpeed_ = 0.0;

  struct PreviousEye {
    const X3DNode *viewpoint = nullptr;
    const X3DNode *layer = nullptr;
    Mat4 authored = Mat4::identity();
    SFVec3f position{0, 0, 0};
  } previousEye_;
  std::uint64_t lastLandingRevision_ = 0;
  struct SceneMotionCorrection {
    ViewpointOffset desired;
    ViewpointOffset applied;
  };
  std::optional<SceneMotionCorrection> sceneMotionCorrection_;

  struct LookatState {
    bool active = false;
    bool teleport = false;
    double t0 = 0.0;
    double duration = 1.0;
    SFVec3f start{0,0,0};
    SFVec3f endPos{0,0,0};
    SFRotation startOri{0,0,1,0};
    SFRotation endOri{0,0,1,0};
  } lookat_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NAVIGATION_SYSTEM_HPP
