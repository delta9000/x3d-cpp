// NodeKind.hpp — per-node-type classification bits, computed once per C++
// type and cached per thread, for hot paths (event writes, transform
// accumulation, extraction) that used to compare type-name strings or chain
// dynamic_casts on every call. namespace x3d::runtime.
#ifndef X3D_RUNTIME_NODE_KIND_HPP
#define X3D_RUNTIME_NODE_KIND_HPP

#include "x3d/nodes/X3DNode.hpp"

#include <cstdint>

namespace x3d::runtime {

enum NodeKindBits : std::uint32_t {
  /// Carries a TRS frame and joins the transform hierarchy (TransformSystem::isTransform).
  kKindTransform = 1u << 0,
  /// localMatrix variants (all also kKindTransform).
  kKindGeoLocation = 1u << 1,
  kKindGeoTransform = 1u << 2,
  kKindEspduTransform = 1u << 3,
  kKindCollidable = 1u << 4, // CollidableShape / CollidableOffset: no scale
  /// A write to it can change a tessellated pick mesh (geometry, geometric
  /// property, NURBS control curve, NurbsTextureCoordinate, Contour2D,
  /// GaussianSplats, volume data).
  kKindPickMeshSource = 1u << 5,
  kKindBillboard = 1u << 6,
  kKindSwitch = 1u << 7,
  kKindLayerSet = 1u << 8,
  kKindHAnimJoint = 1u << 9,
  /// ImageTexture, ImageTexture3D or MovieTexture (load outputs are not edits).
  kKindTextureLoad = 1u << 10,
  kKindGeoOrigin = 1u << 11,
  /// DirectionalLight, PointLight or SpotLight (LightSystem::lightType).
  kKindLight = 1u << 12,
  kKindLocalFog = 1u << 13,
  kKindRenderedTexture = 1u << 14,
  kKindFontLibrary = 1u << 15,
  kKindNurbsSet = 1u << 16,
  kKindLOD = 1u << 17,
  kKindGeoLOD = 1u << 18,
  kKindGeometry = 1u << 19,
  kKindGeometricProperty = 1u << 20,
};

/// Classification bits of `n`'s dynamic type; 0 for null. Each distinct C++
/// type is classified once per thread (the same rules the original string
/// and dynamic_cast checks applied), so a call costs one hash lookup.
std::uint32_t nodeKind(const x3d::nodes::X3DNode *n);

inline bool hasNodeKind(const x3d::nodes::X3DNode *n, std::uint32_t bits) {
  return (nodeKind(n) & bits) != 0;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NODE_KIND_HPP
