#pragma once
// A §37 joint for the Jolt backend, as one constraint whose rows are solved
// together. Private to the backend.
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Constraints/ConstraintPart/AngleConstraintPart.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>
#include <cmath>

namespace x3d::runtime::jolt {

// atan2 for the solver. The float functions of the C libraries differ in the
// last bit; those in double agree once rounded to float.
inline float angleOf(float y, float x) {
  return static_cast<float>(std::atan2(static_cast<double>(y), static_cast<double>(x)));
}

class JointGroup;

/// What a joint holds, given in world space at the bodies' current poses.
class JointConstraintSettings final : public JPH::TwoBodyConstraintSettings {
public:
  /// How the bodies may turn relative to each other. Free: any way. Hinge:
  /// about one frame axis (freeAxis). Hooke: about axis1 as one body carries
  /// it and about axis2 as the other does. Locked: not at all.
  enum class Rotation { Free, Hinge, Hooke, Locked };

  JPH::RVec3 anchor1 = JPH::RVec3::sZero(); ///< the anchor on body 1
  JPH::RVec3 anchor2 = JPH::RVec3::sZero(); ///< the anchor on body 2
  JPH::Vec3 axisX = JPH::Vec3::sAxisX();    ///< the joint frame; Z = X x Y
  JPH::Vec3 axisY = JPH::Vec3::sAxisY();
  Rotation rotation = Rotation::Free;
  int freeAxis = 0; ///< Hinge: 0, 1 or 2 for the frame's X, Y or Z
  /// The axes of a Hooke joint and of the motors. axis1 rides body 1, or
  /// body 2 when axis1OnBody2 is set (the joint's body1 is the world, so the
  /// backend's first body is the joint's body2); axis2 rides the other body.
  JPH::Vec3 axis1 = JPH::Vec3::sAxisX();
  JPH::Vec3 axis2 = JPH::Vec3::sAxisY();
  bool axis1OnBody2 = false;

  JPH::TwoBodyConstraint *Create(JPH::Body &body1, JPH::Body &body2) const override;
};

/// Holds the locked translations and rotations of a joint, each hard or with
/// ODE's constraint force mixing, a suspension spring along the frame's Y
/// axis, and a velocity motor about axis1 and axis2.
///
/// The locked rows and the suspension are solved as one linear system, as ODE
/// solves a joint's rows. On a lever that is long against the body's radius of
/// gyration they oppose each other so strongly that solving one after another,
/// as Jolt's six-DOF constraint does with springs, does not converge in the
/// solver's iterations, and what is left over throws the body.
class JointConstraint final : public JPH::TwoBodyConstraint {
public:
  /// One scalar constraint: its Jacobian, its error, and how the velocity
  /// solver treats it (rate = -bias * error - softness * impulse).
  struct Row {
    JPH::Vec3 lin1, ang1, lin2, ang2;
    float error = 0.0f;
    float bias = 0.0f;     ///< 1/s
    float softness = 0.0f; ///< 0 = hard: the position solver corrects the error
  };
  static constexpr int kMaxRows = 6;

  JointConstraint(JPH::Body &body1, JPH::Body &body2, const JointConstraintSettings &settings);

  JPH::EConstraintSubType GetSubType() const override { return JPH::EConstraintSubType::User1; }
  bool IsActive() const override;
  JPH::uint BuildIslandSplits(JPH::LargeIslandSplitter &splitter) const override;
  void NotifyShapeChanged(const JPH::BodyID &body, JPH::Vec3Arg deltaCom) override;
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
  JPH::Mat44 GetConstraintToBody1Matrix() const override;
  JPH::Mat44 GetConstraintToBody2Matrix() const override;

