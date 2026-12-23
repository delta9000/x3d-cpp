#include "PhysicsBackend.hpp"

#include <utility>

namespace x3d::runtime {

ShapeDesc ShapeDesc::box(const SFVec3f &halfExtents) {
  ShapeDesc d;
  d.kind = Kind::Box;
  d.boxHalfExtents = halfExtents;
  return d;
}

ShapeDesc ShapeDesc::sphere(float radius) {
  ShapeDesc d;
  d.kind = Kind::Sphere;
  d.sphereRadius = radius;
  return d;
}

ShapeDesc ShapeDesc::cylinder(float radius, float halfHeight) {
  ShapeDesc d;
  d.kind = Kind::Cylinder;
  d.cylinderRadius = radius;
  d.cylinderHalfHeight = halfHeight;
  return d;
}

ShapeDesc ShapeDesc::mesh(std::vector<SFVec3f> points, std::vector<std::uint32_t> triangles) {
  ShapeDesc d;
  d.kind = Kind::TriangleMesh;
  d.points = std::move(points);
  d.triangles = std::move(triangles);
  return d;
}

PhysicsBackend::~PhysicsBackend() = default;

void PhysicsBackend::destroyWorld(WorldHandle) {}

void PhysicsBackend::removeBody(WorldHandle, BodyHandle) {}

void PhysicsBackend::setGravity(WorldHandle, const SFVec3f &) {}

bool PhysicsBackend::rebuildBody(WorldHandle, BodyHandle, const ShapeDesc &,
                                 const MassProperties &, bool) {
  return false;
}

void PhysicsBackend::setBodyEnabled(WorldHandle, BodyHandle, bool) {}

void PhysicsBackend::setBodyActive(WorldHandle, BodyHandle, bool) {}

bool PhysicsBackend::isBodyActive(WorldHandle, BodyHandle) const { return true; }

void PhysicsBackend::setContactResponse(WorldHandle, float, float) {}

void PhysicsBackend::setContactSoftness(WorldHandle, const ContactSoftness &) {}

void PhysicsBackend::setContactSurface(WorldHandle, const ContactSurface &) {}

void PhysicsBackend::setBodyTransform(WorldHandle, BodyHandle, const SFVec3f &,
                                      const SFRotation &) {}

void PhysicsBackend::setKinematicTarget(WorldHandle world, BodyHandle body,
                                        const SFVec3f &pos, const SFRotation &ori, double) {
  setBodyTransform(world, body, pos, ori);
}

void PhysicsBackend::setBodyVelocity(WorldHandle, BodyHandle, const SFVec3f &, const SFVec3f &) {}

bool PhysicsBackend::getBodyDynamics(WorldHandle, BodyHandle, BodyDynamics &) const {
  return false;
}

void PhysicsBackend::applyImpulse(WorldHandle, BodyHandle, const SFVec3f &, const SFVec3f &) {}

bool PhysicsBackend::setBodyShape(WorldHandle, BodyHandle, const ShapeDesc &) {
  return false;
}

void PhysicsBackend::drainContacts(WorldHandle, std::vector<ContactPoint> &out) {
  out.clear();
}

void PhysicsBackend::setSolverSettings(WorldHandle, const SolverSettings &) {}

bool PhysicsBackend::updateConstraint(WorldHandle, ConstraintHandle, const ConstraintDesc &) {
  return false;
}

void PhysicsBackend::removeConstraint(WorldHandle, ConstraintHandle) {}

bool PhysicsBackend::replaceConstraint(WorldHandle, ConstraintHandle, const ConstraintDesc &) {
  return false;
}

} // namespace x3d::runtime
