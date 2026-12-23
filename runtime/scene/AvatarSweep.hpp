#ifndef X3D_RUNTIME_AVATAR_SWEEP_HPP
#define X3D_RUNTIME_AVATAR_SWEEP_HPP

#include "Ray.hpp"

#include <optional>

namespace x3d::runtime {
struct Aabb;
struct Mat4;
class PickMesh;
namespace extract { struct MeshData; }

/// The lower body in WALK ignores surfaces at or below its climbable step.
struct AvatarStepPlane {
  SFVec3f up;
  float height;
};

struct AvatarSweep {
  Ray centerPath; ///< World origin and unit direction.
  float travel;
  float radius;
  std::optional<AvatarStepPlane> step;
  /// Endpoint query. The ray origin is the destination and its direction is
  /// the preferred escape direction for equally near surfaces.
  bool landing = false;
};

struct AvatarSurfaceHit {
  SFVec3f point; ///< Surface contact, or the corrected center for a landing.
  float distance; ///< Travel at impact, surface separation at rest, or landing correction length.
};

/// Rounding room around a position in world coordinates: an avatar this close to
/// its radius touches the surface. Navigation stops twice as far out, so that
/// the stopped position never rounds onto or through it.
float avatarTolerance(const SFVec3f &position);

/// The world box the avatar covers on its way.
Aabb avatarReach(const AvatarSweep &sweep);
bool avatarMayReach(const AvatarSweep &sweep, const Aabb &worldBounds);
std::optional<AvatarSurfaceHit> sweepAvatar(const AvatarSweep &sweep,
                                            const extract::MeshData &mesh, const Mat4 &world);
/// The same, testing only the triangles near the avatar's way.
std::optional<AvatarSurfaceHit> sweepAvatar(const AvatarSweep &sweep, const PickMesh &mesh,
                                            const Mat4 &world);
std::optional<AvatarSurfaceHit> sweepAvatarBounds(const AvatarSweep &sweep,
                                                  const Aabb &bounds, const Mat4 &world);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_AVATAR_SWEEP_HPP
