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

#include "CoreTypes.hpp"
#include "Mat4.hpp"
#include "NavigationMode.hpp"
#include "PickSystem.hpp" // PickResult for navigation and scene picking callers
#include "ViewpointOffset.hpp"
#include "X3DSystem.hpp"

#include <any>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace x3d::runtime {

struct PointerState;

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

  void attach(X3DNode * /*node*/, X3DExecutionContext & /*ctx*/) override;
  void detach(X3DNode *node, X3DExecutionContext &) override;

  // Override the scene's NavigationInfo.type (dev affordance: the consumer's
  // mode-cycle key). std::nullopt = scene-driven (default).
  void setForcedMode(std::optional<Mode> m);
  /// The user's own factor on the scene's navigation speed, 1 by default. One
  /// that is not a positive, finite number is ignored.
  void setSpeedScale(float scale);
  /// Off lets FLY and WALK pass through geometry, and Collision nodes report
  /// no contact. WALK still stands on the ground.
  void setCollision(bool on);
  /// On turns the user about the centre of the visible scene where the
  /// viewpoint's centerOfRotation is 0 0 0, its default, which can be far from
  /// what there is to see. Off by default: §23.3.1 makes the origin the centre.
  void setOrbitScene(bool on);

  /// The mode the last update used (forced or scene-driven); None before the
  /// first update.
  Mode activeMode() const;
  /// Resolve the pending host override and live scene value for this tick.
  Mode effectiveMode(const NavigationInfo *nav) const;

  // Browser gestures (§23.2.1: the user interface is browser-defined). Each
  // accumulates until the next update consumes it.
  /// Zoom: positive moves toward the point of rotation (EXAMINE, EXPLORE,
  /// LOOKAT: the distance shrinks by exp(-amount)) or forward (FLY, WALK:
  /// amount * kZoomTravel seconds of travel at NavigationInfo.speed).
  void zoom(float amount);
  /// Pan by a normalized screen drag (x right, y up), grabbing the world:
  /// EXAMINE/EXPLORE/LOOKAT translate the eye and pivot across the view; FLY
  /// strafes and rises, WALK strafes and moves forward (dy) on the ground.
  void pan(float dx, float dy);
  /// Analog movement held until changed, each in [-1, 1], added to the arrow
  /// keys: FLY/WALK travel at speed (up is FLY only); EXAMINE/EXPLORE zoom
  /// with forward and orbit with right and up.
  void setMove(float forward, float right, float up);
  /// Analog turning held until changed, each in [-1, 1]: FLY/WALK turn the
  /// view right and up; EXAMINE/EXPLORE orbit the eye right and up around the
  /// point of rotation.
  void setLook(float right, float up);
  /// One-shot view turn in radians, right and up (WALK/FLY).
  /// Finite deltas accumulate up to +/- 2*pi per axis for the next update.
  void lookDelta(float right, float up);
  /// Frame the whole scene on the next update (§23.4.6 viewAll behaviour).
  void viewAll();
  /// Go to the object under the pointer on the next update, as a LOOKAT click
  /// does in that mode, or frame the whole scene where the pointer is on none.
  void viewObject();
  /// Turn the view to the horizon on the next update, without pitch or roll:
  /// the eye and the heading stay. Up is the bound viewpoint's local +Y.
  void levelView();
  /// Return to the bound viewpoint's authored pose on the next update: clears
  /// the user offset, the pan pivot and any LOOKAT transition (§23.2.5).
  void resetView();

  /// The user offset from the navigation viewpoint as of the last update
  /// (identity before one): what `setViewOffset` takes back.
  const Mat4 &viewOffset() const;
  /// Replace the user offset on the next update, the way a host carries the
  /// view across a reload of the same world.
  void setViewOffset(const Mat4 &local);
  void update(double now, X3DExecutionContext &ctx) override;

