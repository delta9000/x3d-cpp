// §37.4.11 RigidBodyCollection.set_contacts: apply author-supplied Contact
// nodes to the bodies as impulses, ahead of the engine's own step.
#ifndef X3D_RUNTIME_PHYSICS_CONTACT_SOLVER_HPP
#define X3D_RUNTIME_PHYSICS_CONTACT_SOLVER_HPP

#include "PhysicsBackend.hpp"

#include "x3d/core/X3Dtypes.hpp"

#include <cstddef>
#include <vector>

namespace x3d::nodes {
class Contact;
class RigidBodyCollection;
}

namespace x3d::runtime {

/**
 * @brief One §37.4.2 Contact, resolved to backend handles, with every
 *        appliedParameters choice settled to a value.
 * @details normal points from body1 toward body2, the direction
 *          CollisionSensor reports: the contact is resolved when body2 has
 *          moved `depth` along it relative to body1. A kInvalidBodyHandle body
 *          is the immovable world.
 */
struct ContactConstraint {
  BodyHandle body1 = kInvalidBodyHandle;
  BodyHandle body2 = kInvalidBodyHandle;
  SFVec3f position{0, 0, 0};
  SFVec3f normal{0, 1, 0};
  float depth = 0.0f;
  /// Restitution in [0,1] (BOUNCE), applied when the approach speed exceeds
  /// minBounceSpeed; 0 without BOUNCE.
  float bounce = 0.0f;
  float minBounceSpeed = 0.1f;
  /// USER_FRICTION: friction direction 1 is frictionDirection projected onto
  /// the contact plane; otherwise the sliding direction.
  bool userFriction = false;
  SFVec3f frictionDirection{0, 1, 0};
  /// Coulomb coefficients for friction directions 1 and 2
  /// (FRICTION_COEFFICIENT-2); both 0 without it, so the contact is frictionless.
  SFVec2f friction{0, 0};
  /// Relative surface speed of body2 over body1 along friction directions 1
  /// and 2 (SPEED-1, SPEED-2), m/s.
  SFVec2f surfaceSpeed{0, 0};
  /// Force-dependent slip along friction directions 1 and 2 (SLIP-1, SLIP-2):
  /// sliding speed per newton of friction force.
  SFVec2f slip{0, 0};
  /// Constraint force mixing (CONSTANT_FORCE, else the collection's
  /// constantForceMix): penetration speed per newton of contact force.
  float constantForceMix = 0.0001f;
  /// Fraction of `depth` corrected over one frame (ERROR_REDUCTION, else the
  /// collection's errorCorrection).
  float errorCorrection = 0.8f;
};

/// The step a set of contacts is solved for.
struct ContactSolveSettings {
  /// Gauss-Seidel passes over the contacts (RigidBodyCollection.iterations).
  int iterations = 10;
  /// The integrator step the impulses act over, in seconds.
  double stepTime = 1.0 / 60.0;
  /// The frame the contacts hold for (every step of one tick), in seconds:
  /// errorCorrection * depth is corrected over it.
  double frameTime = 1.0 / 60.0;
  /// Upper bound on the separation speed of the depth correction, m/s;
  /// negative = none (RigidBodyCollection.maxCorrectionSpeed).
  float maxCorrectionSpeed = -1.0f;
};

/**
 * @brief Settle a Contact node's appliedParameters against its collection.
 * @details body1/body2 are left invalid: the caller resolves them.
 */
ContactConstraint contactConstraint(const nodes::Contact &contact,
                                    const nodes::RigidBodyCollection &collection);

/**
 * @brief Solve `contacts` for one step and apply the resulting impulses
 *        through PhysicsBackend::applyImpulse.
 * @details Sequential impulses: a non-negative normal impulse brings the
 *          approach speed to the bounce (or depth-correction) target, softened
 *          by constantForceMix; friction impulses along the two friction
 *          directions are bounded by the Coulomb cone and softened by slip.
 *          Contacts whose bodies the backend cannot report
 *          (getBodyDynamics false), or with no movable body, are skipped.
 * @return The number of contacts applied.
 */
std::size_t solveContacts(PhysicsBackend &backend, WorldHandle world,
                          const std::vector<ContactConstraint> &contacts,
                          const ContactSolveSettings &settings);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_CONTACT_SOLVER_HPP
