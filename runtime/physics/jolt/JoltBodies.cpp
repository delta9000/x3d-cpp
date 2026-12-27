#include "JoltBackendDetail.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

JPH_SUPPRESS_WARNINGS

using namespace JPH;

namespace x3d::runtime {
using namespace jolt;

NativePhysics &JoltBackend::nativePhysics() { return *impl_; }

namespace {

// Jolt's float ray/sphere quadratic can round distance² - radius² to
// distance² and return the sphere centre (or miss it). Compare candidates
// before discarding any hit, including individual leaves of a compound.
class SegmentLeaves final : public TransformedShapeCollector {
public:
  explicit SegmentLeaves(const RRayCast &segment) : ray(segment) {}

  void AddHit(const TransformedShape &shape) override {
    RayCastResult hit;
    double fraction;
    Vec3 normal = Vec3::sZero();
    if (shape.mShape->GetSubType() == EShapeSubType::Sphere) {
      // The backend builds spheres at their final radius (unit shape scale).
      const double radius = static_cast<const SphereShape *>(shape.mShape.GetPtr())->GetRadius();
      const DVec3 offset = DVec3(ray.mOrigin) - DVec3(shape.mShapePositionCOM);
      fraction = 0;
      if (offset.LengthSq() > radius * radius) {
        const DVec3 direction(ray.mDirection);
        const double lengthSq = direction.LengthSq();
        const double closest = -offset.Dot(direction) / lengthSq;
        if (closest <= 0) return;
        // Compare squared distances scaled by |direction|². Projecting
        // first can round an exact tangent outside the sphere, while an
        // epsilon would also admit nearby misses. The cross product avoids
        // subtracting the large squared distance along the ray.
        const DVec3 cross = offset.Cross(direction);
        const double scaledChordSq = radius * radius * lengthSq - cross.LengthSq();
        if (scaledChordSq < 0) return;
        const double halfChord = std::sqrt(scaledChordSq) / lengthSq;
        const DVec3 perpendicular = direction.Cross(cross) / lengthSq;
        fraction = closest - halfChord;
        // An exact endpoint hit may round a double ulp beyond the segment.
        if (fraction > 1 && (offset + direction).LengthSq() <= radius * radius)
          fraction = 1;
        // Compute relative to the centre before rounding the world point.
        normal = Vec3((perpendicular - halfChord * direction) / radius);
      }
      hit.mSubShapeID2 = shape.mSubShapeIDCreator.GetID();
    } else {
      if (!shape.CastRay(ray, hit)) return;
      fraction = hit.mFraction;
      if (fraction > 0 && fraction < nearest)
        normal = shape.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, ray.GetPointOnRay(hit.mFraction));
    }
    if (!(fraction >= 0 && fraction <= 1 && fraction < nearest)) return;
    nearest = fraction;
    worldPoint = DVec3(ray.mOrigin) + fraction * DVec3(ray.mDirection);
    const Vec3 point(worldPoint);
    result.part = static_cast<std::uint32_t>(shape.GetSubShapeUserData(hit.mSubShapeID2));
    result.fraction = static_cast<float>(fraction);
    result.position = {point.GetX(), point.GetY(), point.GetZ()};
    result.normal = {normal.GetX(), normal.GetY(), normal.GetZ()};
  }

  RRayCast ray;
  double nearest = 2;
  DVec3 worldPoint = DVec3::sZero();
  SegmentHit result;
};

class SegmentBodies final : public RayCastBodyCollector {
public:
  SegmentBodies(const BodyLockInterface &locks, BodyHandle ignored, SegmentLeaves &leaves)
      : locks_(locks), ignored_(ignored), leaves_(leaves) {}

