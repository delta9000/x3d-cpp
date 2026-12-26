// HAnimPose (X3D 4.1 §26.3.5): poses in an HAnimHumanoid's `children` or
// `poses` field set the humanoid's skeleton joints to the pose's joint values.
//
//   commencePose TRUE      starts a transition now.
//   set_startTime t        starts a transition at t (now when t has passed).
//   transitionDuration d   a transition blends from the joints' values at its
//                          start to the pose over d seconds (0: at once);
//                          isActive is TRUE while it runs.
//   set_fraction f         blends from the joints' values when the first
//                          fraction arrived to the pose (0 none, 1 full).
//   resetAllJoints TRUE    every skeleton joint back to the binding pose
//                          (translation 0, rotation and scaleOrientation
//                          identity, scale 1).
//   enabled FALSE          inputs are ignored and a running transition stops.
//   loa                    -1 applies every pose joint; otherwise only joints
//                          whose standard name's level of articulation is at
//                          most loa.
//
// A pose joint (anywhere in the pose's joint tree) drives the skeleton joint
// with the same name (§26.2.1); a name used by two skeleton joints matches
// neither. Each pose joint sets translation, rotation and scale. Starting a
// pose stops any other pose of the same humanoid.
#ifndef X3D_RUNTIME_HANIM_POSE_SYSTEM_HPP
#define X3D_RUNTIME_HANIM_POSE_SYSTEM_HPP

#include "FieldRead.hpp"
#include "HAnimMotionSystem.hpp"
#include "HAnimNames.hpp"
#include "Interpolation.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimPose.hpp"

#include <algorithm>
#include <any>
#include <cstdint>
#include <limits>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::hanim {

using nodes::HAnimHumanoid;
using nodes::HAnimJoint;
using nodes::HAnimPose;
using nodes::X3DNode;

class HAnimPoseSystem : public System {
public:
  /// One skeleton joint a pose drives and the values it sets.
  struct Target {
    HAnimJoint *joint = nullptr;
    SFVec3f translation{0, 0, 0};
    SFRotation rotation{0, 0, 1, 0};
    SFVec3f scale{1, 1, 1};
  };

  /// The skeleton joints `pose` drives on `humanoid`, with the pose's values,
  /// filtered by the pose's loa.
  static std::vector<Target> targets(HAnimHumanoid &humanoid, const HAnimPose &pose) {
    const auto joints = HAnimMotionSystem::jointsByName(humanoid);
    const int loa = pose.getLoa();
    std::vector<Target> out;
    std::unordered_set<const X3DNode *> seen;
    auto visit = [&](auto &self, const X3DNode *node) -> void {
      const auto *joint = dynamic_cast<const HAnimJoint *>(node);
      if (!joint || !seen.insert(node).second) return;
      const auto it = joints.find(joint->getName());
      if (it != joints.end() && it->second && it->second != joint &&
          withinLoa(joint->getName(), loa, humanoid.getName()))
        out.push_back({it->second, joint->getTranslation(), joint->getRotation(),
                       joint->getScale()});
      for (const auto &child : joint->getChildren()) self(self, child.get());
    };
    for (const auto &child : pose.getChildren()) visit(visit, child.get());
    return out;
  }

  /// Whether a joint named `name` in the humanoid named `humanoid` belongs to
  /// level of articulation `loa` (-1: every joint; a non-standard name only
  /// then).
  static bool withinLoa(std::string_view name, int loa, std::string_view humanoid = {}) {
    if (loa < 0) return true;
    const auto *entry = findStandardName(standardJointNames(), name, humanoid);
    return entry && entry->loa <= loa;
  }

  /// `from` blended toward `to` by `t` in [0, 1] (rotation by slerp).
  static Target blend(const Target &from, const Target &to, float t) {
    return {to.joint, lerpVec3(from.translation, to.translation, t),
            slerpRotation(from.rotation, to.rotation, t), lerpVec3(from.scale, to.scale, t)};
  }

private:
  struct Pose {
    HAnimHumanoid *humanoid = nullptr;
    HAnimPose *pose = nullptr;
    double startAt = std::numeric_limits<double>::infinity(); // scheduled start
    bool active = false;
    double start = 0;
    std::vector<Target> from, to;       // the running transition
    std::vector<Target> fractionBase;   // set_fraction's starting values
    bool hasFractionBase = false;
    std::uint64_t tick = 0; // a tick's cascade may re-evaluate systems
  };
  std::vector<Pose> poses_;
  std::unordered_map<HAnimHumanoid *, std::vector<std::shared_ptr<X3DNode>>> lists_;
  bool watchingEnabled_ = false;

