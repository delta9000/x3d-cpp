// ViewpointBindSystem.hpp — bind-time offset rules
// (ISO/IEC 19775-1 §23.3.1). A post-cascade hook that, when the bound viewpoint
// changes, applies jump / retainUserOffsets (the viewpoint's or an enclosing
// ViewpointGroup's, §23.4.7) to the per-viewpoint user offset —
// never the authored fields, and animates the effective camera between viewpoints
// over the bound NavigationInfo's transitionTime, emitting transitionComplete.
// The per-node offset store persists each viewpoint's "stored relative
// transformation".
#ifndef X3D_RUNTIME_VIEWPOINT_BIND_SYSTEM_HPP
#define X3D_RUNTIME_VIEWPOINT_BIND_SYSTEM_HPP

#include "GeometryFields.hpp" // geombounds::getField
#include "HeadPose.hpp"
#include "Interpolation.hpp"  // slerpRotation
#include "Mat4.hpp"           // rotationFromMatrix
#include "ViewpointOffset.hpp"
#include "X3DExecutionContext.hpp"

#include "x3d/nodes/NavigationInfo.hpp" // NavigationTransitionTypeValues

#include <memory>
#include "CoreTypes.hpp"

namespace x3d::runtime {


class ViewpointBindSystem {
public:
  // The read already bound the first viewpoint (BindingSystem::bindDefaults),
  // so start from that state rather than treating it as a bind in the first
  // timestamp.
  void start(X3DExecutionContext &ctx) {
    lastVp_ = ctx.boundViewpoint();
    ctx.viewpointMarks().setPendingBind(BindTransition::None);
  }

  void onPostCascade(X3DExecutionContext &ctx) {
    X3DNode *cur = ctx.boundViewpoint();
    const BindTransition kind = ctx.viewpointMarks().pendingBind();
    if (cur && cur == lastVp_ && kind == BindTransition::Reselect && ctx.viewpointRetainsOffsets(cur)) {
      ctx.viewpointMarks().setPendingBind(BindTransition::None);
    } else if (cur != lastVp_ || kind == BindTransition::Reselect) {
      anim_.active = false; // a new bind supersedes any in-flight transition
      onBind(ctx, cur, kind);
      lastVp_ = cur;
      ctx.viewpointMarks().setPendingBind(BindTransition::None); // consume
    } else if (anim_.active && cur == anim_.vp) {
      if (ctx.viewpointMarks().framed(ctx.activeLayer(), ctx.tickGeneration())) anim_.active = false;
      else advance(ctx);
    }
    lastBase_ = ctx.viewerBasePose();
    lastHead_ = headTransform(ctx);
    lastCam_ = lastBase_ * lastHead_;
    haveCam_ = true;
  }

private:
  struct Anim {
    bool active = false;
    X3DNode *vp = nullptr;
    X3DNode *nav = nullptr;
    Mat4 from = Mat4::identity();
    Mat4 to = Mat4::identity();
    double t0 = 0.0, dur = 0.0;
  } anim_;

  // Bind rules keep operating on the relative camera while a host owns the
  // effective world camera. Clearing the override resumes this ordinary state.
  static Mat4 headTransform(const X3DExecutionContext &ctx) {
    const HeadPose &h = ctx.headPose();
    return Mat4::translation(h.position) * Mat4::rotation(h.orientation);
  }

  static Mat4 relativeCamera(const X3DExecutionContext &ctx) {
    return ctx.viewerBasePose() * headTransform(ctx);
  }

  // Choose the offset so the effective camera equals `targetCam` (§23.3.1):
  //   Onew = Ocur · head · currentCam⁻¹ · targetCam · head⁻¹   (all public API).
  static void driveCameraTo(X3DExecutionContext &ctx, X3DNode *vp, const Mat4 &targetCam) {
    const Mat4 Ocur = ctx.viewpointOffset(vp).local;
    const Mat4 currentCam = relativeCamera(ctx);
    const Mat4 head = headTransform(ctx);
    ViewpointOffset off;
    off.local = Ocur * head * currentCam.inverse() * targetCam * head.inverse();
    ctx.setViewpointOffset(vp, off);
  }

