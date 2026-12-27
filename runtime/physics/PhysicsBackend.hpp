// Physics backend boundary for ISO/IEC 19775-1 §37 RigidBodyPhysics.
// See docs/wiki/explanation/decisions/0019-physics-seam.md.
#ifndef X3D_RUNTIME_PHYSICS_BACKEND_HPP
#define X3D_RUNTIME_PHYSICS_BACKEND_HPP

#include "x3d/core/X3Dtypes.hpp"  // SFVec3f, SFRotation — the runtime's own field types

#include <cstdint>
#include <vector>

namespace x3d::runtime {

using x3d::core::SFMatrix3f;
using x3d::core::SFRotation;
using x3d::core::SFVec2f;
using x3d::core::SFVec3f;

/**
 * @brief Opaque physics-world handle. Zero is invalid; return it only to the
 *        backend that created it.
 */
using WorldHandle = std::uint64_t;

/**
 * @brief Opaque handle a backend returns from addBody() to identify one body.
 *        Zero is the invalid handle.
 */
using BodyHandle = std::uint64_t;

/**
 * @brief Opaque handle a backend returns from addConstraint() to identify one
 *        joint/constraint. Zero is the invalid handle.
 */
using ConstraintHandle = std::uint64_t;

inline constexpr WorldHandle kInvalidWorldHandle = 0;

inline constexpr BodyHandle kInvalidBodyHandle = 0;

inline constexpr ConstraintHandle kInvalidConstraintHandle = 0;

/// The most solver iterations a step takes, whatever a scene's
/// RigidBodyCollection.iterations asks for.
inline constexpr int kMaxSolverIterations = 1000;

struct ContactPoint;

/** Nearest segment intersection. All vectors are world space. */
struct SegmentHit {
  BodyHandle body = kInvalidBodyHandle;
  std::uint32_t part = 0; // as in ContactPoint
  float fraction = 0;    // [0, 1]
  SFVec3f position{0, 0, 0};
  SFVec3f normal{0, 0, 0};
  SFVec3f pointVelocity{0, 0, 0}; // m/s, includes angular motion
};

/**
 * Optional native companion to PhysicsBackend, for use between steps.
 * Obtain it from the concrete backend (JoltBackend::nativePhysics()) and
 * pass it alongside the backend. It shares the backend's lifetime and handle
 * domains. Defaults report unsupported without changing outputs. Keeping this
 * separate preserves existing backend vtables and descriptor layouts.
 */
class NativePhysics {
public:
  virtual ~NativePhysics() = default;

  /**
   * Opt a joint into ordinary pair contacts from the next step. Every joint
   * on the pair must opt in. Jolt wakes the pair on change. The setting
   * follows the handle across update and replacement, never across removal.
   * False for unsupported, absent or world joints.
   */
  virtual bool setConstraintContacts(WorldHandle, ConstraintHandle, bool) { return false; }

  /**
   * Last step's world-space linear reaction on bodyA (N s). Negate for
   * bodyB or the world. Includes velocity rows (including suspension and
   * warm start) and limit impulses. Angular motors and external loads can
   * affect the reaction, but their impulses, contact impulses and position
   * correction are not added to it. Redundant joints may share load unevenly.
   * Jolt returns false without writing for absent, disabled or unsolved
   * joints, including steps spent asleep. Edits to the joint and disabling
   * or putting a body to sleep invalidate the sample until another solve.
   * As with other handle operations, discard handles on removal (slots reuse).
   */
  virtual bool getConstraintImpulse(WorldHandle, ConstraintHandle, SFVec3f &) const {
    return false;
  }

  /**
   * Consume the same buffer as PhysicsBackend::drainContacts, replacing both
   * outputs. linearApproachSpeeds[i] is max(0, (vA - vB) dot normal) in m/s
   * for contacts[i], sampled before resolution with the A-to-B normal and
   * centre-of-mass velocities (static zero, kinematic as driven). No angular
   * contribution. False for unsupported or invalid world, true even if empty.
   */
  virtual bool drainContactsWithLinearSpeeds(WorldHandle, std::vector<ContactPoint> &,
                                              std::vector<float> &) { return false; }

