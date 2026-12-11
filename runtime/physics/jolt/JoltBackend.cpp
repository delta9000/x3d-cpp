// JoltBackend.cpp — the Jolt Physics implementation of the PhysicsBackend seam.
//
// This is the single translation unit where Jolt and the runtime meet. It is
// compiled with -w (Jolt headers are warning-noisy) and only when
// X3D_CPP_BUILD_PHYSICS=ON. The layer/broadphase filter boilerplate is the
// canonical Jolt HelloWorld pattern (two object layers: NON_MOVING / MOVING),
// and these filter objects must outlive every JPH::PhysicsSystem, so they are
// owned by the backend Impl (not per-world locals).

#include <mutex>
#include "JoltBackend.hpp"
#include "HookeConstraint.hpp"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <unordered_map>
#include <vector>

JPH_SUPPRESS_WARNINGS

using namespace JPH;
using namespace JPH::literals;

namespace x3d::runtime {
namespace {

// Collision layers: a body is either NON_MOVING (static) or MOVING (dynamic);
// a GHOST body moves but collides with nothing (a RigidBody with no geometry).
namespace Layers {
static constexpr ObjectLayer NON_MOVING = 0;
static constexpr ObjectLayer MOVING = 1;
static constexpr ObjectLayer GHOST = 2;
static constexpr ObjectLayer NUM_LAYERS = 3;
} // namespace Layers

// Broadphase layers.
namespace BroadPhaseLayers {
static constexpr BroadPhaseLayer NON_MOVING(0);
static constexpr BroadPhaseLayer MOVING(1);
static constexpr uint NUM_LAYERS(2);
} // namespace BroadPhaseLayers

// Maps each object layer to a broadphase layer.
class BPLayerInterfaceImpl final : public BroadPhaseLayerInterface {
public:
  BPLayerInterfaceImpl() {
    mObjectToBroadPhase[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
    mObjectToBroadPhase[Layers::MOVING] = BroadPhaseLayers::MOVING;
    mObjectToBroadPhase[Layers::GHOST] = BroadPhaseLayers::MOVING;
  }
  uint GetNumBroadPhaseLayers() const override {
    return BroadPhaseLayers::NUM_LAYERS;
  }
  BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer inLayer) const override {
    return mObjectToBroadPhase[inLayer];
  }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char *GetBroadPhaseLayerName(BroadPhaseLayer inLayer) const override {
    return "Layer";
  }
#endif
private:
  BroadPhaseLayer mObjectToBroadPhase[Layers::NUM_LAYERS];
};

// Which object layers collide with which broadphase layers.
class ObjectVsBroadPhaseLayerFilterImpl final
    : public ObjectVsBroadPhaseLayerFilter {
public:
  bool ShouldCollide(ObjectLayer inLayer1,
                     BroadPhaseLayer inLayer2) const override {
    switch (inLayer1) {
    case Layers::NON_MOVING:
      return inLayer2 == BroadPhaseLayers::MOVING;
    case Layers::MOVING:
      return true;
    default: // GHOST collides with nothing
      return false;
    }
  }
};

// Which object layers collide with which object layers.
class ObjectLayerPairFilterImpl final : public ObjectLayerPairFilter {
public:
  bool ShouldCollide(ObjectLayer inObject1,
                     ObjectLayer inObject2) const override {
    switch (inObject1) {
    case Layers::NON_MOVING:
      return inObject2 == Layers::MOVING; // static collides only with dynamic
    case Layers::MOVING:
      return inObject2 != Layers::GHOST; // dynamic collides with all but ghosts
    default:
      return false;
    }
  }
};

// ODE's constraint force mixing (CFM) and error reduction (ERP) as a Jolt
// spring. A row ODE solves with CFM and ERP over a step h is the spring of
// stiffness ERP / (h CFM) and damping (1 - ERP) / CFM: Jolt's soft constraint
// then has the softness CFM / h and the bias ERP * C / h, which are ODE's
// terms. CFM 0 leaves the row hard. An ERP of 0 keeps a vanishing stiffness,
// as a Jolt spring without one is hard.
SpringSettings odeSpring(float erp, float cfm, float h) {
  SpringSettings s; // frequency 0: hard
  if (!(cfm > 0.0f) || !(h > 0.0f) || !std::isfinite(cfm)) return s;
  erp = std::clamp(erp, 1e-6f, 1.0f);
  s.mMode = ESpringMode::StiffnessAndDamping;
  s.mStiffness = erp / (h * cfm);
  s.mDamping = (1.0f - erp) / cfm;
  return s;
}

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
class ContactCollector : public ContactListener {
public:
  void OnContactAdded(const Body &b1, const Body &b2,
                      const ContactManifold &manifold,
                      ContactSettings &ioSettings) override {
    applyResponse(b1, b2, ioSettings);
    record(b1, b2, manifold);
  }
  void OnContactPersisted(const Body &b1, const Body &b2,
                          const ContactManifold &manifold,
                          ContactSettings &ioSettings) override {
    applyResponse(b1, b2, ioSettings);
    record(b1, b2, manifold);
  }

  // Map a Jolt BodyID to the runtime's BodyHandle (index+1 into world.bodies).
  // Bound once after the world is in impl_->worlds (see createWorld). This vector
  // is mutated only by addBody at attach time; it is fully populated and
  // thereafter immutable before any step()/Update runs, so the contact callbacks
  // (which fire only during Update) always read a stable vector — safe even under
  // a thread-pool job system without locking handleFor's read.
  const std::vector<BodyID> *bodies = nullptr;

  // Per-contact response override (negative = unset, keep Jolt's default combine).
  // Set by setContactResponse from §37 CollisionCollection.frictionCoefficients/bounce.
  float combinedFriction = -1.0f;
  float combinedRestitution = -1.0f;

  // §37 contact softness (setContactSoftness): ODE's constraint force mixing
  // and error reduction, as the spring every contact's non-penetration
  // constraint gets for the current step length. The spring's correction
  // speed, ERP * penetration / h, stays within maxCorrectionSpeed.
  ContactSoftness softness;
  SpringSettings normalSpring; // hard until set
  float normalSpringMaxPenetration = FLT_MAX;
  float springStep = 0.0f;
  void refreshSpring(float h) {
    springStep = h;
    normalSpring = odeSpring(softness.errorCorrection, softness.constantForceMix, h);
    normalSpringMaxPenetration = FLT_MAX;
    if (softness.maxCorrectionSpeed >= 0.0f && softness.errorCorrection > 0.0f && h > 0.0f)
      normalSpringMaxPenetration = softness.maxCorrectionSpeed * h / softness.errorCorrection;
  }

