// §37 rigid joints: build each joint's backend constraint, track run-time field
// changes, apply the forces the engine does not model (SliderJoint.sliderForce,
// MotorJoint torques) and compute the joints' output fields from body poses.
// See docs/wiki/reference/subsystems/physics.md.
#ifndef X3D_RUNTIME_PHYSICS_JOINT_DRIVER_HPP
#define X3D_RUNTIME_PHYSICS_JOINT_DRIVER_HPP

#include "PhysicsBackend.hpp"

#include "X3DExecutionContext.hpp"

#include "x3d/nodes/BallJoint.hpp"
#include "x3d/nodes/DoubleAxisHingeJoint.hpp"
#include "x3d/nodes/MotorJoint.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/SingleAxisHingeJoint.hpp"
#include "x3d/nodes/SliderJoint.hpp"
#include "x3d/nodes/UniversalJoint.hpp"
#include "x3d/nodes/X3DRigidJointNode.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <iostream>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

namespace joint_math {


/** Unit quaternion (x, y, z, w). */
struct Q {
  double x = 0, y = 0, z = 0, w = 1;
};
struct V {
  double x = 0, y = 0, z = 0;
};

inline V v(const SFVec3f &a) { return V{a.x, a.y, a.z}; }
inline SFVec3f sf(const V &a) {
  return SFVec3f{static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(a.z)};
}
inline V add(V a, V b) { return V{a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V sub(V a, V b) { return V{a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V scale(V a, double s) { return V{a.x * s, a.y * s, a.z * s}; }
inline double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double len(V a) { return std::sqrt(dot(a, a)); }
/** The unit vector along `a`, or the zero vector when `a` is (near) zero. */
inline V unit(V a) {
  const double l = len(a);
  return l < 1e-9 ? V{} : scale(a, 1.0 / l);
}

inline Q mul(const Q &a, const Q &b) {
  return Q{a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
           a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
           a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
           a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Q conj(const Q &q) { return Q{-q.x, -q.y, -q.z, q.w}; }
inline Q fromAxisAngle(V axis, double angle) {
  const V a = unit(axis);
  if (len(a) == 0.0) return Q{};
  const double s = std::sin(angle * 0.5);
  return Q{a.x * s, a.y * s, a.z * s, std::cos(angle * 0.5)};
}
inline Q fromRotation(const SFRotation &r) { return fromAxisAngle(V{r.x, r.y, r.z}, r.angle); }
inline V rotate(const Q &q, V p) {
  const Q r = mul(mul(q, Q{p.x, p.y, p.z, 0.0}), conj(q));
  return V{r.x, r.y, r.z};
}

/** The angle of `q`'s twist about unit `axis`, in (-pi, pi]. 0 for a zero axis. */
inline double twistAngle(const Q &q, V axis) {
  const V a = unit(axis);
  if (len(a) == 0.0) return 0.0;
  const double p = q.x * a.x + q.y * a.y + q.z * a.z;
  double ang = 2.0 * std::atan2(p, q.w);
  constexpr double kPi = 3.14159265358979323846;
  if (ang > kPi) ang -= 2.0 * kPi;
  if (ang <= -kPi) ang += 2.0 * kPi;
  return ang;
}

/** A rigid pose: position, orientation, linear and angular velocity. */
struct Pose {
  V p;
  Q q;
  V lin, ang;
};

} // namespace joint_math

/** Drives the joints of every RigidBodyCollection a PhysicsSystem enrols. */
class JointDriver {
public:
  using HandleMap = std::unordered_map<const x3d::nodes::RigidBody *, BodyHandle>;

  explicit JointDriver(PhysicsBackend &backend) : backend_(backend) {}

  /** Build a record (and its backend constraint) for each joint of `collection`. */
  void attach(const x3d::nodes::RigidBodyCollection &collection, WorldHandle world,
              const HandleMap &handles) {
    handles_[world] = handles;
    for (const auto &jointNode : collection.getJoints()) {
      auto *joint = dynamic_cast<x3d::nodes::X3DRigidJointNode *>(jointNode.get());
      if (!joint) continue;
      const std::string &kind = joint->nodeTypeName();
      if (kind != "BallJoint" && kind != "SingleAxisHingeJoint" && kind != "SliderJoint" &&
          kind != "UniversalJoint" && kind != "DoubleAxisHingeJoint" && kind != "MotorJoint") {
        std::cerr << "[PhysicsSystem] unsupported joint type '" << kind << "'; skipping\n";
        continue;
      }
      Rec rec;
      rec.node = joint;
      rec.kind = kind;
      rec.world = world;
      rec.collection = &collection;
      if (!resolve(rec)) {
        std::cerr << "[PhysicsSystem] joint has no resolvable body; skipping\n";
        continue;
      }
      // The initial pose is the authored one: nothing has stepped yet.
      rec.pose1 = authoredPose(rec.node->getBody1(), rec.h1);
      rec.pose2 = authoredPose(rec.node->getBody2(), rec.h2);
      captureFrame(rec);
      if (rec.kind != "MotorJoint") { // MotorJoint: torques only, no engine constraint
        rec.desc = describe(rec);
        rec.constraint = backend_.addConstraint(world, rec.desc);
      }
      recs_.push_back(std::move(rec));
    }
  }

  /** Forget every joint of `world`. */
  void detachWorld(WorldHandle world) {
    recs_.erase(std::remove_if(recs_.begin(), recs_.end(),
                               [&](const Rec &r) { return r.world == world; }),
                recs_.end());
    handles_.erase(world);
  }

  /** Apply run-time joint field changes to the backend constraints. */
  void syncParameters() {
    for (Rec &rec : recs_) {
      const BodyHandle oldH1 = rec.h1, oldH2 = rec.h2;
      if (!resolve(rec)) continue; // a body went away: keep the last constraint
      const bool bodiesChanged = rec.h1 != oldH1 || rec.h2 != oldH2;
      if (rec.kind == "MotorJoint") {
        if (bodiesChanged) captureFrame(rec);
        continue;
      }
      ConstraintDesc desc = describe(rec);
      if (!bodiesChanged && desc == rec.desc) continue;
      const bool frameChanged = bodiesChanged || desc.anchor != rec.desc.anchor ||
                                desc.axis != rec.desc.axis || desc.axis2 != rec.desc.axis2;
      if (!frameChanged && backend_.updateConstraint(rec.world, rec.constraint, desc)) {
        rec.desc = desc;
        continue;
      }
      // An anchor, axis or body change rebuilds the constraint, and angles and
      // separations are measured from the bodies' current pose from then on.
      const joint_math::Pose old1 = rec.pose1, old2 = rec.pose2;
      captureCurrentPoses(rec);
      desc = describe(rec); // the slider's anchor follows body1 to where it is now
      if (backend_.replaceConstraint(rec.world, rec.constraint, desc)) {
        rec.desc = desc;
        captureFrame(rec);
      } else {
        rec.pose1 = old1;
        rec.pose2 = old2;
      }
    }
  }

  /** Apply SliderJoint.sliderForce and MotorJoint torques for one substep. */
  void applyForces() {
    using joint_math::V;
    using joint_math::add;
    using joint_math::len;
    using joint_math::rotate;
    using joint_math::scale;
    for (const Rec &rec : recs_) {
      if (auto *sj = dynamic_cast<x3d::nodes::SliderJoint *>(rec.node)) {
        const float f = sj->getSliderForce();
        if (f == 0.0f) continue;
        // +F pushes body2 away from body1 along the axis carried by body1.
        const V axis = rotate(currentQ(rec.h1, rec.world), rec.axisL1);
        push(rec.world, rec.h2, scale(axis, f), V{});
        push(rec.world, rec.h1, scale(axis, -f), V{});
      } else if (auto *mj = dynamic_cast<x3d::nodes::MotorJoint *>(rec.node)) {
        const int n = std::clamp(mj->getEnabledAxes(), 0, 3);
        const float torques[3] = {mj->getAxis1Torque(), mj->getAxis2Torque(),
                                  mj->getAxis3Torque()};
        V tau;
        for (int i = 0; i < n; ++i) {
          if (torques[i] == 0.0f) continue;
          tau = add(tau, scale(motorAxisWorld(rec, i), torques[i]));
        }
        if (len(tau) == 0.0) continue;
        push(rec.world, rec.h1, V{}, tau);
        push(rec.world, rec.h2, V{}, scale(tau, -1.0));
      }
    }
  }

  /** Post each joint's requested output fields that changed. */
  void postOutputs(X3DExecutionContext &ctx) {
    using joint_math::Pose;
    using joint_math::Q;
    using joint_math::V;
    using joint_math::add;
    using joint_math::conj;
    using joint_math::dot;
    using joint_math::fromAxisAngle;
    using joint_math::mul;
    using joint_math::rotate;
    using joint_math::sub;
    using joint_math::twistAngle;
    for (Rec &rec : recs_) {
      if (!wantsAny(rec)) continue;
      const Pose b1 = currentPose(rec.h1, rec.world);
      const Pose b2 = currentPose(rec.h2, rec.world);
      const V relAng = sub(b1.ang, b2.ang);
      // Body1's rotation relative to body2 since the joint's frame was taken,
      // in body2's frame at that moment.
      const Q d = mul(mul(mul(conj(b2.q), b1.q), conj(rec.pose1.q)), rec.pose2.q);
      // §37.4.1 / §37.2.5.1: where the anchor riding each body now lies, in
      // that body's local frame of reference, which its initial pose defines.
      // At rest this is the anchor's body-local coordinates; a separation
      // shows as the two values diverging from them.
      auto anchors = [&] {
        const V world1 = add(b1.p, rotate(b1.q, rec.anchorL1));
        const V world2 = add(b2.p, rotate(b2.q, rec.anchorL2));
        emitVec(ctx, rec, "body1AnchorPoint", rotate(conj(rec.pose1.q), sub(world1, rec.pose1.p)));
        emitVec(ctx, rec, "body2AnchorPoint", rotate(conj(rec.pose2.q), sub(world2, rec.pose2.p)));
      };
      if (rec.kind == "BallJoint") {
        anchors();
      } else if (rec.kind == "SingleAxisHingeJoint") {
        anchors();
        const V axisNow = rotate(b2.q, rec.axisL2);
        emitFloat(ctx, rec, "angle", twistAngle(d, rec.axisL2));
        emitFloat(ctx, rec, "angleRate", dot(relAng, axisNow));
      } else if (rec.kind == "SliderJoint") {
        const V axis = rotate(b1.q, rec.axisL1);
        const V rel = sub(sub(b2.p, b1.p), rec.offset0);
        emitFloat(ctx, rec, "separation", dot(rel, axis));
        emitFloat(ctx, rec, "separationRate", dot(sub(b2.lin, b1.lin), axis));
      } else if (rec.kind == "UniversalJoint" || rec.kind == "DoubleAxisHingeJoint") {
        anchors();
        const V axis1Now = rotate(b1.q, rec.axisL1);
        const V axis2Now = rotate(b2.q, rec.axis2L2);
        // §37.2.5.1: like the anchors, each axis as it lies now in its body's
        // frame of reference, which the body's initial pose defines.
        emitVec(ctx, rec, "body1Axis", rotate(conj(rec.pose1.q), axis1Now));
        emitVec(ctx, rec, "body2Axis", rotate(conj(rec.pose2.q), axis2Now));
        if (rec.kind == "DoubleAxisHingeJoint") {
          // Twist about axis2 (carried by body2), then about axis1 in what is left.
          const double a2 = twistAngle(d, rec.axis2L2);
          const Q rest = mul(conj(fromAxisAngle(rec.axis2L2, a2)), d);
          const double a1 = twistAngle(rest, rec.axisL2);
          emitFloat(ctx, rec, "hinge1Angle", a1);
          emitFloat(ctx, rec, "hinge1AngleRate", dot(relAng, axis1Now));
          emitFloat(ctx, rec, "hinge2Angle", a2);
          emitFloat(ctx, rec, "hinge2AngleRate", dot(relAng, axis2Now));
        }
      } else if (auto *mj = dynamic_cast<x3d::nodes::MotorJoint *>(rec.node)) {
        static const char *kAngle[3] = {"motor1Angle", "motor2Angle", "motor3Angle"};
        static const char *kRate[3] = {"motor1AngleRate", "motor2AngleRate",
                                       "motor3AngleRate"};
        const float given[3] = {mj->getAxis1Angle(), mj->getAxis2Angle(), mj->getAxis3Angle()};
        const int n = std::clamp(mj->getEnabledAxes(), 0, 3);
        for (int i = 0; i < n; ++i) {
          const double angle =
              mj->getAutoCalc() ? twistAngle(d, rotate(conj(rec.pose2.q),
                                                       motorAxisAt(rec, i, rec.pose1, rec.pose2)))
                                : given[i];
          emitFloat(ctx, rec, kAngle[i], angle);
          emitFloat(ctx, rec, kRate[i], dot(relAng, motorAxisWorld(rec, i)));
        }
      }
    }
  }

  /** A force and torque the joints add to one body this substep. */
  struct Push {
    joint_math::V force, torque;
  };
  /** Forces and torques the joints add to `body` this substep. */
  bool take(WorldHandle world, BodyHandle body, x3d::core::SFVec3f &force,
            x3d::core::SFVec3f &torque) {
    auto it = pushes_.find({world, body});
    if (it == pushes_.end()) return false;
    force = joint_math::sf(it->second.force);
    torque = joint_math::sf(it->second.torque);
    pushes_.erase(it);
    return true;
  }
  /** Drop what no enrolled body took (call after each substep's forces). */
  void clearPushes() { pushes_.clear(); }

  std::size_t jointCount() const { return recs_.size(); }

private:
  struct Rec {
    x3d::nodes::X3DRigidJointNode *node = nullptr;
    std::string kind;
    WorldHandle world = kInvalidWorldHandle;
    const x3d::nodes::RigidBodyCollection *collection = nullptr; // solver fields
    BodyHandle h1 = kInvalidBodyHandle, h2 = kInvalidBodyHandle; // node order
    bool swapped = false; // desc.bodyA is body2 (body1 unset)
    ConstraintHandle constraint = kInvalidConstraintHandle;
    ConstraintDesc desc; // what the backend constraint was last built from
    joint_math::Pose pose1, pose2; // the bodies' poses when the frame was taken
    // The frame, in each body's local coordinates.
    joint_math::V anchorL1, anchorL2; // anchorPoint
    joint_math::V axisL1, axisL2;     // axis / axis1 in body1's and body2's frames
    joint_math::V axis2L2;            // axis2 in body2's frame
    joint_math::V motorL[3];          // MotorJoint axes (1, 2 in body1; 3 in body2)
    joint_math::V offset0;            // SliderJoint: p2 - p1 at frame time
    std::map<std::string, std::any> last; // last posted output values
  };


  bool resolve(Rec &rec) {
    const HandleMap &hm = handles_[rec.world];
    auto look = [&](const x3d::core::SFNode &n) {
      auto *rb = dynamic_cast<const x3d::nodes::RigidBody *>(n.get());
      if (!rb) return kInvalidBodyHandle;
      auto it = hm.find(rb);
      return it == hm.end() ? kInvalidBodyHandle : it->second;
    };
    rec.h1 = look(rec.node->getBody1());
    rec.h2 = look(rec.node->getBody2());
    rec.swapped = rec.h1 == kInvalidBodyHandle && rec.h2 != kInvalidBodyHandle;
    return rec.h1 != kInvalidBodyHandle || rec.h2 != kInvalidBodyHandle;
  }

  /** The ConstraintDesc the joint's current fields describe. */
  ConstraintDesc describe(const Rec &rec) const {
    namespace xn = x3d::nodes;
    ConstraintDesc d;
    d.bodyA = rec.swapped ? rec.h2 : rec.h1;
    d.bodyB = rec.swapped ? kInvalidBodyHandle : rec.h2;
    d.reversed = rec.swapped;
    float vel1 = 0, vel2 = 0;
    if (auto *bj = dynamic_cast<xn::BallJoint *>(rec.node)) {
      d.kind = ConstraintDesc::Kind::Ball;
      d.anchor = bj->getAnchorPoint();
    } else if (auto *hj = dynamic_cast<xn::SingleAxisHingeJoint *>(rec.node)) {
      d.kind = ConstraintDesc::Kind::Hinge;
      d.anchor = hj->getAnchorPoint();
      d.axis = hj->getAxis();
      d.minLimit = hj->getMinAngle();
      d.maxLimit = hj->getMaxAngle();
      d.stopBounce = hj->getStopBounce();
      d.stopErrorCorrection = hj->getStopErrorCorrection();
      d.stopConstantForceMix = rec.collection->getConstantForceMix();
    } else if (auto *sj = dynamic_cast<xn::SliderJoint *>(rec.node)) {
      d.kind = ConstraintDesc::Kind::Slider;
      d.anchor = joint_math::sf(rec.pose1.p);
      d.axis = sj->getAxis();
      d.minLimit = sj->getMinSeparation();
      d.maxLimit = sj->getMaxSeparation();
      d.stopBounce = sj->getStopBounce();
      d.stopErrorCorrection = sj->getStopErrorCorrection();
      d.stopConstantForceMix = rec.collection->getConstantForceMix();
    } else if (auto *uj = dynamic_cast<xn::UniversalJoint *>(rec.node)) {
      d.kind = ConstraintDesc::Kind::Universal;
      d.anchor = uj->getAnchorPoint();
      d.axis = uj->getAxis1();
      d.axis2 = uj->getAxis2();
    } else if (auto *dj = dynamic_cast<xn::DoubleAxisHingeJoint *>(rec.node)) {
      d.kind = ConstraintDesc::Kind::DoubleAxisHinge;
      d.anchor = dj->getAnchorPoint();
      d.axis = dj->getAxis1();
      d.axis2 = dj->getAxis2();
      d.minLimit = dj->getMinAngle1();
      d.maxLimit = dj->getMaxAngle1();
      d.stopBounce = dj->getStop1Bounce();
      d.stopErrorCorrection = dj->getStop1ErrorCorrection();
      d.stopConstantForceMix = dj->getStop1ConstantForceMix();
      vel1 = dj->getDesiredAngularVelocity1();
      vel2 = dj->getDesiredAngularVelocity2();
      d.motor1MaxTorque = dj->getMaxTorque1();
      d.motor2MaxTorque = dj->getMaxTorque2();
      d.suspensionForce = dj->getSuspensionForce();
      d.suspensionErrorCorrection = dj->getSuspensionErrorCorrection();
    }
    d.motor1Velocity = vel1;
    d.motor2Velocity = vel2;
    // §37.4.11: constantForceMix softens every constraint, joints included;
    // errorCorrection is the rate a soft joint closes its error at.
    d.constantForceMix = rec.collection->getConstantForceMix();
    d.errorCorrection = rec.collection->getErrorCorrection();
    if (rec.swapped) {
      // bodyA is body2: angles, separations and rates flip sign.
      const float lo = d.minLimit, hi = d.maxLimit;
      if (d.kind == ConstraintDesc::Kind::Slider) {
        if (lo <= hi) {
          d.minLimit = -hi;
          d.maxLimit = -lo;
        }
      } else {
        d.minLimit = -hi;
        d.maxLimit = -lo;
      }
      d.motor1Velocity = -vel1;
      d.motor2Velocity = -vel2;
    }
    return d;
  }

  /** Take the joint frame from the joint's fields and the stored poses. */
  void captureFrame(Rec &rec) {
    using joint_math::Q;
    using joint_math::V;
    using joint_math::conj;
    using joint_math::rotate;
    using joint_math::sub;
    using joint_math::unit;
    using joint_math::v;
    namespace xn = x3d::nodes;
    const Q inv1 = conj(rec.pose1.q), inv2 = conj(rec.pose2.q);
    V anchor, axis1, axis2;
    if (auto *bj = dynamic_cast<xn::BallJoint *>(rec.node)) {
      anchor = v(bj->getAnchorPoint());
    } else if (auto *hj = dynamic_cast<xn::SingleAxisHingeJoint *>(rec.node)) {
      anchor = v(hj->getAnchorPoint());
      axis1 = unit(v(hj->getAxis()));
    } else if (auto *sj = dynamic_cast<xn::SliderJoint *>(rec.node)) {
      anchor = rec.pose1.p;
      axis1 = unit(v(sj->getAxis()));
    } else if (auto *uj = dynamic_cast<xn::UniversalJoint *>(rec.node)) {
      anchor = v(uj->getAnchorPoint());
      axis1 = unit(v(uj->getAxis1()));
      axis2 = unit(v(uj->getAxis2()));
    } else if (auto *dj = dynamic_cast<xn::DoubleAxisHingeJoint *>(rec.node)) {
      anchor = v(dj->getAnchorPoint());
      axis1 = unit(v(dj->getAxis1()));
      axis2 = unit(v(dj->getAxis2()));
    } else if (auto *mj = dynamic_cast<xn::MotorJoint *>(rec.node)) {
      rec.motorL[0] = rotate(inv1, unit(v(mj->getMotor1Axis())));
      rec.motorL[1] = rotate(inv1, unit(v(mj->getMotor2Axis())));
      rec.motorL[2] = rotate(inv2, unit(v(mj->getMotor3Axis())));
    }
    rec.anchorL1 = rotate(inv1, sub(anchor, rec.pose1.p));
    rec.anchorL2 = rotate(inv2, sub(anchor, rec.pose2.p));
    rec.axisL1 = rotate(inv1, axis1);
    rec.axisL2 = rotate(inv2, axis1);
    rec.axis2L2 = rotate(inv2, axis2);
    rec.offset0 = sub(rec.pose2.p, rec.pose1.p);
  }

  /** Motor axis `i` in world space now (axes 1 and 2 ride body1, 3 rides body2). */
  joint_math::V motorAxisWorld(const Rec &rec, int i) const {
    using joint_math::rotate;
    return rotate(currentQ(i < 2 ? rec.h1 : rec.h2, rec.world), rec.motorL[i]);
  }
  /** Motor axis `i` in world space for the given poses. */
  static joint_math::V motorAxisAt(const Rec &rec, int i, const joint_math::Pose &p1,
                                   const joint_math::Pose &p2) {
    return joint_math::rotate(i < 2 ? p1.q : p2.q, rec.motorL[i]);
  }

  joint_math::Pose authoredPose(const x3d::core::SFNode &n, BodyHandle h) const {
    joint_math::Pose p;
    if (h == kInvalidBodyHandle) return p;
    if (auto *rb = dynamic_cast<const x3d::nodes::RigidBody *>(n.get())) {
      p.p = joint_math::v(rb->getPosition());
      p.q = joint_math::fromRotation(rb->getOrientation());
    }
    return p;
  }

  joint_math::Pose currentPose(BodyHandle h, WorldHandle world) const {
    joint_math::Pose p;
    if (h == kInvalidBodyHandle) return p;
    x3d::core::SFVec3f pos{0, 0, 0}, lin{0, 0, 0}, ang{0, 0, 0};
    x3d::core::SFRotation ori{0, 0, 1, 0};
    backend_.getBodyTransform(world, h, pos, ori);
    backend_.getBodyVelocity(world, h, lin, ang);
    p.p = joint_math::v(pos);
    p.q = joint_math::fromRotation(ori);
    p.lin = joint_math::v(lin);
    p.ang = joint_math::v(ang);
    return p;
  }
  joint_math::Q currentQ(BodyHandle h, WorldHandle world) const {
    return currentPose(h, world).q;
  }

  void captureCurrentPoses(Rec &rec) {
    rec.pose1 = currentPose(rec.h1, rec.world);
    rec.pose2 = currentPose(rec.h2, rec.world);
  }

  void push(WorldHandle world, BodyHandle h, joint_math::V f, joint_math::V t) {
    if (h == kInvalidBodyHandle) return;
    Push &p = pushes_[{world, h}];
    p.force = joint_math::add(p.force, f);
    p.torque = joint_math::add(p.torque, t);
  }

  // §37.3.3: "ALL" anywhere updates every output; otherwise "NONE" (or an
  // empty list) updates none and the other values are ignored.
  static bool has(const std::vector<std::string> &fo, const char *value) {
    return std::find(fo.begin(), fo.end(), value) != fo.end();
  }
  static bool wantsAny(const Rec &rec) {
    const auto &fo = rec.node->getForceOutput();
    if (has(fo, "ALL")) return true;
    return !fo.empty() && !has(fo, "NONE");
  }
  static bool wants(const Rec &rec, const char *field) {
    const auto &fo = rec.node->getForceOutput();
    if (has(fo, "ALL")) return true;
    return !has(fo, "NONE") && has(fo, field);
  }

  void emitFloat(X3DExecutionContext &ctx, Rec &rec, const char *field, double value) {
    if (!wants(rec, field)) return;
    const float f = static_cast<float>(value);
    auto it = rec.last.find(field);
    if (it != rec.last.end() && std::any_cast<float>(it->second) == f) return;
    rec.last[field] = f;
    ctx.postPhysicalEvent(rec.node, field, std::any(x3d::core::SFFloat{f}));
  }
  void emitVec(X3DExecutionContext &ctx, Rec &rec, const char *field,
               joint_math::V value) {
    if (!wants(rec, field)) return;
    const x3d::core::SFVec3f s = joint_math::sf(value);
    auto it = rec.last.find(field);
    if (it != rec.last.end()) {
      const auto &o = std::any_cast<const x3d::core::SFVec3f &>(it->second);
      if (o.x == s.x && o.y == s.y && o.z == s.z) return;
    }
    rec.last[field] = s;
    ctx.postPhysicalEvent(rec.node, field, std::any(s));
  }

  PhysicsBackend &backend_;
  std::vector<Rec> recs_;
  std::unordered_map<WorldHandle, HandleMap> handles_;
  std::map<std::pair<WorldHandle, BodyHandle>, Push> pushes_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_JOINT_DRIVER_HPP