  /// Hold (the default) or free translation along the frame's X, Y or Z.
  void LockTranslation(int axis, bool locked) { lock_[axis] = locked; }
  /// The constraint force mixing and error reduction of the locked rows, as
  /// ODE defines them; a mixing of 0 makes them hard.
  void SetSoftness(float forceMixing, float errorReduction);
  /// A spring along the frame's Y axis, which acts while that translation is
  /// not locked; a stiffness of 0 removes it.
  void SetSuspension(float stiffness, float damping);
  /// Drive axis 0 (axis1) or 1 (axis2): body 2's angular velocity relative
  /// to body 1 along the axis is held at `rate` with at most `maxTorque`;
  /// a torque of 0 turns the motor off.
  void SetMotor(int axis, float rate, float maxTorque);

  /// Does the world's frame on backend body 2 carry the steering axis?
  bool Axis1OnBody2() const { return axis1OnBody2_; }
  /// The rotation of body 2's frame in body 1's.
  JPH::Quat RelativeRotation() const;
  /// Fill `out` with the rows at the bodies' current poses, for a step of
  /// `deltaTime` seconds, and return how many there are.
  int Rows(float deltaTime, Row (&out)[kMaxRows]) const;

  // Keep query validity independent of the warm-start cache. A sleeping
  // island can skip the solver entirely while retaining the old cache.
  bool contactsEnabled = false;
  void InvalidateReaction() { solved_ = false; }
  void BeginStep() {
    InvalidateReaction();
    stopImpulse_ = JPH::Vec3::sZero();
  }
  void SetStopImpulse(JPH::Vec3 impulseOnA) { stopImpulse_ = impulseOnA; }
  bool Reaction(JPH::Vec3 &onA) const {
    if (!solved_ || !GetEnabled()) return false;
    onA = stopImpulse_ - linearImpulse_;
    return true;
  }

private:
  friend class JointGroup;
  JointGroup *group_ = nullptr;
  void setupMotors();
  bool solveMotors(float deltaTime);
  void warmStart(float ratio);
  void saveImpulse();

  /// The rows and the factored matrix J M^-1 J^T + softness.
  struct System {
    Row rows[kMaxRows];
    double l[kMaxRows][kMaxRows] = {}; ///< unit lower triangle of L D L^T
    double invD[kMaxRows] = {};        ///< 0 for a row the others already hold
    int count = 0;
    float invMass1 = 0.0f, invMass2 = 0.0f;
    JPH::Mat44 invInertia1 = JPH::Mat44::sZero(), invInertia2 = JPH::Mat44::sZero();
    void factor(const JPH::Body &body1, const JPH::Body &body2);
    void solve(double (&x)[kMaxRows]) const;
    /// The change of the bodies' motion under an impulse on each row.
    struct Change {
      JPH::Vec3 lin1, ang1, lin2, ang2;
    };
    Change change(const double (&impulse)[kMaxRows]) const;
  };
  JPH::Vec3 axis1World() const;
  JPH::Vec3 axis2World() const;
  void applyImpulse(const double (&impulse)[kMaxRows]);

  // The anchors relative to each body's centre of mass, and the joint frame,
  // in the bodies' local frames.
  JPH::Vec3 local1_, local2_;
  JPH::Quat frame1_, frame2_;
  JPH::Vec3 localAxis1_, localAxis2_;
  bool lock_[3] = {true, true, true};
  JointConstraintSettings::Rotation rotation_;
  int freeAxis_;
  bool axis1OnBody2_;

  float forceMixing_ = 0.0f, errorReduction_ = 0.8f;
  float stiffness_ = 0.0f, damping_ = 0.0f;
  float motorRate_[2] = {0.0f, 0.0f};
  float motorTorque_[2] = {0.0f, 0.0f};

  bool solved_ = false;
  JPH::Vec3 stopImpulse_ = JPH::Vec3::sZero();
  System system_;
  double total_[kMaxRows] = {};
  // The step's impulse on body 2 in world space, from which the next step
  // starts whatever its rows' directions.
  JPH::Vec3 linearImpulse_ = JPH::Vec3::sZero();
  JPH::Vec3 angularImpulse_ = JPH::Vec3::sZero();
  JPH::Vec3 motorAxis_[2] = {JPH::Vec3::sZero(), JPH::Vec3::sZero()};
  JPH::AngleConstraintPart motor_[2];
};

} // namespace x3d::runtime::jolt
