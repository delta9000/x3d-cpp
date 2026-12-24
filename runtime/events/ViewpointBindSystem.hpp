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
#include "Interpolation.hpp"  // slerpRotation
#include "Layering.hpp"       // LayerIndex
#include "Mat4.hpp"           // rotationFromMatrix
#include "ViewpointOffset.hpp"
#include "X3DExecutionContext.hpp"

#include "x3d/nodes/NavigationInfo.hpp" // NavigationTransitionTypeValues

#include <algorithm>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


class ViewpointBindSystem {
public:
  // The read already bound each layer's first viewpoint
  // (BindingSystem::bindDefaults), so start from that state rather than
  // treating it as a bind in the first timestamp.
  void start(X3DExecutionContext &ctx) {
    for (const X3DNode *layer : layersOf(ctx)) views_[layer].viewpoint = ctx.boundViewpoint(layer);
    (void)ctx.viewpointMarks().takePendingBinds();
  }

  // §35.2.3: each layer has its own stack, viewer and transitions. A change of
  // LayerSet.activeLayer moves navigation to another layer; it binds nothing.
  void onPostCascade(X3DExecutionContext &ctx) {
    const auto layers = layersOf(ctx);
    const auto pending = ctx.viewpointMarks().takePendingBinds();
    if (views_.size() > layers.size())
      std::erase_if(views_, [&](const auto &entry) {
        return std::find(layers.begin(), layers.end(), entry.first) == layers.end();
      });
    for (const X3DNode *layer : layers) {
      const auto found = pending.find(layer);
      update(ctx, layer, views_[layer], found == pending.end() ? BindTransition::None : found->second);
    }
  }

private:
  // A running transition. The end is the viewpoint's own offset, so the view
  // arrives where the viewpoint is by then, and keeps nothing of the way.
  struct Transition {
    Mat4 from;          // the world eye at the bind
    ViewpointOffset to; // the offset the bind rules gave the viewpoint
    NodeId navigation;  // the NavigationInfo that hears of the end, if any
    double start = 0.0, duration = 0.0;
  };
  // Poses exclude head tracking and a host's world pose: those stay live over
  // whatever the bind rules do to the eye beneath them.
  struct View {
    X3DNode *viewpoint = nullptr;
    std::optional<Mat4> eye; // the world eye after the last pass
    std::optional<Transition> transition;
  };
  std::unordered_map<const X3DNode *, View> views_;

  static std::vector<const X3DNode *> layersOf(const X3DExecutionContext &ctx) {
    const auto &index = ctx.layerIndex();
    return index.layerSet() ? index.layers() : std::vector<const X3DNode *>{nullptr};
  }

  static void update(X3DExecutionContext &ctx, const X3DNode *layer, View &view, BindTransition kind) {
    X3DNode *cur = ctx.boundViewpoint(layer);
    // Unbinding and binding a viewpoint in one timestamp binds it anew.
    const bool rebound = cur && (kind == BindTransition::Push || kind == BindTransition::UrlPush ||
                                 kind == BindTransition::UrlJump);
    if (cur && cur == view.viewpoint && kind == BindTransition::Reselect && ctx.viewpointRetainsOffsets(cur)) {
      // The view stays where the user took it.
    } else if (cur != view.viewpoint || kind == BindTransition::Reselect || rebound) {
      view.transition.reset(); // a new bind supersedes any in-flight transition
      onBind(ctx, layer, view, cur, kind);
      view.viewpoint = cur;
    } else if (view.transition) {
      if (ctx.viewpointMarks().framed(layer, ctx.tickGeneration())) view.transition.reset();
      else advance(ctx, layer, view);
    }
    view.eye = ctx.viewerBasePose(layer);
  }

  // Leave the eye where it was, relative to a newly bound viewpoint.
  static void preserveEye(X3DExecutionContext &ctx, X3DNode *vp, const Mat4 &authored, const Mat4 &eye) {
    if (const auto inverse = authored.tryInverse())
      ctx.setViewpointOffset(vp, ViewpointOffset{*inverse * eye, ViewpointOffset::ContinuousBind{authored, eye}});
  }

