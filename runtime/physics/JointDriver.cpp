#include "JointDriver.hpp"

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
#include <array>
#include <cmath>
#include <iostream>
#include <unordered_set>

namespace x3d::runtime {

namespace joint_math {

/** Unit quaternion (x, y, z, w). */
struct Q {
  double x = 0, y = 0, z = 0, w = 1;
};

/** A rigid pose: position, orientation, linear and angular velocity. */
struct Pose {
  V p;
  Q q;
  V lin, ang;
};

namespace {

V v(const SFVec3f &a) { return V{a.x, a.y, a.z}; }
SFVec3f sf(const V &a) {
  return SFVec3f{static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(a.z)};
}
V add(V a, V b) { return V{a.x + b.x, a.y + b.y, a.z + b.z}; }
V sub(V a, V b) { return V{a.x - b.x, a.y - b.y, a.z - b.z}; }
V scale(V a, double s) { return V{a.x * s, a.y * s, a.z * s}; }
double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(V a) { return std::sqrt(dot(a, a)); }
/** The unit vector along `a`, or the zero vector when `a` is (near) zero. */
V unit(V a) {
  const double l = len(a);
  return l < 1e-9 ? V{} : scale(a, 1.0 / l);
}

Q mul(const Q &a, const Q &b) {
  return Q{a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
           a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
           a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
           a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Q conj(const Q &q) { return Q{-q.x, -q.y, -q.z, q.w}; }
Q fromAxisAngle(V axis, double angle) {
  const V a = unit(axis);
  if (len(a) == 0.0) return Q{};
  const double s = std::sin(angle * 0.5);
  return Q{a.x * s, a.y * s, a.z * s, std::cos(angle * 0.5)};
}
Q fromRotation(const SFRotation &r) { return fromAxisAngle(V{r.x, r.y, r.z}, r.angle); }
V rotate(const Q &q, V p) {
  const Q r = mul(mul(q, Q{p.x, p.y, p.z, 0.0}), conj(q));
  return V{r.x, r.y, r.z};
}

/** The angle of `q`'s twist about unit `axis`, in (-pi, pi]. 0 for a zero axis. */
double twistAngle(const Q &q, V axis) {
  const V a = unit(axis);
  if (len(a) == 0.0) return 0.0;
  const double p = q.x * a.x + q.y * a.y + q.z * a.z;
  double ang = 2.0 * std::atan2(p, q.w);
  constexpr double kPi = 3.14159265358979323846;
  if (ang > kPi) ang -= 2.0 * kPi;
  if (ang <= -kPi) ang += 2.0 * kPi;
  return ang;
}

} // namespace
} // namespace joint_math

namespace {
std::array<SFVec3f, 3> motorAxesOf(const x3d::nodes::MotorJoint &joint) {
  return {joint.getMotor1Axis(), joint.getMotor2Axis(), joint.getMotor3Axis()};
}
} // namespace

struct JointDriver::Rec {
  x3d::nodes::X3DRigidJointNode *node = nullptr;
  x3d::core::SFNode owner; // keeps `node` until its record goes
  bool held = false;       // resolved, with its constraint and frame built
  std::string kind;
  WorldHandle world = kInvalidWorldHandle;
  const x3d::nodes::RigidBodyCollection *collection = nullptr; // solver fields
  BodyHandle h1 = kInvalidBodyHandle, h2 = kInvalidBodyHandle; // node order
  bool swapped = false; // desc.bodyA is body2 (body1 unset)
  ConstraintHandle constraint = kInvalidConstraintHandle;
  ConstraintDesc desc; // what the backend constraint was last built from
  joint_math::Pose pose1, pose2; // the bodies' poses when the frame was taken
  joint_math::V sliderPoint;        // SliderJoint: where it holds them, by those poses
  // The frame, in each body's local coordinates.
  joint_math::V anchorL1, anchorL2; // anchorPoint
  joint_math::V axisL1, axisL2;     // axis / axis1 in body1's and body2's frames
  joint_math::V axis2L2;            // axis2 in body2's frame
  joint_math::V motorL[3];          // MotorJoint axes: 1 in the world, 2 in body1, 3 in body2
  std::array<SFVec3f, 3> motorAxes; // MotorJoint's fields when the frame was taken
  joint_math::V offset0;            // SliderJoint: p2 - p1 at frame time
  std::map<std::string, std::any> last; // last posted output values
};

JointDriver::JointDriver(PhysicsBackend &backend) : backend_(backend) {}

JointDriver::JointDriver(const JointDriver &) = default;
JointDriver::JointDriver(JointDriver &&) noexcept = default;
JointDriver::~JointDriver() = default;

JointDriver::Collection &JointDriver::collectionOf(WorldHandle world) {
  for (Collection &c : collections_)
    if (c.world == world) return c;
  return collections_.emplace_back(Collection{nullptr, world, {}, {}});
}

const JointDriver::Collection *JointDriver::findCollection(WorldHandle world) const {
  for (const Collection &c : collections_)
    if (c.world == world) return &c;
  return nullptr;
}

void JointDriver::addBody(WorldHandle world, const x3d::nodes::RigidBody *body, BodyHandle handle) {
  collectionOf(world).handles.insert_or_assign(body, handle);
}

void JointDriver::removeBody(WorldHandle world, const x3d::nodes::RigidBody *body) {
  Collection &c = collectionOf(world);
  c.handles.erase(body);
  for (Rec &rec : recs_)
    if (rec.world == world && rec.held && !resolve(rec)) letGo(rec);
}

void JointDriver::attach(const x3d::nodes::RigidBodyCollection &collection, WorldHandle world) {
  Collection &c = collectionOf(world);
  c.node = &collection;
  syncJoints(c, true);
}

void JointDriver::syncJoints(Collection &c, bool initial) {
  if (!c.node) return;
  const auto &joints = c.node->getJoints();
  if (std::equal(joints.begin(), joints.end(), c.listed.begin(), c.listed.end(),
                 [](const auto &a, const auto *b) { return a.get() == b; }))
    return;
  c.listed.clear();
  for (const auto &joint : joints) c.listed.push_back(joint.get());
  std::unordered_set<const x3d::nodes::X3DNode *> known;
  const std::unordered_set<const x3d::nodes::X3DNode *> listed(c.listed.begin(), c.listed.end());
  std::erase_if(recs_, [&](Rec &rec) {
    if (rec.world != c.world) return false;
    if (listed.contains(rec.owner.get())) {
      known.insert(rec.owner.get());
      return false;
    }
    if (rec.held) letGo(rec);
    return true;
  });
  for (const auto &jointNode : joints) {
    auto *joint = dynamic_cast<x3d::nodes::X3DRigidJointNode *>(jointNode.get());
    if (!joint || !known.insert(jointNode.get()).second) continue;
    const std::string &kind = joint->nodeTypeName();
    if (kind != "BallJoint" && kind != "SingleAxisHingeJoint" && kind != "SliderJoint" &&
        kind != "UniversalJoint" && kind != "DoubleAxisHingeJoint" && kind != "MotorJoint") {
      std::cerr << "[PhysicsSystem] unsupported joint type '" << kind << "'; skipping\n";
      continue;
    }
    Rec rec;
    rec.node = joint;
    rec.owner = jointNode;
    rec.kind = kind;
    rec.world = c.world;
    rec.collection = c.node;
    if (initial && resolve(rec)) {
      rec.pose1 = authoredPose(joint->getBody1(), rec.h1);
      rec.pose2 = authoredPose(joint->getBody2(), rec.h2);
      rec.sliderPoint = sliderAnchor(rec);
      hold(rec);
    }
    recs_.push_back(std::move(rec));
  }
}

void JointDriver::hold(Rec &rec) {
  captureFrame(rec);
  if (rec.kind != "MotorJoint") { // MotorJoint: torques only, no engine constraint
    rec.desc = describe(rec);
    rec.constraint = backend_.addConstraint(rec.world, rec.desc);
  }
  rec.held = true;
}

void JointDriver::letGo(Rec &rec) {
  if (rec.constraint != kInvalidConstraintHandle)
    backend_.removeConstraint(rec.world, rec.constraint);
  rec.constraint = kInvalidConstraintHandle;
  rec.held = false;
}

void JointDriver::detachWorld(WorldHandle world) {
  std::erase_if(recs_, [&](const Rec &r) { return r.world == world; });
  std::erase_if(collections_, [&](const Collection &c) { return c.world == world; });
}

void JointDriver::syncParameters() {
  for (Collection &c : collections_) syncJoints(c, false);
  for (Rec &rec : recs_) {
    const BodyHandle oldH1 = rec.h1, oldH2 = rec.h2;
    if (!resolve(rec)) {
      if (rec.held) letGo(rec);
      continue;
    }
    if (!rec.held) {
      // Angles and separations are measured from where the bodies are now.
      captureCurrentPoses(rec);
      hold(rec);
      continue;
    }
    const bool bodiesChanged = rec.h1 != oldH1 || rec.h2 != oldH2;
    if (auto *motor = dynamic_cast<const x3d::nodes::MotorJoint *>(rec.node)) {
      if (bodiesChanged || rec.motorAxes != motorAxesOf(*motor)) {
        captureCurrentPoses(rec);
        captureFrame(rec);
      }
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
    const joint_math::V oldPoint = rec.sliderPoint;
    captureCurrentPoses(rec);
    desc = describe(rec); // the slider's anchor follows the bodies to where they are now
    if (backend_.replaceConstraint(rec.world, rec.constraint, desc)) {
      rec.desc = desc;
      captureFrame(rec);
    } else {
      rec.pose1 = old1;
      rec.pose2 = old2;
      rec.sliderPoint = oldPoint;
    }
  }
}

void JointDriver::applyForces() {
  using joint_math::V;
  using joint_math::add;
  using joint_math::len;
  using joint_math::rotate;
  using joint_math::scale;
  // A joint on a body that is out of the simulation holds nothing, and
  // neither pulls nor turns the other body.
  auto running = [](const x3d::core::SFNode &n) {
    auto *body = dynamic_cast<const x3d::nodes::RigidBody *>(n.get());
    return !body || body->getEnabled();
  };
  for (const Rec &rec : recs_) {
    if (!rec.held || !running(rec.node->getBody1()) || !running(rec.node->getBody2())) continue;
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

void JointDriver::postOutputs(X3DExecutionContext &ctx) {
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
    if (!rec.held || !wantsAny(rec)) continue;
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

bool JointDriver::take(WorldHandle world, BodyHandle body, x3d::core::SFVec3f &force,
                       x3d::core::SFVec3f &torque) {
  auto it = pushes_.find({world, body});
  if (it == pushes_.end()) return false;
  force = joint_math::sf(it->second.force);
  torque = joint_math::sf(it->second.torque);
  pushes_.erase(it);
  return true;
}

void JointDriver::clearPushes() { pushes_.clear(); }

std::size_t JointDriver::jointCount() const {
  return static_cast<std::size_t>(
      std::count_if(recs_.begin(), recs_.end(), [](const Rec &r) { return r.held; }));
}

bool JointDriver::resolve(Rec &rec) const {
  const Collection *c = findCollection(rec.world);
  bool simulated = c != nullptr;
  auto look = [&](const x3d::core::SFNode &n) {
    if (!n || !c) return kInvalidBodyHandle; // NULL: the immovable world
    const auto it = c->handles.find(dynamic_cast<const x3d::nodes::RigidBody *>(n.get()));
    if (it != c->handles.end()) return it->second;
    simulated = false;
    return kInvalidBodyHandle;
  };
  rec.h1 = look(rec.node->getBody1());
  rec.h2 = look(rec.node->getBody2());
  rec.swapped = rec.h1 == kInvalidBodyHandle && rec.h2 != kInvalidBodyHandle;
  return simulated && (rec.h1 != kInvalidBodyHandle || rec.h2 != kInvalidBodyHandle);
}

ConstraintDesc JointDriver::describe(const Rec &rec) const {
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
    d.anchor = joint_math::sf(rec.sliderPoint);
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

void JointDriver::captureFrame(Rec &rec) {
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
    anchor = rec.sliderPoint;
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
    rec.motorAxes = motorAxesOf(*mj);
    rec.motorL[0] = unit(v(mj->getMotor1Axis())); // §37.4.9: in the global frame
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

// Where a slider holds its bodies. §37.4.13 names no point and every point is
// the same constraint, but the solver converges slowly when a body it moves is
// far from the point: a slider to the world held at the origin let its body
// swing off the axis. So hold it at the one body that moves, or halfway.
joint_math::V JointDriver::sliderAnchor(const Rec &rec) {
  const auto moves = [](const x3d::core::SFNode &node, BodyHandle h) {
    const auto *body = dynamic_cast<const x3d::nodes::RigidBody *>(node.get());
    return h != kInvalidBodyHandle && body != nullptr && !body->getFixed();
  };
  const bool first = moves(rec.node->getBody1(), rec.h1), second = moves(rec.node->getBody2(), rec.h2);
  if (first != second) return first ? rec.pose1.p : rec.pose2.p;
  return joint_math::scale(joint_math::add(rec.pose1.p, rec.pose2.p), 0.5);
}

joint_math::V JointDriver::motorAxisWorld(const Rec &rec, int i) const {
  using joint_math::rotate;
  if (i == 0) return rec.motorL[0];
  return rotate(currentQ(i == 1 ? rec.h1 : rec.h2, rec.world), rec.motorL[i]);
}

joint_math::V JointDriver::motorAxisAt(const Rec &rec, int i, const joint_math::Pose &p1,
                                       const joint_math::Pose &p2) {
  if (i == 0) return rec.motorL[0];
  return joint_math::rotate(i == 1 ? p1.q : p2.q, rec.motorL[i]);
}

joint_math::Pose JointDriver::authoredPose(const x3d::core::SFNode &n, BodyHandle h) const {
  joint_math::Pose p;
  if (h == kInvalidBodyHandle) return p;
  if (auto *rb = dynamic_cast<const x3d::nodes::RigidBody *>(n.get())) {
    p.p = joint_math::v(rb->getPosition());
    p.q = joint_math::fromRotation(rb->getOrientation());
  }
  return p;
}

joint_math::Pose JointDriver::currentPose(BodyHandle h, WorldHandle world) const {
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

joint_math::Q JointDriver::currentQ(BodyHandle h, WorldHandle world) const {
  return currentPose(h, world).q;
}

void JointDriver::captureCurrentPoses(Rec &rec) {
  rec.pose1 = currentPose(rec.h1, rec.world);
  rec.pose2 = currentPose(rec.h2, rec.world);
  rec.sliderPoint = sliderAnchor(rec);
}

void JointDriver::push(WorldHandle world, BodyHandle h, joint_math::V f, joint_math::V t) {
  if (h == kInvalidBodyHandle) return;
  Push &p = pushes_[{world, h}];
  p.force = joint_math::add(p.force, f);
  p.torque = joint_math::add(p.torque, t);
}

bool JointDriver::has(const std::vector<std::string> &fo, const char *value) {
  return std::find(fo.begin(), fo.end(), value) != fo.end();
}

bool JointDriver::wantsAny(const Rec &rec) {
  const auto &fo = rec.node->getForceOutput();
  if (has(fo, "ALL")) return true;
  return !fo.empty() && !has(fo, "NONE");
}

bool JointDriver::wants(const Rec &rec, const char *field) {
  const auto &fo = rec.node->getForceOutput();
  if (has(fo, "ALL")) return true;
  return !has(fo, "NONE") && has(fo, field);
}

void JointDriver::emitFloat(X3DExecutionContext &ctx, Rec &rec, const char *field, double value) {
  if (!wants(rec, field)) return;
  const float f = static_cast<float>(value);
  auto it = rec.last.find(field);
  if (it != rec.last.end() && std::any_cast<float>(it->second) == f) return;
  rec.last[field] = f;
  ctx.postPhysicalEvent(rec.node, field, std::any(x3d::core::SFFloat{f}));
}

void JointDriver::emitVec(X3DExecutionContext &ctx, Rec &rec, const char *field,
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

} // namespace x3d::runtime