  /**
   * Nearest physical hit from origin to origin + displacement (metres),
   * endpoints included. False on miss, invalid input or unsupported, leaving
   * out unchanged. Jolt accepts finite components up to 1e9 in magnitude and
   * nonzero displacement with representable squared length. A solid containing
   * the origin gives fraction zero and a zero normal (also for boundary hits
   * at zero). Otherwise the normal is the shape's surface normal. Mesh
   * triangles are two-sided. Equal fractions may return any tied hit.
   * Skip ignored, disabled, noncolliding and sensor bodies. No body-pair
   * filters apply. Handles are local to world.
   */
  virtual bool castSegment(WorldHandle, const SFVec3f &, const SFVec3f &,
                           SegmentHit &, BodyHandle ignored = kInvalidBodyHandle) const {
    (void)ignored;
    return false;
  }
};

struct ShapePart;

/**
 * @brief Collision shape parameters; see docs/wiki/explanation/decisions/0019-physics-seam.md.
 * @details Box, Sphere and Cylinder are centred on the body's origin.
 *          ConvexHull and TriangleMesh carry body-local points: a backend uses
 *          the hull for a body that moves and the exact triangles for a fixed
 *          one (a fixed body can still be driven kinematically). Compound holds
 *          several shapes, each placed by its own offset from the body origin.
 */
struct ShapeDesc {
  enum class Kind { Box, Sphere, Cylinder, ConvexHull, TriangleMesh, Compound };

  Kind kind = Kind::Box;
  /** @brief Half-extents (x,y,z) when kind==Box. */
  SFVec3f boxHalfExtents{1, 1, 1};
  /** @brief Radius when kind==Sphere. */
  float sphereRadius = 1.0f;
  /** @brief Radius when kind==Cylinder (axis = Y, matching X3D Cylinder). */
  float cylinderRadius = 1.0f;
  /** @brief Half-height when kind==Cylinder. */
  float cylinderHalfHeight = 1.0f;
  /** @brief ConvexHull: the points to wrap. TriangleMesh: the vertices. */
  std::vector<SFVec3f> points;
  /** @brief TriangleMesh: three indices into points per triangle. */
  std::vector<std::uint32_t> triangles;
  /** @brief Compound: the parts, in collidable order. A contact names the
   *         part it touched (ContactPoint::partA/partB). */
  std::vector<ShapePart> parts;
  /** @brief False for a body that moves but takes part in no collision
   *         (§37.4.10: a RigidBody whose geometry field is empty). */
  bool collides = true;