  void drain(std::vector<ContactPoint> &out) {
    std::lock_guard<std::mutex> lk(mutex_);
    // Move-assign (not append) — replaces out's contents; the caller need not
    // pre-clear. clear() then normalises the moved-from buffer back to empty.
    out = std::move(buffer_);
    buffer_.clear();
  }

private:
  void applyResponse(const Body &b1, const Body &b2, ContactSettings &ioSettings) const {
    if (combinedFriction >= 0.0f) ioSettings.mCombinedFriction = combinedFriction;
    if (combinedRestitution >= 0.0f)
      ioSettings.mCombinedRestitution = combinedRestitution;
    // The step resolves the spring only while it is no stiffer than m / h^2
    // (m the pair's reduced mass). A stiffer one stays rigid: the implicit
    // step would turn its penetration into a rebound in one step, and the
    // pair's own weight would sink it less than g h^2.
    auto inverseMass = [](const Body &b) {
      return b.IsDynamic() ? b.GetMotionProperties()->GetInverseMass() : 0.0f;
    };
    const float invMass = inverseMass(b1) + inverseMass(b2);
    if (normalSpring.HasStiffness() && invMass > 0.0f &&
        normalSpring.mStiffness * springStep * springStep * invMass <= 1.0f) {
      ioSettings.mNormalSpringSettings = normalSpring;
      ioSettings.mNormalSpringMaxPenetration = normalSpringMaxPenetration;
    }
  }
  BodyHandle handleFor(const BodyID &id) const {
    if (!bodies) return kInvalidBodyHandle;
    for (std::size_t i = 0; i < bodies->size(); ++i)
      if ((*bodies)[i] == id)
        return static_cast<BodyHandle>(i + 1);
    return kInvalidBodyHandle;
  }
  void record(const Body &b1, const Body &b2,
              const ContactManifold &manifold) {
    ContactPoint cp;
    cp.bodyA = handleFor(b1.GetID());
    cp.bodyB = handleFor(b2.GetID());
    if (cp.bodyA == kInvalidBodyHandle || cp.bodyB == kInvalidBodyHandle)
      return;
    // Each leaf shape carries its Compound part index as user data; the
    // lookup walks the centre-of-mass decorator and the compound.
    cp.partA = static_cast<std::uint32_t>(b1.GetShape()->GetSubShapeUserData(manifold.mSubShapeID1));
    cp.partB = static_cast<std::uint32_t>(b2.GetShape()->GetSubShapeUserData(manifold.mSubShapeID2));
    // GetWorldSpaceContactPointOn1 is confirmed present in Jolt v5.5:
    // inline RVec3 GetWorldSpaceContactPointOn1(uint inIndex) const
    //   { return mBaseOffset + mRelativeContactPointsOn1[inIndex]; }
    if (manifold.mRelativeContactPointsOn1.empty()) return;
    RVec3 p = manifold.GetWorldSpaceContactPointOn1(0);
    cp.position = SFVec3f{static_cast<float>(p.GetX()),
                          static_cast<float>(p.GetY()),
                          static_cast<float>(p.GetZ())};
    Vec3 n = manifold.mWorldSpaceNormal;
    cp.normal = SFVec3f{n.GetX(), n.GetY(), n.GetZ()};
    cp.depth = manifold.mPenetrationDepth;
    std::lock_guard<std::mutex> lk(mutex_);
    buffer_.push_back(cp);
  }
  std::vector<ContactPoint> buffer_;
  std::mutex mutex_;
};

// Convert an X3D axis-angle SFRotation to a Jolt quaternion.
inline Quat toQuat(const SFRotation &r) {
  float ax = r.x, ay = r.y, az = r.z;
  float len = std::sqrt(ax * ax + ay * ay + az * az);
  if (len < 1e-8f) return Quat::sIdentity();
  ax /= len;
  ay /= len;
  az /= len;
  return Quat::sRotation(Vec3(ax, ay, az), r.angle);
}

// Convert a Jolt quaternion to an X3D axis-angle SFRotation.
inline SFRotation toRotation(const Quat &q) {
  Quat n = q.Normalized();
  Vec3 axis;
  float angle = 0.0f;
  n.GetAxisAngle(axis, angle);
  if (axis.LengthSq() < 1e-12f) return SFRotation{0, 0, 1, 0};
  return SFRotation{axis.GetX(), axis.GetY(), axis.GetZ(), angle};
}

} // namespace

// World: one JPH::PhysicsSystem + the bodies created in it.
struct JoltWorld {
  std::unique_ptr<PhysicsSystem> physics;
  std::vector<BodyID> bodies;       // index+1 is the BodyHandle we hand out
  std::vector<Body *> bodyPtrs;     // parallel: the Body* for constraint Create()
  std::vector<Ref<Constraint>> constraints;  // keep joints alive for the world
  std::vector<ConstraintDesc> constraintDescs;  // parallel: what each was built from
  std::vector<JointStop> stops;                 // parallel: each joint's stop
  // parallel: the axis row of a Universal or DoubleAxisHinge joint, else null
  std::vector<Ref<jolt::HookeConstraint>> hookes;
  std::unique_ptr<ContactCollector> contacts;  // per-world contact buffer
  bool optimized = false;           // broadphase optimized after bulk insertion
  // The step length the soft springs were computed for (ODE's softness
  // depends on it); step() recomputes them when a step's length differs.
  float springStep = 1.0f / 60.0f;
};

// pImpl: all Jolt-owning state. The filter interfaces are members (they must
//    outlive every JPH::PhysicsSystem). Globals (Factory, types) are init'd once
//    per process here; refcounted so multiple backends don't double-init.
struct JoltBackend::Impl {
  TempAllocatorImpl tempAllocator;
  uint maxBodies;
  std::unique_ptr<JobSystem> jobSystem;
  BPLayerInterfaceImpl broadPhaseLayerInterface;
  ObjectVsBroadPhaseLayerFilterImpl objectVsBroadPhaseLayerFilter;
  ObjectLayerPairFilterImpl objectVsObjectLayerFilter;
  std::unordered_map<WorldHandle, JoltWorld> worlds;
  WorldHandle nextWorld = 1;

  explicit Impl(const JoltOptions &options)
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
};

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
  for (Ref<Constraint> &c : world.constraints)
    if (c != nullptr) world.physics->RemoveConstraint(c.GetPtr());
  for (Ref<jolt::HookeConstraint> &c : world.hookes)
    if (c != nullptr) world.physics->RemoveConstraint(c.GetPtr());
  world.constraints.clear();
  world.constraintDescs.clear();
  world.stops.clear();
  world.hookes.clear();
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

// Per-world body / pair / contact capacity is JoltOptions::maxBodiesPerWorld;
// the temp allocator scales with it. A body past it is not added (addBody
// returns the invalid handle) and PhysicsSystem counts it.
WorldHandle JoltBackend::createWorld(const SFVec3f &gravity) {
  const uint cMaxBodies = impl_->maxBodies;
  const uint cNumBodyMutexes = 0;
  const uint cMaxBodyPairs = impl_->maxBodies;
  const uint cMaxContactConstraints = impl_->maxBodies;

  JoltWorld world;
  world.physics = std::make_unique<PhysicsSystem>();
  world.physics->Init(cMaxBodies, cNumBodyMutexes, cMaxBodyPairs,
                      cMaxContactConstraints, impl_->broadPhaseLayerInterface,
                      impl_->objectVsBroadPhaseLayerFilter,
                      impl_->objectVsObjectLayerFilter);
  world.physics->SetGravity(Vec3(gravity.x, gravity.y, gravity.z));

  world.contacts = std::make_unique<ContactCollector>();
  world.physics->SetContactListener(world.contacts.get());

  WorldHandle h = impl_->nextWorld++;
  auto [it, ok] = impl_->worlds.emplace(h, std::move(world));
  // The collector resolves BodyID -> handle via the world's bodies vector;
  // bind it after the world and its bodies vector have stable addresses in the map.
  it->second.contacts->bodies = &it->second.bodies;
  return h;
}

void JoltBackend::destroyWorld(WorldHandle world) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  clearWorld(it->second);
  impl_->worlds.erase(it);
}

void JoltBackend::removeBody(WorldHandle world, BodyHandle body) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  const std::size_t i = static_cast<std::size_t>(body) - 1;
  Body *ptr = w.bodyPtrs[i];
  if (ptr == nullptr) return;
  // A joint on the body goes with it; its handle stays allocated and empty.
  for (std::size_t j = 0; j < w.constraints.size(); ++j) {
    Ref<Constraint> &c = w.constraints[j];
    // Every constraint createConstraint makes is six-DOF, a
    // TwoBodyConstraint; Jolt is built without C++ RTTI.
    auto *two = c != nullptr ? static_cast<TwoBodyConstraint *>(c.GetPtr()) : nullptr;
    if (two && (two->GetBody1() == ptr || two->GetBody2() == ptr)) {
      w.physics->RemoveConstraint(c.GetPtr());
      c = nullptr;
      if (w.hookes[j] != nullptr) w.physics->RemoveConstraint(w.hookes[j].GetPtr());
      w.hookes[j] = nullptr;
    }
  }
  BodyInterface &bi = w.physics->GetBodyInterface();
  if (bi.IsAdded(w.bodies[i])) bi.RemoveBody(w.bodies[i]);
  bi.DestroyBody(w.bodies[i]);
  // Handles are indices: the slot stays, invalid, so later handles keep their meaning.
  w.bodies[i] = BodyID();
  w.bodyPtrs[i] = nullptr;
}

