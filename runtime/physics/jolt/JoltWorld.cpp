#include "JoltBackendDetail.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <utility>

JPH_SUPPRESS_WARNINGS

using namespace JPH;

namespace x3d::runtime::jolt {

// Broadphase layers.
namespace BroadPhaseLayers {
static constexpr BroadPhaseLayer NON_MOVING(0);
static constexpr BroadPhaseLayer MOVING(1);
static constexpr uint NUM_LAYERS(2);
} // namespace BroadPhaseLayers

BPLayerInterfaceImpl::BPLayerInterfaceImpl() {
  mObjectToBroadPhase[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
  mObjectToBroadPhase[Layers::MOVING] = BroadPhaseLayers::MOVING;
  mObjectToBroadPhase[Layers::GHOST] = BroadPhaseLayers::MOVING;
}

uint BPLayerInterfaceImpl::GetNumBroadPhaseLayers() const {
  return BroadPhaseLayers::NUM_LAYERS;
}

BroadPhaseLayer BPLayerInterfaceImpl::GetBroadPhaseLayer(ObjectLayer inLayer) const {
  return mObjectToBroadPhase[inLayer];
}

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
const char *BPLayerInterfaceImpl::GetBroadPhaseLayerName(BroadPhaseLayer inLayer) const {
  return "Layer";
}
#endif

bool ObjectVsBroadPhaseLayerFilterImpl::ShouldCollide(ObjectLayer inLayer1,
                                                      BroadPhaseLayer inLayer2) const {
  switch (inLayer1) {
  case Layers::NON_MOVING:
    return inLayer2 == BroadPhaseLayers::MOVING;
  case Layers::MOVING:
    return true;
  default: // GHOST collides with nothing
    return false;
  }
}

bool ObjectLayerPairFilterImpl::ShouldCollide(ObjectLayer inObject1,
                                              ObjectLayer inObject2) const {
  switch (inObject1) {
  case Layers::NON_MOVING:
    return inObject2 == Layers::MOVING; // static collides only with dynamic
  case Layers::MOVING:
    return inObject2 != Layers::GHOST; // dynamic collides with all but ghosts
  default:
    return false;
  }
}

// ODE's constraint force mixing (CFM) and error reduction (ERP) as a Jolt
// spring. A row ODE solves with CFM and ERP over a step h is the spring of
// stiffness ERP / (h CFM) and damping (1 - ERP) / CFM: Jolt's soft constraint
// then has the softness CFM / h and the bias ERP * C / h, which are ODE's
// terms. CFM 0 leaves the row hard. An ERP of 0 keeps a vanishing stiffness,
// as a Jolt spring without one is hard.
SpringSettings odeSpring(float erp, float cfm, float h) {
  SpringSettings s; // frequency 0: hard
  if (!(cfm > 0.0f) || !(h > 0.0f) || !std::isfinite(cfm)) return s;
  // Outside these bounds Jolt's softness, the inverse of the spring, leaves float range.
  cfm = std::clamp(cfm, 1e-12f, 1e9f);
  erp = std::clamp(erp, 1e-6f, 1.0f);
  s.mMode = ESpringMode::StiffnessAndDamping;
  s.mStiffness = erp / (h * cfm);
  s.mDamping = (1.0f - erp) / cfm;
  return s;
}

} // namespace x3d::runtime::jolt

namespace x3d::runtime {
using namespace jolt;

JoltBackend::Impl::Impl(const JoltOptions &options)
    : tempAllocator(static_cast<uint>(
          options.tempAllocatorBytes
              ? options.tempAllocatorBytes
              : std::max<std::size_t>(10 * 1024 * 1024,
                                      std::size_t(options.maxBodiesPerWorld) * 10 * 1024))),
      maxBodies(std::max(1u, options.maxBodiesPerWorld)) {
  const unsigned workerThreads = options.workerThreads;
  if (workerThreads == 0) {
    // Host-independent deterministic default: a single-threaded job system
    // gives identical results regardless of the machine's core count.
    jobSystem = std::make_unique<JobSystemSingleThreaded>(cMaxPhysicsJobs);
  } else {
    // Fixed worker count: faster for large scenes; deterministic only for a
    // fixed thread count (not across differing pools).
    jobSystem = std::make_unique<JobSystemThreadPool>(
        cMaxPhysicsJobs, cMaxPhysicsBarriers,
        static_cast<int>(workerThreads));
  }
}

// Process-wide Jolt globals (Factory + type registration), refcounted so
//    constructing/destroying multiple backends is safe.
namespace {
std::mutex g_joltMutex;       // guards the refcount and the register/unregister blocks:
int g_joltRefCount = 0;       // an atomic alone is insufficient — the init/teardown must be
                              // mutually exclusive so two threads can't both run RegisterTypes.
void acquireJoltGlobals() {
  std::lock_guard<std::mutex> lock(g_joltMutex);
  if (g_joltRefCount++ == 0) {
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory();
    RegisterTypes();
  }
}
void releaseJoltGlobals() {
  std::lock_guard<std::mutex> lock(g_joltMutex);
  if (--g_joltRefCount == 0) {
    UnregisterTypes();
    delete Factory::sInstance;
    Factory::sInstance = nullptr;
  }
}
} // namespace

JoltBackend::JoltBackend(unsigned workerThreads)
    : JoltBackend(JoltOptions{workerThreads}) {}

JoltBackend::JoltBackend(const JoltOptions &options) {
  acquireJoltGlobals();
  impl_ = std::make_unique<Impl>(options);
}

// Remove every constraint, then remove and destroy every body (constraints
// reference the bodies they join).
static void clearWorld(JoltWorld &world) {
  if (!world.physics) return;
  for (Ref<jolt::JointConstraint> &c : world.constraints)
    if (c != nullptr) world.physics->RemoveConstraint(c.GetPtr());
  world.constraints.clear();
  world.constraintDescs.clear();
  world.stops.clear();
  world.freeConstraints.clear();
  BodyInterface &bi = world.physics->GetBodyInterface();
  for (BodyID id : world.bodies) {
    if (!id.IsInvalid()) {
      if (bi.IsAdded(id)) bi.RemoveBody(id);
      bi.DestroyBody(id);
    }
  }
  world.bodies.clear();
  world.bodyPtrs.clear();
}

JoltBackend::~JoltBackend() {
  // Remove every constraint, then remove + destroy every body, before the
  // worlds are torn down (constraints reference the bodies they join).
  for (auto &[h, world] : impl_->worlds) clearWorld(world);
  impl_.reset();
  releaseJoltGlobals();
}

// A sphere can cross an entire thin surface in a single step once its
// centre travels a diameter. Jolt tests the actual displacement after
// forces and constraints and only casts above this threshold.
static PhysicsSettings solverDefaults() {
  PhysicsSettings settings;
  settings.mLinearCastThreshold = 2.0f;
  return settings;
}

// Per-world body / pair / contact capacity is JoltOptions::maxBodiesPerWorld;
// the temp allocator scales with it. A body past it is not added (addBody
// returns the invalid handle) and PhysicsSystem counts it.
WorldHandle JoltBackend::createWorld(const SFVec3f &gravity) {
  const uint cMaxBodies = impl_->maxBodies;
  const uint cNumBodyMutexes = 0;
  // Jolt's contact caches need at least four entries.
  const uint cMaxBodyPairs = std::max(4u, impl_->maxBodies);
  const uint cMaxContactConstraints = cMaxBodyPairs;

  JoltWorld world;
  world.physics = std::make_unique<PhysicsSystem>();
  world.physics->Init(cMaxBodies, cNumBodyMutexes, cMaxBodyPairs,
                      cMaxContactConstraints, impl_->broadPhaseLayerInterface,
                      impl_->objectVsBroadPhaseLayerFilter,
                      impl_->objectVsObjectLayerFilter);
  world.physics->SetPhysicsSettings(solverDefaults());
  world.physics->SetGravity(boundedLength(gravity, kMaxAcceleration));

  world.contacts = std::make_unique<ContactCollector>();
  world.physics->SetContactListener(world.contacts.get());

  WorldHandle h = impl_->nextWorld++;
  impl_->worlds.emplace(h, std::move(world));
  return h;
}

void JoltBackend::destroyWorld(WorldHandle world) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  clearWorld(it->second);
  impl_->worlds.erase(it);
}

void JoltBackend::setGravity(WorldHandle world, const SFVec3f &gravity) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.physics) return;
  it->second.physics->SetGravity(boundedLength(gravity, kMaxAcceleration));
}