  void preserveCamera(X3DExecutionContext &ctx, X3DNode *vp, const Mat4 &authored) {
    if (const auto inverse = authored.tryInverse()) {
      const Mat4 head = headTransform(ctx);
      const Mat4 eye = head.m == lastHead_.m ? lastBase_ : lastCam_ * head.inverse();
      ctx.setViewpointOffset(vp, ViewpointOffset{
          *inverse * eye, ViewpointOffset::ContinuousBind{authored, eye}});
    } else {
      driveCameraTo(ctx, vp, lastCam_);
    }
  }

  // Rigid interpolation of two camera matrices: lerp position, slerp rotation.
  static Mat4 rigidLerp(const Mat4 &a, const Mat4 &b, float t) {
    const SFVec3f pa = a.transformPoint(SFVec3f{0,0,0}), pb = b.transformPoint(SFVec3f{0,0,0});
    const SFVec3f p{pa.x+(pb.x-pa.x)*t, pa.y+(pb.y-pa.y)*t, pa.z+(pb.z-pa.z)*t};
    const SFRotation r = slerpRotation(rotationFromMatrix(a), rotationFromMatrix(b), t);
    return Mat4::translation(p) * Mat4::rotation(r);
  }

  static bool isTeleport(X3DNode *nav) {
    if (!nav) return false;
    // transitionType is an open MFString vocabulary: the first recognised
    // token wins and unknown tokens are skipped (as NavigationSystem does).
    for (const auto &tt : geombounds::getField<std::vector<std::string>>(
             *nav, "transitionType", {})) {
      if (tt == "TELEPORT") return true;
      if (tt == "LINEAR" || tt == "ANIMATE") return false;
    }
    return false;
  }

  void onBind(X3DExecutionContext &ctx, X3DNode *vp, BindTransition kind) {
    if (!vp) {
      if (kind == BindTransition::PopContinuous && haveCam_) {
        auto *fallback = ctx.navigationViewpoint();
        preserveCamera(ctx, fallback, ctx.viewpointLocalPose(*fallback));
      } else if (kind == BindTransition::Pop) {
        ctx.viewpointMarks().markLanding();
        if (haveCam_ && camsDiffer(lastCam_, relativeCamera(ctx))) ctx.viewpointMarks().markJump(ctx.tickGeneration());
      }
      return;
    }
    const bool urlJump = kind == BindTransition::UrlJump;
    const bool jump = urlJump || kind == BindTransition::UrlPush || kind == BindTransition::Reselect ||
                      geombounds::getField<bool>(*vp, "jump", true);
    const bool pop = kind == BindTransition::Pop || kind == BindTransition::PopContinuous;

    // §23.3.1: a continuous bind preserves the current pose. An un-jump
    // uses the resumed viewpoint's stored offset regardless of retention.
    if (kind == BindTransition::PopContinuous || (!pop && !jump)) {
      if (haveCam_) preserveCamera(ctx, vp, ctx.boundViewpointWorldPose());
      return;
    }
    if (!pop && !ctx.viewpointRetainsOffsets(vp)) {
      ctx.setViewpointOffset(vp, ViewpointOffset{});
    }

    // 2. animate the effective camera from the old view to the target,
    //    unless `TELEPORT` / zero transitionTime / no prior view. The transition is
    //    governed by the binding viewpoint's own navigationInfo if it names one
    //    (that NavigationInfo is becoming bound), else the currently-bound one.
    const Mat4 targetCam = relativeCamera(ctx);
    SFNode niField = geombounds::getField<SFNode>(*vp, "navigationInfo", nullptr);
    X3DNode *nav = niField ? niField.get() : ctx.boundNavigationInfo();
    const double dur = nav ? geombounds::getField<double>(*nav, "transitionTime", 1.0) : 0.0;
    if (haveCam_ && dur > 0.0 && !urlJump && !isTeleport(nav) && camsDiffer(lastCam_, targetCam)) {
      anim_ = Anim{true, vp, nav, lastCam_, targetCam, ctx.now(), dur};
      driveCameraTo(ctx, vp, lastCam_); // start the animation at the old camera
    } else {
      ctx.viewpointMarks().markLanding();
      if (haveCam_ && camsDiffer(lastCam_, targetCam)) {
        ctx.viewpointMarks().markJump(ctx.tickGeneration());
        // §23.4.4: instantaneous transitions also signal completion.
        if (nav) ctx.postPhysicalEvent(nav, "transitionComplete", std::any(SFBool{true}));
      }
    }
  }

