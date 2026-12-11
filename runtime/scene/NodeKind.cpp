// NodeKind.cpp — see NodeKind.hpp.
#include "NodeKind.hpp"

#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/Contour2D.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/FontLibrary.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/LayerSet.hpp"
#include "x3d/nodes/LocalFog.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/NurbsSet.hpp"
#include "x3d/nodes/NurbsTextureCoordinate.hpp"
#include "x3d/nodes/RenderedTexture.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DNurbsControlCurveNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <string>
#include <typeinfo>
#include <unordered_map>

namespace x3d::runtime {
namespace {

using x3d::nodes::X3DNode;

std::uint32_t classify(const X3DNode &n) {
  std::uint32_t k = 0;
  const std::string t = n.nodeTypeName();
  if (t == "Transform" || t == "HAnimHumanoid" || t == "HAnimJoint" || t == "HAnimSite" ||
      t == "CADPart" || t == "GeoLocation" || t == "GeoTransform" || t == "EspduTransform" ||
      t == "CollidableShape" || t == "CollidableOffset")
    k |= kKindTransform;
  if (t == "GeoLocation") k |= kKindGeoLocation;
  if (t == "GeoTransform") k |= kKindGeoTransform;
  if (t == "EspduTransform") k |= kKindEspduTransform;
  if (t == "CollidableShape" || t == "CollidableOffset") k |= kKindCollidable;
  if (dynamic_cast<const x3d::nodes::X3DGeometryNode *>(&n)) k |= kKindGeometry;
  if (dynamic_cast<const x3d::nodes::X3DGeometricPropertyNode *>(&n)) k |= kKindGeometricProperty;
  if ((k & (kKindGeometry | kKindGeometricProperty)) ||
      dynamic_cast<const x3d::nodes::X3DNurbsControlCurveNode *>(&n) ||
      dynamic_cast<const x3d::nodes::NurbsTextureCoordinate *>(&n) ||
      dynamic_cast<const x3d::nodes::Contour2D *>(&n) ||
      dynamic_cast<const x3d::nodes::GaussianSplats *>(&n) ||
      dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&n))
    k |= kKindPickMeshSource;
  if (dynamic_cast<const x3d::nodes::Billboard *>(&n)) k |= kKindBillboard;
  if (dynamic_cast<const x3d::nodes::Switch *>(&n)) k |= kKindSwitch;
  if (dynamic_cast<const x3d::nodes::LayerSet *>(&n)) k |= kKindLayerSet;
  if (dynamic_cast<const x3d::nodes::HAnimJoint *>(&n)) k |= kKindHAnimJoint;
  if (dynamic_cast<const x3d::nodes::ImageTexture *>(&n) ||
      dynamic_cast<const x3d::nodes::ImageTexture3D *>(&n) ||
      dynamic_cast<const x3d::nodes::MovieTexture *>(&n))
    k |= kKindTextureLoad;
  if (dynamic_cast<const x3d::nodes::GeoOrigin *>(&n)) k |= kKindGeoOrigin;
  if (t == "DirectionalLight" || t == "PointLight" || t == "SpotLight") k |= kKindLight;
  if (dynamic_cast<const x3d::nodes::LocalFog *>(&n)) k |= kKindLocalFog;
  if (dynamic_cast<const x3d::nodes::RenderedTexture *>(&n)) k |= kKindRenderedTexture;
  if (dynamic_cast<const x3d::nodes::FontLibrary *>(&n)) k |= kKindFontLibrary;
  if (dynamic_cast<const x3d::nodes::NurbsSet *>(&n)) k |= kKindNurbsSet;
  if (dynamic_cast<const x3d::nodes::LOD *>(&n)) k |= kKindLOD;
  if (dynamic_cast<const x3d::nodes::GeoLOD *>(&n)) k |= kKindGeoLOD;
  return k;
}

} // namespace

std::uint32_t nodeKind(const X3DNode *n) {
  if (!n) return 0;
  // Keyed by the dynamic type's type_info. Thread-local: independent worlds on
  // different owner threads never share the table, so no locking is needed.
  // The table holds one entry per node class ever seen on the thread.
  thread_local std::unordered_map<const std::type_info *, std::uint32_t> cache;
  thread_local const std::type_info *lastType = nullptr;
  thread_local std::uint32_t lastKind = 0;
  const std::type_info *type = &typeid(*n);
  if (type == lastType) return lastKind;
  auto it = cache.find(type);
  if (it == cache.end()) it = cache.emplace(type, classify(*n)).first;
  lastType = type;
  lastKind = it->second;
  return lastKind;
}

} // namespace x3d::runtime
