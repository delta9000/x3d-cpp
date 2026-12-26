// NodeKind.hpp — per-node-type classification bits, computed once per C++
// type and cached per thread, for hot paths (event writes, transform
// accumulation, extraction) that used to compare type-name strings or chain
// dynamic_casts on every call. namespace x3d::runtime.
#ifndef X3D_RUNTIME_NODE_KIND_HPP
#define X3D_RUNTIME_NODE_KIND_HPP

#include "x3d/nodes/X3DNode.hpp"

#include <cstdint>

namespace x3d::runtime {

enum NodeKindBits : std::uint64_t {
  /// Carries a TRS frame and joins the transform hierarchy (TransformSystem::isTransform).
  kKindTransform = 1ull << 0,
  /// localMatrix variants (all also kKindTransform).
  kKindGeoLocation = 1ull << 1,
  kKindGeoTransform = 1ull << 2,
  kKindEspduTransform = 1ull << 3,
  kKindCollidable = 1ull << 4, // CollidableShape / CollidableOffset: no scale
  /// A write to it can change a tessellated pick mesh (geometry, geometric
  /// property, NURBS control curve, NurbsTextureCoordinate, Contour2D, font style,
  /// GaussianSplats, volume data).
  kKindPickMeshSource = 1ull << 5,
  kKindBillboard = 1ull << 6,
  kKindSwitch = 1ull << 7,
  kKindLayerSet = 1ull << 8,
  kKindHAnimJoint = 1ull << 9,
  /// ImageTexture, ImageTexture3D or MovieTexture (load outputs are not edits).
  kKindTextureLoad = 1ull << 10,
  kKindGeoOrigin = 1ull << 11,
  /// DirectionalLight, PointLight or SpotLight (LightSystem::lightType).
  kKindLight = 1ull << 12,
  kKindLocalFog = 1ull << 13,
  kKindRenderedTexture = 1ull << 14,
  kKindFontLibrary = 1ull << 15,
  kKindNurbsSet = 1ull << 16,
  kKindLOD = 1ull << 17,
  kKindGeoLOD = 1ull << 18,
  kKindGeometry = 1ull << 19,
  kKindGeometricProperty = 1ull << 20,
  kKindTimeSensor = 1ull << 21,
  kKindTimeDependent = 1ull << 22,
  kKindMediaTime = 1ull << 23,
  kKindSoundTime = 1ull << 24,
  kKindInterpolator = 1ull << 25,
  kKindFollower = 1ull << 26,
  kKindEventUtility = 1ull << 27,
  kKindKeyDeviceSensor = 1ull << 28,
  kKindPickSensor = 1ull << 29,
  kKindLoadSensor = 1ull << 30,
  kKindShaderAttachment = 1ull << 31,
  kKindGeneratedCubeMap = 1ull << 32,
  kKindTextureProjector = 1ull << 33,
  kKindText = 1ull << 34,
  kKindParticleSystem = 1ull << 35,
  kKindDis = 1ull << 36,
  kKindInline = 1ull << 37,
  kKindTouchSensor = 1ull << 38,
  kKindAnchor = 1ull << 39,
  kKindUrlObject = 1ull << 40,
  kKindHAnimMotion = 1ull << 41,
  kKindHAnimHumanoid = 1ull << 42,
  kKindBindable = 1ull << 43,
  kKindStaticGroup = 1ull << 44,
  /// Has a node field that sceneEdge() classifies by node type.
  kKindSpecialEdges = 1ull << 45,
  kKindEnvironmentLight = 1ull << 46,
  /// A write to it can move a §36 layout frame (LayoutFrames.hpp), apart from
  /// transforms: a layout, viewport or Layer, or the axis of a Billboard.
  kKindLayoutFrameSource = 1ull << 47,
  /// Appearance, LineProperties, PointProperties: how wide lines and points are.
  kKindDrawnWidth = 1ull << 48,
  /// HAnimSegment and HAnimSite: its displacers can offset the points of its coord.
  kKindDisplacerOwner = 1ull << 49,
};

/// Classification bits of `n`'s dynamic type; 0 for null. Each distinct C++
/// type is classified once per thread using the original name and RTTI checks.
std::uint64_t nodeKind(const x3d::nodes::X3DNode *n);

inline bool hasNodeKind(const x3d::nodes::X3DNode *n, std::uint64_t bits) {
  return (nodeKind(n) & bits) != 0;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NODE_KIND_HPP
