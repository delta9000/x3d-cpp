#include "JointGroup.hpp"

#include <Jolt/Physics/LargeIslandSplitter.h>
#include <Jolt/Physics/StateRecorder.h>
#ifdef JPH_DEBUG_RENDERER
#include <Jolt/Renderer/DebugRenderer.h>
#endif
#include <algorithm>
#include <cmath>

namespace x3d::runtime::jolt {

using JPH::Body;
using JPH::Mat44;
using JPH::Quat;
using JPH::RVec3;
using JPH::Vec3;
using Rotation = JointConstraintSettings::Rotation;

namespace {

// The rotation whose columns are the joint frame's axes.
Quat frameRotation(Vec3 x, Vec3 y) {
  const Vec3 z = x.Cross(y);
  return Mat44(JPH::Vec4(x, 0), JPH::Vec4(y, 0), JPH::Vec4(z, 0), JPH::Vec4(0, 0, 0, 1))
      .GetQuaternion()
      .Normalized();
}

// The rotation vector that turns unit vector `from` onto `to` the short way.
Vec3 turnBetween(Vec3 from, Vec3 to) {
  const Vec3 cross = from.Cross(to);
  const float sine = cross.Length();
  if (sine < 1.0e-9f) return Vec3::sZero();
  return cross * (angleOf(sine, from.Dot(to)) / sine);
}

// The rotation vector of `q`, at most half a turn.
Vec3 rotationVector(Quat q) {
  if (q.GetW() < 0.0f) q = -q;
  const Vec3 v = q.GetXYZ();
  const float sine = v.Length();
  return v * (sine < 1.0e-6f ? 2.0f : 2.0f * angleOf(sine, q.GetW()) / sine);
}

float inverseMass(const Body &b) {
  return b.IsDynamic() ? b.GetMotionProperties()->GetInverseMass() : 0.0f;
}

Mat44 inverseInertia(const Body &b) { return b.IsDynamic() ? b.GetInverseInertia() : Mat44::sZero(); }

} // namespace

JPH::TwoBodyConstraint *JointConstraintSettings::Create(Body &body1, Body &body2) const {
  return new JointConstraint(body1, body2, *this);
}

JointConstraint::JointConstraint(Body &body1, Body &body2, const JointConstraintSettings &s)
    : TwoBodyConstraint(body1, body2, s), rotation_(s.rotation), freeAxis_(s.freeAxis),
      axis1OnBody2_(s.axis1OnBody2) {
  const Quat inv1 = body1.GetRotation().Conjugated();
  const Quat inv2 = body2.GetRotation().Conjugated();
  local1_ = inv1 * Vec3(s.anchor1 - body1.GetCenterOfMassPosition());
  local2_ = inv2 * Vec3(s.anchor2 - body2.GetCenterOfMassPosition());
  const Quat frame = frameRotation(s.axisX, s.axisY);
  frame1_ = (inv1 * frame).Normalized();
  frame2_ = (inv2 * frame).Normalized();
  localAxis1_ = ((axis1OnBody2_ ? inv2 : inv1) * s.axis1).Normalized();
  localAxis2_ = ((axis1OnBody2_ ? inv1 : inv2) * s.axis2).Normalized();
}

void JointConstraint::NotifyShapeChanged(const JPH::BodyID &body, JPH::Vec3Arg deltaCom) {
  if (mBody1->GetID() == body) local1_ -= deltaCom;
  else if (mBody2->GetID() == body) local2_ -= deltaCom;
}

Vec3 JointConstraint::axis1World() const {
  return (axis1OnBody2_ ? mBody2 : mBody1)->GetRotation() * localAxis1_;
}

Vec3 JointConstraint::axis2World() const {
  return (axis1OnBody2_ ? mBody1 : mBody2)->GetRotation() * localAxis2_;
}

Quat JointConstraint::RelativeRotation() const {
  return (mBody1->GetRotation() * frame1_).Conjugated() * (mBody2->GetRotation() * frame2_);
}

void JointConstraint::SetSoftness(float forceMixing, float errorReduction) {
  // Outside these bounds the rows leave the range single precision resolves.
  forceMixing_ = forceMixing > 0.0f ? std::clamp(forceMixing, 1.0e-12f, 1.0e9f) : 0.0f;
  errorReduction_ = std::clamp(errorReduction, 0.0f, 1.0f);
}

void JointConstraint::SetSuspension(float stiffness, float damping) {
  stiffness_ = std::max(stiffness, 0.0f);
  damping_ = std::max(damping, 0.0f);
}

void JointConstraint::SetMotor(int axis, float rate, float maxTorque) {
  if (axis < 0 || axis > 1) return;
  motorRate_[axis] = rate;
  motorTorque_[axis] = std::isfinite(maxTorque) ? std::max(maxTorque, 0.0f) : 0.0f;
}

int JointConstraint::Rows(float deltaTime, Row (&out)[kMaxRows]) const {
  int count = 0;
  const float invStep = deltaTime > 0.0f ? 1.0f / deltaTime : 0.0f;
  // As with contacts, the step resolves the spring only while it is no stiffer
  // than m / h^2 (m the bodies' reduced mass); a stiffer one stays rigid.
  const bool soft = forceMixing_ > 0.0f && invStep > 0.0f &&
                    errorReduction_ * deltaTime * (inverseMass(*mBody1) + inverseMass(*mBody2)) <=
                        forceMixing_;
  const auto add = [&](Row row) {
    if (soft) {
      row.bias = errorReduction_ * invStep;
      row.softness = forceMixing_ * invStep;
    }
    out[count++] = row;
  };

  const Quat rotation1 = mBody1->GetRotation(), rotation2 = mBody2->GetRotation();
  const Mat44 frame = Mat44::sRotation(rotation1 * frame1_);
  // The suspension and its transverse locks follow axis1. When the wheel
  // is the only body, the backend puts it first and the world carries axis1.
  // Measure the gap in the carrier's frame. Its lever reaches the other
  // anchor, where the rotating frame measures the relative velocity.
  const bool worldSuspension = axis1OnBody2_ && stiffness_ > 0.0f;
  const Mat44 translationFrame = worldSuspension ? Mat44::sRotation(rotation2 * frame2_) : frame;
  const Vec3 centres(mBody2->GetCenterOfMassPosition() - mBody1->GetCenterOfMassPosition());
  const Vec3 arm1 = rotation1 * local1_, arm2 = rotation2 * local2_;
  Vec3 gap = centres + arm2 - arm1;
  Vec3 lever1 = worldSuspension ? arm1 : centres + arm2;
  Vec3 lever2 = worldSuspension ? arm1 - centres : arm2;
  Vec3 turn = Vec3::sZero(); // Locked: the rotation error, in the frame on body 1
  if (rotation_ == Rotation::Locked) {
    turn = rotationVector(RelativeRotation());
    // Bodies that do not turn against each other are held as well at any other
    // point. Between their centres, nearer the lighter one, the levers stay
    // short however far a slider has moved from its anchor.
    const float m1 = inverseMass(*mBody1), m2 = inverseMass(*mBody2);
    const Vec3 point = m1 + m2 > 0.0f ? centres * (m2 / (m1 + m2)) : lever1;
    gap += frame.Multiply3x3(turn).Cross(point - lever1);
    lever1 = point;
    lever2 = point - centres;
  } else if (lock_[0] && lock_[1] && lock_[2]) {
    // Equate the two anchor velocities. Unlike a suspension, a joint that
    // locks all translations needs no rotating axis to measure the gap.
    // Extending either arm across a residual gap adds a spurious torque
    // that can feed energy into the next joint in a chain.
    lever1 = arm1;
    lever2 = arm2;
  }
  for (int i = 0; i < 3; ++i) {
    const bool spring = i == 1 && !lock_[i] && stiffness_ > 0.0f && invStep > 0.0f;
    if (!lock_[i] && !spring) continue;
    const Vec3 t = translationFrame.GetColumn3(i);
    const Row row{-t, -lever1.Cross(t), t, lever2.Cross(t), gap.Dot(t)};
    if (lock_[i]) {
      add(row);
      continue;
    }
    // The implicit step of a spring and damper.
    const float reach = damping_ + deltaTime * stiffness_;
    out[count] = row;
    out[count].bias = stiffness_ / reach;
    out[count].softness = invStep / reach;
    ++count;
  }

  const auto addAngular = [&](Vec3 t, float error) {
    add(Row{Vec3::sZero(), -t, Vec3::sZero(), t, error});
  };
  switch (rotation_) {
  case Rotation::Free:
    break;
  case Rotation::Hinge: {
    const Vec3 axisOn2 = Mat44::sRotation(rotation2 * frame2_).GetColumn3(freeAxis_);
    const Vec3 error = turnBetween(frame.GetColumn3(freeAxis_), axisOn2);
    for (int i = 1; i < 3; ++i) {
      const Vec3 t = frame.GetColumn3((freeAxis_ + i) % 3);
      addAngular(t, error.Dot(t));
    }
    break;
  }
  case Rotation::Hooke: {
    // With u = axis1 and v = axis2, the error angle(u, v) - pi/2 = -asin(u.v)
    // changes at (w_v - w_u) . (u x v) / |u x v|, where w_u and w_v are the
    // angular velocities of the bodies carrying u and v.
    const Vec3 u = axis1World(), v = axis2World();
    const Vec3 cross = u.Cross(v);
    const float length = cross.Length();
    if (length > 1.0e-6f) // else parallel: no direction to hold
      addAngular((axis1OnBody2_ ? -cross : cross) / length,
                 -static_cast<float>(std::asin(double(std::clamp(u.Dot(v), -1.0f, 1.0f)))));
    break;
  }
  case Rotation::Locked:
    for (int i = 0; i < 3; ++i) addAngular(frame.GetColumn3(i), turn[i]);
    break;
  }
  return count;
}

bool JointConstraint::locksPoint() const {
  // Only a point lock uses the body's own arm on all three translation rows.
  return rotation_ != Rotation::Locked && lock_[0] && lock_[1] && lock_[2];
}

void JointConstraint::setupVelocityRows(float deltaTime) {
  system_.count = Rows(deltaTime, system_.rows);
  predictionStep_ = locksPoint() && system_.rows[0].softness > 0.0f ? deltaTime : 0.0f;
  setupMotors();
}

bool JointConstraint::canPredictAnchorMotion() const {
  if (predictionStep_ == 0.0f) return true;
  // At a turn of 0.2 radians the neglected second-order displacement of
  // the predicted arm is at most 2% of its length. A large existing gap
  // can also change the motion substantially as the spring recoils. Stay
  // in the same small-displacement regime for both, relative to the arms
  // that can move. The world's local anchor can be an absolute position.
  constexpr float limit = 0.2f;
  // Angular springs can also recoil into a neighbouring joint, even if
  // their own anchors are at the centres of mass.
  float tilt2 = 0.0f;
  for (int i = 3; i < system_.count; ++i) tilt2 += system_.rows[i].error * system_.rows[i].error;
  if (tilt2 > limit * limit) return false;
  const float a = mBody1->IsStatic() ? 0.0f : local1_.LengthSq();
  const float b = mBody2->IsStatic() ? 0.0f : local2_.LengthSq();
  if (a + b == 0.0f) return true;
  const float spin = std::max(a > 0.0f ? mBody1->GetAngularVelocity().LengthSq() : 0.0f,
                              b > 0.0f ? mBody2->GetAngularVelocity().LengthSq() : 0.0f);
  float gap2 = 0.0f;
  for (int i = 0; i < 3; ++i) gap2 += system_.rows[i].error * system_.rows[i].error;
  return predictionStep_ * predictionStep_ * spin <= limit * limit &&
         gap2 <= limit * limit * (a + b);
}

void JointConstraint::predictAnchorMotion(float deltaTime) {
  // A rotating anchor travels on an arc. Using its initial tangent for the
  // whole step misses the inward displacement and can add energy to a loop.
  // Predict the arm at mid-step, r + h/2 (w x r). Use the same lever for
  // anchor displacement and for the torque of its reaction.
  const auto shift = [deltaTime](const Body &body, Vec3 local) {
    return (0.5f * deltaTime) * body.GetAngularVelocity().Cross(body.GetRotation() * local);
  };
  const Vec3 a = shift(*mBody1, local1_), b = shift(*mBody2, local2_);
  for (int i = 0; i < 3; ++i) {
    Row &row = system_.rows[i];
    row.ang1 += a.Cross(row.lin1);
    row.ang2 += b.Cross(row.lin2);
  }
}

// L D L^T of the rows' matrix. A row that the earlier ones hold already, or
// that neither body can answer, gets no impulse.
void JointConstraint::System::factor(const Body &body1, const Body &body2) {
  invMass1 = inverseMass(body1);
  invMass2 = inverseMass(body2);
  invInertia1 = inverseInertia(body1);
  invInertia2 = inverseInertia(body2);
  double d[kMaxRows] = {};
  for (int i = 0; i < count; ++i) {
    const Vec3 lin1 = invMass1 * rows[i].lin1, lin2 = invMass2 * rows[i].lin2;
    const Vec3 ang1 = invInertia1.Multiply3x3(rows[i].ang1);
    const Vec3 ang2 = invInertia2.Multiply3x3(rows[i].ang2);
    for (int j = 0; j <= i; ++j) {
      double v = double(lin1.Dot(rows[j].lin1)) + double(ang1.Dot(rows[j].ang1)) +
                 double(lin2.Dot(rows[j].lin2)) + double(ang2.Dot(rows[j].ang2));
      if (i == j) v += rows[i].softness;
      const double diagonal = v;
      for (int k = 0; k < j; ++k) v -= l[i][k] * l[j][k] * d[k];
      if (j < i) {
        l[i][j] = v * invD[j];
      } else {
        const bool held = !(v > 1.0e-9 * diagonal) || !std::isfinite(v);
        d[i] = held ? 0.0 : v;
        invD[i] = held ? 0.0 : 1.0 / v;
      }
    }
  }
}

void JointConstraint::System::solve(double (&x)[kMaxRows]) const {
  for (int i = 0; i < count; ++i)
    for (int j = 0; j < i; ++j) x[i] -= l[i][j] * x[j];
  for (int i = 0; i < count; ++i) x[i] *= invD[i];
  for (int i = count - 1; i >= 0; --i)
    for (int j = i + 1; j < count; ++j) x[i] -= l[j][i] * x[j];
}

JointConstraint::System::Change
JointConstraint::System::change(const double (&impulse)[kMaxRows]) const {
  Vec3 lin1 = Vec3::sZero(), ang1 = Vec3::sZero(), lin2 = Vec3::sZero(), ang2 = Vec3::sZero();
  for (int i = 0; i < count; ++i) {
    const float x = static_cast<float>(impulse[i]);
    lin1 += x * rows[i].lin1;
    ang1 += x * rows[i].ang1;
    lin2 += x * rows[i].lin2;
    ang2 += x * rows[i].ang2;
  }
  return {invMass1 * lin1, invInertia1.Multiply3x3(ang1), invMass2 * lin2,
          invInertia2.Multiply3x3(ang2)};
}

void JointConstraint::ResetWarmStart() {
  linearImpulse_ = angularImpulse_ = Vec3::sZero();
  for (JPH::AngleConstraintPart &m : motor_) m.Deactivate();
}

bool JointConstraint::IsActive() const {
  // All the edges must enter the same island, including a sleeping tail.
  return group_ ? group_->active_ : TwoBodyConstraint::IsActive();
}

JPH::uint JointConstraint::BuildIslandSplits(JPH::LargeIslandSplitter &splitter) const {
  if (!group_) return TwoBodyConstraint::BuildIslandSplits(splitter);
  // The first edge writes every body, so contacts on any edge must wait.
  splitter.AssignToNonParallelSplit(mBody1);
  return splitter.AssignToNonParallelSplit(mBody2);
}

void JointConstraint::SetupVelocityConstraint(float deltaTime) {
  if (group_) {
    if (group_->links_.front().joint == this) group_->setup(deltaTime);
    return;
  }
  system_ = {};
  setupVelocityRows(deltaTime);
  if (predictionStep_ == 0.0f) system_.factor(*mBody1, *mBody2);
}

void JointConstraint::setupMotors() {
  for (int i = 0; i < 2; ++i) {
    if (motorTorque_[i] > 0.0f) {
      motorAxis_[i] = i == 0 ? axis1World() : axis2World();
      // The part holds axis . (w2 - w1) at -bias.
      motor_[i].CalculateConstraintProperties(*mBody1, *mBody2, motorAxis_[i], -motorRate_[i]);
    } else {
      motor_[i].Deactivate();
    }
  }
}

void JointConstraint::applyImpulse(const double (&impulse)[kMaxRows]) {
  const System::Change c = system_.change(impulse);
  if (mBody1->IsDynamic()) {
    mBody1->GetMotionProperties()->AddLinearVelocityStep(c.lin1);
    mBody1->GetMotionProperties()->AddAngularVelocityStep(c.ang1);
  }
  if (mBody2->IsDynamic()) {
    mBody2->GetMotionProperties()->AddLinearVelocityStep(c.lin2);
    mBody2->GetMotionProperties()->AddAngularVelocityStep(c.ang2);
  }
}

void JointConstraint::WarmStartVelocityConstraint(float ratio) {
  if (group_) {
    if (group_->links_.front().joint == this) group_->warmStart(ratio);
    return;
  }
  if (predictionStep_ != 0.0f) {
    if (canPredictAnchorMotion()) predictAnchorMotion(predictionStep_);
    system_.factor(*mBody1, *mBody2);
  }
  warmStart(ratio);
  applyImpulse(total_);
}

void JointConstraint::warmStart(float warmStartImpulseRatio) {
  for (JPH::AngleConstraintPart &m : motor_) m.WarmStart(*mBody1, *mBody2, warmStartImpulseRatio);
  for (int i = 0; i < system_.count; ++i) {
    const Row &row = system_.rows[i];
    // A translation row has a linear direction, a rotation row only an angular one.
    const bool linear = row.lin2 != Vec3::sZero();
    total_[i] = system_.invD[i] == 0.0 ? 0.0
                : warmStartImpulseRatio *
                      (linear ? linearImpulse_.Dot(row.lin2) : angularImpulse_.Dot(row.ang2));
  }
}

bool JointConstraint::solveMotors(float deltaTime) {
  bool applied = false;
  // The motors first, the rows last, as Jolt solves its motors before the
  // limits they push against.
  for (int i = 0; i < 2; ++i) {
    if (!motor_[i].IsActive()) continue;
    const float limit = deltaTime * motorTorque_[i];
    applied |= motor_[i].SolveVelocityConstraint(*mBody1, *mBody2, motorAxis_[i], -limit, limit);
  }
  return applied;
}

bool JointConstraint::SolveVelocityConstraint(float deltaTime) {
  if (group_) return group_->links_.front().joint == this && group_->solveVelocity(deltaTime);
  bool applied = solveMotors(deltaTime);
  const Vec3 v1 = mBody1->GetLinearVelocity(), w1 = mBody1->GetAngularVelocity();
  const Vec3 v2 = mBody2->GetLinearVelocity(), w2 = mBody2->GetAngularVelocity();
  double impulse[kMaxRows] = {};
  for (int i = 0; i < system_.count; ++i) {
    const Row &row = system_.rows[i];
    const float rate = row.lin1.Dot(v1) + row.ang1.Dot(w1) + row.lin2.Dot(v2) + row.ang2.Dot(w2);
    impulse[i] = -(rate + double(row.bias) * row.error + row.softness * total_[i]);
  }
  system_.solve(impulse);
  for (int i = 0; i < system_.count; ++i) {
    applied |= impulse[i] != 0.0;
    total_[i] += impulse[i];
  }
  saveImpulse();
  applyImpulse(impulse);
  return applied;
}

void JointConstraint::saveImpulse() {
  linearImpulse_ = angularImpulse_ = Vec3::sZero();
  for (int i = 0; i < system_.count; ++i) {
    const Row &row = system_.rows[i];
    if (row.lin2 != Vec3::sZero()) linearImpulse_ += static_cast<float>(total_[i]) * row.lin2;
    else angularImpulse_ += static_cast<float>(total_[i]) * row.ang2;
  }
}

bool JointConstraint::SolvePositionConstraint(float deltaTime, float baumgarte) {
  if (group_) return group_->links_.front().joint == this && group_->solvePosition(deltaTime, baumgarte);
  // A soft row closes its error through its velocity bias alone.
  Row rows[kMaxRows];
  const int all = Rows(deltaTime, rows);
  System hard;
  double x[kMaxRows] = {};
  bool applied = false;
  for (int i = 0; i < all; ++i) {
    if (rows[i].softness > 0.0f) continue;
    applied |= rows[i].error != 0.0f;
    x[hard.count] = -double(baumgarte) * rows[i].error;
    hard.rows[hard.count++] = rows[i];
  }
  if (!applied) return false;
  hard.factor(*mBody1, *mBody2);
  hard.solve(x);
  const System::Change c = hard.change(x);
  if (mBody1->IsDynamic()) {
    mBody1->AddPositionStep(c.lin1);
    mBody1->AddRotationStep(c.ang1);
  }
  if (mBody2->IsDynamic()) {
    mBody2->AddPositionStep(c.lin2);
    mBody2->AddRotationStep(c.ang2);
  }
  return true;
}

#ifdef JPH_DEBUG_RENDERER
void JointConstraint::DrawConstraint(JPH::DebugRenderer *renderer) const {
  const RVec3 a1 = mBody1->GetCenterOfMassTransform() * local1_;
  const RVec3 a2 = mBody2->GetCenterOfMassTransform() * local2_;
  renderer->DrawArrow(mBody1->GetCenterOfMassPosition(), a1, JPH::Color::sRed, 0.05f);
  renderer->DrawArrow(mBody2->GetCenterOfMassPosition(), a2, JPH::Color::sGreen, 0.05f);
}
#endif

void JointConstraint::SaveState(JPH::StateRecorder &stream) const {
  TwoBodyConstraint::SaveState(stream);
  stream.Write(linearImpulse_);
  stream.Write(angularImpulse_);
  for (const JPH::AngleConstraintPart &m : motor_) m.SaveState(stream);
}

void JointConstraint::RestoreState(JPH::StateRecorder &stream) {
  TwoBodyConstraint::RestoreState(stream);
  stream.Read(linearImpulse_);
  stream.Read(angularImpulse_);
  for (JPH::AngleConstraintPart &m : motor_) m.RestoreState(stream);
}

JPH::Ref<JPH::ConstraintSettings> JointConstraint::GetConstraintSettings() const {
  auto *s = new JointConstraintSettings;
  ToConstraintSettings(*s);
  s->anchor1 = mBody1->GetCenterOfMassTransform() * local1_;
  s->anchor2 = mBody2->GetCenterOfMassTransform() * local2_;
  const Mat44 frame = Mat44::sRotation(mBody1->GetRotation() * frame1_);
  s->axisX = frame.GetColumn3(0);
  s->axisY = frame.GetColumn3(1);
  s->rotation = rotation_;
  s->freeAxis = freeAxis_;
  s->axis1 = axis1World();
  s->axis2 = axis2World();
  s->axis1OnBody2 = axis1OnBody2_;
  return s;
}

Mat44 JointConstraint::GetConstraintToBody1Matrix() const {
  return Mat44::sRotationTranslation(frame1_, local1_);
}

Mat44 JointConstraint::GetConstraintToBody2Matrix() const {
  return Mat44::sRotationTranslation(frame2_, local2_);
}

} // namespace x3d::runtime::jolt
