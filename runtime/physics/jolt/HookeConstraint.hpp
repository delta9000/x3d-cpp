#pragma once
// The rotational part of a §37 UniversalJoint or DoubleAxisHingeJoint for
// the Jolt backend: a Hooke's (Cardan) joint. Internal to JoltBackend.cpp;
// not installed.
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Constraints/ConstraintPart/AngleConstraintPart.h>
#include <Jolt/Physics/Constraints/SpringSettings.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

namespace x3d::runtime::jolt {

/// Where the two axes are, given in world space at the bodies' current poses.
/// axis1 rides body 2 when axis1OnBody2 is set (the joint's body1 is the
/// world, so the backend's first body is the joint's body2), else body 1;
/// axis2 rides the other body.
class HookeConstraintSettings final : public JPH::TwoBodyConstraintSettings {
public:
  JPH::Vec3 axis1 = JPH::Vec3::sAxisX();
  JPH::Vec3 axis2 = JPH::Vec3::sAxisY();
  bool axis1OnBody2 = false;
  JPH::TwoBodyConstraint *Create(JPH::Body &body1, JPH::Body &body2) const override;
};

/// Keeps axis1, carried by one body, perpendicular to axis2, carried by the
/// other: one angular row about their cross product, so the bodies turn
/// freely about both axes and about nothing else. The row is hard, or soft
/// through a spring (the joint's constant force mixing). Each axis can also
/// have a velocity motor about the axis as its body carries it now.
///
/// Jolt's six-DOF constraint cannot express this: it splits the relative
/// rotation into a swing and a twist, and locking the twist about axis1 x
/// axis2 (or holding it with a position motor) lets the axes drift off
/// perpendicular as soon as both turn.
class HookeConstraint final : public JPH::TwoBodyConstraint {
public:
  HookeConstraint(JPH::Body &body1, JPH::Body &body2, const HookeConstraintSettings &settings);

  JPH::EConstraintSubType GetSubType() const override { return JPH::EConstraintSubType::User1; }
  void NotifyShapeChanged(const JPH::BodyID &, JPH::Vec3Arg) override {} // axes only
  void ResetWarmStart() override;
  void SetupVelocityConstraint(float deltaTime) override;
  void WarmStartVelocityConstraint(float warmStartImpulseRatio) override;
  bool SolveVelocityConstraint(float deltaTime) override;
  bool SolvePositionConstraint(float deltaTime, float baumgarte) override;
#ifdef JPH_DEBUG_RENDERER
  void DrawConstraint(JPH::DebugRenderer *renderer) const override;
#endif
  void SaveState(JPH::StateRecorder &stream) const override;
  void RestoreState(JPH::StateRecorder &stream) override;
  JPH::Ref<JPH::ConstraintSettings> GetConstraintSettings() const override;
  /// X is the axis that body carries.
  JPH::Mat44 GetConstraintToBody1Matrix() const override;
  JPH::Mat44 GetConstraintToBody2Matrix() const override;

  /// Soften the row (a spring without stiffness leaves it hard).
  void SetSpring(const JPH::SpringSettings &spring) { spring_ = spring; }
  /// Drive axis 0 (axis1) or 1 (axis2): body 2's angular velocity relative
  /// to body 1 along the axis is held at `rate` with at most `maxTorque`;
  /// a torque of 0 turns the motor off.
  void SetMotor(int axis, float rate, float maxTorque);
  /// The row's axis in world space, in Jolt's Jacobian convention (the row
  /// holds axis . (w2 - w1)); zero when the axes are parallel.
  JPH::Vec3 RowAxis() const;

private:
  JPH::Vec3 axis1World() const;
  JPH::Vec3 axis2World() const;
  /// The row's axis and error (the angle between the axes less 90 degrees).
  bool row(JPH::Vec3 &axis, float &error) const;

  JPH::Vec3 local1_; // axis1 in the local frame of the body carrying it
  JPH::Vec3 local2_; // axis2 likewise
  bool axis1OnBody2_ = false;
  JPH::SpringSettings spring_;
  JPH::Vec3 rowAxis_ = JPH::Vec3::sZero();
  JPH::AngleConstraintPart row_;
  float motorRate_[2] = {0.0f, 0.0f};
  float motorTorque_[2] = {0.0f, 0.0f};
  JPH::Vec3 motorAxis_[2] = {JPH::Vec3::sZero(), JPH::Vec3::sZero()};
  JPH::AngleConstraintPart motor_[2];
};

} // namespace x3d::runtime::jolt