  void AddHit(const BroadPhaseCastResult &candidate) override {
    BodyLockRead lock(locks_, candidate.mBodyID);
    if (!lock.SucceededAndIsInBroadPhase()) return;
    const Body &body = lock.GetBody();
    if (body.GetUserData() == ignored_ || body.GetObjectLayer() == Layers::GHOST ||
        body.IsSensor()) return;
    const auto &ray = leaves_.ray;
    const double previous = leaves_.nearest;
    body.GetTransformedShape().CollectTransformedShapes(
        AABox::sFromTwoPoints(ray.mOrigin, ray.GetPointOnRay(1)), leaves_);
    if (leaves_.nearest < previous) {
      const Vec3 lever(leaves_.worldPoint - DVec3(body.GetCenterOfMassPosition()));
      const Vec3 velocity = body.GetPointVelocityCOM(lever);
      leaves_.result.body = body.GetUserData();
      leaves_.result.pointVelocity = {velocity.GetX(), velocity.GetY(), velocity.GetZ()};
      if (leaves_.nearest == 0) ForceEarlyOut();
    }
  }

private:
  const BodyLockInterface &locks_;
  BodyHandle ignored_;
  SegmentLeaves &leaves_;
};

} // namespace

bool JoltBackend::Impl::castSegment(WorldHandle world, const SFVec3f &origin,
                                    const SFVec3f &displacement, SegmentHit &out,
                                    BodyHandle ignored) const {
  const auto it = worlds.find(world);
  if (it == worlds.end()) return false;
  const auto valid = [](const SFVec3f &v) {
    return std::abs(v.x) <= kMaxDistance && std::abs(v.y) <= kMaxDistance &&
           std::abs(v.z) <= kMaxDistance;
  };
  if (!valid(origin) || !valid(displacement)) return false;
  const Vec3 direction(displacement.x, displacement.y, displacement.z);
  if (!(direction.LengthSq() > 0)) return false;
  const RRayCast ray(RVec3(origin.x, origin.y, origin.z), direction);
  const auto &physics = *it->second.physics;
  SegmentLeaves leaves(ray);
  SegmentBodies bodies(physics.GetBodyLockInterface(), ignored, leaves);
  physics.GetBroadPhaseQuery().CastRay(RayCast(ray), bodies);
  if (leaves.result.body == kInvalidBodyHandle) return false;
  out = leaves.result;
  return true;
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
  for (Ref<jolt::JointConstraint> &c : w.constraints) {
    if (c != nullptr && (c->GetBody1() == ptr || c->GetBody2() == ptr)) {
      w.physics->RemoveConstraint(c.GetPtr());
      c = nullptr;
      w.jointsChanged = true;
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

// Convert an X3D axis-angle SFRotation to a Jolt quaternion.
inline Quat toQuat(const SFRotation &r) {
  const double ax = r.x, ay = r.y, az = r.z;
  const double len = std::sqrt(ax * ax + ay * ay + az * az);
  if (!(len >= 1e-8) || !std::isfinite(len) || !std::isfinite(r.angle)) return Quat::sIdentity();
  return Quat::sRotation(Vec3(static_cast<float>(ax / len), static_cast<float>(ay / len),
                              static_cast<float>(az / len)),
                         std::fmod(r.angle, 2.0f * JPH_PI));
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

// Largest point or triangle count a hull or mesh shape is built from; a
// larger one fails the body (PhysicsSystem bounds it before this).
constexpr std::size_t kMaxShapePoints = 1u << 20;

// How large a shape may be, in metres from its origin, and how far out a
// Compound part may sit. Jolt sums a moving or compound shape's inertia at
// 1000 kg/m^3 in single precision, which overflows past these.
float maxExtent(bool fixed) { return fixed ? 1.0e7f : 1.0e6f; }
float maxPartOffset(bool fixed) { return fixed ? kMaxDistance : 1.0e7f; }

// Whether an authored inertia tensor is one a solid body can have, near
// enough for Jolt to invert: finite and positive definite.
bool usableInertia(const SFMatrix3f &m) {
  const auto &a = m.matrix;
  for (const auto &row : a)
    for (const float v : row)
      if (!(std::fabs(v) <= 1.0e18f)) return false;
  const double xx = a[0][0], yy = a[1][1], zz = a[2][2], xy = 0.5 * (a[0][1] + a[1][0]),
               xz = 0.5 * (a[0][2] + a[2][0]), yz = 0.5 * (a[1][2] + a[2][1]);
  // Each pivot of the elimination, against its diagonal: past about 1e-6 the
  // smallest moment is lost in single precision.
  const auto pivot = [](double left, double diagonal) {
    return diagonal > 1e-18 && left > 1e-6 * diagonal;
  };
  if (!pivot(xx, xx)) return false;
  const double y = yy - xy * xy / xx, w = yz - xy * xz / xx;
  return pivot(y, yy) && pivot(zz - xz * xz / xx - w * w / y, zz);
}

// Build a Jolt shape. `part` is stored as the leaf's user data so a contact
// can name the Compound part it touched.
ShapeRefC buildShape(const ShapeDesc &shape, bool fixed, std::uint32_t part) {
  ShapeRefC out;
  const float limit = maxExtent(fixed);
  // A shape dimension Jolt can build from.
  auto extent = [limit](float v) { return std::max(bounded(v, limit), 1e-4f); };
  auto take = [&out](const ShapeSettings::ShapeResult &res) {
    if (!res.HasError()) out = res.Get();
  };
  switch (shape.kind) {
  case ShapeDesc::Kind::Sphere: {
    SphereShapeSettings ss(extent(shape.sphereRadius));
    ss.SetEmbedded();
    take(ss.Create());
    break;
  }
  case ShapeDesc::Kind::Cylinder: {
    // Jolt cylinders need a convex radius strictly less than radius/half-height;
    // clamp it so thin/short cylinders still build.
    const float r = extent(shape.cylinderRadius);
    const float h = extent(shape.cylinderHalfHeight);
    float cr = std::min(r, h) * 0.5f;
    if (cr > 0.05f) cr = 0.05f;
    CylinderShapeSettings cs(h, r, cr);
    cs.SetEmbedded();
    take(cs.Create());
    break;
  }
  case ShapeDesc::Kind::Box: {
    const Vec3 he(extent(shape.boxHalfExtents.x), extent(shape.boxHalfExtents.y),
                  extent(shape.boxHalfExtents.z));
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
      for (const SFVec3f &p : shape.points)
        verts.push_back(Float3(bounded(p.x, kMaxDistance), bounded(p.y, kMaxDistance),
                               bounded(p.z, kMaxDistance)));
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
      for (const SFVec3f &p : shape.points) pts.push_back(bounded(p, limit));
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
      cs.AddShape(bounded(p.translation, maxPartOffset(fixed)), toQuat(p.rotation),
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
    // A point this far outside the shape is no centre of its mass, and its
    // inertia about it no longer fits single precision.
    const float reach = 32.0f * shapeRef->GetLocalBounds().GetExtent().Length();
    const Vec3 offset = boundedLength(mass.centerOfMass, reach + shapeRef->GetCenterOfMass().Length()) -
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
  settings.mMaxLinearVelocity = kMaxLinearSpeed;
  settings.mMaxAngularVelocity = kMaxAngularSpeed;
  if (!fixed) {
    if (mass.mass > 0.0f) {
      settings.mMassPropertiesOverride.mMass = std::clamp(mass.mass, kMinMass, kMaxMass);
      if (mass.overrideInertia && usableInertia(mass.inertia)) {
        // §37 RigidBody.inertia: use the authored 3x3 tensor. An inertia tensor
        // is symmetric; one that is not is read as its symmetric part.
        const auto &m = mass.inertia.matrix;
        Mat44 inertia = Mat44::sZero();
        for (uint c = 0; c < 3; ++c)
          inertia.SetColumn3(c, Vec3(0.5f * (m[0][c] + m[c][0]), 0.5f * (m[1][c] + m[c][1]),
                                     0.5f * (m[2][c] + m[c][2])));
        inertia.SetColumn4(3, Vec4(0, 0, 0, 1));
        settings.mMassPropertiesOverride.mInertia = inertia;
        settings.mOverrideMassProperties =
            EOverrideMassProperties::MassAndInertiaProvided;
      } else {
        settings.mOverrideMassProperties =
            EOverrideMassProperties::CalculateInertia;
      }
    } else if (!(shapeRef->GetMassProperties().mMass > 0.0f)) {
      // No authored mass and a surface, which has no volume to derive one
      // from: take the solid box around it.
      settings.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
      settings.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(
          Vec3::sMax(shapeRef->GetLocalBounds().GetSize(), Vec3::sReplicate(1.0e-4f)), 1000.0f);
    }
  } else {
    // A fixed body may later be driven kinematically (setKinematicTarget) or
    // made free (rebuildBody), so it keeps motion properties. A triangle mesh
    // has no volume to derive mass from; a fixed body only needs one to become
    // kinematic, where it never moves by force.
    settings.mAllowDynamicOrKinematic = true;
    settings.mOverrideMassProperties = EOverrideMassProperties::MassAndInertiaProvided;
    settings.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(Vec3::sReplicate(1.0f), 1000.0f);
  }
  return true;
}

} // namespace

// Whether both bodies of a constraint are in the simulation (setBodyEnabled).
bool jolt::bothAdded(const BodyInterface &bi, const TwoBodyConstraint &c) {
  auto in = [&](const Body *b) {
    return b == nullptr || b == &Body::sFixedToWorld || bi.IsAdded(b->GetID());
  };
  return in(c.GetBody1()) && in(c.GetBody2());
}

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
  settings.mPosition = RVec3(bounded(pos, kMaxDistance));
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
  settings.mUseManifoldReduction = shape.kind != ShapeDesc::Kind::Compound;
  settings.mUserData = w.bodies.size() + 1; // the handle, for contacts
  if (!fixed) {
    settings.mLinearVelocity = boundedLength(linVel, kMaxLinearSpeed);
    settings.mAngularVelocity = boundedLength(angVel, kMaxAngularSpeed);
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
Body *jolt::bodyPtrForHandle(const JoltWorld &w, BodyHandle h) {
  if (h == kInvalidBodyHandle || h > w.bodyPtrs.size()) return nullptr;
  return w.bodyPtrs[static_cast<std::size_t>(h) - 1];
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
  const Body *b = bodyPtrForHandle(w, body);
  if (!b->IsDynamic()) return;
  // Bound the accelerations, not the force: a heavy body needs a large one.
  Vec3 f = bounded(force, 1.0e18f), t = bounded(torque, 1.0e18f);
  const float push = (f * b->GetMotionProperties()->GetInverseMass()).Length();
  if (push > kMaxAcceleration) f *= kMaxAcceleration / push;
  const float turn = b->GetInverseInertia().Multiply3x3(t).Length();
  if (turn > kMaxAcceleration) t *= kMaxAcceleration / turn;
  bi.AddForceAndTorque(id, f, t, EActivation::Activate);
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
  if (b->IsDynamic() == fixed) w.jointsChanged = true;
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
  bi.SetUseManifoldReduction(id, shape.kind != ShapeDesc::Kind::Compound);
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
  w.jointsChanged = true;
  // A constraint holds only while both its bodies are in the simulation.
  for (Ref<jolt::JointConstraint> &c : w.constraints)
    if (c != nullptr && (c->GetBody1() == b || c->GetBody2() == b)) {
      c->InvalidateReaction();
      c->SetEnabled(bothAdded(bi, *c));
    }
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
  else {
    bi.DeactivateBody(b->GetID());
    for (auto &c : w.constraints)
      if (c != nullptr && (c->GetBody1() == b || c->GetBody2() == b))
        c->InvalidateReaction();
  }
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
  bi.SetPositionAndRotation(id, RVec3(bounded(pos, kMaxDistance)), toQuat(ori),
                            EActivation::Activate);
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
  const RVec3 target(bounded(pos, kMaxDistance));
  // Farther than the fastest body goes in `dt`: place it there.
  if (dt <= 0.0 || Vec3(target - bi.GetPosition(id)).Length() > 0.5 * kMaxLinearSpeed * dt) {
    bi.SetPositionAndRotation(id, target, toQuat(ori), EActivation::Activate);
    bi.SetLinearAndAngularVelocity(id, Vec3::sZero(), Vec3::sZero());
    return;
  }
  bi.MoveKinematic(id, target, toQuat(ori), static_cast<float>(dt));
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
  bi.SetLinearAndAngularVelocity(id, boundedLength(lin, kMaxLinearSpeed),
                                 boundedLength(ang, kMaxAngularSpeed));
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
  bi.AddImpulse(b->GetID(), bounded(linear, 1.0e18f));
  bi.AddAngularImpulse(b->GetID(), bounded(angular, 1.0e18f));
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
  bi.SetUseManifoldReduction(b->GetID(), shape.kind != ShapeDesc::Kind::Compound);
  // A shape that no longer collides makes the body a ghost, and back.
  bi.SetObjectLayer(b->GetID(), !shape.collides ? Layers::GHOST
                                : b->IsDynamic() ? Layers::MOVING
                                                 : Layers::NON_MOVING);
  return true;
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