namespace {

// Largest point or triangle count a hull or mesh shape is built from; a
// larger one fails the body (PhysicsSystem bounds it before this).
constexpr std::size_t kMaxShapePoints = 1u << 20;

// Build a Jolt shape. `part` is stored as the leaf's user data so a contact
// can name the Compound part it touched.
ShapeRefC buildShape(const ShapeDesc &shape, bool fixed, std::uint32_t part) {
  ShapeRefC out;
  auto take = [&out](const ShapeSettings::ShapeResult &res) {
    if (!res.HasError()) out = res.Get();
  };
  switch (shape.kind) {
  case ShapeDesc::Kind::Sphere: {
    SphereShapeSettings ss(std::max(shape.sphereRadius, 1e-4f));
    ss.SetEmbedded();
    take(ss.Create());
    break;
  }
  case ShapeDesc::Kind::Cylinder: {
    // Jolt cylinders need a convex radius strictly less than radius/half-height;
    // clamp it so thin/short cylinders still build.
    const float r = std::max(shape.cylinderRadius, 1e-4f);
    const float h = std::max(shape.cylinderHalfHeight, 1e-4f);
    float cr = std::min(r, h) * 0.5f;
    if (cr > 0.05f) cr = 0.05f;
    CylinderShapeSettings cs(h, r, cr);
    cs.SetEmbedded();
    take(cs.Create());
    break;
  }
  case ShapeDesc::Kind::Box: {
    const Vec3 he(std::max(shape.boxHalfExtents.x, 1e-4f), std::max(shape.boxHalfExtents.y, 1e-4f),
                  std::max(shape.boxHalfExtents.z, 1e-4f));
    BoxShapeSettings bs(he, std::min(cDefaultConvexRadius, he.ReduceMin() * 0.5f));
    bs.SetEmbedded();
    take(bs.Create());
    break;
  }
  case ShapeDesc::Kind::ConvexHull:
  case ShapeDesc::Kind::TriangleMesh: {
    if (shape.points.empty() || shape.points.size() > kMaxShapePoints ||
        shape.triangles.size() > 3 * kMaxShapePoints)
      return nullptr;
    const bool exact = fixed && shape.kind == ShapeDesc::Kind::TriangleMesh;
    if (exact) {
      VertexList verts;
      verts.reserve(shape.points.size());
      for (const SFVec3f &p : shape.points) verts.push_back(Float3(p.x, p.y, p.z));
      IndexedTriangleList tris;
      tris.reserve(shape.triangles.size() / 3);
      for (std::size_t i = 0; i + 2 < shape.triangles.size(); i += 3) {
        const std::uint32_t a = shape.triangles[i], b = shape.triangles[i + 1],
                            c = shape.triangles[i + 2];
        if (a >= verts.size() || b >= verts.size() || c >= verts.size()) return nullptr;
        if (a == b || b == c || a == c) continue;
        tris.push_back(IndexedTriangle(a, b, c));
      }
      if (tris.empty()) return nullptr;
      MeshShapeSettings ms(std::move(verts), std::move(tris));
      ms.SetEmbedded();
      take(ms.Create());
    } else {
      // A moving body collides through the convex hull of its points
      // (Jolt collides triangle meshes only against convex shapes).
      Array<Vec3> pts;
      pts.reserve(shape.points.size());
      for (const SFVec3f &p : shape.points) pts.push_back(Vec3(p.x, p.y, p.z));
      ConvexHullShapeSettings hs(pts, 0.0f);
      hs.SetEmbedded();
      take(hs.Create());
    }
    break;
  }
  case ShapeDesc::Kind::Compound: {
    if (shape.parts.empty() || shape.parts.size() > kMaxShapePoints) return nullptr;
    StaticCompoundShapeSettings cs;
    cs.SetEmbedded();
    for (std::size_t i = 0; i < shape.parts.size(); ++i) {
      const ShapePart &p = shape.parts[i];
      if (p.shape.kind == ShapeDesc::Kind::Compound) return nullptr; // flat parts only
      ShapeRefC leaf = buildShape(p.shape, fixed, static_cast<std::uint32_t>(i));
      if (leaf == nullptr) return nullptr;
      cs.AddShape(Vec3(p.translation.x, p.translation.y, p.translation.z), toQuat(p.rotation),
                  leaf.GetPtr(), static_cast<uint32>(i));
    }
    take(cs.Create());
    return out;
  }
  }
  // ShapeRefC holds a const Shape; the user data lives on the freshly built,
  // still unshared leaf.
  if (out != nullptr) const_cast<Shape *>(out.GetPtr())->SetUserData(part);
  return out;
}

// The settings a body is created from: its shape with the §37 centerOfMass
// offset, motion type, object layer and mass properties. addBody creates the
// body from them; rebuildBody gives an existing body their shape and mass.
bool bodySettings(const ShapeDesc &shape, const MassProperties &mass, bool fixed,
                  BodyCreationSettings &settings) {
  ShapeRefC shapeRef = buildShape(shape, fixed, 0);
  if (shapeRef == nullptr) return false;

  // §37 centerOfMass: a non-zero value places the centre of mass at that
  // body-local point; zero keeps the shape's own centroid (the origin for a
  // primitive, the volume centroid for a hull or a compound).
  if (mass.centerOfMass.x != 0.0f || mass.centerOfMass.y != 0.0f ||
      mass.centerOfMass.z != 0.0f) {
    const Vec3 offset = Vec3(mass.centerOfMass.x, mass.centerOfMass.y, mass.centerOfMass.z) -
                        shapeRef->GetCenterOfMass();
    OffsetCenterOfMassShapeSettings comSettings(offset, shapeRef);
    comSettings.SetEmbedded();
    ShapeSettings::ShapeResult comRes = comSettings.Create();
    if (comRes.HasError()) return false;
    shapeRef = comRes.Get();
  }
  settings.SetShape(shapeRef);
  settings.mMotionType = fixed ? EMotionType::Static : EMotionType::Dynamic;
  settings.mObjectLayer = !shape.collides ? Layers::GHOST
                          : fixed         ? Layers::NON_MOVING
                                          : Layers::MOVING;
  // §37 sets no speed limit; Jolt's defaults (500 m/s, and a quarter turn per
  // 60 Hz step, 47 rad/s) held back a fast spin. These bounds only keep a
  // hostile scene's speeds finite.
  settings.mMaxLinearVelocity = 1.0e5f;
  settings.mMaxAngularVelocity = 1.0e4f;
  if (!fixed) {
    if (mass.mass > 0.0f) {
      settings.mMassPropertiesOverride.mMass = mass.mass;
      if (mass.overrideInertia) {
        // §37 RigidBody.inertia: use the authored 3x3 tensor verbatim. SFMatrix3f
        // is matrix[row][col]; build the Jolt Mat44 column-by-column (symmetric
        // tensor → row/col convention is immaterial).
        const SFMatrix3f &m = mass.inertia;
        Mat44 inertia = Mat44::sZero();
        inertia.SetColumn3(0, Vec3(m.matrix[0][0], m.matrix[1][0], m.matrix[2][0]));
        inertia.SetColumn3(1, Vec3(m.matrix[0][1], m.matrix[1][1], m.matrix[2][1]));
        inertia.SetColumn3(2, Vec3(m.matrix[0][2], m.matrix[1][2], m.matrix[2][2]));
        inertia.SetColumn4(3, Vec4(0, 0, 0, 1));
        settings.mMassPropertiesOverride.mInertia = inertia;
        settings.mOverrideMassProperties =
            EOverrideMassProperties::MassAndInertiaProvided;
      } else {
        settings.mOverrideMassProperties =
            EOverrideMassProperties::CalculateInertia;
      }
    }
  } else {
    // A fixed body may later be driven kinematically (setKinematicTarget) or
    // made free (rebuildBody), so it keeps motion properties. A triangle mesh
    // has no volume to derive mass from; a fixed body only needs one to become
    // kinematic, where it never moves by force.
    settings.mAllowDynamicOrKinematic = true;
    settings.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
    settings.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(
        Vec3::sReplicate(2.0f) * shapeRef->GetLocalBounds().GetExtent() + Vec3::sReplicate(1e-3f),
        1000.0f);
  }
  return true;
}

// Whether both bodies of a constraint are in the simulation (setBodyEnabled).
bool bothAdded(const BodyInterface &bi, const TwoBodyConstraint &c) {
  auto in = [&](const Body *b) {
    return b == nullptr || b == &Body::sFixedToWorld || bi.IsAdded(b->GetID());
  };
  return in(c.GetBody1()) && in(c.GetBody2());
}

} // namespace

BodyHandle JoltBackend::addBody(WorldHandle world, const ShapeDesc &shape,
                                const MassProperties &mass, bool fixed,
                                const SFVec3f &pos, const SFRotation &ori,
                                const SFVec3f &linVel, const SFVec3f &angVel) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return kInvalidBodyHandle;
  JoltWorld &w = it->second;
  BodyInterface &bi = w.physics->GetBodyInterface();

  BodyCreationSettings settings;
  if (!bodySettings(shape, mass, fixed, settings)) return kInvalidBodyHandle;
  settings.mPosition = RVec3(pos.x, pos.y, pos.z);
  settings.mRotation = toQuat(ori);
  // §37.4.10: damping is only the autoDamp force PhysicsSystem applies;
  // Jolt's own default per-body damping would slow every free body.
  settings.mLinearDamping = 0.0f;
  settings.mAngularDamping = 0.0f;
  // §37 auto-disable is PhysicsSystem's (setBodyActive): Jolt never puts a
  // body to sleep by itself.
  settings.mAllowSleeping = false;
  // Jolt merges coplanar contacts across sub-shapes; keep a compound's apart
  // so each contact names the part it touched.
  if (shape.kind == ShapeDesc::Kind::Compound) settings.mUseManifoldReduction = false;
  if (!fixed) {
    settings.mLinearVelocity = Vec3(linVel.x, linVel.y, linVel.z);
    settings.mAngularVelocity = Vec3(angVel.x, angVel.y, angVel.z);
  }

  // Create the Body explicitly (returns Body*, which constraints need) and add
  // it. CreateAndAddBody returns only a BodyID; constraints' Create() wants the
  // Body&, so we retain the pointer per handle for addConstraint.
  Body *body = bi.CreateBody(settings);
  // Out of body capacity: the caller counts the dropped body.
  if (body == nullptr) return kInvalidBodyHandle;
  bi.AddBody(body->GetID(),
             fixed ? EActivation::DontActivate : EActivation::Activate);

  w.bodies.push_back(body->GetID());
  w.bodyPtrs.push_back(body);
  return static_cast<BodyHandle>(w.bodies.size()); // 1-based handle
}