private:
  void updateNavigation(double now, X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav);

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
  // Held look: radians per second at full deflection.
  static constexpr float kLookRate = 2.0f;
  // Travel along the surfaces that stop the avatar: how many one move follows,
  // and the least share of what is left of it that goes on.
  static constexpr int kMaxSlides = 4;
  static constexpr float kMinSlide = 5e-3f;
  // EXPLORE Shift-click moves the eye this fraction of the way to the new pivot.
  static constexpr float kExploreApproach = 0.2f;

  float navigationSpeed(const NavigationInfo *nav) const;
  static Mat4 navigationParentFrame(X3DExecutionContext &ctx, X3DNode *vp);
  static Mat4 navigationWorldPose(X3DExecutionContext &ctx, X3DNode *vp);
  static void writeViewpointField(X3DExecutionContext &ctx, X3DNode *vp,
                                  const char *field, std::any value);
  static Mat4 poseOf(X3DNode *vp, const geo::GeoProjection &projection);
  static SFVec3f effPos(X3DExecutionContext &ctx, X3DNode *vp);
  static SFRotation effOri(X3DExecutionContext &ctx, X3DNode *vp);
  static SFVec3f cor(X3DNode *vp, const geo::GeoProjection &projection);
  static void commitEye(X3DExecutionContext &ctx, X3DNode *vp,
                        const SFVec3f &pos, const SFRotation &ori);
  static Quat axisAngleQuat(const SFVec3f &axis, float angle);
  static SFVec3f rotateByQuat(const Quat &q, const SFVec3f &v);
  static void decomposeLookRotation(const Quat &q, float &yaw, float &pitch);
  static SFVec3f levelHeading(const Quat &q);
  static SFRotation lookRotation(const SFVec3f &viewDir, const Quat &current);
  void examineOrbit(X3DExecutionContext &ctx, X3DNode *vp, float dx, float dy);
  SFVec3f pivot(X3DExecutionContext &ctx, X3DNode *vp);
  SFVec3f sceneCentre(X3DExecutionContext &ctx, X3DNode *vp);
  void examineZoom(X3DExecutionContext &ctx, X3DNode *vp, float amount);
  static std::optional<SFVec3f> hostFrame(X3DExecutionContext &ctx, X3DNode *vp,
                                         float depth, float radius);
  SFVec2f viewSpanAtPivot(X3DExecutionContext &ctx, X3DNode *vp);
  void examinePan(X3DExecutionContext &ctx, X3DNode *vp, float dx, float dy);
  static bool finitePosition(const SFVec3f &v);
  void examineGestures(X3DExecutionContext &ctx, X3DNode *vp, float zoom, float panX,
                       float panY, double dt, float speed);
  void writeCenterOfRotation(X3DExecutionContext &ctx, X3DNode *vp, const SFVec3f &centerLocal);
  void setPointOfRotation(X3DExecutionContext &ctx, X3DNode *vp, const PointerState &ps);
  bool frameScene(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav);
  void flyUpdate(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                 float dx, float dy, double dt, bool walk,
                 const SFVec3f &impulse);

  // collision + terrain following (§23.4.2, §23.4.4)
  struct Avatar {
    float radius = 0.25f, height = 1.6f, step = 0.75f; // §23.4.4 defaults
  };
  void scaleGeoNavigation(X3DNode *vp, NavigationInfo *nav,
                          X3DExecutionContext &ctx);
  // World frame of the bound viewpoint's parent, its uniform scale and world up.
  struct Frame {
    Mat4 world;
    float scale = 1.0f;
    SFVec3f up{0, 1, 0};
  };
  static Frame frameOf(X3DExecutionContext &ctx, X3DNode *vp);
  static Avatar avatarOf(NavigationInfo *nav, float scale, float geoFactor);
  void touch(const std::vector<X3DNode *> &groups);
  SFVec3f resolveMove(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                      const SFVec3f &fromL, const SFVec3f &toL, bool walk);
  SFVec3f stopAtCollision(X3DExecutionContext &ctx, const Frame &f, const Avatar &a,
                          const SFVec3f &from, const SFVec3f &to, bool walk,
                          std::optional<SFVec3f> &normal);
  void adjustBindingDestination(X3DExecutionContext &ctx, X3DNode *vp,
                                NavigationInfo *nav, bool walk);
  bool followTerrain(X3DExecutionContext &ctx, X3DNode *vp, NavigationInfo *nav,
                     SFVec3f &P, double dt);
  static auto avatarVolumes(const Frame &f, const Avatar &avatar, const SFVec3f &eye,
                            const SFVec3f &direction, float travel, bool walk)
      -> std::vector<AvatarSweep>;

  void updateRestingContacts(double now, X3DExecutionContext &ctx, X3DNode *vp,
                             NavigationInfo *nav, bool walk);
  void finishContacts(double now, X3DExecutionContext &ctx);
  bool beginLookat(double now, X3DExecutionContext &ctx, X3DNode *vp,
                   NavigationInfo *nav, const PointerState &ps);
  void advanceLookat(double now, X3DExecutionContext &ctx, X3DNode *vp,
                     NavigationInfo *nav);
  static bool isTeleport(NavigationInfo *nav);

  // cross-tick state
  double lastNow_ = 0.0; // the viewer's time, as is LookatState::t0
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
  float lookR_ = 0.0f, lookU_ = 0.0f;
  float lookDeltaR_ = 0.0f, lookDeltaU_ = 0.0f;
  bool viewAllRequested_ = false, resetRequested_ = false;
  bool viewObjectRequested_ = false, levelRequested_ = false;
  float speedScale_ = 1.0f;
  bool collision_ = true;
  bool orbitScene_ = false;
  std::optional<Mat4> offsetRequested_;
  Mat4 viewOffset_ = Mat4::identity();
  // Pan offset added to centerOfRotation for the bound viewpoint `pivotVp_`,
  // and the last seen viewAll field (a FALSE -> TRUE change frames the scene).
  SFVec3f panPivot_{0, 0, 0};
  std::optional<SFVec3f> browserPivot_; // point chosen by navigation when the field is ignored
  // Centre of the scene for setOrbitScene, held from the first movement to the
  // last of a gesture, so an animated scene does not swing the view.
  std::optional<SFVec3f> sceneCentre_;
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
  // Whether the scene holds a Collision node, as of the scene topology
  // revision and node count in collisionCensus_. Adding or removing scene
  // nodes, dynamically attached children included, changes one of the two.
  std::optional<std::pair<std::uint64_t, std::size_t>> collisionCensus_;
  bool sceneHasCollision_ = false;
  bool sceneHasCollision(const X3DExecutionContext &ctx);
  double fallSpeed_ = 0.0;

  struct PreviousEye {
    const X3DNode *viewpoint = nullptr;
    const X3DNode *layer = nullptr;
    Mat4 authored = Mat4::identity();
    SFVec3f position{0, 0, 0};
  } previousEye_;
  std::uint64_t lastLandingRevision_ = 0;

  struct LookatState {
    bool active = false;
    bool teleport = false;
    double t0 = 0.0;
    double duration = 1.0;
    SFVec3f start{0,0,0};
    SFVec3f endPos{0,0,0};
    SFRotation startOri{0,0,1,0};
    SFRotation endOri{0,0,1,0};
    // OrthoViewpoint.fieldOfView on the way; empty for other viewpoints.
    MFFloat startExtents, endExtents;
  } lookat_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NAVIGATION_SYSTEM_HPP