  // Rigid interpolation of two camera matrices: lerp position, slerp rotation.
  static Mat4 rigidLerp(const Mat4 &a, const Mat4 &b, float t) {
    const SFVec3f pa = a.transformPoint(SFVec3f{0,0,0}), pb = b.transformPoint(SFVec3f{0,0,0});
    const SFVec3f p{pa.x+(pb.x-pa.x)*t, pa.y+(pb.y-pa.y)*t, pa.z+(pb.z-pa.z)*t};
    const SFRotation r = slerpRotation(rotationFromMatrix(a), rotationFromMatrix(b), t);
    return Mat4::translation(p) * Mat4::rotation(r);
  }

  // A transition is the viewer's motion, so it goes on in a held scene.
  static double viewerNow(const X3DExecutionContext &ctx) { return ctx.now() + ctx.viewerLead(); }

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

  static void land(X3DExecutionContext &ctx, const X3DNode *layer) {
    if (layer == ctx.activeLayer()) ctx.viewpointMarks().markLanding();
  }

  static void onBind(X3DExecutionContext &ctx, const X3DNode *layer, View &view, X3DNode *vp,
                     BindTransition kind) {
    const auto moved = [&] { return view.eye && camsDiffer(*view.eye, ctx.viewerBasePose(layer)); };
    if (!vp) {
      if (kind == BindTransition::PopContinuous && view.eye) {
        auto *fallback = ctx.navigationViewpoint(layer);
        preserveEye(ctx, fallback, ctx.viewpointLocalPose(*fallback), *view.eye);
      } else if (kind == BindTransition::Pop) {
        land(ctx, layer);
        if (moved()) ctx.viewpointMarks().markJump(layer, ctx.tickGeneration());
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
      if (view.eye) preserveEye(ctx, vp, ctx.boundViewpointWorldPose(layer), *view.eye);
      return;
    }
    if (!pop && !ctx.viewpointRetainsOffsets(vp)) {
      ctx.setViewpointOffset(vp, ViewpointOffset{});
    }

    // 2. animate the eye from the old view to the target,
    //    unless `TELEPORT` / zero transitionTime / no prior view. The transition is
    //    governed by the binding viewpoint's own navigationInfo if it names one
    //    (that NavigationInfo is becoming bound), else the currently-bound one.
    SFNode niField = geombounds::getField<SFNode>(*vp, "navigationInfo", nullptr);
    X3DNode *nav = niField ? niField.get() : ctx.boundNavigationInfo(layer);
    const double dur = nav ? geombounds::getField<double>(*nav, "transitionTime", 1.0) : 0.0;
    if (dur > 0.0 && !urlJump && !isTeleport(nav) && moved()) {
      view.transition = Transition{*view.eye, ctx.viewpointOffset(vp), ctx.idOf(nav), viewerNow(ctx), dur};
      advance(ctx, layer, view); // start the animation at the old eye
    } else {
      land(ctx, layer);
      if (moved()) {
        ctx.viewpointMarks().markJump(layer, ctx.tickGeneration());
        // §23.4.4: instantaneous transitions also signal completion.
        if (nav) ctx.postPhysicalEvent(nav, "transitionComplete", std::any(SFBool{true}));
      }
    }
  }

  static void advance(X3DExecutionContext &ctx, const X3DNode *layer, View &view) {
    const Transition &way = *view.transition;
    X3DNode *vp = ctx.boundViewpoint(layer);
    const double t = std::max(0.0, (viewerNow(ctx) - way.start) / way.duration);
    if (t < 1.0) {
      const Mat4 authored = ctx.boundViewpointWorldPose(layer);
      if (const auto inverse = authored.tryInverse()) {
        const Mat4 eye = rigidLerp(way.from, way.to.worldEye(authored), static_cast<float>(t));
        ctx.setViewpointOffset(vp, ViewpointOffset{*inverse * eye});
      }
      return;
    }
    ctx.setViewpointOffset(vp, way.to);
    land(ctx, layer);
    if (X3DNode *nav = ctx.nodeById(way.navigation))
      ctx.postPhysicalEvent(nav, "transitionComplete", std::any(SFBool{true}));
    view.transition.reset();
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
