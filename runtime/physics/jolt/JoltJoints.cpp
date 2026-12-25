#include "JoltBackendDetail.hpp"

#include <Jolt/Physics/Constraints/SixDOFConstraint.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <set>
#include <utility>

JPH_SUPPRESS_WARNINGS

using namespace JPH;

namespace x3d::runtime {
using namespace jolt;

// Pick any unit vector perpendicular to `axis` (the angle=0 reference for hinge/
// slider constraints). axis is assumed non-zero; normalized internally.
static Vec3 perpendicularTo(Vec3 axis) {
  if (axis.LengthSq() < 1e-12f) axis = Vec3(0, 1, 0);
  axis = axis.Normalized();
  // Cross with the world axis least parallel to `axis` for numerical stability.
  Vec3 ref = std::abs(axis.GetX()) < 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
  Vec3 perp = axis.Cross(ref);
  if (perp.LengthSq() < 1e-12f) perp = axis.Cross(Vec3(0, 0, 1));
  return perp.Normalized();
}

namespace {

using Axis = SixDOFConstraintSettings::EAxis;

constexpr float kFreeAngle = 3.14159f; // |limit| at or past pi leaves an angle free
constexpr float kMaxLever = 1.0e5f;       // m, from a joint's body to its anchor

// `d` with every number finite and small enough to solve in single precision.
ConstraintDesc boundedDesc(ConstraintDesc d) {
  for (SFVec3f *v : {&d.anchor, &d.axis, &d.axis2})
    for (float *c : {&v->x, &v->y, &v->z}) *c = bounded(*c, kMaxDistance);
  for (float *v : {&d.minLimit, &d.maxLimit}) *v = bounded(*v, kMaxDistance);
  for (float *v : {&d.motor1Velocity, &d.motor2Velocity}) *v = bounded(*v, kMaxAngularSpeed);
  for (float *v : {&d.motor1MaxTorque, &d.motor2MaxTorque, &d.suspensionForce})
    *v = bounded(*v, 1.0e12f);
  for (float *v : {&d.stopConstantForceMix, &d.constantForceMix, &d.stopBounce,
                   &d.stopErrorCorrection, &d.suspensionErrorCorrection, &d.errorCorrection})
    *v = bounded(*v, 1.0e9f);
  return d;
}

Vec3 unitOr(const SFVec3f &v, Vec3 fallback) {
  const Vec3 a(v.x, v.y, v.z);
  return a.LengthSq() < 1e-12f ? fallback : a.Normalized();
}

bool isZero(const SFVec3f &v) { return Vec3(v.x, v.y, v.z).LengthSq() < 1e-12f; }

// The constraint frame of a joint: X and Y in world space (Z = X x Y).
// Hinge and Slider: X is the axis. Universal: X is axis1 x axis2 (locked),
// Y is axis1. DoubleAxisHinge: X is axis2 (the wheel), Y is axis1 (the
// steering, with the stop).
struct SixDofFrame {
  Vec3 x, y;
};

SixDofFrame sixDofFrame(const ConstraintDesc &desc) {
  switch (desc.kind) {
  case ConstraintDesc::Kind::Ball:
    return {Vec3::sAxisX(), Vec3::sAxisY()};
  case ConstraintDesc::Kind::Hinge:
  case ConstraintDesc::Kind::Slider: {
    const Vec3 a = unitOr(desc.axis, Vec3(0, 1, 0));
    return {a, perpendicularTo(a)};
  }
  case ConstraintDesc::Kind::Universal:
  case ConstraintDesc::Kind::DoubleAxisHinge:
    break;
  }
  const Vec3 a1 = unitOr(desc.axis, Vec3::sAxisX());
  Vec3 a2 = unitOr(desc.axis2, Vec3::sAxisY());
  if (std::abs(a1.Dot(a2)) > 0.999f) a2 = perpendicularTo(a1);
  if (desc.kind == ConstraintDesc::Kind::Universal) return {a1.Cross(a2).Normalized(), a1};
  return {a2, (a1 - a1.Dot(a2) * a2).Normalized()};
}

// A Universal or DoubleAxisHinge joint with both axes keeps them
// perpendicular through a HookeConstraint row instead of a six-DOF lock.
bool hookeAxes(const ConstraintDesc &d) {
  return (d.kind == ConstraintDesc::Kind::Universal ||
          d.kind == ConstraintDesc::Kind::DoubleAxisHinge) &&
         !isZero(d.axis) && !isZero(d.axis2);
}

// The degrees of freedom the joint's six-DOF constraint removes. A Hinge,
// Universal or DoubleAxisHinge axis given as zero locks its rotation too; with
// both axes the rotation about their cross product is the HookeConstraint's.
bool locks(const ConstraintDesc &d, Axis a) {
  using K = ConstraintDesc::Kind;
  switch (d.kind) {
  case K::Ball:
    return a < Axis::NumTranslation;
  case K::Hinge:
    return a != Axis::RotationX || isZero(d.axis);
  case K::Slider:
    return a != Axis::TranslationX;
  case K::Universal:
    return a < Axis::NumTranslation || (a == Axis::RotationX && !hookeAxes(d)) ||
           (a == Axis::RotationY && isZero(d.axis)) || (a == Axis::RotationZ && isZero(d.axis2));
  case K::DoubleAxisHinge:
    return (a < Axis::NumTranslation && !(a == Axis::TranslationY && d.suspensionForce > 0.0f)) ||
           (a == Axis::RotationZ && !hookeAxes(d)) || (a == Axis::RotationX && isZero(d.axis2)) ||
           (a == Axis::RotationY && isZero(d.axis));
  }
  return false;
}

bool hasSuspension(const ConstraintDesc &d) {
  return d.kind == ConstraintDesc::Kind::DoubleAxisHinge && d.suspensionForce > 0.0f;
}

// §37 DoubleAxisHinge suspension: a spring along axis1 (constraint Y) at rest at 0.
SpringSettings suspensionSpring(const ConstraintDesc &d) {
  SpringSettings spring;
  spring.mMode = ESpringMode::StiffnessAndDamping;
  spring.mStiffness = d.suspensionForce;
  spring.mDamping = std::clamp(d.suspensionErrorCorrection, 0.0f, 1.0f) * 2.0f *
                    std::sqrt(d.suspensionForce);
  return spring;
}

// The joint's rows, soft when its constantForceMix is above 0.
SpringSettings jointSpring(const ConstraintDesc &d, float h) {
  return odeSpring(d.errorCorrection, std::max(d.constantForceMix, 0.0f), h);
}

// Limits for every axis: a locked axis is [0, 0] (hard, or soft through its
// spring), a free one unbounded. A soft locked rotation is left free and held
// by a position motor instead, as Jolt's rotation limits take no spring. The
// joint's own degree of freedom has no Jolt limit: its stop is applyStop's.
void jointLimits(const ConstraintDesc &d, bool soft, Vec3 &tMin, Vec3 &tMax, Vec3 &rMin,
                 Vec3 &rMax) {
  float lo[Axis::Num], hi[Axis::Num];
  for (int i = 0; i < Axis::Num; ++i) {
    const auto a = static_cast<Axis>(i);
    const bool rotation = a >= Axis::RotationX;
    const bool locked = locks(d, a) && !(rotation && soft);
    const float free = rotation ? JPH_PI : FLT_MAX;
    lo[i] = locked || (a == Axis::TranslationY && hasSuspension(d)) ? 0.0f : -free;
    hi[i] = locked || (a == Axis::TranslationY && hasSuspension(d)) ? 0.0f : free;
  }
  tMin = Vec3(lo[0], lo[1], lo[2]);
  tMax = Vec3(hi[0], hi[1], hi[2]);
  rMin = Vec3(lo[3], lo[4], lo[5]);
  rMax = Vec3(hi[3], hi[4], hi[5]);
}

// The springs of the locked translations (and the suspension), and the
// motors: a position motor holds each soft locked rotation; the
// DoubleAxisHinge velocity motors drive axis1 and axis2 when their torque is
// positive (the HookeConstraint's, when the joint has one).
void applyJointDrive(SixDOFConstraint &c, const ConstraintDesc &d, const SpringSettings &soft) {
  for (int i = 0; i < Axis::NumTranslation; ++i) {
    const auto a = static_cast<Axis>(i);
    if (a == Axis::TranslationY && hasSuspension(d)) c.SetLimitsSpringSettings(a, suspensionSpring(d));
    else c.SetLimitsSpringSettings(a, locks(d, a) ? soft : SpringSettings());
  }
  const bool dah = d.kind == ConstraintDesc::Kind::DoubleAxisHinge && !hookeAxes(d);
  for (int i = Axis::RotationX; i < Axis::Num; ++i) {
    const auto a = static_cast<Axis>(i);
    MotorSettings &motor = c.GetMotorSettings(a);
    EMotorState state = EMotorState::Off;
    if (locks(d, a)) {
      motor.SetTorqueLimit(FLT_MAX);
      motor.mSpringSettings = soft;
      if (soft.HasStiffness()) state = EMotorState::Position;
    } else if (dah && (a == Axis::RotationX || a == Axis::RotationY)) {
      const float torque = std::max(0.0f, a == Axis::RotationX ? d.motor2MaxTorque : d.motor1MaxTorque);
      motor.SetTorqueLimit(torque);
      if (torque > 0.0f) state = EMotorState::Velocity;
    }
    c.SetMotorState(a, state);
  }
  // desc velocities are bodyA's rate relative to bodyB; Jolt's target is
  // bodyB's rate relative to bodyA.
  if (dah) c.SetTargetAngularVelocityCS(Vec3(-d.motor2Velocity, -d.motor1Velocity, 0.0f));
}

// The HookeConstraint's softness and motors: axis1 and axis2 as each body
// carries it now (a DoubleAxisHinge's; a Universal joint has none).
void applyHookeDrive(jolt::HookeConstraint &c, const ConstraintDesc &d, const SpringSettings &soft) {
  c.SetSpring(soft);
  const bool dah = d.kind == ConstraintDesc::Kind::DoubleAxisHinge;
  // desc velocities are bodyA's rate relative to bodyB; the motor's is the reverse.
  c.SetMotor(0, -d.motor1Velocity, dah ? d.motor1MaxTorque : 0.0f);
  c.SetMotor(1, -d.motor2Velocity, dah ? d.motor2MaxTorque : 0.0f);
}

// Hinge limits in the §37 domain: minAngle <= 0 <= maxAngle, at most pi each
// way, measured from the initial pose.
void hingeLimits(const ConstraintDesc &desc, float &outMin, float &outMax) {
  const float lo = std::clamp(desc.minLimit, -JPH_PI, 0.0f);
  const float hi = std::clamp(desc.maxLimit, 0.0f, JPH_PI);
  if (lo != desc.minLimit || hi != desc.maxLimit) {
    std::fprintf(stderr,
                 "[JoltBackend] hinge limits [%g, %g] clamped to the §37 valid "
                 "domain [%g, %g] (minAngle must be <= 0, maxAngle >= 0, |angle| "
                 "<= pi; the initial pose must be in range) — see "
                 "CONF-RBP-HINGE-LIMITS\n",
                 desc.minLimit, desc.maxLimit, lo, hi);
  }
  outMin = lo;
  outMax = hi;
}

JointStop jointStop(const ConstraintDesc &d) {
  JointStop s;
  s.bounce = std::clamp(d.stopBounce, 0.0f, 1.0f);
  s.erp = std::clamp(d.stopErrorCorrection, 0.0f, 1.0f);
  s.cfm = std::max(d.stopConstantForceMix, 0.0f);
  switch (d.kind) {
  case ConstraintDesc::Kind::Hinge: {
    if (isZero(d.axis) || (d.minLimit <= -kFreeAngle && d.maxLimit >= kFreeAngle)) return s;
    float lo = 0, hi = 0;
    hingeLimits(d, lo, hi);
    // Jolt measures bodyB relative to bodyA, the negative of the authored angle.
    s.row = JointStop::Row::TwistX;
    s.lo = -hi;
    s.hi = -lo;
    return s;
  }
  case ConstraintDesc::Kind::DoubleAxisHinge: {
    if (isZero(d.axis) || (d.minLimit <= -kFreeAngle && d.maxLimit >= kFreeAngle)) return s;
    const float lo = std::clamp(d.minLimit, -JPH_PI, JPH_PI);
    const float hi = std::clamp(d.maxLimit, lo, JPH_PI);
    s.row = JointStop::Row::SwingY;
    s.lo = -hi;
    s.hi = -lo;
    return s;
  }
  case ConstraintDesc::Kind::Slider:
    // §37: minSeparation > maxSeparation means the stops have no effect.
    // Separation is bodyB's displacement from bodyA, Jolt's own measure.
    if (d.minLimit > d.maxLimit) return s;
    s.row = JointStop::Row::SlideX;
    s.lo = d.minLimit;
    s.hi = d.maxLimit;
    return s;
  case ConstraintDesc::Kind::Ball:
  case ConstraintDesc::Kind::Universal:
    break;
  }
  return s;
}

// A §37 joint stop as ODE's limit row, applied as an impulse before each
// step and made speculative: the rate along the joint's free axis may close
// at most the gap to a limit in one step, so the body stops at it; past a
// limit the stop error correction pulls the overshoot back per second; the
// stop bounce reverses that fraction of the incoming rate; and the stop's
// constraint force mixing softens the impulse as ODE's does. The impulse
// only pushes back inside the range. It is solved together with the rows
// the joint locks, as ODE solves a joint's rows together, so stopping a
// body hinged off its centre of mass turns it about the anchor rather than
// spinning it in place.
void applyStop(BodyInterface &bi, SixDOFConstraint &c, const jolt::HookeConstraint *hooke,
               const ConstraintDesc &desc, const JointStop &stop, float dt) {
  if (stop.row == JointStop::Row::None || dt <= 0.0f) return;
  Body *b1 = c.GetBody1();
  Body *b2 = c.GetBody2();
  const bool dyn1 = b1->IsDynamic(), dyn2 = b2->IsDynamic();
  if ((!dyn1 || !b1->IsActive()) && (!dyn2 || !b2->IsActive())) return;
  const Mat44 frame1 = c.GetConstraintToBody1Matrix();
  const RVec3 a1 = b1->GetCenterOfMassTransform() * frame1.GetTranslation();
  const RVec3 a2 = b2->GetCenterOfMassTransform() * c.GetConstraintToBody2Matrix().GetTranslation();
  const Vec3 r1 = Vec3(a1 - b1->GetCenterOfMassPosition());
  const Vec3 r2 = Vec3(a2 - b2->GetCenterOfMassPosition());
  Vec3 axes[3];
  for (int i = 0; i < 3; ++i) axes[i] = (b1->GetRotation() * frame1.GetColumn3(i)).Normalized();
  const bool linear = stop.row == JointStop::Row::SlideX;
  const Vec3 n = axes[stop.row == JointStop::Row::SwingY ? 1 : 0];

  float position = 0.0f, rate = 0.0f;
  if (linear) {
    position = Vec3(a2 - a1).Dot(n);
    rate = (b2->GetPointVelocity(a2) - b1->GetPointVelocity(a1)).Dot(n);
  } else {
    Quat q = c.GetRotationInConstraintSpace();
    if (q.GetW() < 0.0f) q = -q;
    if (stop.row == JointStop::Row::TwistX) {
      position = 2.0f * std::atan2(q.GetX(), q.GetW());
    } else {
      Quat swing, twist;
      q.GetSwingTwist(swing, twist);
      position = 2.0f * std::atan2(swing.GetY(), swing.GetW());
    }
    rate = (b2->GetAngularVelocity() - b1->GetAngularVelocity()).Dot(n);
  }
  // Each limit is a speculative one-sided constraint on the rate away from
  // it ("outward"): inside, the body may close at most the remaining gap
  // this step, so it stops at the limit instead of passing it; past it, the
  // error correction pulls it back. A bouncy stop reverses the incoming rate.
  float dRate = 0.0f;
  for (const float sign : {1.0f, -1.0f}) {
    const float gap = sign > 0.0f ? stop.hi - position : position - stop.lo; // < 0: past it
    const float outward = sign * rate;
    float allowed = gap >= 0.0f ? gap / dt : stop.erp * gap / dt;
    if (stop.bounce > 0.0f && outward > 0.0f && outward * dt >= gap)
      allowed = std::min(allowed, -stop.bounce * outward);
    if (outward > allowed) {
      dRate = sign * (allowed - outward);
      break;
    }
  }
  if (dRate == 0.0f) return;

  // The rows: those the joint locks keep their relative velocity, the stop
  // row changes by dRate. A row's Jacobian acts +1 on body2, -1 on body1;
  // translations are measured at the anchors, as the constraint measures them.
  struct Row {
    Vec3 lin1, ang1, lin2, ang2;
  };
  constexpr int kMaxRows = 8; // six locked axes, the Hooke row and the stop
  Row rows[kMaxRows];
  int count = 0;
  for (int i = 0; i < 6; ++i) {
    const auto a = static_cast<Axis>(i);
    if (!locks(desc, a)) continue;
    const Vec3 t = axes[i % 3];
    rows[count++] = i < 3 ? Row{-t, -r1.Cross(t), t, r2.Cross(t)}
                          : Row{Vec3::sZero(), -t, Vec3::sZero(), t};
  }
  if (hooke != nullptr) {
    const Vec3 t = hooke->RowAxis();
    if (t != Vec3::sZero()) rows[count++] = Row{Vec3::sZero(), -t, Vec3::sZero(), t};
  }
  const int s = count++;
  rows[s] = linear ? Row{-n, -r1.Cross(n), n, r2.Cross(n)}
                   : Row{Vec3::sZero(), -n, Vec3::sZero(), n};
  // Effective mass K = J M^-1 J^T (the stop's diagonal softened by its CFM)
  // and the impulse solving K x = (0, ..., dRate), by Gaussian elimination.
  const float im1 = dyn1 ? b1->GetMotionProperties()->GetInverseMass() : 0.0f;
  const float im2 = dyn2 ? b2->GetMotionProperties()->GetInverseMass() : 0.0f;
  const Mat44 ii1 = dyn1 ? b1->GetInverseInertia() : Mat44::sZero();
  const Mat44 ii2 = dyn2 ? b2->GetInverseInertia() : Mat44::sZero();
  double k[kMaxRows][kMaxRows + 1] = {};
  for (int i = 0; i < count; ++i) {
    for (int j = 0; j < count; ++j)
      k[i][j] = im1 * rows[i].lin1.Dot(rows[j].lin1) + rows[i].ang1.Dot(ii1.Multiply3x3(rows[j].ang1)) +
                im2 * rows[i].lin2.Dot(rows[j].lin2) + rows[i].ang2.Dot(ii2.Multiply3x3(rows[j].ang2));
    k[i][count] = i == s ? dRate : 0.0;
  }
  k[s][s] += stop.cfm / dt;
  for (int col = 0; col < count; ++col) {
    int pivot = col;
    for (int i = col + 1; i < count; ++i)
      if (std::abs(k[i][col]) > std::abs(k[pivot][col])) pivot = i;
    if (std::abs(k[pivot][col]) < 1e-12) return; // a row the bodies cannot move
    if (pivot != col)
      for (int j = 0; j <= count; ++j) std::swap(k[col][j], k[pivot][j]);
    for (int i = 0; i < count; ++i) {
      if (i == col) continue;
      const double f = k[i][col] / k[col][col];
      for (int j = col; j <= count; ++j) k[i][j] -= f * k[col][j];
    }
  }
  Vec3 lin1 = Vec3::sZero(), ang1 = Vec3::sZero(), lin2 = Vec3::sZero(), ang2 = Vec3::sZero();
  for (int i = 0; i < count; ++i) {
    const float x = static_cast<float>(k[i][count] / k[i][i]);
    lin1 += x * rows[i].lin1;
    ang1 += x * rows[i].ang1;
    lin2 += x * rows[i].lin2;
    ang2 += x * rows[i].ang2;
  }
  if (dyn1) {
    bi.AddImpulse(b1->GetID(), lin1);
    bi.AddAngularImpulse(b1->GetID(), ang1);
  }
  if (dyn2) {
    bi.AddImpulse(b2->GetID(), lin2);
    bi.AddAngularImpulse(b2->GetID(), ang2);
  }
}

// Every §37 joint is one Jolt six-DOF constraint at the anchor, in the
// joint's frame: Jolt's own soft springs and position motors give its locked
// rows ODE's constraint force mixing.
Ref<Constraint> createConstraint(Body &bodyA, Body &b2, const ConstraintDesc &desc, float h) {
  SixDOFConstraintSettings ss;
  ss.mSpace = EConstraintSpace::WorldSpace;
  const auto withinLever = [](Vec3 anchor, const Body &body) {
    const Vec3 com(body.GetCenterOfMassPosition());
    const float lever = (anchor - com).Length();
    return lever > kMaxLever ? com + (anchor - com) * (kMaxLever / lever) : anchor;
  };
  const Vec3 anchor = withinLever(Vec3(desc.anchor.x, desc.anchor.y, desc.anchor.z), bodyA);
  ss.mPosition1 = RVec3(anchor);
  // The world (or a fixed body) does not turn, so its lever has no effect.
  ss.mPosition2 = RVec3(b2.IsStatic() ? anchor : withinLever(anchor, b2));
  const SixDofFrame f = sixDofFrame(desc);
  ss.mAxisX1 = ss.mAxisX2 = f.x;
  ss.mAxisY1 = ss.mAxisY2 = f.y;
  ss.mSwingType = ESwingType::Pyramid;
  const SpringSettings soft = jointSpring(desc, h);
  Vec3 tMin, tMax, rMin, rMax;
  jointLimits(desc, soft.HasStiffness(), tMin, tMax, rMin, rMax);
  for (int i = 0; i < 3; ++i) {
    ss.SetLimitedAxis(static_cast<Axis>(i), tMin[i], tMax[i]);
    ss.SetLimitedAxis(static_cast<Axis>(Axis::RotationX + i), rMin[i], rMax[i]);
  }
  Ref<Constraint> c = ss.Create(bodyA, b2);
  if (c != nullptr) applyJointDrive(static_cast<SixDOFConstraint &>(*c), desc, soft);
  return c;
}

// The axis row of a Universal or DoubleAxisHinge joint with both axes, from
// the six-DOF frame's axes: Universal axis1 = Y, axis2 = Z (axis2 made
// perpendicular to axis1); DoubleAxisHinge axis1 = Y, axis2 = X. Axis1 rides
// the joint's body1, which is bodyB (the world) when the joint is reversed.
Ref<jolt::HookeConstraint> createHooke(Body &bodyA, Body &b2, const ConstraintDesc &desc, float h) {
  if (!hookeAxes(desc)) return nullptr;
  const SixDofFrame f = sixDofFrame(desc);
  jolt::HookeConstraintSettings hs;
  hs.axis1 = f.y;
  hs.axis2 = desc.kind == ConstraintDesc::Kind::Universal ? f.x.Cross(f.y) : f.x;
  hs.axis1OnBody2 = desc.reversed;
  Ref<jolt::HookeConstraint> c = static_cast<jolt::HookeConstraint *>(hs.Create(bodyA, b2));
  applyHookeDrive(*c, desc, jointSpring(desc, h));
  return c;
}

// Add a joint's constraints to the world, enabled while both its bodies are.
void addJoint(JoltWorld &w, Constraint &c, jolt::HookeConstraint *hooke) {
  const BodyInterface &bi = w.physics->GetBodyInterface();
  for (Constraint *part : {&c, static_cast<Constraint *>(hooke)}) {
    if (part == nullptr) continue;
    part->SetEnabled(bothAdded(bi, static_cast<TwoBodyConstraint &>(*part)));
    w.physics->AddConstraint(part);
  }
}

} // namespace

void jolt::refreshJointSprings(JoltWorld &w, float h) {
  for (std::size_t i = 0; i < w.constraints.size(); ++i) {
    if (w.constraints[i] == nullptr) continue;
    const SpringSettings soft = jointSpring(w.constraintDescs[i], h);
    applyJointDrive(static_cast<SixDOFConstraint &>(*w.constraints[i]), w.constraintDescs[i], soft);
    if (w.hookes[i] != nullptr) applyHookeDrive(*w.hookes[i], w.constraintDescs[i], soft);
  }
}

void jolt::applyJointStops(JoltWorld &w, float h) {
  BodyInterface &bi = w.physics->GetBodyInterface();
  for (std::size_t i = 0; i < w.constraints.size(); ++i)
    if (w.constraints[i] != nullptr && w.constraints[i]->GetEnabled())
      applyStop(bi, static_cast<SixDOFConstraint &>(*w.constraints[i]), w.hookes[i].GetPtr(),
                w.constraintDescs[i], w.stops[i], h);
}

void jolt::refreshJointedPairs(JoltWorld &w) {
  std::set<std::pair<BodyHandle, BodyHandle>> now;
  for (std::size_t i = 0; i < w.constraints.size(); ++i)
    if (const ConstraintDesc &d = w.constraintDescs[i];
        w.constraints[i] != nullptr && d.bodyB != kInvalidBodyHandle)
      now.insert(std::minmax(d.bodyA, d.bodyB));
  // Jolt reuses the contacts of a pair at rest without asking again.
  BodyInterface &bi = w.physics->GetBodyInterface();
  std::vector<std::pair<BodyHandle, BodyHandle>> changed;
  std::set_symmetric_difference(now.begin(), now.end(), w.contacts->jointed.begin(),
                                w.contacts->jointed.end(), std::back_inserter(changed));
  for (const auto &[a, b] : changed)
    if (Body *body = bodyPtrForHandle(w, a)) bi.InvalidateContactCache(body->GetID());
  w.contacts->jointed = std::move(now);
}

ConstraintHandle JoltBackend::addConstraint(WorldHandle world,
                                            const ConstraintDesc &authored) {
  const ConstraintDesc desc = boundedDesc(authored);
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return kInvalidConstraintHandle;
  JoltWorld &w = it->second;

  // Resolve bodyA (required) and bodyB (invalid handle -> bind A to the world).
  Body *bodyA = bodyPtrForHandle(w, desc.bodyA);
  if (bodyA == nullptr) return kInvalidConstraintHandle;
  Body *bodyB = bodyPtrForHandle(w, desc.bodyB);
  Body &b2 = bodyB ? *bodyB : Body::sFixedToWorld;
  Ref<Constraint> c = createConstraint(*bodyA, b2, desc, w.springStep);
  if (c == nullptr) return kInvalidConstraintHandle;
  Ref<jolt::HookeConstraint> hooke = createHooke(*bodyA, b2, desc, w.springStep);
  addJoint(w, *c, hooke.GetPtr());
  if (!w.freeConstraints.empty()) {
    const std::size_t i = w.freeConstraints.back();
    w.freeConstraints.pop_back();
    w.constraints[i] = c;
    w.constraintDescs[i] = desc;
    w.stops[i] = jointStop(desc);
    w.hookes[i] = hooke;
    w.jointsChanged = true;
    return static_cast<ConstraintHandle>(i + 1);
  }
  w.constraints.push_back(c);  // keep the Ref alive for the world's lifetime
  w.constraintDescs.push_back(desc);
  w.stops.push_back(jointStop(desc));
  w.hookes.push_back(hooke);
  w.jointsChanged = true;
  return static_cast<ConstraintHandle>(w.constraints.size());  // 1-based handle
}

bool JoltBackend::updateConstraint(WorldHandle world, ConstraintHandle handle,
                                   const ConstraintDesc &authored) {
  const ConstraintDesc desc = boundedDesc(authored);
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return false;
  JoltWorld &w = it->second;
  if (handle == kInvalidConstraintHandle || handle > w.constraints.size()) return false;
  const std::size_t i = static_cast<std::size_t>(handle) - 1;
  const ConstraintDesc &old = w.constraintDescs[i];
  if (old.kind != desc.kind || old.bodyA != desc.bodyA || old.bodyB != desc.bodyB ||
      old.anchor != desc.anchor || old.axis != desc.axis || old.axis2 != desc.axis2)
    return false; // geometry changed: replaceConstraint
  Constraint *c = w.constraints[i].GetPtr();
  if (c == nullptr) return false; // its body was removed
  // Every constraint this backend creates is six-DOF (Jolt builds without RTTI).
  auto &sd = static_cast<SixDOFConstraint &>(*c);
  const SpringSettings soft = jointSpring(desc, w.springStep);
  Vec3 tMin, tMax, rMin, rMax;
  jointLimits(desc, soft.HasStiffness(), tMin, tMax, rMin, rMax);
  sd.SetTranslationLimits(tMin, tMax);
  sd.SetRotationLimits(rMin, rMax);
  applyJointDrive(sd, desc, soft);
  if (w.hookes[i] != nullptr) applyHookeDrive(*w.hookes[i], desc, soft);
  // Wake the bodies so a changed motor, stop or softness acts on a resting joint.
  BodyInterface &bi = w.physics->GetBodyInterface();
  for (Body *b : {sd.GetBody1(), sd.GetBody2()})
    if (b != nullptr && !b->IsStatic() && b != &Body::sFixedToWorld && bi.IsAdded(b->GetID()))
      bi.ActivateBody(b->GetID());
  w.constraintDescs[i] = desc;
  w.stops[i] = jointStop(desc);
  return true;
}

void JoltBackend::removeConstraint(WorldHandle world, ConstraintHandle handle) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  if (handle == kInvalidConstraintHandle || handle > w.constraints.size()) return;
  const std::size_t i = static_cast<std::size_t>(handle) - 1;
  if (Constraint *c = w.constraints[i].GetPtr()) {
    BodyInterface &bi = w.physics->GetBodyInterface();
    for (Body *b : {static_cast<TwoBodyConstraint *>(c)->GetBody1(),
                    static_cast<TwoBodyConstraint *>(c)->GetBody2()})
      if (b != &Body::sFixedToWorld && !b->IsStatic() && bi.IsAdded(b->GetID()))
        bi.ActivateBody(b->GetID());
    w.physics->RemoveConstraint(c);
  }
  if (w.hookes[i] != nullptr) w.physics->RemoveConstraint(w.hookes[i].GetPtr());
  w.constraints[i] = nullptr;
  w.hookes[i] = nullptr;
  w.freeConstraints.push_back(i);
  w.jointsChanged = true;
}

