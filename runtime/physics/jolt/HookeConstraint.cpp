#include "HookeConstraint.hpp"

#include <Jolt/Physics/StateRecorder.h>
#ifdef JPH_DEBUG_RENDERER
#include <Jolt/Renderer/DebugRenderer.h>
#endif
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace x3d::runtime::jolt {

JPH::TwoBodyConstraint *HookeConstraintSettings::Create(JPH::Body &body1,
                                                        JPH::Body &body2) const {
  return new HookeConstraint(body1, body2, *this);
}

HookeConstraint::HookeConstraint(JPH::Body &body1, JPH::Body &body2,
                                 const HookeConstraintSettings &settings)
    : TwoBodyConstraint(body1, body2, settings), axis1OnBody2_(settings.axis1OnBody2) {
  const JPH::Body &carrier1 = axis1OnBody2_ ? body2 : body1;
  const JPH::Body &carrier2 = axis1OnBody2_ ? body1 : body2;
  local1_ = (carrier1.GetRotation().Conjugated() * settings.axis1).Normalized();
  local2_ = (carrier2.GetRotation().Conjugated() * settings.axis2).Normalized();
}

JPH::Vec3 HookeConstraint::axis1World() const {
  return (axis1OnBody2_ ? mBody2 : mBody1)->GetRotation() * local1_;
}

JPH::Vec3 HookeConstraint::axis2World() const {
  return (axis1OnBody2_ ? mBody1 : mBody2)->GetRotation() * local2_;
}

// With u = axis1 and v = axis2, the error C = angle(u, v) - pi/2 = -asin(u.v)
// changes at (w_v - w_u) . (u x v) / |u x v|, where w_u and w_v are the
// angular velocities of the bodies carrying u and v. Jolt's angle row holds
// axis . (w2 - w1), so the axis is (u x v) / |u x v|, negated when u rides
// body 2.
bool HookeConstraint::row(JPH::Vec3 &axis, float &error) const {
  const JPH::Vec3 u = axis1World();
  const JPH::Vec3 v = axis2World();
  const JPH::Vec3 cross = u.Cross(v);
  const float length = cross.Length();
  if (!(length > 1.0e-6f)) return false; // parallel: no direction to hold
  axis = (axis1OnBody2_ ? -cross : cross) / length;
  error = -std::asin(std::clamp(u.Dot(v), -1.0f, 1.0f));
  return true;
}

JPH::Vec3 HookeConstraint::RowAxis() const {
  JPH::Vec3 axis = JPH::Vec3::sZero();
  float error = 0.0f;
  return row(axis, error) ? axis : JPH::Vec3::sZero();
}

void HookeConstraint::SetMotor(int axis, float rate, float maxTorque) {
  if (axis < 0 || axis > 1) return;
  motorRate_[axis] = rate;
  motorTorque_[axis] = std::isfinite(maxTorque) ? std::max(maxTorque, 0.0f) : 0.0f;
}

void HookeConstraint::ResetWarmStart() {
  row_.Deactivate();
  for (JPH::AngleConstraintPart &m : motor_) m.Deactivate();
}

void HookeConstraint::SetupVelocityConstraint(float deltaTime) {
  float error = 0.0f;
  if (!row(rowAxis_, error)) {
    row_.Deactivate();
  } else if (spring_.HasStiffness()) {
    row_.CalculateConstraintPropertiesWithSettings(deltaTime, *mBody1, *mBody2, rowAxis_, 0.0f,
                                                   error, spring_);
  } else {
    row_.CalculateConstraintProperties(*mBody1, *mBody2, rowAxis_);
  }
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

void HookeConstraint::WarmStartVelocityConstraint(float warmStartImpulseRatio) {
  for (JPH::AngleConstraintPart &m : motor_) m.WarmStart(*mBody1, *mBody2, warmStartImpulseRatio);
  row_.WarmStart(*mBody1, *mBody2, warmStartImpulseRatio);
}

bool HookeConstraint::SolveVelocityConstraint(float deltaTime) {
  bool applied = false;
  // The motors first, the row last, as Jolt solves its motors before the
  // limits they push against.
  for (int i = 0; i < 2; ++i) {
    if (!motor_[i].IsActive()) continue;
    const float limit = deltaTime * motorTorque_[i];
    applied |= motor_[i].SolveVelocityConstraint(*mBody1, *mBody2, motorAxis_[i], -limit, limit);
  }
  if (row_.IsActive())
    applied |= row_.SolveVelocityConstraint(*mBody1, *mBody2, rowAxis_, -FLT_MAX, FLT_MAX);
  return applied;
}

bool HookeConstraint::SolvePositionConstraint(float, float baumgarte) {
  // A soft row closes its error through the spring's velocity bias alone.
  if (spring_.HasStiffness()) return false;
  JPH::Vec3 axis;
  float error = 0.0f;
  if (!row(axis, error) || error == 0.0f) return false;
  row_.CalculateConstraintProperties(*mBody1, *mBody2, axis);
  return row_.SolvePositionConstraint(*mBody1, *mBody2, error, baumgarte);
}

#ifdef JPH_DEBUG_RENDERER
void HookeConstraint::DrawConstraint(JPH::DebugRenderer *renderer) const {
  const JPH::Body &carrier1 = axis1OnBody2_ ? *mBody2 : *mBody1;
  const JPH::Body &carrier2 = axis1OnBody2_ ? *mBody1 : *mBody2;
  const JPH::RVec3 p1 = carrier1.GetCenterOfMassPosition();
  const JPH::RVec3 p2 = carrier2.GetCenterOfMassPosition();
  renderer->DrawArrow(p1, p1 + axis1World(), JPH::Color::sRed, 0.05f);
  renderer->DrawArrow(p2, p2 + axis2World(), JPH::Color::sGreen, 0.05f);
}
#endif

void HookeConstraint::SaveState(JPH::StateRecorder &stream) const {
  TwoBodyConstraint::SaveState(stream);
  row_.SaveState(stream);
  for (const JPH::AngleConstraintPart &m : motor_) m.SaveState(stream);
}

void HookeConstraint::RestoreState(JPH::StateRecorder &stream) {
  TwoBodyConstraint::RestoreState(stream);
  row_.RestoreState(stream);
  for (JPH::AngleConstraintPart &m : motor_) m.RestoreState(stream);
}

JPH::Ref<JPH::ConstraintSettings> HookeConstraint::GetConstraintSettings() const {
  auto *settings = new HookeConstraintSettings;
  ToConstraintSettings(*settings);
  settings->axis1 = axis1World();
  settings->axis2 = axis2World();
  settings->axis1OnBody2 = axis1OnBody2_;
  return settings;
}

namespace {
JPH::Mat44 frameAlong(JPH::Vec3Arg axis) {
  return JPH::Mat44::sRotation(JPH::Quat::sFromTo(JPH::Vec3::sAxisX(), axis));
}
} // namespace

JPH::Mat44 HookeConstraint::GetConstraintToBody1Matrix() const {
  return frameAlong(axis1OnBody2_ ? local2_ : local1_);
}

JPH::Mat44 HookeConstraint::GetConstraintToBody2Matrix() const {
  return frameAlong(axis1OnBody2_ ? local1_ : local2_);
}

} // namespace x3d::runtime::jolt
