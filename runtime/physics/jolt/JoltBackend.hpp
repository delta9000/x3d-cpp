// Jolt implementation of PhysicsBackend, enabled by X3D_CPP_BUILD_PHYSICS.
// Keep Jolt headers in the implementation to isolate their types and warnings.
// See docs/wiki/explanation/decisions/0019-physics-seam.md.
#ifndef X3D_RUNTIME_PHYSICS_JOLT_BACKEND_HPP
#define X3D_RUNTIME_PHYSICS_JOLT_BACKEND_HPP

#include "PhysicsBackend.hpp"

#include <cstddef>
#include <memory>

namespace x3d::runtime {

/// JoltBackend construction options.
struct JoltOptions {
  /// 0: a single-threaded, host-independent deterministic job system (the
  /// golden-trace contract). N > 0: a pool of N workers, deterministic only for
  /// a fixed N.
  unsigned workerThreads = 0;
  /// Bodies one world (one RigidBodyCollection) holds; also its body-pair and
  /// contact-constraint capacity. A body past it is not added, and
  /// PhysicsSystem::droppedBodyCount() counts it.
  unsigned maxBodiesPerWorld = 1024;
  /// Per-step scratch memory. 0 sizes it from maxBodiesPerWorld (10 KiB per
  /// body, at least 10 MiB).
  std::size_t tempAllocatorBytes = 0;
};

/**
 * @brief Jolt-backed PhysicsBackend. Owns all Jolt state; deterministic step.
 * @details Construction performs the one-time Jolt global init (allocator,
 *          Factory, type registration); destruction tears it down. Each
 *          createWorld() builds a JPH::PhysicsSystem with its own gravity;
 *          addBody() creates + adds a Jolt body from a ShapeDesc; step() runs one
 *          fixed-substep Update(); getBodyTransform() reads the body's
 *          center-of-mass pose back into SF* types.
 */
class JoltBackend : public PhysicsBackend {
public:
  /**
   * @brief Construct the backend.
   * @param workerThreads 0 (default) → a single-threaded, host-independent
   *        deterministic job system (the golden-trace contract: identical results
   *        regardless of CPU core count). A value > 0 uses a thread pool of that
   *        many workers — faster for large scenes, but determinism then holds only
   *        for a fixed thread count.
   */
  explicit JoltBackend(unsigned workerThreads = 0);
  /** @brief Construct with explicit options (threads, world capacity). */
  explicit JoltBackend(const JoltOptions &options);
  ~JoltBackend() override;

  JoltBackend(const JoltBackend &) = delete;
  JoltBackend &operator=(const JoltBackend &) = delete;

  NativePhysics &nativePhysics();

  WorldHandle createWorld(const SFVec3f &gravity) override;
  void destroyWorld(WorldHandle world) override;
  void removeBody(WorldHandle world, BodyHandle body) override;
  BodyHandle addBody(WorldHandle world, const ShapeDesc &shape,
                     const MassProperties &mass, bool fixed, const SFVec3f &pos,
                     const SFRotation &ori, const SFVec3f &linVel,
                     const SFVec3f &angVel) override;
  ConstraintHandle addConstraint(WorldHandle world,
                                 const ConstraintDesc &desc) override;
  bool updateConstraint(WorldHandle world, ConstraintHandle constraint,
                        const ConstraintDesc &desc) override;
  void removeConstraint(WorldHandle world, ConstraintHandle constraint) override;
  bool replaceConstraint(WorldHandle world, ConstraintHandle constraint,
                         const ConstraintDesc &desc) override;
  void applyForce(WorldHandle world, BodyHandle body, const SFVec3f &force,
                  const SFVec3f &torque) override;
  void setGravityFactor(WorldHandle world, BodyHandle body,
                        float factor) override;
  void setGravity(WorldHandle world, const SFVec3f &gravity) override;
  bool rebuildBody(WorldHandle world, BodyHandle body, const ShapeDesc &shape,
                   const MassProperties &mass, bool fixed) override;
  void setBodyEnabled(WorldHandle world, BodyHandle body, bool enabled) override;
  void setBodyActive(WorldHandle world, BodyHandle body, bool active) override;
  bool isBodyActive(WorldHandle world, BodyHandle body) const override;
  void setContactResponse(WorldHandle world, float friction,
                          float restitution) override;
  void setContactSoftness(WorldHandle world, const ContactSoftness &softness) override;
  void setContactSurface(WorldHandle world, const ContactSurface &surface) override;
  void setSolverSettings(WorldHandle world,
                         const SolverSettings &settings) override;
  void setBodyTransform(WorldHandle world, BodyHandle body, const SFVec3f &pos,
                        const SFRotation &ori) override;
  void setKinematicTarget(WorldHandle world, BodyHandle body, const SFVec3f &pos,
                          const SFRotation &ori, double dt) override;
  void setBodyVelocity(WorldHandle world, BodyHandle body, const SFVec3f &lin,
                       const SFVec3f &ang) override;
  void getBodyVelocity(WorldHandle world, BodyHandle body, SFVec3f &lin,
                       SFVec3f &ang) const override;
  bool getBodyDynamics(WorldHandle world, BodyHandle body, BodyDynamics &out) const override;
  void applyImpulse(WorldHandle world, BodyHandle body, const SFVec3f &linear,
                    const SFVec3f &angular) override;
  bool setBodyShape(WorldHandle world, BodyHandle body, const ShapeDesc &shape) override;
  void step(WorldHandle world, double dt) override;
  void getBodyTransform(WorldHandle world, BodyHandle body, SFVec3f &pos,
                        SFRotation &ori) const override;
  void drainContacts(WorldHandle world,
                     std::vector<ContactPoint> &out) override;

private:
  struct Impl;            // hides every JPH type from this header
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_JOLT_BACKEND_HPP