// §37 maxCorrectionSpeed is a speed. Jolt caps the penetration that each of its
// position steps works on, and a step corrects mBaumgarte of that, so the cap
// for a step of length springStep is that speed's distance shared among them.
static void capCorrection(JoltWorld &w) {
  if (w.maxCorrectionSpeed < 0.0f) return; // setSolverSettings left Jolt's default
  PhysicsSettings js = w.physics->GetPhysicsSettings();
  const float shares = js.mBaumgarte * static_cast<float>(js.mNumPositionSteps);
  js.mMaxPenetrationDistance =
      shares > 0.0f ? bounded(w.maxCorrectionSpeed * w.springStep / shares, kMaxDistance) : 0.0f;
  w.physics->SetPhysicsSettings(js);
}

void JoltBackend::setSolverSettings(WorldHandle world,
                                    const SolverSettings &settings) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.physics) return;
  PhysicsSystem *ps = it->second.physics.get();

  // Start from Jolt's defaults and change only the fields the runtime
  // supplied (each sentinel means "leave Jolt's default"), so each call
  // replaces the last: a run-time change back to a §37 default restores
  // Jolt's value, and preferAccuracy doubles the default steps only once.
  PhysicsSettings js = solverDefaults();
  if (settings.velocityIterations > 0) {
    // §37 iterations -> Jolt's velocity-solver iteration count. Jolt's default
    // (10) equals the §37 default, so the spec default is a no-op.
    js.mNumVelocitySteps =
        static_cast<uint>(std::min(settings.velocityIterations, kMaxSolverIterations));
  }
  if (settings.errorCorrection >= 0.0f) {
    // §37 errorCorrection [0,1] -> Jolt's Baumgarte stabilization factor, the
    // fraction of the position error corrected per update (same [0,1] meaning).
    js.mBaumgarte = std::clamp(settings.errorCorrection, 0.0f, 1.0f);
  }
  if (settings.contactSurfaceThickness >= 0.0f) {
    // §37 contactSurfaceThickness (allowed interpenetration, m) -> Jolt's
    // penetration slop (how far bodies may sink into each other, m). The
    // closest equivalent: both are the post-contact allowed overlap.
    js.mPenetrationSlop = bounded(settings.contactSurfaceThickness, kMaxDistance);
  }
  if (settings.minBounceSpeed >= 0.0f)
    js.mMinVelocityForRestitution = bounded(settings.minBounceSpeed, kMaxLinearSpeed);
  if (settings.preferAccuracy) {
    // §37 preferAccuracy: twice the solver iterations, velocity and position.
    js.mNumVelocitySteps *= 2;
    js.mNumPositionSteps *= 2;
  }
  ps->SetPhysicsSettings(js);
  it->second.maxCorrectionSpeed = settings.maxCorrectionSpeed;
  capCorrection(it->second);
}

