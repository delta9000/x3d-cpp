// Reference CPU evaluator of X3D §41 volume rendering over a VolumeDesc.
#ifndef X3D_RUNTIME_EXTRACT_VOLUME_TRACE_HPP
#define X3D_RUNTIME_EXTRACT_VOLUME_TRACE_HPP

#include "Mat4.hpp"
#include "RenderItem.hpp"
#include "Texture3D.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <optional>
#include <vector>

namespace x3d::runtime::extract {

struct VolumeDesc;
struct VolumeStyle;

/// A VolumeDesc with every texture decoded. `textures[i]` is the volume of
/// VolumeDesc::textures[i] (nullopt while it is not decoded).
struct PreparedVolume {
  const VolumeDesc *desc = nullptr;
  std::vector<std::optional<Volume3D>> textures;
  const Volume3D *texture(int i) const;
  /// Normal and gradient sources require RGB (§41.2.2.2.2).
  const Volume3D *vectorTexture(int i) const;
  /// Whether the voxels are decoded (nothing is drawn until they are).
  bool ready() const;
};

/// Decode each texture once. The descriptor must outlive the prepared volume.
PreparedVolume prepareVolume(const VolumeDesc &desc);

struct VolumeTraceOptions {
  /// Sample spacing as a multiple of the smallest voxel spacing.
  float stepScale = 1.0f;
  /// The volume's local-to-world frame (light falloff is evaluated in world).
  Mat4 world = Mat4::identity();
  /// The lights that reach the volume (RenderItem::lights resolved).
  std::vector<LightDesc> lights;
  /// The fog of the volume (its LocalFog, else the bound Fog) and the viewer's
  /// world position. ShadedVolumeStyle mixes it into its lit colour (§41.4.10).
  FogDesc fog;
  x3d::core::SFVec3f eye{0, 0, 0};
};

/// (s, t, r) of the volume-local point `p`.
x3d::core::SFVec3f volumeTexCoord(const VolumeDesc &d, const x3d::core::SFVec3f &p);

/// Cast the volume-local ray `origin + t * direction` (t in [0, tMax]) through
/// the volume and return its composited colour with straight alpha. Nothing
/// is drawn (alpha 0) until the voxels are decoded and the volume style is enabled.
x3d::core::SFColorRGBA traceVolume(const PreparedVolume &volume,
                                   const x3d::core::SFVec3f &origin,
                                   const x3d::core::SFVec3f &direction,
                                   const VolumeTraceOptions &options = {},
                                   float tMax = 1e30f);

namespace detail_volume_trace {

using x3d::core::SFColorRGBA;
using x3d::core::SFVec3f;

struct Rgba;

// Reuse voxel spacing and the inverse light transform across rays.
class Tracer {
public:
  Tracer(const PreparedVolume &p, const VolumeTraceOptions &o);
  SFColorRGBA trace(const SFVec3f &origin, const SFVec3f &direction, float tMax);
  bool rayBox(const SFVec3f &o, const SFVec3f &dir, float &t0, float &t1) const;

private:
  struct Point;
  struct Projected;

  Point at(float t) const;
  float scalar(const SFVec3f &stp) const;
  SFVec3f gradient(const SFVec3f &stp) const;
  SFVec3f normal(const VolumeStyle &s, const Point &pt) const;
  SFVec3f toLight(const LightDesc &L, const SFVec3f &p) const;
  float lightDistance(const LightDesc &L, const SFVec3f &p) const;
  void opacityMap(const VolumeStyle &s, const Rgba &voxel, Rgba &c) const;
  float shadowTransmittance(const LightDesc &L, const SFVec3f &p) const;
  /// `own`: no style has been applied yet, so `c` is the volume's own voxel.
  void apply(const VolumeStyle &s, const Point &pt, Rgba &c, bool &own) const;
  int segmentAt(const SFVec3f &stp) const;
  void projectSample(const VolumeStyle &s, Projected &pr, const Rgba &voxel) const;
  static Rgba projectResult(const VolumeStyle &s, const Projected &pr);
  SFColorRGBA project(const VolumeStyle &s, float t0, float t1, int segment) const;
  SFColorRGBA composite(float t0, float t1);
  SFColorRGBA isoSurfaces(float t0, float t1);

  const PreparedVolume &p_;
  const VolumeDesc &d_;
  const VolumeTraceOptions &opt_;
  const Volume3D *voxels_;
  SFVec3f spacing_{1, 1, 1};
  float refStep_ = 1, step_ = 1;
  Mat4 inverse_ = Mat4::identity();
  SFVec3f origin_{0, 0, 0}, dir_{0, 0, -1}, view_{0, 0, 1};
  const VolumeStyle *density_ = nullptr;
};

} // namespace detail_volume_trace

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_VOLUME_TRACE_HPP
