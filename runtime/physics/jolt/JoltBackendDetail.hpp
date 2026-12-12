#pragma once

#include "JoltBackend.hpp"
#include "HookeConstraint.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cfloat>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace x3d::runtime {
namespace jolt {

// Collision layers: a body is either NON_MOVING (static) or MOVING (dynamic);
// a GHOST body moves but collides with nothing (a RigidBody with no geometry).
namespace Layers {
inline constexpr JPH::ObjectLayer NON_MOVING = 0;
inline constexpr JPH::ObjectLayer MOVING = 1;
inline constexpr JPH::ObjectLayer GHOST = 2;
inline constexpr JPH::ObjectLayer NUM_LAYERS = 3;
} // namespace Layers

// Maps each object layer to a broadphase layer.
class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
  BPLayerInterfaceImpl();
  JPH::uint GetNumBroadPhaseLayers() const override;
  JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer inLayer) const override;
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer inLayer) const override;
#endif
private:
  JPH::BroadPhaseLayer mObjectToBroadPhase[Layers::NUM_LAYERS];
};

// Which object layers collide with which broadphase layers.
class ObjectVsBroadPhaseLayerFilterImpl final
    : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
  bool ShouldCollide(JPH::ObjectLayer inLayer1,
                     JPH::BroadPhaseLayer inLayer2) const override;
};

// Which object layers collide with which object layers.
class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter {
public:
  bool ShouldCollide(JPH::ObjectLayer inObject1,
                     JPH::ObjectLayer inObject2) const override;
};

// A joint's stop: the limits of its own degree of freedom, in Jolt's
// convention (bodyB relative to bodyA), with ODE's limit-row parameters.
struct JointStop {
  enum class Row { None, TwistX, SwingY, SlideX } row = Row::None;
  float lo = 0.0f, hi = 0.0f;
  float bounce = 0.0f, erp = 0.8f, cfm = 0.0f;
};

// Records contacts during PhysicsSystem::Update into a buffer the runtime drains
// after each frame. Single-threaded job system (the deterministic default)
// serialises these callbacks; the mutex keeps it correct under a thread pool too.
class ContactCollector : public JPH::ContactListener {
public:
  void OnContactAdded(const JPH::Body &b1, const JPH::Body &b2,
                      const JPH::ContactManifold &manifold,
                      JPH::ContactSettings &ioSettings) override;
  void OnContactPersisted(const JPH::Body &b1, const JPH::Body &b2,
                          const JPH::ContactManifold &manifold,
                          JPH::ContactSettings &ioSettings) override;

  // Map a Jolt BodyID to the runtime's BodyHandle (index+1 into world.bodies).
  // Bound once after the world is in impl_->worlds (see createWorld). This vector
  // is mutated only by addBody at attach time; it is fully populated and
  // thereafter immutable before any step()/Update runs, so the contact callbacks
  // (which fire only during Update) always read a stable vector — safe even under
  // a thread-pool job system without locking handleFor's read.
  const std::vector<JPH::BodyID> *bodies = nullptr;

  // Per-contact response override (negative = unset, keep Jolt's default combine).
  // Set by setContactResponse from §37 CollisionCollection.frictionCoefficients/bounce.
  float combinedFriction = -1.0f;
  float combinedRestitution = -1.0f;

  // §37 contact softness (setContactSoftness): ODE's constraint force mixing
  // and error reduction, as the spring every contact's non-penetration
  // constraint gets for the current step length. The spring's correction
  // speed, ERP * penetration / h, stays within maxCorrectionSpeed.
  ContactSoftness softness;
  JPH::SpringSettings normalSpring; // hard until set
  float normalSpringMaxPenetration = FLT_MAX;
  float springStep = 0.0f;
  void refreshSpring(float h);
  void drain(std::vector<ContactPoint> &out);

private:
  void applyResponse(const JPH::Body &b1, const JPH::Body &b2, JPH::ContactSettings &ioSettings) const;
  BodyHandle handleFor(const JPH::BodyID &id) const;
  void record(const JPH::Body &b1, const JPH::Body &b2, const JPH::ContactManifold &manifold);
  std::vector<ContactPoint> buffer_;
  std::mutex mutex_;
};

// World: one JPH::PhysicsSystem + the bodies created in it.
struct JoltWorld {
  std::unique_ptr<JPH::PhysicsSystem> physics;
  std::vector<JPH::BodyID> bodies;       // index+1 is the BodyHandle we hand out
  std::vector<JPH::Body *> bodyPtrs;     // parallel: the Body* for constraint Create()
  std::vector<JPH::Ref<JPH::Constraint>> constraints;  // keep joints alive for the world
  std::vector<ConstraintDesc> constraintDescs;  // parallel: what each was built from
  std::vector<JointStop> stops;                 // parallel: each joint's stop
  // parallel: the axis row of a Universal or DoubleAxisHinge joint, else null
  std::vector<JPH::Ref<HookeConstraint>> hookes;
  std::unique_ptr<ContactCollector> contacts;  // per-world contact buffer
  bool optimized = false;           // broadphase optimized after bulk insertion
  // The step length the soft springs were computed for (ODE's softness
  // depends on it); step() recomputes them when a step's length differs.
  float springStep = 1.0f / 60.0f;
};

JPH::Body *bodyPtrForHandle(const JoltWorld &w, BodyHandle h);
bool bothAdded(const JPH::BodyInterface &bi, const JPH::TwoBodyConstraint &c);
JPH::SpringSettings odeSpring(float erp, float cfm, float h);
void refreshJointSprings(JoltWorld &w, float h);
void applyJointStops(JoltWorld &w, float h);

} // namespace jolt

// pImpl: all Jolt-owning state. The filter interfaces are members (they must
//    outlive every JPH::PhysicsSystem). Globals (Factory, types) are init'd once
//    per process here; refcounted so multiple backends don't double-init.
struct JoltBackend::Impl {
  JPH::TempAllocatorImpl tempAllocator;
  JPH::uint maxBodies;
  std::unique_ptr<JPH::JobSystem> jobSystem;
  jolt::BPLayerInterfaceImpl broadPhaseLayerInterface;
  jolt::ObjectVsBroadPhaseLayerFilterImpl objectVsBroadPhaseLayerFilter;
  jolt::ObjectLayerPairFilterImpl objectVsObjectLayerFilter;
  std::unordered_map<WorldHandle, jolt::JoltWorld> worlds;
  WorldHandle nextWorld = 1;

  explicit Impl(const JoltOptions &options);
};

} // namespace x3d::runtime
