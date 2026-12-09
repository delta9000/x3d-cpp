#include "AvatarSweep.hpp"

#include "Aabb.hpp"
#include "PickSystem.hpp"
#include "RenderItem.hpp"
#include "Vec3.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace x3d::runtime {
namespace {

using vec3::add;
using vec3::cross;
using vec3::dot;
using vec3::scale;
using vec3::sub;
using Triangle = std::array<SFVec3f, 3>;

double lengthSquared(const SFVec3f &v) {
  return double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z;
}

bool insideFace(const SFVec3f &point, const Triangle &triangle, const SFVec3f &normal) {
  for (std::size_t i = 0; i < triangle.size(); ++i) {
    const auto edge = sub(triangle[(i + 1) % triangle.size()], triangle[i]);
    if (dot(cross(edge, sub(point, triangle[i])), normal) < 0.0f) return false;
  }
  return true;
}

SFVec3f closestPoint(const SFVec3f &center, const Triangle &triangle,
                     const SFVec3f &normal, float height) {
  const auto onPlane = sub(center, scale(normal, height));
  if (insideFace(onPlane, triangle, normal)) return onPlane;
  auto closest = triangle.front();
  double nearest = lengthSquared(sub(center, closest));
  for (std::size_t i = 0; i < triangle.size(); ++i) {
    const auto &a = triangle[i];
    const auto edge = sub(triangle[(i + 1) % triangle.size()], a);
    const float edgeSquared = dot(edge, edge);
    if (!(edgeSquared > 0.0f)) continue;
    const auto t = std::clamp(dot(sub(center, a), edge) / edgeSquared, 0.0f, 1.0f);
    const auto point = add(a, scale(edge, t));
    const double distance = lengthSquared(sub(center, point));
    if (distance < nearest) {
      closest = point;
      nearest = distance;
    }
  }
  return closest;
}

// First entry into a sphere or infinite cylinder, expressed in the ray's
// coordinates. For the cylinder, origin and direction are projected off its axis.
std::optional<float> roundedEntry(const SFVec3f &origin, const SFVec3f &direction,
                                  double radiusSquared) {
  const double a = lengthSquared(direction);
  const double b = double(origin.x) * direction.x + double(origin.y) * direction.y +
                   double(origin.z) * direction.z;
  const double c = lengthSquared(origin) - radiusSquared;
  const double discriminant = b * b - a * c;
  if (!(a > 0 && b < 0 && c >= 0 && discriminant >= 0)) return std::nullopt;
  return static_cast<float>(c / (-b + std::sqrt(discriminant)));
}

void testTriangle(const AvatarSweep &sweep, const Triangle &triangle,
                  std::optional<AvatarSurfaceHit> &best) {
  const auto normal = vec3::normalizeOrZero(cross(sub(triangle[1], triangle[0]),
                                                  sub(triangle[2], triangle[0])));
  if (normal == SFVec3f{}) return;
  const auto &ray = sweep.centerPath;
  const float height = dot(sub(ray.origin, triangle[0]), normal);
  const double radiusSquared = double(sweep.radius) * sweep.radius;
  const auto initial = closestPoint(ray.origin, triangle, normal, height);
  const auto separation = sub(ray.origin, initial);
  const double distanceSquared = lengthSquared(separation);
  const bool resting = sweep.travel == 0.0f;
  // Leave a small tolerance at a boundary already reached in float coordinates.
  if (distanceSquared <= radiusSquared * (1.0 + 2e-6)) {
    const float distance = resting ? static_cast<float>(std::sqrt(distanceSquared)) : 0.0f;
    // A move away from a touching surface must remain available. The triangle
    // dilated by a sphere is convex, so this ray does not enter it again.
    if ((resting || dot(separation, ray.direction) < 0.0f) &&
        (!best || distance < best->distance))
      best = AvatarSurfaceHit{initial, distance};
    return;
  }
  if (resting) return;

  const auto withinTravel = [&](float t) {
    return t >= 0.0f && t <= sweep.travel && (!best || t < best->distance);
  };
  const float slope = dot(ray.direction, normal);
  if (slope != 0.0f) {
    const float side = std::copysign(sweep.radius, -slope);
    const float t = (side - height) / slope;
    if (withinTravel(t)) {
      const auto point = sub(ray.pointAt(t), scale(normal, side));
      if (insideFace(point, triangle, normal)) best = AvatarSurfaceHit{point, t};
    }
  }
  for (std::size_t i = 0; i < triangle.size(); ++i) {
    const auto &a = triangle[i];
    const auto fromVertex = sub(ray.origin, a);
    if (const auto t = roundedEntry(fromVertex, ray.direction, radiusSquared);
        t && withinTravel(*t))
      best = AvatarSurfaceHit{a, *t};

    const auto edge = sub(triangle[(i + 1) % triangle.size()], a);
    const float edgeLength = vec3::length(edge);
    if (!(edgeLength > 0.0f)) continue;
    const auto axis = scale(edge, 1.0f / edgeLength);
    const float along = dot(fromVertex, axis);
    const float alongVelocity = dot(ray.direction, axis);
    const auto across = sub(fromVertex, scale(axis, along));
    const auto acrossVelocity = sub(ray.direction, scale(axis, alongVelocity));
    const auto t = roundedEntry(across, acrossVelocity, radiusSquared);
    if (!t || !withinTravel(*t)) continue;
    const float edgePosition = along + *t * alongVelocity;
    if (edgePosition >= 0.0f && edgePosition <= edgeLength)
      best = AvatarSurfaceHit{add(a, scale(axis, edgePosition)), *t};
  }
}

void testSurface(const AvatarSweep &sweep, const Triangle &triangle,
                 std::optional<AvatarSurfaceHit> &best) {
  if (!sweep.step) {
    testTriangle(sweep, triangle, best);
    return;
  }
  const auto &plane = *sweep.step;
  std::array<SFVec3f, 4> clipped;
  std::size_t count = 0;
  auto previous = triangle.back();
  float previousHeight = dot(previous, plane.up) - plane.height;
  for (const auto &vertex : triangle) {
    const float height = dot(vertex, plane.up) - plane.height;
    if ((previousHeight > 0.0f) != (height > 0.0f)) {
      const float t = previousHeight / (previousHeight - height);
      clipped[count++] = add(previous, scale(sub(vertex, previous), t));
    }
    if (height > 0.0f) clipped[count++] = vertex;
    previous = vertex;
    previousHeight = height;
  }
  for (std::size_t i = 1; i + 1 < count; ++i)
    testTriangle(sweep, {clipped[0], clipped[i], clipped[i + 1]}, best);
}

} // namespace