// Map a 1-based BodyHandle to its Body* (nullptr if invalid/out of range).
static Body *bodyPtrForHandle(const JoltWorld &w, BodyHandle h) {
  if (h == kInvalidBodyHandle || h > w.bodyPtrs.size()) return nullptr;
  return w.bodyPtrs[static_cast<std::size_t>(h) - 1];
}

// Pick any unit vector perpendicular to `axis` (the angle=0 reference for hinge/
// slider constraints). axis is assumed non-zero; normalized internally.
static Vec3 perpendicularTo(Vec3 axis) {
  if (axis.LengthSq() < 1e-12f) axis = Vec3(0, 1, 0);
  axis = axis.Normalized();
  // Cross with the world axis least parallel to `axis` for numerical stability.
  Vec3 ref = std::abs(axis.GetX()) < 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
  Vec3 perp = axis.Cross(ref);
  if (perp.LengthSq() < 1e-12f) perp = axis.Cross(Vec3(0, 0, 1));
  return perp.Normalized();
}

namespace {

using Axis = SixDOFConstraintSettings::EAxis;

constexpr float kFreeAngle = 3.14159f; // |limit| at or past pi leaves an angle free

Vec3 toVec3(const SFVec3f &v) { return Vec3(v.x, v.y, v.z); }

Vec3 unitOr(const SFVec3f &v, Vec3 fallback) {
  const Vec3 a = toVec3(v);
  return a.LengthSq() < 1e-12f ? fallback : a.Normalized();
}

bool isZero(const SFVec3f &v) { return v.x * v.x + v.y * v.y + v.z * v.z < 1e-12f; }

// The constraint frame of a joint: X and Y in world space (Z = X x Y).
// Hinge and Slider: X is the axis. Universal: X is axis1 x axis2 (locked),
// Y is axis1. DoubleAxisHinge: X is axis2 (the wheel), Y is axis1 (the
// steering, with the stop).
struct SixDofFrame {
  Vec3 x, y;
};

SixDofFrame sixDofFrame(const ConstraintDesc &desc) {
  switch (desc.kind) {
  case ConstraintDesc::Kind::Ball:
    return {Vec3::sAxisX(), Vec3::sAxisY()};
  case ConstraintDesc::Kind::Hinge:
  case ConstraintDesc::Kind::Slider: {
    const Vec3 a = unitOr(desc.axis, Vec3(0, 1, 0));
    return {a, perpendicularTo(a)};
  }
  case ConstraintDesc::Kind::Universal:
  case ConstraintDesc::Kind::DoubleAxisHinge:
    break;
  }
  const Vec3 a1 = unitOr(desc.axis, Vec3::sAxisX());
  Vec3 a2 = unitOr(desc.axis2, Vec3::sAxisY());
  if (std::abs(a1.Dot(a2)) > 0.999f) a2 = perpendicularTo(a1);
  if (desc.kind == ConstraintDesc::Kind::Universal) return {a1.Cross(a2).Normalized(), a1};
  return {a2, (a1 - a1.Dot(a2) * a2).Normalized()};
}

// A Universal or DoubleAxisHinge joint with both axes keeps them
// perpendicular through a HookeConstraint row instead of a six-DOF lock.
bool hookeAxes(const ConstraintDesc &d) {
  return (d.kind == ConstraintDesc::Kind::Universal ||
          d.kind == ConstraintDesc::Kind::DoubleAxisHinge) &&
         !isZero(d.axis) && !isZero(d.axis2);
}

// The degrees of freedom the joint's six-DOF constraint removes. A Universal
// or DoubleAxisHinge axis given as zero locks its rotation too; with both
// axes the rotation about their cross product is the HookeConstraint's.
bool locks(const ConstraintDesc &d, Axis a) {
  using K = ConstraintDesc::Kind;
  switch (d.kind) {
  case K::Ball:
    return a < Axis::NumTranslation;
  case K::Hinge:
    return a != Axis::RotationX;
  case K::Slider:
    return a != Axis::TranslationX;
  case K::Universal:
    return a < Axis::NumTranslation || (a == Axis::RotationX && !hookeAxes(d)) ||
           (a == Axis::RotationY && isZero(d.axis)) || (a == Axis::RotationZ && isZero(d.axis2));
  case K::DoubleAxisHinge:
    return (a < Axis::NumTranslation && !(a == Axis::TranslationY && d.suspensionForce > 0.0f)) ||
           (a == Axis::RotationZ && !hookeAxes(d)) || (a == Axis::RotationX && isZero(d.axis2)) ||
           (a == Axis::RotationY && isZero(d.axis));
  }
  return false;
}

bool hasSuspension(const ConstraintDesc &d) {
  return d.kind == ConstraintDesc::Kind::DoubleAxisHinge && d.suspensionForce > 0.0f;
}

// §37 DoubleAxisHinge suspension: a spring along axis1 (constraint Y) at rest at 0.
SpringSettings suspensionSpring(const ConstraintDesc &d) {
  SpringSettings spring;
  spring.mMode = ESpringMode::StiffnessAndDamping;
  spring.mStiffness = d.suspensionForce;
  spring.mDamping = std::clamp(d.suspensionErrorCorrection, 0.0f, 1.0f) * 2.0f *
                    std::sqrt(d.suspensionForce);
  return spring;
}

// The joint's rows, soft when its constantForceMix is above 0.
SpringSettings jointSpring(const ConstraintDesc &d, float h) {
  return odeSpring(d.errorCorrection, std::max(d.constantForceMix, 0.0f), h);
}

// Limits for every axis: a locked axis is [0, 0] (hard, or soft through its
// spring), a free one unbounded. A soft locked rotation is left free and held
// by a position motor instead, as Jolt's rotation limits take no spring. The
// joint's own degree of freedom has no Jolt limit: its stop is applyStop's.
void jointLimits(const ConstraintDesc &d, bool soft, Vec3 &tMin, Vec3 &tMax, Vec3 &rMin,
                 Vec3 &rMax) {
  float lo[Axis::Num], hi[Axis::Num];
  for (int i = 0; i < Axis::Num; ++i) {
    const auto a = static_cast<Axis>(i);
    const bool rotation = a >= Axis::RotationX;
    const bool locked = locks(d, a) && !(rotation && soft);
    const float free = rotation ? JPH_PI : FLT_MAX;
    lo[i] = locked || (a == Axis::TranslationY && hasSuspension(d)) ? 0.0f : -free;
    hi[i] = locked || (a == Axis::TranslationY && hasSuspension(d)) ? 0.0f : free;
  }
  tMin = Vec3(lo[0], lo[1], lo[2]);
  tMax = Vec3(hi[0], hi[1], hi[2]);
  rMin = Vec3(lo[3], lo[4], lo[5]);
  rMax = Vec3(hi[3], hi[4], hi[5]);
}

// The springs of the locked translations (and the suspension), and the
// motors: a position motor holds each soft locked rotation; the
// DoubleAxisHinge velocity motors drive axis1 and axis2 when their torque is
// positive (the HookeConstraint's, when the joint has one).
void applyJointDrive(SixDOFConstraint &c, const ConstraintDesc &d, const SpringSettings &soft) {
  for (int i = 0; i < Axis::NumTranslation; ++i) {
    const auto a = static_cast<Axis>(i);
    if (a == Axis::TranslationY && hasSuspension(d)) c.SetLimitsSpringSettings(a, suspensionSpring(d));
    else c.SetLimitsSpringSettings(a, locks(d, a) ? soft : SpringSettings());
  }
  const bool dah = d.kind == ConstraintDesc::Kind::DoubleAxisHinge && !hookeAxes(d);
  for (int i = Axis::RotationX; i < Axis::Num; ++i) {
    const auto a = static_cast<Axis>(i);
    MotorSettings &motor = c.GetMotorSettings(a);
    EMotorState state = EMotorState::Off;
    if (locks(d, a)) {
      motor.SetTorqueLimit(FLT_MAX);
      motor.mSpringSettings = soft;
      if (soft.HasStiffness()) state = EMotorState::Position;
    } else if (dah && (a == Axis::RotationX || a == Axis::RotationY)) {
      const float torque = std::max(0.0f, a == Axis::RotationX ? d.motor2MaxTorque : d.motor1MaxTorque);
      motor.SetTorqueLimit(torque);
      if (torque > 0.0f) state = EMotorState::Velocity;
    }
    c.SetMotorState(a, state);
  }
  // desc velocities are bodyA's rate relative to bodyB; Jolt's target is
  // bodyB's rate relative to bodyA.
  if (dah) c.SetTargetAngularVelocityCS(Vec3(-d.motor2Velocity, -d.motor1Velocity, 0.0f));
}

// The HookeConstraint's softness and motors: axis1 and axis2 as each body
// carries it now (a DoubleAxisHinge's; a Universal joint has none).
void applyHookeDrive(jolt::HookeConstraint &c, const ConstraintDesc &d, const SpringSettings &soft) {
  c.SetSpring(soft);
  const bool dah = d.kind == ConstraintDesc::Kind::DoubleAxisHinge;
  // desc velocities are bodyA's rate relative to bodyB; the motor's is the reverse.
  c.SetMotor(0, -d.motor1Velocity, dah ? d.motor1MaxTorque : 0.0f);
  c.SetMotor(1, -d.motor2Velocity, dah ? d.motor2MaxTorque : 0.0f);
}

// Hinge limits in the §37 domain: minAngle <= 0 <= maxAngle, at most pi each
// way, measured from the initial pose.
void hingeLimits(const ConstraintDesc &desc, float &outMin, float &outMax) {
  const float lo = std::clamp(desc.minLimit, -JPH_PI, 0.0f);
  const float hi = std::clamp(desc.maxLimit, 0.0f, JPH_PI);
  if (lo != desc.minLimit || hi != desc.maxLimit) {
    std::fprintf(stderr,
                 "[JoltBackend] hinge limits [%g, %g] clamped to the §37 valid "
                 "domain [%g, %g] (minAngle must be <= 0, maxAngle >= 0, |angle| "
                 "<= pi; the initial pose must be in range) — see "
                 "CONF-RBP-HINGE-LIMITS\n",
                 desc.minLimit, desc.maxLimit, lo, hi);
  }
  outMin = lo;
  outMax = hi;
}

JointStop jointStop(const ConstraintDesc &d) {
  JointStop s;
  s.bounce = std::clamp(d.stopBounce, 0.0f, 1.0f);
  s.erp = std::clamp(d.stopErrorCorrection, 0.0f, 1.0f);
  s.cfm = std::max(d.stopConstantForceMix, 0.0f);
  switch (d.kind) {
  case ConstraintDesc::Kind::Hinge: {
    if (d.minLimit <= -kFreeAngle && d.maxLimit >= kFreeAngle) return s;
    float lo = 0, hi = 0;
    hingeLimits(d, lo, hi);
    // Jolt measures bodyB relative to bodyA, the negative of the authored angle.
    s.row = JointStop::Row::TwistX;
    s.lo = -hi;
    s.hi = -lo;
    return s;
  }
  case ConstraintDesc::Kind::DoubleAxisHinge: {
    if (isZero(d.axis) || (d.minLimit <= -kFreeAngle && d.maxLimit >= kFreeAngle)) return s;
    const float lo = std::clamp(d.minLimit, -JPH_PI, JPH_PI);
    const float hi = std::clamp(d.maxLimit, lo, JPH_PI);
    s.row = JointStop::Row::SwingY;
    s.lo = -hi;
    s.hi = -lo;
    return s;
  }
  case ConstraintDesc::Kind::Slider:
    // §37: minSeparation > maxSeparation means the stops have no effect.
    // Separation is bodyB's displacement from bodyA, Jolt's own measure.
    if (d.minLimit > d.maxLimit) return s;
    s.row = JointStop::Row::SlideX;
    s.lo = d.minLimit;
    s.hi = d.maxLimit;
    return s;
  case ConstraintDesc::Kind::Ball:
  case ConstraintDesc::Kind::Universal:
    break;
  }
  return s;
}

// A §37 joint stop as ODE's limit row, applied as an impulse before each
// step and made speculative: the rate along the joint's free axis may close
// at most the gap to a limit in one step, so the body stops at it; past a
// limit the stop error correction pulls the overshoot back per second; the
// stop bounce reverses that fraction of the incoming rate; and the stop's
// constraint force mixing softens the impulse as ODE's does. The impulse
// only pushes back inside the range. It is solved together with the rows
// the joint locks, as ODE solves a joint's rows together, so stopping a
// body hinged off its centre of mass turns it about the anchor rather than
// spinning it in place.
void applyStop(BodyInterface &bi, SixDOFConstraint &c, const jolt::HookeConstraint *hooke,
               const ConstraintDesc &desc, const JointStop &stop, float dt) {
  if (stop.row == JointStop::Row::None || dt <= 0.0f) return;
  Body *b1 = c.GetBody1();
  Body *b2 = c.GetBody2();
  const bool dyn1 = b1->IsDynamic(), dyn2 = b2->IsDynamic();
  if ((!dyn1 || !b1->IsActive()) && (!dyn2 || !b2->IsActive())) return;
  const Mat44 frame1 = c.GetConstraintToBody1Matrix();
  const RVec3 a1 = b1->GetCenterOfMassTransform() * frame1.GetTranslation();
  const RVec3 a2 = b2->GetCenterOfMassTransform() * c.GetConstraintToBody2Matrix().GetTranslation();
  const Vec3 r1 = Vec3(a1 - b1->GetCenterOfMassPosition());
  const Vec3 r2 = Vec3(a2 - b2->GetCenterOfMassPosition());
  Vec3 axes[3];
  for (int i = 0; i < 3; ++i) axes[i] = (b1->GetRotation() * frame1.GetColumn3(i)).Normalized();
  const bool linear = stop.row == JointStop::Row::SlideX;
  const Vec3 n = axes[stop.row == JointStop::Row::SwingY ? 1 : 0];

  float position = 0.0f, rate = 0.0f;
  if (linear) {
    position = Vec3(a2 - a1).Dot(n);
    rate = (b2->GetPointVelocity(a2) - b1->GetPointVelocity(a1)).Dot(n);
  } else {
    Quat q = c.GetRotationInConstraintSpace();
    if (q.GetW() < 0.0f) q = -q;
    if (stop.row == JointStop::Row::TwistX) {
      position = 2.0f * std::atan2(q.GetX(), q.GetW());
    } else {
      Quat swing, twist;
      q.GetSwingTwist(swing, twist);
      position = 2.0f * std::atan2(swing.GetY(), swing.GetW());
    }
    rate = (b2->GetAngularVelocity() - b1->GetAngularVelocity()).Dot(n);
  }
  // Each limit is a speculative one-sided constraint on the rate away from
  // it ("outward"): inside, the body may close at most the remaining gap
  // this step, so it stops at the limit instead of passing it; past it, the
  // error correction pulls it back. A bouncy stop reverses the incoming rate.
  float dRate = 0.0f;
  for (const float sign : {1.0f, -1.0f}) {
    const float gap = sign > 0.0f ? stop.hi - position : position - stop.lo; // < 0: past it
    const float outward = sign * rate;
    float allowed = gap >= 0.0f ? gap / dt : stop.erp * gap / dt;
    if (stop.bounce > 0.0f && outward > 0.0f && outward * dt >= gap)
      allowed = std::min(allowed, -stop.bounce * outward);
    if (outward > allowed) {
      dRate = sign * (allowed - outward);
      break;
    }
  }
  if (dRate == 0.0f) return;

  // The rows: those the joint locks keep their relative velocity, the stop
  // row changes by dRate. A row's Jacobian acts +1 on body2, -1 on body1;
  // translations are measured at the anchors, as the constraint measures them.
  struct Row {
    Vec3 lin1, ang1, lin2, ang2;
  };
  constexpr int kMaxRows = 8; // six locked axes, the Hooke row and the stop
  Row rows[kMaxRows];
  int count = 0;
  for (int i = 0; i < 6; ++i) {
    const auto a = static_cast<Axis>(i);
    if (!locks(desc, a)) continue;
    const Vec3 t = axes[i % 3];
    rows[count++] = i < 3 ? Row{-t, -r1.Cross(t), t, r2.Cross(t)}
                          : Row{Vec3::sZero(), -t, Vec3::sZero(), t};
  }
  if (hooke != nullptr) {
    const Vec3 t = hooke->RowAxis();
    if (t != Vec3::sZero()) rows[count++] = Row{Vec3::sZero(), -t, Vec3::sZero(), t};
  }
  const int s = count++;
  rows[s] = linear ? Row{-n, -r1.Cross(n), n, r2.Cross(n)}
                   : Row{Vec3::sZero(), -n, Vec3::sZero(), n};
  // Effective mass K = J M^-1 J^T (the stop's diagonal softened by its CFM)
  // and the impulse solving K x = (0, ..., dRate), by Gaussian elimination.
  const float im1 = dyn1 ? b1->GetMotionProperties()->GetInverseMass() : 0.0f;
  const float im2 = dyn2 ? b2->GetMotionProperties()->GetInverseMass() : 0.0f;
  const Mat44 ii1 = dyn1 ? b1->GetInverseInertia() : Mat44::sZero();
  const Mat44 ii2 = dyn2 ? b2->GetInverseInertia() : Mat44::sZero();
  double k[kMaxRows][kMaxRows + 1] = {};
  for (int i = 0; i < count; ++i) {
    for (int j = 0; j < count; ++j)
      k[i][j] = im1 * rows[i].lin1.Dot(rows[j].lin1) + rows[i].ang1.Dot(ii1.Multiply3x3(rows[j].ang1)) +
                im2 * rows[i].lin2.Dot(rows[j].lin2) + rows[i].ang2.Dot(ii2.Multiply3x3(rows[j].ang2));
    k[i][count] = i == s ? dRate : 0.0;
  }
  k[s][s] += stop.cfm / dt;
  for (int col = 0; col < count; ++col) {
    int pivot = col;
    for (int i = col + 1; i < count; ++i)
      if (std::abs(k[i][col]) > std::abs(k[pivot][col])) pivot = i;
    if (std::abs(k[pivot][col]) < 1e-12) return; // a row the bodies cannot move
    if (pivot != col)
      for (int j = 0; j <= count; ++j) std::swap(k[col][j], k[pivot][j]);
    for (int i = 0; i < count; ++i) {
      if (i == col) continue;
      const double f = k[i][col] / k[col][col];
      for (int j = col; j <= count; ++j) k[i][j] -= f * k[col][j];
    }
  }
  Vec3 lin1 = Vec3::sZero(), ang1 = Vec3::sZero(), lin2 = Vec3::sZero(), ang2 = Vec3::sZero();
  for (int i = 0; i < count; ++i) {
    const float x = static_cast<float>(k[i][count] / k[i][i]);
    lin1 += x * rows[i].lin1;
    ang1 += x * rows[i].ang1;
    lin2 += x * rows[i].lin2;
    ang2 += x * rows[i].ang2;
  }
  if (dyn1) {
    bi.AddImpulse(b1->GetID(), lin1);
    bi.AddAngularImpulse(b1->GetID(), ang1);
  }
  if (dyn2) {
    bi.AddImpulse(b2->GetID(), lin2);
    bi.AddAngularImpulse(b2->GetID(), ang2);
  }
}

// Every §37 joint is one Jolt six-DOF constraint at the anchor, in the
// joint's frame: Jolt's own soft springs and position motors give its locked
// rows ODE's constraint force mixing.
Ref<Constraint> createConstraint(Body &bodyA, Body &b2, const ConstraintDesc &desc, float h) {
  SixDOFConstraintSettings ss;
  ss.mSpace = EConstraintSpace::WorldSpace;
  ss.mPosition1 = ss.mPosition2 = RVec3(desc.anchor.x, desc.anchor.y, desc.anchor.z);
  const SixDofFrame f = sixDofFrame(desc);
  ss.mAxisX1 = ss.mAxisX2 = f.x;
  ss.mAxisY1 = ss.mAxisY2 = f.y;
  ss.mSwingType = ESwingType::Pyramid;
  const SpringSettings soft = jointSpring(desc, h);
  Vec3 tMin, tMax, rMin, rMax;
  jointLimits(desc, soft.HasStiffness(), tMin, tMax, rMin, rMax);
  for (int i = 0; i < 3; ++i) {
    ss.SetLimitedAxis(static_cast<Axis>(i), tMin[i], tMax[i]);
    ss.SetLimitedAxis(static_cast<Axis>(Axis::RotationX + i), rMin[i], rMax[i]);
  }
  Ref<Constraint> c = ss.Create(bodyA, b2);
  if (c != nullptr) applyJointDrive(static_cast<SixDOFConstraint &>(*c), desc, soft);
  return c;
}

// The axis row of a Universal or DoubleAxisHinge joint with both axes, from
// the six-DOF frame's axes: Universal axis1 = Y, axis2 = Z (axis2 made
// perpendicular to axis1); DoubleAxisHinge axis1 = Y, axis2 = X. Axis1 rides
// the joint's body1, which is bodyB (the world) when the joint is reversed.
Ref<jolt::HookeConstraint> createHooke(Body &bodyA, Body &b2, const ConstraintDesc &desc, float h) {
  if (!hookeAxes(desc)) return nullptr;
  const SixDofFrame f = sixDofFrame(desc);
  jolt::HookeConstraintSettings hs;
  hs.axis1 = f.y;
  hs.axis2 = desc.kind == ConstraintDesc::Kind::Universal ? f.x.Cross(f.y) : f.x;
  hs.axis1OnBody2 = desc.reversed;
  Ref<jolt::HookeConstraint> c = static_cast<jolt::HookeConstraint *>(hs.Create(bodyA, b2));
  applyHookeDrive(*c, desc, jointSpring(desc, h));
  return c;
}

// Add a joint's constraints to the world, enabled while both its bodies are.
void addJoint(JoltWorld &w, Constraint &c, jolt::HookeConstraint *hooke) {
  const BodyInterface &bi = w.physics->GetBodyInterface();
  for (Constraint *part : {&c, static_cast<Constraint *>(hooke)}) {
    if (part == nullptr) continue;
    part->SetEnabled(bothAdded(bi, static_cast<TwoBodyConstraint &>(*part)));
    w.physics->AddConstraint(part);
  }
}

} // namespace

