#include "AvatarSweep.hpp"

#include "Aabb.hpp"
#include "CoordDisplacers.hpp"
#include "GeometryBounds.hpp"
#include "MeshBuilder.hpp"
#include "PickMesh.hpp"
#include "PickSystem.hpp"
#include "RenderItemMesh.hpp"
#include "Vec3.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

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
  // Allow for the rounding of a boundary already reached in float coordinates.
  // A resting query measures the radius it is given.
  const double reached = double(sweep.radius) + (resting ? 0.0 : avatarTolerance(ray.origin));
  if (distanceSquared <= std::max(reached * reached, radiusSquared * (1.0 + 2e-6))) {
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

template <class Test>
void testAboveStep(const std::optional<AvatarStepPlane> &step, const Triangle &triangle, const Test &test) {
  if (!step) {
    test(triangle);
    return;
  }
  const auto &plane = *step;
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
    test({clipped[0], clipped[i], clipped[i + 1]});
}

// A closed triangle shell covers the full solid angle around an interior
// point. Use signed angles so the outer shell and a cavity cancel there.
double solidAngle(const Triangle &triangle, const SFVec3f &center) {
  auto a = sub(triangle[0], center), b = sub(triangle[1], center), c = sub(triangle[2], center);
  if (cross(sub(b, a), sub(c, a)) == SFVec3f{}) return 0;
  const double la = std::sqrt(lengthSquared(a)), lb = std::sqrt(lengthSquared(b)),
               lc = std::sqrt(lengthSquared(c));
  if (!(la > 0 && lb > 0 && lc > 0 && std::isfinite(la + lb + lc))) return 0;
  a = {float(a.x / la), float(a.y / la), float(a.z / la)};
  b = {float(b.x / lb), float(b.y / lb), float(b.z / lb)};
  c = {float(c.x / lc), float(c.y / lc), float(c.z / lc)};
  return 2 * std::atan2(dot(a, cross(b, c)), 1.0 + dot(a, b) + dot(b, c) + dot(c, a));
}

template <class Visit>
std::optional<AvatarSurfaceHit> testSurfaces(const AvatarSweep &sweep, const Visit &visit) {
  if (!sweep.landing) {
    std::optional<AvatarSurfaceHit> best;
    visit([&](const Triangle &triangle) {
      testAboveStep(sweep.step, triangle, [&](const Triangle &piece) {
        testTriangle(sweep, piece, best);
      });
    });
    return best;
  }

  const auto &center = sweep.centerPath.origin;
  const auto &preferred = sweep.centerPath.direction;
  double winding = 0.0;
  double nearest = std::numeric_limits<double>::infinity();
  float alignment = -std::numeric_limits<float>::infinity();
  SFVec3f point{}, faceNormal{};
  visit([&](const Triangle &triangle) {
    winding += solidAngle(triangle, center);
    testAboveStep(sweep.step, triangle, [&](const Triangle &piece) {
      const auto normal = vec3::normalizeOrZero(cross(sub(piece[1], piece[0]), sub(piece[2], piece[0])));
      if (normal == SFVec3f{}) return;
      const auto candidate = closestPoint(center, piece, normal, dot(sub(center, piece[0]), normal));
      const auto delta = sub(candidate, center);
      const auto distance = lengthSquared(delta);
      const auto score = dot(delta, preferred);
      if (distance < nearest || (distance == nearest && score > alignment)) {
        nearest = distance;
        alignment = score;
        point = candidate;
        faceNormal = normal;
      }
    });
  });
  if (!std::isfinite(nearest)) return std::nullopt;
  const double turns = winding / (4.0 * std::numbers::pi);
  const double shells = std::round(turns);
  const bool inside = shells != 0 && std::abs(turns - shells) < 1e-4;
  const auto distance = static_cast<float>(std::sqrt(nearest));
  const float clearance = sweep.radius - (inside ? -distance : distance);
  // Leave points already at the surface clearance to the resting query.
  if (clearance <= 4 * std::numeric_limits<float>::epsilon() * std::max(1.0f, sweep.radius))
    return std::nullopt;
  const auto away = distance > 0 ? scale(sub(center, point), (inside ? -1.0f : 1.0f) / distance)
                                 : scale(faceNormal, dot(faceNormal, preferred) < 0 ? -1.0f : 1.0f);
  return AvatarSurfaceHit{add(point, scale(away, sweep.radius)), clearance};
}

// Pass on the world triangles of indices [first, last).
template <class Test>
void testMesh(const extract::MeshData &mesh, std::size_t first, std::size_t last, const Mat4 &world,
              const Test &test) {
  for (std::size_t i = first; i + 2 < last; i += 3) {
    const auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
    if (a >= mesh.positions.size() || b >= mesh.positions.size() || c >= mesh.positions.size()) continue;
    test({world.transformPoint(mesh.positions[a]), world.transformPoint(mesh.positions[b]),
          world.transformPoint(mesh.positions[c])});
  }
}

} // namespace