  static Target current(HAnimJoint *joint) {
    return {joint, joint->getTranslation(), joint->getRotation(), joint->getScale()};
  }
  static void post(X3DExecutionContext &ctx, const Target &t) {
    ctx.postPhysicalEvent(t.joint, "translation", std::any(t.translation));
    ctx.postPhysicalEvent(t.joint, "rotation", std::any(t.rotation));
    ctx.postPhysicalEvent(t.joint, "scale", std::any(t.scale));
  }
  Pose *find(HAnimPose *pose) {
    auto it = std::find_if(poses_.begin(), poses_.end(),
                           [pose](const Pose &p) { return p.pose == pose; });
    return it == poses_.end() ? nullptr : &*it;
  }
  static void stop(Pose &p, X3DExecutionContext &ctx) {
    if (!p.active) return;
    p.active = false;
    ctx.postPhysicalEvent(p.pose, "isActive", std::any(SFBool{false}));
  }
  // Stop and forget the other poses of `p`'s humanoid.
  void supersede(const Pose &p, X3DExecutionContext &ctx) {
    for (Pose &other : poses_) {
      if (other.humanoid != p.humanoid || other.pose == p.pose) continue;
      stop(other, ctx);
      other.startAt = std::numeric_limits<double>::infinity();
      other.hasFractionBase = false;
    }
  }
  void begin(Pose &p, double now, X3DExecutionContext &ctx) {
    supersede(p, ctx);
    p.startAt = std::numeric_limits<double>::infinity();
    p.hasFractionBase = false;
    p.to = targets(*p.humanoid, *p.pose);
    p.from.clear();
    for (const Target &t : p.to) p.from.push_back(current(t.joint));
    p.start = now;
    if (!p.active) {
      p.active = true;
      // An instantaneous pose has one completion event in this timestamp.
      if (p.pose->getTransitionDuration() > 0)
        ctx.postPhysicalEvent(p.pose, "isActive", std::any(SFBool{true}));
    }
    advance(p, now, ctx);
  }
  void advance(Pose &p, double now, X3DExecutionContext &ctx) {
    const double duration = p.pose->getTransitionDuration();
    const float t = duration > 0 ? static_cast<float>(std::clamp((now - p.start) / duration, 0.0, 1.0))
                                 : 1.0f;
    for (std::size_t i = 0; i < p.to.size(); ++i) post(ctx, blend(p.from[i], p.to[i], t));
    if (t >= 1.0f) stop(p, ctx);
  }
  void fraction(Pose &p, float f, X3DExecutionContext &ctx) {
    supersede(p, ctx);
    stop(p, ctx);
    p.startAt = std::numeric_limits<double>::infinity();
    p.to = targets(*p.humanoid, *p.pose);
    if (!p.hasFractionBase) {
      p.fractionBase.clear();
      for (const Target &t : p.to) p.fractionBase.push_back(current(t.joint));
      p.hasFractionBase = true;
    }
    const float t = std::clamp(f, 0.0f, 1.0f);
    for (const Target &to : p.to) {
      auto base = std::find_if(p.fractionBase.begin(), p.fractionBase.end(),
                               [&](const Target &b) { return b.joint == to.joint; });
      post(ctx, blend(base == p.fractionBase.end() ? current(to.joint) : *base, to, t));
    }
  }
  void reset(Pose &p, X3DExecutionContext &ctx) {
    for (Pose &other : poses_)
      if (other.humanoid == p.humanoid) {
        stop(other, ctx);
        other.startAt = std::numeric_limits<double>::infinity();
        other.hasFractionBase = false;
      }
    std::vector<HAnimJoint *> joints;
    HAnimMotionSystem::forEachSkeletonJoint(*p.humanoid,
                                            [&](HAnimJoint *j) { joints.push_back(j); });
    for (HAnimJoint *joint : joints) {
      post(ctx, Target{joint});
      ctx.postPhysicalEvent(joint, "scaleOrientation", std::any(SFRotation{0, 0, 1, 0}));
    }
  }

  void wire(HAnimPose *pose, X3DExecutionContext &ctx) {
    pose->setOnCommencePoseHandler(ctx.guardCallback(*this, [this, pose, &ctx](const SFBool &v) {
      Pose *p = find(pose);
      if (v && p && pose->getEnabled()) begin(*p, ctx.now(), ctx);
    }));
    pose->setOnSet_startTimeHandler(ctx.guardCallback(*this, [this, pose, &ctx](const SFTime &t) {
      Pose *p = find(pose);
      if (!p || !pose->getEnabled()) return;
      if (t <= ctx.now()) begin(*p, ctx.now(), ctx);
      else p->startAt = t;
    }));
    pose->setOnSet_fractionHandler(ctx.guardCallback(*this, [this, pose, &ctx](const SFFloat &f) {
      Pose *p = find(pose);
      if (p && pose->getEnabled()) fraction(*p, f, ctx);
    }));
    pose->setOnResetAllJointsHandler(ctx.guardCallback(*this, [this, pose, &ctx](const SFBool &v) {
      Pose *p = find(pose);
      if (v && p && pose->getEnabled()) reset(*p, ctx);
    }));
  }
  static void unwire(HAnimPose *pose) {
    pose->setOnCommencePoseHandler({});
    pose->setOnSet_startTimeHandler({});
    pose->setOnSet_fractionHandler({});
    pose->setOnResetAllJointsHandler({});
  }