  static ShapeDesc box(const SFVec3f &halfExtents);
  static ShapeDesc sphere(float radius);
  static ShapeDesc cylinder(float radius, float halfHeight);
  static ShapeDesc mesh(std::vector<SFVec3f> points, std::vector<std::uint32_t> triangles);
};

/** @brief One shape of a Compound, placed relative to the body origin. */
struct ShapePart {
  ShapeDesc shape;
  SFVec3f translation{0, 0, 0};
  SFRotation rotation{0, 0, 1, 0};
};

/**
 * @brief Joint parameters in world space.
 * @details One descriptor per §37 joint that maps to an engine constraint.
 *          MotorJoint and SliderJoint.sliderForce are torques/forces the
 *          PhysicsSystem applies itself (applyForce), so they need no kind.
 */
struct ConstraintDesc {
  /// Ball: BallJoint. Hinge: SingleAxisHingeJoint. Slider: SliderJoint.
  /// Universal: UniversalJoint (rotation about axis and axis2, none about
  /// their cross product). DoubleAxisHinge: DoubleAxisHingeJoint (rotation
  /// about axis, limited, and axis2; translation along axis only through the
  /// suspension spring).
  enum class Kind { Ball, Hinge, Slider, Universal, DoubleAxisHinge };
  Kind kind = Kind::Ball;
  BodyHandle bodyA = kInvalidBodyHandle;
  /** @brief The second body, or kInvalidBodyHandle to bind bodyA to the world. */
  BodyHandle bodyB = kInvalidBodyHandle;
  /** @brief anchorPoint (world space, as authored). Ignored for pure-axis use. */
  SFVec3f anchor{0, 0, 0};
  /** @brief Hinge/slider axis, or the first axis (world space). Ignored for Ball. */
  SFVec3f axis{0, 1, 0};
  /** @brief Second axis (Universal, DoubleAxisHinge; world space). */
  SFVec3f axis2{0, 1, 0};
  /** @brief Lower limit: angle (Hinge, DoubleAxisHinge axis, radians) or
   *         separation (Slider). Both limits at their ±pi / unbounded
   *         defaults leave the axis free. */
  float minLimit = 0.0f;
  /** @brief Upper limit, as minLimit. */
  float maxLimit = 0.0f;
  /** @brief §37 stopBounce at the limits, in [0,1] (0 = hard stop). */
  float stopBounce = 0.0f;
  /** @brief §37 stopErrorCorrection at the limits, in [0,1]. */
  float stopErrorCorrection = 0.8f;
  /** @brief The stops' softness, as ODE's constraint force mixing (0 =
   *         rigid): DoubleAxisHinge stop1ConstantForceMix; the collection's
   *         constantForceMix for the Hinge and Slider stops. */
  float stopConstantForceMix = 0.0f;
  /** @brief Motor target angular velocity about axis / axis2 (rad/s): the
   *         rate of bodyA relative to bodyB. Limits are measured the same way. */
  float motor1Velocity = 0.0f;
  float motor2Velocity = 0.0f;
  /** @brief Motor torque limit about axis / axis2 (N·m); 0 = no motor. */
  float motor1MaxTorque = 0.0f;
  float motor2MaxTorque = 0.0f;
  /** @brief DoubleAxisHinge suspension stiffness along axis (N/m); 0 = rigid. */
  float suspensionForce = 0.0f;
  /** @brief DoubleAxisHinge suspensionErrorCorrection, in [0,1]. */
  float suspensionErrorCorrection = 0.8f;
  /** @brief §37 RigidBodyCollection.constantForceMix: the softness of the
   *         degrees of freedom the joint locks, as ODE's constraint force
   *         mixing (0 = rigid). */
  float constantForceMix = 0.0f;
  /** @brief §37 RigidBodyCollection.errorCorrection: the fraction of a soft
   *         joint's error corrected per step (ODE's ERP), in [0,1]. */
  float errorCorrection = 0.8f;
  /** @brief bodyA is the joint's body2 and bodyB, the world, its body1: what
   *         the joint's body1 carries (Universal and DoubleAxisHinge axis)
   *         rides bodyB. Limits and motor velocities are given for bodyA as
   *         always. */
  bool reversed = false;