ConstraintHandle JoltBackend::addConstraint(WorldHandle world,
                                            const ConstraintDesc &desc) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return kInvalidConstraintHandle;
  JoltWorld &w = it->second;

  // Resolve bodyA (required) and bodyB (invalid handle -> bind A to the world).
  Body *bodyA = bodyPtrForHandle(w, desc.bodyA);
  if (bodyA == nullptr) return kInvalidConstraintHandle;
  Body *bodyB = bodyPtrForHandle(w, desc.bodyB);
  Body &b2 = bodyB ? *bodyB : Body::sFixedToWorld;
  Ref<Constraint> c = createConstraint(*bodyA, b2, desc, w.springStep);
  if (c == nullptr) return kInvalidConstraintHandle;
  Ref<jolt::HookeConstraint> hooke = createHooke(*bodyA, b2, desc, w.springStep);
  addJoint(w, *c, hooke.GetPtr());
  w.constraints.push_back(c);  // keep the Ref alive for the world's lifetime
  w.constraintDescs.push_back(desc);
  w.stops.push_back(jointStop(desc));
  w.hookes.push_back(hooke);
  return static_cast<ConstraintHandle>(w.constraints.size());  // 1-based handle
}

bool JoltBackend::updateConstraint(WorldHandle world, ConstraintHandle handle,
                                   const ConstraintDesc &desc) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return false;
  JoltWorld &w = it->second;
  if (handle == kInvalidConstraintHandle || handle > w.constraints.size()) return false;
  const std::size_t i = static_cast<std::size_t>(handle) - 1;
  const ConstraintDesc &old = w.constraintDescs[i];
  if (old.kind != desc.kind || old.bodyA != desc.bodyA || old.bodyB != desc.bodyB ||
      old.anchor != desc.anchor || old.axis != desc.axis || old.axis2 != desc.axis2)
    return false; // geometry changed: replaceConstraint
  Constraint *c = w.constraints[i].GetPtr();
  if (c == nullptr) return false; // its body was removed
  // Every constraint this backend creates is six-DOF (Jolt builds without RTTI).
  auto &sd = static_cast<SixDOFConstraint &>(*c);
  const SpringSettings soft = jointSpring(desc, w.springStep);
  Vec3 tMin, tMax, rMin, rMax;
  jointLimits(desc, soft.HasStiffness(), tMin, tMax, rMin, rMax);
  sd.SetTranslationLimits(tMin, tMax);
  sd.SetRotationLimits(rMin, rMax);
  applyJointDrive(sd, desc, soft);
  if (w.hookes[i] != nullptr) applyHookeDrive(*w.hookes[i], desc, soft);
  // Wake the bodies so a changed motor, stop or softness acts on a resting joint.
  BodyInterface &bi = w.physics->GetBodyInterface();
  for (Body *b : {sd.GetBody1(), sd.GetBody2()})
    if (b != nullptr && !b->IsStatic() && b != &Body::sFixedToWorld && bi.IsAdded(b->GetID()))
      bi.ActivateBody(b->GetID());
  w.constraintDescs[i] = desc;
  w.stops[i] = jointStop(desc);
  return true;
}