  // The draft types both `children` and `poses` [HAnimPose].
  static std::vector<std::shared_ptr<X3DNode>> listed(const HAnimHumanoid &humanoid) {
    auto nodes = humanoid.getChildren();
    const auto &poses = humanoid.getPoses();
    nodes.insert(nodes.end(), poses.begin(), poses.end());
    return nodes;
  }
  static bool unchanged(const HAnimHumanoid &humanoid,
                        const std::vector<std::shared_ptr<X3DNode>> &list) {
    const auto &children = humanoid.getChildren();
    const auto &poses = humanoid.getPoses();
    return list.size() == children.size() + poses.size() &&
           std::equal(children.begin(), children.end(), list.begin()) &&
           std::equal(poses.begin(), poses.end(),
                      list.begin() + static_cast<std::ptrdiff_t>(children.size()));
  }

  // Bring the poses of `humanoid` in line with its lists: keep the state of
  // poses still listed, add new ones, drop (and unwire) the rest.
  void sync(HAnimHumanoid *humanoid, X3DExecutionContext &ctx) {
    auto nodes = listed(*humanoid);
    std::vector<Pose> kept;
    for (const auto &child : nodes) {
      auto *pose = dynamic_cast<HAnimPose *>(child.get());
      if (!pose || std::ranges::any_of(kept, [pose](const Pose &p) { return p.pose == pose; }))
        continue;
      auto it = std::find_if(poses_.begin(), poses_.end(), [&](const Pose &p) {
        return p.humanoid == humanoid && p.pose == pose;
      });
      if (it != poses_.end()) {
        kept.push_back(std::move(*it));
        poses_.erase(it);
        continue;
      }
      Pose p;
      p.humanoid = humanoid;
      p.pose = pose;
      kept.push_back(std::move(p));
      wire(pose, ctx);
    }
    for (Pose &p : poses_)
      if (p.humanoid == humanoid) unwire(p.pose);
    std::erase_if(poses_, [humanoid](const Pose &p) { return p.humanoid == humanoid; });
    for (Pose &p : kept) poses_.push_back(std::move(p));
    lists_[humanoid] = std::move(nodes);
  }

public:
  ~HAnimPoseSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *humanoid = dynamic_cast<HAnimHumanoid *>(node);
    if (!humanoid) return;
    if (!watchingEnabled_) {
      // enabled FALSE stops a running or scheduled transition at once.
      ctx.addFieldWriteListener(ctx.guardCallback(*this, [this, &ctx](const FieldAddress &a) {
        if (a.field != "enabled") return;
        auto *pose = dynamic_cast<HAnimPose *>(a.node);
        Pose *p = pose ? find(pose) : nullptr;
        if (!p || pose->getEnabled()) return;
        stop(*p, ctx);
        p->startAt = std::numeric_limits<double>::infinity();
      }));
      watchingEnabled_ = true;
    }
    sync(humanoid, ctx);
  }
  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *pose = dynamic_cast<HAnimPose *>(node)) {
      unwire(pose);
      std::erase_if(poses_, [pose](const Pose &p) { return p.pose == pose; });
      return;
    }
    auto *humanoid = dynamic_cast<HAnimHumanoid *>(node);
    if (!humanoid) return;
    for (Pose &p : poses_)
      if (p.humanoid == humanoid) unwire(p.pose);
    std::erase_if(poses_, [humanoid](const Pose &p) { return p.humanoid == humanoid; });
    lists_.erase(humanoid);
  }
  void update(double now, X3DExecutionContext &ctx) override {
    for (auto &[humanoid, list] : lists_)
      if (!unchanged(*humanoid, list)) sync(humanoid, ctx);
    for (Pose &p : poses_) {
      if (p.tick == ctx.tickGeneration()) continue;
      p.tick = ctx.tickGeneration();
      if (!p.pose->getEnabled()) {
        stop(p, ctx);
        p.startAt = std::numeric_limits<double>::infinity();
        continue;
      }
      if (p.startAt <= now) begin(p, now, ctx);
      else if (p.active) advance(p, now, ctx);
    }
  }
};

} // namespace x3d::runtime::hanim

#endif