  bool operator==(const ConstraintDesc &) const = default;
};

/**
 * @brief bodyA/bodyB belong to the drained world; normal points from bodyA to bodyB.
 *        depth is penetration along normal.
 */
struct ContactPoint {
  BodyHandle bodyA = kInvalidBodyHandle;
  BodyHandle bodyB = kInvalidBodyHandle;
  /** @brief The Compound part of each body that touched; 0 otherwise. */
  std::uint32_t partA = 0;
  std::uint32_t partB = 0;
  SFVec3f position{0, 0, 0};
  SFVec3f normal{0, 1, 0};
  float depth = 0.0f;
  /** @brief Impulse along the normal that the step applied to keep the bodies
   *         apart (N s); 0 from a backend that does not report it. */
  float impulse = 0.0f;
  /** @brief Speed at which the touching points closed along the normal before
   *         the step resolved the contact (m/s, never negative); 0 from a
   *         backend that does not report it. */
  float approachSpeed = 0.0f;
};

/**
 * @brief §37 mass, inertia and center-of-mass overrides.
 *        Without overrideInertia, derive inertia from the collision shape; otherwise
 *        use the authored tensor verbatim (§37 RigidBody.inertia).
 *        centerOfMass offsets the shape centroid (§37 RigidBody.centerOfMass).
 */
struct MassProperties {
  float      mass = 1.0f;
  bool       overrideInertia = false;
  SFMatrix3f inertia{};              // 3x3, used iff overrideInertia
  SFVec3f    centerOfMass{0, 0, 0};  // (0,0,0) → no offset
};

/**
 * @brief A body's state as an impulse solver needs it (getBodyDynamics).
 * @details World space. A fixed or kinematic body has zero inverse mass and
 *          inverse inertia: an impulse does not move it, but its velocity
 *          still counts toward the relative velocity at a contact.
 */
struct BodyDynamics {
  SFVec3f centerOfMass{0, 0, 0};
  SFVec3f linearVelocity{0, 0, 0};
  SFVec3f angularVelocity{0, 0, 0};
  float inverseMass = 0.0f;
  /** @brief Inverse inertia tensor in world space, matrix[row][col]. */
  SFMatrix3f inverseInertia{};
  /** @brief The accelerations the next step applies on its own: gravity
   *         (scaled by the body's gravity factor) plus the accumulated force
   *         over the mass, and the accumulated torque through the inverse
   *         inertia. The solver predicts the step's velocities from them. */
  SFVec3f linearAcceleration{0, 0, 0};
  SFVec3f angularAcceleration{0, 0, 0};
};

/**
 * @brief The softness of a world's engine-generated contacts, as ODE's
 *        constraint force mixing and error reduction.
 * @details §37 CollisionCollection.softnessConstantForceMix / softnessErrorCorrection
 *          when appliedParameters selects CONSTANT_FORCE / ERROR_REDUCTION,
 *          otherwise RigidBodyCollection.constantForceMix / errorCorrection;
 *          maxCorrectionSpeed is the RigidBodyCollection's.
 */
struct ContactSoftness {
  /** @brief Constraint force mixing; 0 = rigid. */
  float constantForceMix = 0.0f;
  /** @brief Fraction of the penetration corrected per step, in [0,1]. */
  float errorCorrection = 0.8f;
  /** @brief Most speed (m/s) at which the correction separates bodies; < 0 = no limit. */
  float maxCorrectionSpeed = -1.0f;
  bool operator==(const ContactSoftness &) const = default;
};

/**
 * @brief How the surfaces of a world's engine-generated contacts move and slip
 *        (§37 CollisionCollection.surfaceSpeed, slipFactors, and the second
 *        of frictionCoefficients).
 * @details One of the two bodies carries the other: the one that is fixed, or
 *          of two free bodies the one added to the world first. Friction
 *          direction 1 is the world X axis projected onto the contact plane
 *          (Y where X is the contact normal). Direction 2 is direction 1 ×
 *          the normal pointing away from the carrying body: on a floor, +Z.
 */
struct ContactSurface {
  /** @brief Speed (m/s) of the carrying body's surface along friction
   *         directions 1 and 2, which friction gives to the other body. */
  SFVec2f speed{0, 0};
  /** @brief Sliding speed per newton of friction force along each direction. */
  SFVec2f slip{0, 0};
  /** @brief Friction coefficient along direction 2, when setContactResponse()'s
   *         is that of direction 1 only; < 0 = one coefficient for both. */
  float friction2 = -1.0f;
  bool operator==(const ContactSurface &o) const {
    return speed.x == o.speed.x && speed.y == o.speed.y && slip.x == o.slip.x &&
           slip.y == o.slip.y && friction2 == o.friction2;
  }
};

/**
 * @brief Non-default §37 solver settings; sentinels preserve backend defaults.
 */
struct SolverSettings {
  /** @brief §37 iterations (solver velocity iterations). 0 sentinel → default. */
  int velocityIterations = 0;
  /** @brief §37 errorCorrection [0,1] (position-error correction fraction).
   *         < 0 sentinel → default. */
  float errorCorrection = -1.0f;
  /** @brief §37 contactSurfaceThickness (m, allowed interpenetration).
   *         < 0 sentinel → default. */
  float contactSurfaceThickness = -1.0f;
  /** @brief §37 maxCorrectionSpeed (m/s, < 0 = no limit; -1 is the §37 default).
   *         < 0 sentinel → default. */
  float maxCorrectionSpeed = -1.0f;
  /** @brief §37 CollisionCollection.minBounceSpeed (m/s): a contact closing
   *         slower than this does not rebound. < 0 sentinel → default. */
  float minBounceSpeed = -1.0f;
  /** @brief §37 preferAccuracy: spend more solver iterations per step. */
  bool preferAccuracy = false;
  bool operator==(const SolverSettings &) const = default;
};

/**
 * @brief Owns worlds, bodies and engine state. PhysicsSystem retains the backend
 *        through a shared_ptr for the worlds' lifetime.
 */
class PhysicsBackend {
public:
  virtual ~PhysicsBackend();