bool JoltBackend::replaceConstraint(WorldHandle world, ConstraintHandle handle,
                                    const ConstraintDesc &desc) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return false;
  JoltWorld &w = it->second;
  if (handle == kInvalidConstraintHandle || handle > w.constraints.size()) return false;
  Body *bodyA = bodyPtrForHandle(w, desc.bodyA);
  if (bodyA == nullptr) return false;
  Body *bodyB = bodyPtrForHandle(w, desc.bodyB);
  Body &b2 = bodyB ? *bodyB : Body::sFixedToWorld;
  Ref<Constraint> c = createConstraint(*bodyA, b2, desc, w.springStep);
  if (c == nullptr) return false;
  const std::size_t i = static_cast<std::size_t>(handle) - 1;
  if (w.constraints[i] != nullptr) w.physics->RemoveConstraint(w.constraints[i].GetPtr());
  if (w.hookes[i] != nullptr) w.physics->RemoveConstraint(w.hookes[i].GetPtr());
  Ref<jolt::HookeConstraint> hooke = createHooke(*bodyA, b2, desc, w.springStep);
  addJoint(w, *c, hooke.GetPtr());
  BodyInterface &bi = w.physics->GetBodyInterface();
  w.constraints[i] = c;
  w.constraintDescs[i] = desc;
  w.stops[i] = jointStop(desc);
  w.hookes[i] = hooke;
  if (!bodyA->IsStatic() && bi.IsAdded(bodyA->GetID())) bi.ActivateBody(bodyA->GetID());
  if (bodyB != nullptr && !bodyB->IsStatic() && bi.IsAdded(bodyB->GetID()))
    bi.ActivateBody(bodyB->GetID());
  return true;
}