float avatarTolerance(const SFVec3f &position) {
  return 8.0f * std::numeric_limits<float>::epsilon() *
         std::max({1.0f, std::fabs(position.x), std::fabs(position.y), std::fabs(position.z)});
}

Aabb avatarReach(const AvatarSweep &sweep) {
  const auto &a = sweep.centerPath.origin;
  const auto b = sweep.centerPath.pointAt(sweep.travel);
  const float r = sweep.radius;
  return {{std::min(a.x, b.x) - r, std::min(a.y, b.y) - r, std::min(a.z, b.z) - r},
          {std::max(a.x, b.x) + r, std::max(a.y, b.y) + r, std::max(a.z, b.z) + r},
          false};
}

bool avatarMayReach(const AvatarSweep &sweep, const Aabb &bounds) {
  const Aabb reach = avatarReach(sweep);
  return !bounds.empty && reach.min.x <= bounds.max.x && reach.max.x >= bounds.min.x &&
         reach.min.y <= bounds.max.y && reach.max.y >= bounds.min.y &&
         reach.min.z <= bounds.max.z && reach.max.z >= bounds.min.z;
}

std::optional<AvatarSurfaceHit> sweepAvatar(const AvatarSweep &sweep,
                                            const extract::MeshData &mesh, const Mat4 &world) {
  if (mesh.topology != extract::Topology::Triangles) return std::nullopt;
  return testSurfaces(sweep, [&](const auto &test) {
    testMesh(mesh, 0, mesh.indices.size(), world, test);
  });
}

std::optional<AvatarSurfaceHit> sweepAvatar(const AvatarSweep &sweep, const PickMesh &mesh,
                                            const Mat4 &world) {
  // A landing needs every triangle: whether the point is inside depends on all.
  const auto inverse = world.tryInverse();
  if (sweep.landing || !inverse || mesh.data().topology != extract::Topology::Triangles)
    return sweepAvatar(sweep, mesh.data(), world);
  Aabb reach = avatarReach(sweep).transformed(*inverse);
  // The transforms round, relative to the coordinates on either side.
  float size = 0.0f;
  for (const auto axis : {&SFVec3f::x, &SFVec3f::y, &SFVec3f::z})
    size = std::max({size, std::fabs(reach.min.*axis), std::fabs(reach.max.*axis)});
  for (const auto axis : {&SFVec3f::x, &SFVec3f::y, &SFVec3f::z}) {
    reach.min.*axis -= 1e-4f * size;
    reach.max.*axis += 1e-4f * size;
  }
  if (reach.empty || !std::isfinite(size)) return sweepAvatar(sweep, mesh.data(), world);
  return testSurfaces(sweep, [&](const auto &test) {
    mesh.visitTouching(reach, [&](std::size_t first, std::size_t last) {
      testMesh(mesh.data(), first, last, world, test);
    });
  });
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
  return testSurfaces(sweep, [&](const auto &test) {
    for (const auto &face : faces) {
      test({corners[face[0]], corners[face[1]], corners[face[2]]});
      test({corners[face[0]], corners[face[2]], corners[face[3]]});
    }
  });
}

std::optional<AvatarSurfaceHit> PickSystem::sweepGeometry(const AvatarSweep &sweep,
                                                          const X3DNode &geometry,
                                                          const X3DNode *owner,
                                                          const Mat4 &world) const {
  // Measuring a large geometry costs far more than searching its boxes.
  if (const auto it = owner ? meshCache_.end() : meshCache_.find(&geometry);
      it != meshCache_.end() && !it->second->mesh.data().indices.empty())
    return sweepAvatar(sweep, it->second->mesh, world);

  const auto bounds = owner ? extract::displacedPointBounds(geometry, *owner, geoProjection())
                            : localGeometryBounds(&geometry, geoProjection(), fontMetrics_, fontShaper_);
  if (!bounds.empty && !avatarMayReach(sweep, bounds.transformed(world))) return std::nullopt;

  const auto type = geometry.nodeTypeName();
  if (type == "Box" || dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&geometry))
    return sweepAvatarBounds(sweep, bounds, world);

  const PickMesh &mesh = meshOf(geometry, owner);
  // Geometry that has no SDK surface representation collides as its bounds.
  // An empty trimmed surface has no contact.
  if (mesh.data().indices.empty() && type != "NurbsTrimmedSurface")
    return sweepAvatarBounds(sweep, bounds, world);
  return sweepAvatar(sweep, mesh, world);
}

} // namespace x3d::runtime