  /**
   * @brief Create a physics world with the given gravity vector (m/s^2).
   * @return A non-zero WorldHandle on success, kInvalidWorldHandle on failure.
   */
  virtual WorldHandle createWorld(const SFVec3f &gravity) = 0;

  /**
   * @brief Destroy a world with its bodies and constraints; its handles become
   *        invalid. Called when the RigidBodyCollection leaves the scene. A
   *        backend that keeps worlds until its own destruction may ignore it.
   */
  virtual void destroyWorld(WorldHandle world);

  /**
   * @brief Remove one body, and any constraint attached to it, from its world.
   *        Called when a RigidBody leaves the scene while its collection stays,
   *        so the body no longer moves or collides. Default: ignored.
   */
  virtual void removeBody(WorldHandle world, BodyHandle body);

  /**
   * @brief Add one rigid body to a world.
   * @param world The world the body belongs to.
   * @param shape The collision and mass shape (see ShapeDesc).
   * @param mass Mass properties: mass in kilograms (fixed bodies ignore it);
   *             when overrideInertia=true the authored 3x3 inertia tensor is
   *             used verbatim (§37 RigidBody.inertia), otherwise the backend
   *             derives it from the collision shape; a non-zero centerOfMass
   *             offsets the body's COM from the shape centroid (§37
   *             RigidBody.centerOfMass).
   * @param fixed TRUE for an immovable (static) body; FALSE for a dynamic one.
   * @param pos Initial world-space position (the body's center).
   * @param ori Initial world-space orientation (axis-angle SFRotation).
   * @param linVel Initial linear velocity (m/s).
   * @param angVel Initial angular velocity (rad/s, axis-scaled).
   * @return A non-zero BodyHandle on success, kInvalidBodyHandle on failure.
   */
  virtual BodyHandle addBody(WorldHandle world, const ShapeDesc &shape,
                             const MassProperties &mass, bool fixed,
                             const SFVec3f &pos, const SFRotation &ori,
                             const SFVec3f &linVel, const SFVec3f &angVel) = 0;

  /**
   * @brief Add one joint/constraint to a world, between two bodies (or one body
   *        and the world).
   * @param world The world the bodies belong to.
   * @param desc The constraint description (kind, bodies, anchor, axis, limits).
   * @details All bodies the constraint references must already have been added
   *          (addBody) to `world` — constraints are built after the bodies exist.
   *          Two bodies a constraint joins do not collide with each other while
   *          it exists unless opted in via NativePhysics::setConstraintContacts.
   *          A backend with no joint support may return kInvalidConstraintHandle.
   * @return A non-zero ConstraintHandle on success, kInvalidConstraintHandle on
   *         failure.
   */
  virtual ConstraintHandle addConstraint(WorldHandle world,
                                         const ConstraintDesc &desc) = 0;

  /**
   * @brief Apply a linear force and torque to a body for the next step.
   * @details §37 forces/torques are "applied every presentation frame ...
   *          continuously applied until reset" — so the PhysicsSystem re-applies
   *          the body's summed forces/torques before each step (most engines,
   *          Jolt included, clear accumulated forces after each integration). A
   *          zero force+torque is a no-op. The body is (re)activated so a resting
   *          body responds to a newly-authored force.
   */
  virtual void applyForce(WorldHandle world, BodyHandle body,
                          const SFVec3f &force, const SFVec3f &torque) = 0;

  /**
   * @brief Set a body's gravity factor (1 = full world gravity, 0 = none).
   * @details Maps §37 RigidBody.useGlobalGravity: FALSE → 0 (the body ignores the
   *          collection's gravity), TRUE → 1. Set at enrol time and whenever
   *          useGlobalGravity changes.
   */
  virtual void setGravityFactor(WorldHandle world, BodyHandle body,
                                float factor) = 0;

  /**
   * @brief Change a world's gravity vector (m/s^2) from the next step
   *        (§37.4.11 RigidBodyCollection.gravity changed at run time).
   *        Default: ignored.
   */
  virtual void setGravity(WorldHandle world, const SFVec3f &gravity);

