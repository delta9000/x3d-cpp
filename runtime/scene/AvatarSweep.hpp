#ifndef X3D_RUNTIME_AVATAR_SWEEP_HPP
#define X3D_RUNTIME_AVATAR_SWEEP_HPP

#include "Ray.hpp"

#include <optional>

namespace x3d::runtime {
struct Aabb;
struct Mat4;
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
};

struct AvatarSurfaceHit {
  SFVec3f point;
  float distance; ///< Travel at impact, or surface separation for a resting query.
};

bool avatarMayReach(const AvatarSweep &sweep, const Aabb &worldBounds);
std::optional<AvatarSurfaceHit> sweepAvatar(const AvatarSweep &sweep,
                                            const extract::MeshData &mesh, const Mat4 &world);
std::optional<AvatarSurfaceHit> sweepAvatarBounds(const AvatarSweep &sweep,
                                                  const Aabb &bounds, const Mat4 &world);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_AVATAR_SWEEP_HPP
