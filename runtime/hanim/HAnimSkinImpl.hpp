// Skin deformation shared by the CPU skinner and mesh extraction.
#ifndef X3D_RUNTIME_HANIM_SKIN_IMPL_HPP
#define X3D_RUNTIME_HANIM_SKIN_IMPL_HPP

#include <cstdint>
#include <vector>

namespace x3d::core {
struct SFVec3f;
}

namespace x3d::nodes {
class X3DNode;
}

namespace x3d::runtime {
struct Mat4;
}

namespace x3d::runtime::hanim {

struct SkinBinding;
struct SkinPose;

namespace detail {

using core::SFVec3f;

/// Whether a skin geometry's normals are the humanoid's: its normal field holds
/// the skinNormal node, or the humanoid has none. A geometry with another Normal
/// keeps its own vectors.
bool usesSkinNormal(const nodes::X3DNode &humanoid, const nodes::X3DNode &geometry);

/// The inverse transpose, whose upper 3x3 carries normals.
Mat4 inverseTranspose(const Mat4 &m);

// Normals, when requested, start with one bind normal per source coordinate.
void deformSources(const SkinBinding &b, const SkinPose &pose, std::vector<SFVec3f> &positions,
                   std::vector<SFVec3f> *normals);

/// Skin one bind-pose direction with the influences of a source coordinate.
/// Normals take the inverse transposes of the palette. Tangents lie in the
/// surface and take the palette itself.
SFVec3f deformDirectionWithCoordinate(const SkinBinding &b, const std::vector<Mat4> &matrices,
                                      std::uint32_t coordinate, SFVec3f bind);

} // namespace detail
} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_SKIN_IMPL_HPP
