#include "JoltBackendDetail.hpp"

#include <algorithm>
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

// A joint's degrees of freedom, along and about the axes of its frame.
enum Axis { TranslationX, TranslationY, TranslationZ, RotationX, RotationY, RotationZ };
constexpr int NumTranslation = RotationX;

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
struct JointFrame {
  Vec3 x, y;
};

JointFrame jointFrame(const ConstraintDesc &desc) {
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
// perpendicular instead of locking a rotation of its frame.
bool hookeAxes(const ConstraintDesc &d) {
  return (d.kind == ConstraintDesc::Kind::Universal ||
          d.kind == ConstraintDesc::Kind::DoubleAxisHinge) &&
         !isZero(d.axis) && !isZero(d.axis2);
}

// The degrees of freedom the joint removes from its frame. A Hinge, Universal
// or DoubleAxisHinge axis given as zero locks its rotation too; with both axes
// the rotation about their cross product is held by hookeAxes' row instead.
bool locks(const ConstraintDesc &d, Axis a) {
  using K = ConstraintDesc::Kind;
  switch (d.kind) {
  case K::Ball:
    return a < NumTranslation;
  case K::Hinge:
    return a != RotationX || isZero(d.axis);
  case K::Slider:
    return a != TranslationX;
  case K::Universal:
    return a < NumTranslation || (a == RotationX && !hookeAxes(d)) ||
           (a == RotationY && isZero(d.axis)) || (a == RotationZ && isZero(d.axis2));
  case K::DoubleAxisHinge:
    return (a < NumTranslation && !(a == TranslationY && d.suspensionForce > 0.0f)) ||
           (a == RotationZ && !hookeAxes(d)) || (a == RotationX && isZero(d.axis2)) ||
           (a == RotationY && isZero(d.axis));
  }
  return false;
}

bool hasSuspension(const ConstraintDesc &d) {
  return d.kind == ConstraintDesc::Kind::DoubleAxisHinge && d.suspensionForce > 0.0f;
}

// The joint's locked translations, softness, suspension and motors: what a run-time change to its
// fields or to the step length updates in place.
void applyJointDrive(jolt::JointConstraint &c, const ConstraintDesc &d) {
  for (int i = 0; i < NumTranslation; ++i) c.LockTranslation(i, locks(d, static_cast<Axis>(i)));
  c.SetSoftness(d.constantForceMix, d.errorCorrection);
  // §37 DoubleAxisHinge suspension: a spring along axis1 at rest at 0.
  const float stiffness = hasSuspension(d) ? d.suspensionForce : 0.0f;
  c.SetSuspension(stiffness, std::clamp(d.suspensionErrorCorrection, 0.0f, 1.0f) * 2.0f *
                                 std::sqrt(stiffness));
  // desc velocities are bodyA's rate relative to bodyB; the motor's is the
  // reverse. A motor about an axis given as zero has nothing to turn.
  const bool dah = d.kind == ConstraintDesc::Kind::DoubleAxisHinge;
  c.SetMotor(0, -d.motor1Velocity, dah && !isZero(d.axis) ? d.motor1MaxTorque : 0.0f);
  c.SetMotor(1, -d.motor2Velocity, dah && !isZero(d.axis2) ? d.motor2MaxTorque : 0.0f);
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
void applyStop(BodyInterface &bi, jolt::JointConstraint &c, const JointStop &stop, float dt) {
  if (stop.row == JointStop::Row::None || dt <= 0.0f) return;
  Body *b1 = c.GetBody1();
  Body *b2 = c.GetBody2();
  const bool dyn1 = b1->IsDynamic(), dyn2 = b2->IsDynamic();
  if ((!dyn1 || !b1->IsActive()) && (!dyn2 || !b2->IsActive())) return;
  const Mat44 frame1 = c.GetConstraintToBody1Matrix();
  const Mat44 frame2 = c.GetConstraintToBody2Matrix();
  const RVec3 a1 = b1->GetCenterOfMassTransform() * frame1.GetTranslation();
  const RVec3 a2 = b2->GetCenterOfMassTransform() * frame2.GetTranslation();
  const Vec3 r1 = Vec3(a1 - b1->GetCenterOfMassPosition());
  const Vec3 r2 = Vec3(a2 - b2->GetCenterOfMassPosition());
  const bool linear = stop.row == JointStop::Row::SlideX;
  const bool steering = stop.row == JointStop::Row::SwingY;
  const bool reversed = steering && c.Axis1OnBody2();
  const Vec3 n = reversed ? (b2->GetRotation() * frame2.GetColumn3(1)).Normalized()
                          : (b1->GetRotation() * frame1.GetColumn3(steering ? 1 : 0)).Normalized();

  float position = 0.0f, rate = 0.0f;
  if (linear) {
    position = Vec3(a2 - a1).Dot(n);
    rate = (b2->GetPointVelocity(a2) - b1->GetPointVelocity(a1)).Dot(n);
  } else {
    Quat q = c.RelativeRotation();
    if (q.GetW() < 0.0f) q = -q;
    if (stop.row == JointStop::Row::TwistX) {
      position = 2.0f * angleOf(q.GetX(), q.GetW());
    } else {
      Quat swing, twist;
      // Remove wheel spin in the frame carrying axis1, then express the
      // steering angle in the same body2-relative-to-body1 sign as the rate.
      (reversed ? q.Conjugated() : q).GetSwingTwist(swing, twist);
      position = 2.0f * angleOf(swing.GetY(), swing.GetW());
      if (reversed) position = -position;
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
  using Row = jolt::JointConstraint::Row;
  Row held[jolt::JointConstraint::kMaxRows];
  const int locked = c.Rows(0.0f, held); // no step: the suspension is no lock
  constexpr int kMaxRows = jolt::JointConstraint::kMaxRows + 1;
  Row rows[kMaxRows];
  std::copy_n(held, locked, rows);
  int count = locked;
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
  c.SetStopImpulse(lin1);
  if (dyn1) {
    bi.AddImpulse(b1->GetID(), lin1);
    bi.AddAngularImpulse(b1->GetID(), ang1);
  }
  if (dyn2) {
    bi.AddImpulse(b2->GetID(), lin2);
    bi.AddAngularImpulse(b2->GetID(), ang2);
  }
}

// Every §37 joint is one JointConstraint at the anchor, in the joint's frame.
Ref<jolt::JointConstraint> createConstraint(Body &bodyA, Body &b2, const ConstraintDesc &desc) {
  using Rotation = jolt::JointConstraintSettings::Rotation;
  jolt::JointConstraintSettings s;
  const auto withinLever = [](Vec3 anchor, const Body &body) {
    const Vec3 com(body.GetCenterOfMassPosition());
    const float lever = (anchor - com).Length();
    return lever > kMaxLever ? com + (anchor - com) * (kMaxLever / lever) : anchor;
  };
  const Vec3 anchor = withinLever(Vec3(desc.anchor.x, desc.anchor.y, desc.anchor.z), bodyA);
  s.anchor1 = RVec3(anchor);
  // The world (or a fixed body) does not turn, so its lever has no effect.
  s.anchor2 = RVec3(b2.IsStatic() ? anchor : withinLever(anchor, b2));
  const JointFrame f = jointFrame(desc);
  s.axisX = f.x;
  s.axisY = f.y;
  // The frame's rotations: none, two or all three are locked.
  int lockedRotations = 0;
  for (int i = 0; i < 3; ++i) {
    if (locks(desc, static_cast<Axis>(RotationX + i))) ++lockedRotations;
    else s.freeAxis = i;
  }
  s.rotation = hookeAxes(desc)       ? Rotation::Hooke
               : lockedRotations == 3 ? Rotation::Locked
               : lockedRotations == 2 ? Rotation::Hinge
                                      : Rotation::Free;
  // Universal axis1 = Y, axis2 = Z (axis2 made perpendicular to axis1);
  // DoubleAxisHinge axis1 = Y, axis2 = X. Axis1 rides the joint's body1,
  // which is bodyB (the world) when the joint is reversed.
  s.axis1 = f.y;
  s.axis2 = desc.kind == ConstraintDesc::Kind::Universal ? f.x.Cross(f.y) : f.x;
  s.axis1OnBody2 = desc.reversed;
  Ref<jolt::JointConstraint> c = static_cast<jolt::JointConstraint *>(s.Create(bodyA, b2));
  applyJointDrive(*c, desc);
  return c;
}

// Add a joint to the world, enabled while both its bodies are.
void addJoint(JoltWorld &w, jolt::JointConstraint &c) {
  c.SetEnabled(bothAdded(w.physics->GetBodyInterface(), c));
  w.physics->AddConstraint(&c);
}

} // namespace

void jolt::applyJointStops(JoltWorld &w, float h) {
  BodyInterface &bi = w.physics->GetBodyInterface();
  for (std::size_t i = 0; i < w.constraints.size(); ++i)
    if (auto *c = w.constraints[i].GetPtr()) {
      c->BeginStep();
      if (c->GetEnabled()) applyStop(bi, *c, w.stops[i], h);
    }
}

void jolt::refreshJointedPairs(JoltWorld &w) {
  std::set<std::pair<BodyHandle, BodyHandle>> now;
  for (std::size_t i = 0; i < w.constraints.size(); ++i)
    if (const ConstraintDesc &d = w.constraintDescs[i];
        w.constraints[i] != nullptr && !w.constraints[i]->contactsEnabled &&
        d.bodyB != kInvalidBodyHandle)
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
  Ref<jolt::JointConstraint> c = createConstraint(*bodyA, b2, desc);
  addJoint(w, *c);
  if (!w.freeConstraints.empty()) {
    const std::size_t i = w.freeConstraints.back();
    w.freeConstraints.pop_back();
    w.constraints[i] = c;
    w.constraintDescs[i] = desc;
    w.stops[i] = jointStop(desc);
    w.jointsChanged = true;
    return static_cast<ConstraintHandle>(i + 1);
  }
  w.constraints.push_back(c);  // keep the Ref alive for the world's lifetime
  w.constraintDescs.push_back(desc);
  w.stops.push_back(jointStop(desc));
  w.jointsChanged = true;
  return static_cast<ConstraintHandle>(w.constraints.size());  // 1-based handle
}

static void wakeJoint(JoltWorld &w, jolt::JointConstraint &c) {
  BodyInterface &bi = w.physics->GetBodyInterface();
  for (Body *b : {c.GetBody1(), c.GetBody2()})
    if (b != &Body::sFixedToWorld && !b->IsStatic() && bi.IsAdded(b->GetID()))
      bi.ActivateBody(b->GetID());
}

bool JoltBackend::Impl::setConstraintContacts(WorldHandle world, ConstraintHandle handle,
                                               bool enabled) {
  auto it = worlds.find(world);
  if (it == worlds.end()) return false;
  auto &w = it->second;
  if (!handle || handle > w.constraints.size()) return false;
  auto *c = w.constraints[handle - 1].GetPtr();
  if (!c || c->GetBody2() == &Body::sFixedToWorld) return false;
  if (c->contactsEnabled != enabled) {
    c->contactsEnabled = enabled;
    c->InvalidateReaction();
    w.jointsChanged = true;
    wakeJoint(w, *c);
  }
  return true;
}

bool JoltBackend::Impl::getConstraintImpulse(WorldHandle world, ConstraintHandle handle,
                                              SFVec3f &out) const {
  const auto it = worlds.find(world);
  if (it == worlds.end() || !handle || handle > it->second.constraints.size()) return false;
  const auto *c = it->second.constraints[handle - 1].GetPtr();
  Vec3 impulse;
  if (!c || !c->Reaction(impulse) || !std::isfinite(impulse.GetX()) ||
      !std::isfinite(impulse.GetY()) || !std::isfinite(impulse.GetZ())) return false;
  out = {impulse.GetX(), impulse.GetY(), impulse.GetZ()};
  return true;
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
  jolt::JointConstraint *c = w.constraints[i].GetPtr();
  if (c == nullptr) return false; // its body was removed
  applyJointDrive(*c, desc);
  // Wake the bodies so a changed motor, stop or softness acts on a resting joint.
  c->InvalidateReaction();
  wakeJoint(w, *c);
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
  if (jolt::JointConstraint *c = w.constraints[i].GetPtr()) {
    wakeJoint(w, *c);
    w.physics->RemoveConstraint(c);
  }
  w.constraints[i] = nullptr;
  w.jointsChanged = true;
  w.freeConstraints.push_back(i);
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
  Ref<jolt::JointConstraint> c = createConstraint(*bodyA, b2, desc);
  const std::size_t i = static_cast<std::size_t>(handle) - 1;
  if (auto *old = w.constraints[i].GetPtr()) {
    c->contactsEnabled = old->contactsEnabled;
    if (old->contactsEnabled) wakeJoint(w, *old);
    w.physics->RemoveConstraint(old);
  }
  addJoint(w, *c);
  BodyInterface &bi = w.physics->GetBodyInterface();
  w.constraints[i] = c;
  w.constraintDescs[i] = desc;
  w.stops[i] = jointStop(desc);
  w.jointsChanged = true;
  if (!bodyA->IsStatic() && bi.IsAdded(bodyA->GetID())) bi.ActivateBody(bodyA->GetID());
  if (bodyB != nullptr && !bodyB->IsStatic() && bi.IsAdded(bodyB->GetID()))
    bi.ActivateBody(bodyB->GetID());
  return true;
}

} // namespace x3d::runtime