bool JoltBackend::replaceConstraint(WorldHandle world, ConstraintHandle handle,
                                    const ConstraintDesc &authored) {
  const ConstraintDesc desc = boundedDesc(authored);
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return false;
  JoltWorld &w = it->second;
  if (handle == kInvalidConstraintHandle || handle > w.constraints.size()) return false;
  Body *bodyA = bodyPtrForHandle(w, desc.bodyA);
  if (bodyA == nullptr) return false;
  Body *bodyB = bodyPtrForHandle(w, desc.bodyB);
  Body &b2 = bodyB ? *bodyB : Body::sFixedToWorld;
  Ref<Constraint> c = createConstraint(*bodyA, b2, desc, w.springStep);
  if (c == nullptr) return false;
  const std::size_t i = static_cast<std::size_t>(handle) - 1;
  if (w.constraints[i] != nullptr) w.physics->RemoveConstraint(w.constraints[i].GetPtr());
  if (w.hookes[i] != nullptr) w.physics->RemoveConstraint(w.hookes[i].GetPtr());
  Ref<jolt::HookeConstraint> hooke = createHooke(*bodyA, b2, desc, w.springStep);
  addJoint(w, *c, hooke.GetPtr());
  BodyInterface &bi = w.physics->GetBodyInterface();
  w.constraints[i] = c;
  w.constraintDescs[i] = desc;
  w.stops[i] = jointStop(desc);
  w.hookes[i] = hooke;
  w.jointsChanged = true;
  if (!bodyA->IsStatic() && bi.IsAdded(bodyA->GetID())) bi.ActivateBody(bodyA->GetID());
  if (bodyB != nullptr && !bodyB->IsStatic() && bi.IsAdded(bodyB->GetID()))
    bi.ActivateBody(bodyB->GetID());
  return true;
}

} // namespace x3d::runtime
