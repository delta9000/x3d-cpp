#pragma once

#include "JoltBackend.hpp"
#include "JointGroup.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <memory>
#include <mutex>
#include <set>
#include <unordered_map>
#include <utility>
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
  JPH::ValidateResult OnContactValidate(const JPH::Body &b1, const JPH::Body &b2,
                                        JPH::RVec3Arg base,
                                        const JPH::CollideShapeResult &hit) override;
  void OnContactAdded(const JPH::Body &b1, const JPH::Body &b2,
                      const JPH::ContactManifold &manifold,
                      JPH::ContactSettings &ioSettings) override;
  void OnContactPersisted(const JPH::Body &b1, const JPH::Body &b2,
                          const JPH::ContactManifold &manifold,
                          JPH::ContactSettings &ioSettings) override;
  void OnContactSolved(JPH::uint64 contact, float impulse) override;

  // Per-contact response override (negative = unset, keep Jolt's default combine).
  // Set by setContactResponse from §37 CollisionCollection.frictionCoefficients/bounce.
  float combinedFriction = -1.0f;
  float combinedRestitution = -1.0f;
  // Set by setContactSurface, within limits the solver holds.
  ContactSurface surface;

  // §37 contact softness (setContactSoftness): ODE's constraint force mixing
  // and error reduction, as the spring every contact's non-penetration
  // constraint gets for the current step length. The spring's correction
  // speed, ERP * penetration / h, stays within maxCorrectionSpeed.
  ContactSoftness softness;
  JPH::SpringSettings normalSpring; // hard until set
  float normalSpringMaxPenetration = FLT_MAX;
  float springStep = 0.0f;
  void refreshSpring(float h);
  void drain(std::vector<ContactPoint> &out, std::vector<float> *speeds = nullptr);
  // The bodies a joint holds together, each pair's lower handle first. Read
  // while a step runs, changed only between steps.
  std::set<std::pair<BodyHandle, BodyHandle>> jointed;

private:
  void applyResponse(const JPH::Body &b1, const JPH::Body &b2, const JPH::ContactManifold &manifold,
                     JPH::ContactSettings &ioSettings) const;
  // Buffers the contact and asks the solver for its impulse.
  void record(const JPH::Body &b1, const JPH::Body &b2, const JPH::ContactManifold &manifold,
              JPH::ContactSettings &ioSettings);
  std::vector<ContactPoint> buffer_;
  std::vector<float> linearSpeeds_;
  std::mutex mutex_;
};

// World: one JPH::PhysicsSystem + the bodies created in it.
struct JoltWorld {
  std::unique_ptr<JPH::PhysicsSystem> physics;
  // index+1 is the BodyHandle we hand out, also kept as the body's user data
  std::vector<JPH::BodyID> bodies;
  std::vector<JPH::Body *> bodyPtrs;     // parallel: the Body* for constraint Create()
  std::vector<JPH::Ref<JointConstraint>> constraints;  // keep joints alive for the world
  std::vector<ConstraintDesc> constraintDescs;  // parallel: what each was built from
  std::vector<JointStop> stops;                 // parallel: each joint's stop
  std::vector<std::size_t> freeConstraints; // slots removeConstraint emptied
  std::vector<JointGroup> groups;
  bool jointsChanged = false;               // refresh jointed pairs and groups before stepping
  std::unique_ptr<ContactCollector> contacts;  // per-world contact buffer
  bool optimized = false;           // broadphase optimized after bulk insertion
  // The step length the soft contacts were computed for (ODE's softness
  // depends on it); step() recomputes them when a step's length differs.
  float springStep = 1.0f / 60.0f;
  float maxCorrectionSpeed = -1.0f; // of the solver settings; negative = no limit
};

// Scene values reach Jolt finite and within a range its single-precision
// squares hold: NaN becomes 0, anything larger is cut to the limit.
inline constexpr float kMaxDistance = 1.0e9f;       // m
inline constexpr float kMaxLinearSpeed = 1.0e5f;    // m/s
inline constexpr float kMaxAngularSpeed = 1.0e4f;   // rad/s
inline constexpr float kMaxAcceleration = 1.0e9f;   // m/s^2, rad/s^2
inline constexpr float kMaxSlip = 1.0e9f;           // m/s per N
inline constexpr float kMaxFriction = 1.0e9f;
inline constexpr float kMaxImpulse = 1.0e30f;       // N s
inline constexpr float kMaxMass = 1.0e12f, kMinMass = 1.0e-12f; // kg
inline float bounded(float v, float limit) {
  return v != v ? 0.0f : std::clamp(v, -limit, limit);
}
inline JPH::Vec3 bounded(const SFVec3f &v, float limit) {
  return JPH::Vec3(bounded(v.x, limit), bounded(v.y, limit), bounded(v.z, limit));
}
// `v` along its own direction, no longer than the limit: the factor keeps the
// scaled length from rounding to just above it, which Jolt asserts against.
inline JPH::Vec3 boundedLength(const SFVec3f &v, float limit) {
  const JPH::Vec3 b = bounded(v, 1.0e18f);
  const float length = b.Length();
  return length > limit ? b * (limit * (1.0f - 1.0e-6f) / length) : b;
}

JPH::Body *bodyPtrForHandle(const JoltWorld &w, BodyHandle h);
bool bothAdded(const JPH::BodyInterface &bi, const JPH::TwoBodyConstraint &c);
JPH::SpringSettings odeSpring(float erp, float cfm, float h);
void refreshJointedPairs(JoltWorld &w);
void applyJointStops(JoltWorld &w, float h);

} // namespace jolt

// pImpl: all Jolt-owning state. The filter interfaces are members (they must
//    outlive every JPH::PhysicsSystem). Globals (Factory, types) are init'd once
//    per process here; refcounted so multiple backends don't double-init.
struct JoltBackend::Impl final : NativePhysics {
  bool setConstraintContacts(WorldHandle, ConstraintHandle, bool) override;
  bool getConstraintImpulse(WorldHandle, ConstraintHandle, SFVec3f &) const override;
  bool drainContactsWithLinearSpeeds(WorldHandle, std::vector<ContactPoint> &,
                                     std::vector<float> &) override;
  bool castSegment(WorldHandle, const SFVec3f &, const SFVec3f &, SegmentHit &,
                   BodyHandle) const override;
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