void JoltBackend::applyForce(WorldHandle world, BodyHandle body,
                             const SFVec3f &force, const SFVec3f &torque) {
  // Skip a pure no-op so a resting body isn't needlessly re-activated each frame.
  if (force.x == 0 && force.y == 0 && force.z == 0 && torque.x == 0 &&
      torque.y == 0 && torque.z == 0)
    return;
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return;
  // AddForce/AddTorque accumulate for the next Update and Jolt clears them after;
  // the PhysicsSystem re-applies every step for §37's continuous-force semantics.
  BodyInterface &bi = w.physics->GetBodyInterface();
  if (!bi.IsAdded(id)) return; // out of the simulation (setBodyEnabled)
  bi.AddForceAndTorque(id, Vec3(force.x, force.y, force.z),
                       Vec3(torque.x, torque.y, torque.z), EActivation::Activate);
}

void JoltBackend::setGravity(WorldHandle world, const SFVec3f &gravity) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.physics) return;
  it->second.physics->SetGravity(Vec3(gravity.x, gravity.y, gravity.z));
}

bool JoltBackend::rebuildBody(WorldHandle world, BodyHandle body, const ShapeDesc &shape,
                              const MassProperties &mass, bool fixed) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return false;
  JoltWorld &w = it->second;
  Body *b = bodyPtrForHandle(w, body);
  if (b == nullptr) return false;
  BodyCreationSettings settings;
  if (!bodySettings(shape, mass, fixed, settings)) return false;
  // Every body has motion properties: a dynamic one by nature, a fixed one
  // because bodySettings allows it to become dynamic or kinematic.
  if (b->GetMotionPropertiesUnchecked() == nullptr) return false;
  BodyInterface &bi = w.physics->GetBodyInterface();
  const BodyID id = b->GetID();
  // Making the body static deactivates it and zeroes its velocities; making
  // it dynamic leaves it at rest until it is activated below.
  bi.SetMotionType(id, settings.mMotionType, EActivation::DontActivate);
  if (fixed) bi.SetLinearAndAngularVelocity(id, Vec3::sZero(), Vec3::sZero());
  // SetShape keeps the body's origin where it is when the centre of mass moves.
  bi.SetShape(id, settings.GetShape(), /*inUpdateMassProperties=*/false,
              EActivation::DontActivate);
  {
    BodyLockWrite lock(w.physics->GetBodyLockInterface(), id);
    // Unchecked: a static body keeps the motion properties it was given.
    if (lock.Succeeded())
      lock.GetBody().GetMotionPropertiesUnchecked()->SetMassProperties(
          EAllowedDOFs::All, settings.GetMassProperties());
  }
  bi.SetObjectLayer(id, settings.mObjectLayer);
  if (!fixed && bi.IsAdded(id)) bi.ActivateBody(id);
  return true;
}

void JoltBackend::setBodyEnabled(WorldHandle world, BodyHandle body, bool enabled) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  Body *b = bodyPtrForHandle(w, body);
  if (b == nullptr) return;
  BodyInterface &bi = w.physics->GetBodyInterface();
  const BodyID id = b->GetID();
  if (bi.IsAdded(id) == enabled) return;
  if (enabled) {
    bi.AddBody(id, b->IsStatic() ? EActivation::DontActivate : EActivation::Activate);
  } else {
    // RemoveBody deactivates the body, which zeroes its velocities.
    bi.RemoveBody(id);
  }
  // A constraint holds only while both its bodies are in the simulation.
  for (Ref<Constraint> &c : w.constraints)
    if (c != nullptr) c->SetEnabled(bothAdded(bi, static_cast<TwoBodyConstraint &>(*c)));
  for (Ref<jolt::HookeConstraint> &c : w.hookes)
    if (c != nullptr) c->SetEnabled(bothAdded(bi, *c));
}

void JoltBackend::setGravityFactor(WorldHandle world, BodyHandle body,
                                   float factor) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return;
  w.physics->GetBodyInterface().SetGravityFactor(id, factor);
}

void JoltBackend::setBodyActive(WorldHandle world, BodyHandle body, bool active) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  Body *b = bodyPtrForHandle(w, body);
  if (b == nullptr || !b->IsDynamic()) return;
  BodyInterface &bi = w.physics->GetBodyInterface();
  if (!bi.IsAdded(b->GetID())) return; // out of the simulation (setBodyEnabled)
  if (active) bi.ActivateBody(b->GetID());
  else bi.DeactivateBody(b->GetID());
}

bool JoltBackend::isBodyActive(WorldHandle world, BodyHandle body) const {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return true;
  const JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return true;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return true;
  return w.physics->GetBodyInterface().IsActive(id);
}

void JoltBackend::setContactResponse(WorldHandle world, float friction,
                                     float restitution) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  it->second.contacts->combinedFriction = friction;
  it->second.contacts->combinedRestitution = restitution;
}

void JoltBackend::setContactSoftness(WorldHandle world, const ContactSoftness &softness) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  ContactCollector &contacts = *it->second.contacts;
  contacts.softness.constantForceMix = std::max(softness.constantForceMix, 0.0f);
  contacts.softness.errorCorrection = std::clamp(softness.errorCorrection, 0.0f, 1.0f);
  contacts.softness.maxCorrectionSpeed = softness.maxCorrectionSpeed;
  contacts.refreshSpring(it->second.springStep);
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
  PhysicsSettings js;
  if (settings.velocityIterations > 0) {
    // §37 iterations -> Jolt's velocity-solver iteration count. Jolt's default
    // (10) equals the §37 default, so the spec default is a no-op.
    js.mNumVelocitySteps = static_cast<uint>(settings.velocityIterations);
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
    js.mPenetrationSlop = settings.contactSurfaceThickness;
  }
  if (settings.maxCorrectionSpeed >= 0.0f) {
    // §37 maxCorrectionSpeed (>=0) -> Jolt's max penetration distance corrected
    // per position iteration (the closest real setting capping how aggressively
    // position error is resolved). Jolt's value is a per-iteration
    // distance (m); §37's is a speed (m/s) — Jolt has no speed-based cap.
    js.mMaxPenetrationDistance = settings.maxCorrectionSpeed;
  }
  if (settings.preferAccuracy) {
    // §37 preferAccuracy: twice the solver iterations, velocity and position.
    js.mNumVelocitySteps *= 2;
    js.mNumPositionSteps *= 2;
  }
  ps->SetPhysicsSettings(js);
}