  /**
   * @brief Give a body a new shape, mass properties and fixed flag in place
   *        (§37.4.10: fixed, mass, inertia, centerOfMass, massDensityModel or
   *        geometry changed at run time).
   * @details `shape`, `mass` and `fixed` mean what they mean to addBody. The
   *          handle, pose and constraints stay, and the body's origin stays
   *          put when its centre of mass moves. A body made fixed stops; a body
   *          made free starts at rest, for the caller to set its velocity.
   * @return false when the backend cannot rebuild it (the body stays as it
   *         was). Default: false.
   */
  virtual bool rebuildBody(WorldHandle world, BodyHandle body, const ShapeDesc &shape,
                           const MassProperties &mass, bool fixed);

  /**
   * @brief Take a body out of the simulation, or put it back (§37.4.10
   *        RigidBody.enabled).
   * @details While out, the body keeps its pose, neither moves nor collides,
   *          and the constraints on it hold nothing; pose, velocity, force and
   *          impulse calls on it are ignored. A body put back starts at rest
   *          where it was, for the caller to set its pose and velocity.
   *          Default: ignored.
   */
  virtual void setBodyEnabled(WorldHandle world, BodyHandle body, bool enabled);

  /**
   * @brief Put a body to sleep (stop integrating it until a contact, joint
   *        or impulse wakes it) or wake it.
   * @details PhysicsSystem calls it for §37 auto-disable, whose speed and time
   *          thresholds it tracks per body; a backend never puts a body to
   *          sleep on its own. Default: ignored.
   */
  virtual void setBodyActive(WorldHandle world, BodyHandle body, bool active);

  /**
   * @brief Whether a body is currently awake (still integrated each step).
   * @details The observable sleeping state behind §37 autoDisable. Default: true
   *          (a backend without sleeping reports every body awake).
   */
  virtual bool isBodyActive(WorldHandle world, BodyHandle body) const;

  /**
   * @brief Set a world's per-contact combined friction + restitution.
   * @details Maps §37 CollisionCollection.frictionCoefficients / bounce, applied
   *          to every contact in the world (one CollisionCollection governs one
   *          RigidBodyCollection = one world). A negative value means "do not
   *          override" — the backend keeps its own default combine for that
   *          parameter. Default: no-op (backends without contacts ignore it).
   */
  virtual void setContactResponse(WorldHandle world, float friction,
                                  float restitution);

  /**
   * @brief Set the softness of a world's engine-generated contacts.
   * @details Default: no-op (backends without contacts ignore it).
   */
  virtual void setContactSoftness(WorldHandle world, const ContactSoftness &softness);

  /**
   * @brief Set the surface speed, slip and second friction coefficient of a
   *        world's engine-generated contacts.
   * @details Default: no-op (backends without contacts ignore it).
   */
  virtual void setContactSurface(WorldHandle world, const ContactSurface &surface);

  /**
   * @brief Read back a body's current linear + angular velocity.
   * @details The PhysicsSystem needs the previous-frame velocity to compute §37
   *          autoDamp damping (a force opposing the last frame's motion).
   * @param lin Out: linear velocity (m/s).
   * @param ang Out: angular velocity (rad/s, axis-scaled).
   */
  virtual void getBodyVelocity(WorldHandle world, BodyHandle body, SFVec3f &lin,
                               SFVec3f &ang) const = 0;

  /**
   * @brief Move a body to a new world pose for the next step (§37.4.10: an
   *        author write to position or orientation). Default: ignored.
   */
  virtual void setBodyTransform(WorldHandle world, BodyHandle body,
                                const SFVec3f &pos, const SFRotation &ori);

  /**
   * @brief Drive a fixed body kinematically so it reaches `pos`/`ori` after
   *        `dt` seconds of stepping.
   * @details The body becomes kinematic: it keeps ignoring forces and gravity
   *          but moves with the velocity that carries it to the target, so
   *          dynamic bodies touching it get a contact response (a platform
   *          carries what rests on it). The velocity holds until the next call
   *          or setBodyVelocity(). Default: teleport with setBodyTransform().
   */
  virtual void setKinematicTarget(WorldHandle world, BodyHandle body,
                                  const SFVec3f &pos, const SFRotation &ori, double dt);