  void advance(X3DExecutionContext &ctx) {
    double t = anim_.dur > 0.0 ? (ctx.now() - anim_.t0) / anim_.dur : 1.0;
    if (t < 0.0) t = 0.0;
    if (t >= 1.0) {
      driveCameraTo(ctx, anim_.vp, anim_.to);
      anim_.active = false;
      ctx.viewpointMarks().markLanding();
      if (anim_.nav) ctx.postPhysicalEvent(anim_.nav, "transitionComplete", std::any(SFBool{true}));
    } else {
      driveCameraTo(ctx, anim_.vp, rigidLerp(anim_.from, anim_.to, static_cast<float>(t)));
    }
  }

  // Forward and up together detect every rotation, including roll.
  static bool camsDiffer(const Mat4 &a, const Mat4 &b) {
    const SFVec3f pa = a.transformPoint(SFVec3f{0,0,0}), pb = b.transformPoint(SFVec3f{0,0,0});
    const float dp = (pa.x-pb.x)*(pa.x-pb.x)+(pa.y-pb.y)*(pa.y-pb.y)+(pa.z-pb.z)*(pa.z-pb.z);
    const SFVec3f fa = a.transformDirection(SFVec3f{0,0,-1}), fb = b.transformDirection(SFVec3f{0,0,-1});
    const float df = (fa.x-fb.x)*(fa.x-fb.x)+(fa.y-fb.y)*(fa.y-fb.y)+(fa.z-fb.z)*(fa.z-fb.z);
    const SFVec3f ua = a.transformDirection(SFVec3f{0,1,0}), ub = b.transformDirection(SFVec3f{0,1,0});
    const float du = (ua.x-ub.x)*(ua.x-ub.x)+(ua.y-ub.y)*(ua.y-ub.y)+(ua.z-ub.z)*(ua.z-ub.z);
    return dp > 1e-12f || df > 1e-12f || du > 1e-12f;
  }

  X3DNode *lastVp_ = nullptr;
  Mat4 lastBase_ = Mat4::identity();
  Mat4 lastHead_ = Mat4::identity();
  Mat4 lastCam_ = Mat4::identity();
  bool haveCam_ = false;
};

/// Runs the bind rules ahead of the systems that read the viewer, so a bind,
/// and each step of a transition, reaches LOD, Billboard and the environmental
/// sensors in its own timestamp (§23.3.1: a jump's enterTime and exitTime carry
/// the bind's timestamp; §23.4.4: the transition starts at the bind).
class ViewpointBindStage final : public System {
public:
  explicit ViewpointBindStage(std::shared_ptr<ViewpointBindSystem> sys) : sys_(std::move(sys)) {}
  ~ViewpointBindStage() override { retireCallbacksBeforeDestruction(); }
  void attach(X3DNode *, X3DExecutionContext &) override {}
  void update(double, X3DExecutionContext &ctx) override { sys_->onPostCascade(ctx); }

private:
  std::shared_ptr<ViewpointBindSystem> sys_;
};

/// Production wiring: drive a ViewpointBindSystem from the per-tick post-cascade
/// hook, which settles binds that post-cascade work (Script eventsProcessed)
/// makes. Returns the stage system a caller places ahead of the viewer readers.
inline std::shared_ptr<ViewpointBindStage> attachViewpointBind(X3DExecutionContext &ctx) {
  auto sys = std::make_shared<ViewpointBindSystem>();
  sys->start(ctx);
  ctx.addPostCascadeHook([sys](X3DExecutionContext &c) { sys->onPostCascade(c); });
  return std::make_shared<ViewpointBindStage>(sys);
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_VIEWPOINT_BIND_SYSTEM_HPP