bool avatarMayReach(const AvatarSweep &sweep, const Aabb &bounds) {
  if (bounds.empty) return false;
  const auto &a = sweep.centerPath.origin;
  const auto b = sweep.centerPath.pointAt(sweep.travel);
  const float r = sweep.radius;
  return std::min(a.x, b.x) - r <= bounds.max.x && std::max(a.x, b.x) + r >= bounds.min.x &&
         std::min(a.y, b.y) - r <= bounds.max.y && std::max(a.y, b.y) + r >= bounds.min.y &&
         std::min(a.z, b.z) - r <= bounds.max.z && std::max(a.z, b.z) + r >= bounds.min.z;
}

std::optional<AvatarSurfaceHit> sweepAvatar(const AvatarSweep &sweep,
                                            const extract::MeshData &mesh, const Mat4 &world) {
  if (mesh.topology != extract::Topology::Triangles) return std::nullopt;
  std::optional<AvatarSurfaceHit> best;
  for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    const auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
    if (a >= mesh.positions.size() || b >= mesh.positions.size() || c >= mesh.positions.size()) continue;
    testSurface(sweep, {world.transformPoint(mesh.positions[a]), world.transformPoint(mesh.positions[b]),
                        world.transformPoint(mesh.positions[c])}, best);
  }
  return best;
}

std::optional<AvatarSurfaceHit> sweepAvatarBounds(const AvatarSweep &sweep,
                                                  const Aabb &bounds, const Mat4 &world) {
  if (bounds.empty) return std::nullopt;
  std::array<SFVec3f, 8> corners;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    corners[i] = world.transformPoint({(i & 1) ? bounds.max.x : bounds.min.x,
                                       (i & 2) ? bounds.max.y : bounds.min.y,
                                       (i & 4) ? bounds.max.z : bounds.min.z});
  }
  constexpr std::array<std::array<int, 4>, 6> faces{{
      {0, 2, 3, 1}, {4, 5, 7, 6}, {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}}};
  std::optional<AvatarSurfaceHit> best;
  for (const auto &face : faces) {
    testSurface(sweep, {corners[face[0]], corners[face[1]], corners[face[2]]}, best);
    testSurface(sweep, {corners[face[0]], corners[face[2]], corners[face[3]]}, best);
  }
  return best;
}

std::optional<AvatarSurfaceHit> PickSystem::sweepGeometry(const AvatarSweep &sweep,
                                                          const X3DNode &geometry,
                                                          const Mat4 &world) const {
  const auto bounds = localGeometryBounds(&geometry, geoProjection());
  if (!bounds.empty && !avatarMayReach(sweep, bounds.transformed(world))) return std::nullopt;

  const auto type = geometry.nodeTypeName();
  if (type == "Box" || dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&geometry))
    return sweepAvatarBounds(sweep, bounds, world);

  auto &mesh = meshCache_[&geometry];
  if (!mesh) {
    extract::MeshBuildOptions options;
    options.nurbsWeightMode = nurbsWeightMode_;
    mesh = std::make_shared<const extract::MeshData>(
        extract::buildLocalMesh(&geometry, geoProjection(), options));
  }
  // Use the same bounds fallback as the old ray query for geometry that has
  // no SDK surface representation. An empty trimmed surface has no contact.
  if (mesh->indices.empty() && type != "NurbsTrimmedSurface")
    return sweepAvatarBounds(sweep, bounds, world);
  return sweepAvatar(sweep, *mesh, world);
}

} // namespace x3d::runtime