void JoltBackend::setBodyTransform(WorldHandle world, BodyHandle body,
                                   const SFVec3f &pos, const SFRotation &ori) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return;
  BodyInterface &bi = w.physics->GetBodyInterface();
  if (!bi.IsAdded(id)) return; // out of the simulation (setBodyEnabled)
  bi.SetPositionAndRotation(id, RVec3(pos.x, pos.y, pos.z), toQuat(ori), EActivation::Activate);
}

void JoltBackend::setKinematicTarget(WorldHandle world, BodyHandle body,
                                     const SFVec3f &pos, const SFRotation &ori,
                                     double dt) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return;
  BodyInterface &bi = w.physics->GetBodyInterface();
  if (!bi.IsAdded(id)) return; // out of the simulation (setBodyEnabled)
  if (bi.GetMotionType(id) == EMotionType::Dynamic) return; // only fixed bodies
  if (bi.GetMotionType(id) == EMotionType::Static) {
    bi.SetMotionType(id, EMotionType::Kinematic, EActivation::Activate);
    if (bi.GetObjectLayer(id) == Layers::NON_MOVING) bi.SetObjectLayer(id, Layers::MOVING);
  }
  if (dt <= 0.0) {
    bi.SetPositionAndRotation(id, RVec3(pos.x, pos.y, pos.z), toQuat(ori), EActivation::Activate);
    return;
  }
  bi.MoveKinematic(id, RVec3(pos.x, pos.y, pos.z), toQuat(ori), static_cast<float>(dt));
}

void JoltBackend::setBodyVelocity(WorldHandle world, BodyHandle body,
                                  const SFVec3f &lin, const SFVec3f &ang) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return;
  BodyInterface &bi = w.physics->GetBodyInterface();
  if (!bi.IsAdded(id)) return; // out of the simulation (setBodyEnabled)
  if (bi.GetMotionType(id) == EMotionType::Static) return; // dynamic or kinematic
  bi.SetLinearAndAngularVelocity(id, Vec3(lin.x, lin.y, lin.z), Vec3(ang.x, ang.y, ang.z));
}

void JoltBackend::getBodyVelocity(WorldHandle world, BodyHandle body,
                                  SFVec3f &lin, SFVec3f &ang) const {
  lin = SFVec3f{0, 0, 0};
  ang = SFVec3f{0, 0, 0};
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  const JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return;
  const BodyInterface &bi = w.physics->GetBodyInterface();
  Vec3 lv = bi.GetLinearVelocity(id);
  Vec3 av = bi.GetAngularVelocity(id);
  lin = SFVec3f{lv.GetX(), lv.GetY(), lv.GetZ()};
  ang = SFVec3f{av.GetX(), av.GetY(), av.GetZ()};
}

bool JoltBackend::getBodyDynamics(WorldHandle world, BodyHandle body, BodyDynamics &out) const {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return false;
  const JoltWorld &w = it->second;
  const Body *b = bodyPtrForHandle(w, body);
  if (b == nullptr) return false;
  const RVec3 com = b->GetCenterOfMassPosition();
  const Vec3 lin = b->GetLinearVelocity(), ang = b->GetAngularVelocity();
  out = BodyDynamics{};
  out.centerOfMass = SFVec3f{static_cast<float>(com.GetX()), static_cast<float>(com.GetY()),
                             static_cast<float>(com.GetZ())};
  out.linearVelocity = SFVec3f{lin.GetX(), lin.GetY(), lin.GetZ()};
  out.angularVelocity = SFVec3f{ang.GetX(), ang.GetY(), ang.GetZ()};
  if (b->IsDynamic()) {
    out.inverseMass = b->GetMotionProperties()->GetInverseMass();
    const Mat44 inv = b->GetInverseInertia();
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c) out.inverseInertia.matrix[r][c] = inv(r, c);
    const MotionProperties *mp = b->GetMotionProperties();
    const Vec3 a = w.physics->GetGravity() * mp->GetGravityFactor() +
                   b->GetAccumulatedForce() * mp->GetInverseMass();
    const Vec3 alpha = inv.Multiply3x3(b->GetAccumulatedTorque());
    out.linearAcceleration = SFVec3f{a.GetX(), a.GetY(), a.GetZ()};
    out.angularAcceleration = SFVec3f{alpha.GetX(), alpha.GetY(), alpha.GetZ()};
  }
  return true;
}

void JoltBackend::applyImpulse(WorldHandle world, BodyHandle body, const SFVec3f &linear,
                               const SFVec3f &angular) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  JoltWorld &w = it->second;
  Body *b = bodyPtrForHandle(w, body);
  if (b == nullptr || !b->IsDynamic()) return;
  BodyInterface &bi = w.physics->GetBodyInterface();
  if (!bi.IsAdded(b->GetID())) return; // out of the simulation (setBodyEnabled)
  // AddImpulse / AddAngularImpulse wake the body.
  bi.AddImpulse(b->GetID(), Vec3(linear.x, linear.y, linear.z));
  bi.AddAngularImpulse(b->GetID(), Vec3(angular.x, angular.y, angular.z));
}

bool JoltBackend::setBodyShape(WorldHandle world, BodyHandle body, const ShapeDesc &shape) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return false;
  JoltWorld &w = it->second;
  Body *b = bodyPtrForHandle(w, body);
  if (b == nullptr) return false;
  ShapeRefC next = buildShape(shape, !b->IsDynamic(), 0);
  if (next == nullptr) return false;
  // Keep the centre of mass where it is, so the body neither jumps nor
  // changes its balance.
  const Vec3 offset = b->GetShape()->GetCenterOfMass() - next->GetCenterOfMass();
  if (!offset.IsNearZero()) {
    OffsetCenterOfMassShapeSettings com(offset, next);
    com.SetEmbedded();
    ShapeSettings::ShapeResult res = com.Create();
    if (res.HasError()) return false;
    next = res.Get();
  }
  BodyInterface &bi = w.physics->GetBodyInterface();
  bi.SetShape(b->GetID(), next, /*inUpdateMassProperties=*/false,
              bi.IsAdded(b->GetID()) ? EActivation::Activate : EActivation::DontActivate);
  // A shape that no longer collides makes the body a ghost, and back.
  bi.SetObjectLayer(b->GetID(), !shape.collides ? Layers::GHOST
                                : b->IsDynamic() ? Layers::MOVING
                                                 : Layers::NON_MOVING);
  return true;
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
    for (std::size_t i = 0; i < w.constraints.size(); ++i) {
      if (w.constraints[i] == nullptr) continue;
      const SpringSettings soft = jointSpring(w.constraintDescs[i], h);
      applyJointDrive(static_cast<SixDOFConstraint &>(*w.constraints[i]), w.constraintDescs[i], soft);
      if (w.hookes[i] != nullptr) applyHookeDrive(*w.hookes[i], w.constraintDescs[i], soft);
    }
  }
  BodyInterface &bi = w.physics->GetBodyInterface();
  for (std::size_t i = 0; i < w.constraints.size(); ++i)
    if (w.constraints[i] != nullptr && w.constraints[i]->GetEnabled())
      applyStop(bi, static_cast<SixDOFConstraint &>(*w.constraints[i]), w.hookes[i].GetPtr(),
                w.constraintDescs[i], w.stops[i], h);
  w.physics->Update(static_cast<float>(dt), 1, &impl_->tempAllocator,
                    impl_->jobSystem.get());
}

void JoltBackend::drainContacts(WorldHandle world,
                                std::vector<ContactPoint> &out) {
  out.clear();
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  it->second.contacts->drain(out);
}

void JoltBackend::getBodyTransform(WorldHandle world, BodyHandle body,
                                   SFVec3f &pos, SFRotation &ori) const {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end()) return;
  const JoltWorld &w = it->second;
  if (body == kInvalidBodyHandle || body > w.bodies.size()) return;
  BodyID id = w.bodies[static_cast<std::size_t>(body) - 1];
  if (id.IsInvalid()) return;
  const BodyInterface &bi = w.physics->GetBodyInterface();
  // §37 RigidBody.position is the body's origin (the authored reference point),
  // not its center of mass — these differ when centerOfMass is offset. Report
  // the origin so a routed Transform tracks the authored placement. For centered
  // bodies the origin equals the center of mass.
  RVec3 p = bi.GetPosition(id);
  Quat q = bi.GetRotation(id);
  pos = SFVec3f{static_cast<float>(p.GetX()), static_cast<float>(p.GetY()),
                static_cast<float>(p.GetZ())};
  ori = toRotation(q);
}

} // namespace x3d::runtime