  /**
   * @brief Reset a body's velocities for the next step (§37.4.10: an author
   *        write to linearVelocity or angularVelocity). Default: ignored.
   */
  virtual void setBodyVelocity(WorldHandle world, BodyHandle body,
                               const SFVec3f &lin, const SFVec3f &ang);

  /**
   * @brief Read a body's centre of mass, velocities and inverse mass
   *        properties for the §37 set_contacts solver (ContactSolver.hpp).
   * @return false when the backend cannot report them; the solver then
   *         leaves Contacts naming the body unapplied. Default: false.
   */
  virtual bool getBodyDynamics(WorldHandle world, BodyHandle body, BodyDynamics &out) const;

  /**
   * @brief Change a body's velocities by an impulse at its centre of mass:
   *        linear += inverseMass * linear impulse, angular += inverse inertia
   *        * angular impulse. Wakes the body. Fixed bodies ignore it.
   *        Default: ignored.
   */
  virtual void applyImpulse(WorldHandle world, BodyHandle body, const SFVec3f &linear,
                            const SFVec3f &angular);

  /**
   * @brief Replace a body's collision shape, keeping its mass, inertia, centre
   *        of mass and pose (§37.4.6: a CollisionSpace.useGeometry change;
   *        §37.3.1, §37.3.2, §37.4.4: an enabled change). A shape with
   *        collides FALSE leaves the body moving but colliding with nothing.
   * @return false when the backend cannot replace it (the old shape stays).
   *         Default: false.
   */
  virtual bool setBodyShape(WorldHandle world, BodyHandle body, const ShapeDesc &shape);

  /**
   * @brief Advance `world` by `dt` seconds (one integration step).
   * @details A fixed dt + fixed configuration must be deterministic so the sim
   *          golden trace is reproducible.
   */
  virtual void step(WorldHandle world, double dt) = 0;

  /**
   * @brief Read back a body's current world-space pose.
   * @param pos Out: the body's center position.
   * @param ori Out: the body's orientation (axis-angle SFRotation).
   */
  virtual void getBodyTransform(WorldHandle world, BodyHandle body,
                                SFVec3f &pos, SFRotation &ori) const = 0;

  /** Move out contacts buffered by step() since the previous drain.
   *  Default: no contacts. */
  virtual void drainContacts(WorldHandle world, std::vector<ContactPoint> &out);

  /**
   * @brief Apply §37 solver tuning to a world.
   * @details Maps the RigidBodyCollection's solver-tuning fields onto the
   *          backend's own solver. Each field is optional (its sentinel value
   *          means "leave the backend default"), so a world created at the §37
   *          defaults is byte-for-byte the backend's default configuration.
   *          Called again when a field changes at run time: each call replaces
   *          the last, so a field back at its sentinel returns to the default.
   *          Default: no-op (a backend without a tunable solver ignores it).
   */
  virtual void setSolverSettings(WorldHandle world,
                                 const SolverSettings &settings);

  /**
   * @brief Change a constraint's limits, stops, motors or suspension in place.
   * @details `desc` has the same kind, bodies, anchor and axes the constraint
   *          was created with; only the scalar parameters differ (an anchor or
   *          axis change re-creates the constraint through replaceConstraint).
   *          Returns false when the backend cannot update it. Default: false.
   */
  virtual bool updateConstraint(WorldHandle world, ConstraintHandle constraint,
                                const ConstraintDesc &desc);

  /**
   * @brief Remove a constraint and wake the bodies it joined; its handle
   *        becomes invalid. Called when a joint leaves its collection, or no
   *        longer names a simulated body. Also called for a constraint that
   *        went with its body (removeBody). Default: ignored.
   */
  virtual void removeConstraint(WorldHandle world, ConstraintHandle constraint);

  /**
   * @brief Re-create a constraint from `desc`, keeping its handle.
   * @details Used when an anchor, axis or body changes at run time. Angles and
   *          separations are then measured from the bodies' current pose.
   *          Returns false when the backend cannot replace it (the old
   *          constraint stays). Default: false.
   */
  virtual bool replaceConstraint(WorldHandle world, ConstraintHandle constraint,
                                 const ConstraintDesc &desc);
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_BACKEND_HPP