static void refreshMotionQuality(JoltWorld &w) {
  // Jolt's swept hit supports restitution and isotropic friction, but
  // bypasses the discrete solver's spring, slip and surface velocity.
  // If a sphere's contact with a fixed surface is rigid, its contact
  // with a dynamic body is too. Adding inverse mass can only make the
  // spring stiffer relative to the reduced mass.
  const auto &contacts = *w.contacts;
  BodyInterface &bi = w.physics->GetBodyInterface();
  for (const Body *body : w.bodyPtrs) {
    if (!body) continue;
    const auto *motion = body->GetMotionPropertiesUnchecked();
    if (!motion) continue;
    const bool sweep = body->IsDynamic() && body->GetObjectLayer() == Layers::MOVING &&
                       body->GetShape()->GetSubType() == EShapeSubType::Sphere &&
                       contacts.surface == ContactSurface{} &&
                       !contacts.softContact(motion->GetInverseMass());
    const auto quality = sweep ? EMotionQuality::LinearCast : EMotionQuality::Discrete;
    if (motion->GetMotionQuality() != quality) bi.SetMotionQuality(body->GetID(), quality);
  }
}

void JoltBackend::step(WorldHandle world, double dt) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  // Optimize the broadphase once, after the bodies for this world are inserted
  // (Jolt requires this exactly once after bulk insertion for correct results).
  if (!w.optimized) {
    w.physics->OptimizeBroadPhase();
    w.optimized = true;
  }
  const float h = static_cast<float>(dt);
  if (h > 0.0f && h != w.springStep) {
    // ODE's softness is per step: recompute the springs for this length.
    w.springStep = h;
    w.contacts->refreshSpring(h);
    w.motionQualityChanged = true;
    capCorrection(w);
  }
  if (std::exchange(w.motionQualityChanged, false)) refreshMotionQuality(w);
  if (w.jointsChanged) {
    refreshJointedPairs(w);
    JointGroup::rebuild(w.groups, w.constraints);
    w.jointsChanged = false;
  }
  applyJointStops(w, h);
  for (auto &group : w.groups) group.updateActivity();
  w.physics->Update(static_cast<float>(dt), 1, &impl_->tempAllocator,
                    impl_->jobSystem.get());
}

} // namespace x3d::runtime
