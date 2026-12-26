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
#include "x3d/nodes/X3DFontStyleNode.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DNurbsControlCurveNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include "x3d/nodes/Anchor.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/BooleanFilter.hpp"
#include "x3d/nodes/BooleanToggle.hpp"
#include "x3d/nodes/BooleanTrigger.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/DISEntityManager.hpp"
#include "x3d/nodes/EaseInEaseOut.hpp"
#include "x3d/nodes/EspduTransform.hpp"
#include "x3d/nodes/GeneratedCubeMapTexture.hpp"
#include "x3d/nodes/GeoTouchSensor.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"
#include "x3d/nodes/IntegerTrigger.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/LoadSensor.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/nodes/NurbsOrientationInterpolator.hpp"
#include "x3d/nodes/NurbsPositionInterpolator.hpp"
#include "x3d/nodes/NurbsSurfaceInterpolator.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/ReceiverPdu.hpp"
#include "x3d/nodes/ShaderPart.hpp"
#include "x3d/nodes/ShaderProgram.hpp"
#include "x3d/nodes/SignalPdu.hpp"
#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/TimeTrigger.hpp"
#include "x3d/nodes/TouchSensor.hpp"
#include "x3d/nodes/TransmitterPdu.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DFollowerNode.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include "x3d/nodes/X3DKeyDeviceSensorNode.hpp"
#include "x3d/nodes/X3DLayerNode.hpp"
#include "x3d/nodes/X3DPickSensorNode.hpp"
#include "x3d/nodes/X3DSequencerNode.hpp"
#include "x3d/nodes/X3DShaderNode.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include "x3d/nodes/X3DViewportNode.hpp"

#include <array>
#include <string>
#include <typeinfo>
#include <unordered_map>

namespace x3d::runtime {
namespace {

using x3d::nodes::X3DNode;

struct KindEntry {
  const std::type_info *type = nullptr;
  std::uint64_t kind = 0;
};

std::uint64_t classify(const X3DNode &n) {
  std::uint64_t k = 0;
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
      dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(&n) ||
      dynamic_cast<const x3d::nodes::X3DFontStyleNode *>(&n) || // sizes Text
      dynamic_cast<const x3d::nodes::GeoOrigin *>(&n)) // places GeoCoordinate points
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
  if ((k & kKindBillboard) || t == "Layout" || t == "LayoutGroup" || t == "ScreenGroup" ||
      dynamic_cast<const x3d::nodes::X3DLayerNode *>(&n) ||
      dynamic_cast<const x3d::nodes::X3DViewportNode *>(&n))
    k |= kKindLayoutFrameSource;
  if (t == "HAnimSegment" || t == "HAnimSite") k |= kKindDisplacerOwner;
  if (t == "Appearance" || t == "LineProperties" || t == "PointProperties") k |= kKindDrawnWidth;
  if (t == "DirectionalLight" || t == "PointLight" || t == "SpotLight") k |= kKindLight;
  if (t == "EnvironmentLight") k |= kKindEnvironmentLight;
  if (dynamic_cast<const x3d::nodes::LocalFog *>(&n)) k |= kKindLocalFog;
  if (dynamic_cast<const x3d::nodes::RenderedTexture *>(&n)) k |= kKindRenderedTexture;
  if (dynamic_cast<const x3d::nodes::FontLibrary *>(&n)) k |= kKindFontLibrary;
  if (dynamic_cast<const x3d::nodes::NurbsSet *>(&n)) k |= kKindNurbsSet;
  if (dynamic_cast<const x3d::nodes::LOD *>(&n)) k |= kKindLOD;
  if (dynamic_cast<const x3d::nodes::GeoLOD *>(&n)) k |= kKindGeoLOD;
  if (dynamic_cast<const x3d::nodes::TimeSensor *>(&n)) k |= kKindTimeSensor;
  if (dynamic_cast<const x3d::nodes::X3DTimeDependentNode *>(&n)) k |= kKindTimeDependent;
  if (dynamic_cast<const x3d::nodes::AudioClip *>(&n) ||
      dynamic_cast<const x3d::nodes::MovieTexture *>(&n) ||
      dynamic_cast<const x3d::nodes::BufferAudioSource *>(&n))
    k |= kKindMediaTime;
  if (dynamic_cast<const x3d::nodes::OscillatorSource *>(&n) ||
      dynamic_cast<const x3d::nodes::StreamAudioSource *>(&n) ||
      dynamic_cast<const x3d::nodes::MicrophoneSource *>(&n) ||
      dynamic_cast<const x3d::nodes::ListenerPointSource *>(&n) ||
      dynamic_cast<const x3d::nodes::X3DSoundProcessingNode *>(&n))
    k |= kKindSoundTime;
  if (dynamic_cast<const x3d::nodes::X3DInterpolatorNode *>(&n) ||
      dynamic_cast<const x3d::nodes::EaseInEaseOut *>(&n) ||
      dynamic_cast<const x3d::nodes::NurbsPositionInterpolator *>(&n) ||
      dynamic_cast<const x3d::nodes::NurbsOrientationInterpolator *>(&n) ||
      dynamic_cast<const x3d::nodes::NurbsSurfaceInterpolator *>(&n))
    k |= kKindInterpolator;
  if (dynamic_cast<const x3d::nodes::X3DFollowerNode *>(&n)) k |= kKindFollower;
  if (dynamic_cast<const x3d::nodes::BooleanTrigger *>(&n) ||
      dynamic_cast<const x3d::nodes::IntegerTrigger *>(&n) ||
      dynamic_cast<const x3d::nodes::TimeTrigger *>(&n) ||
      dynamic_cast<const x3d::nodes::BooleanFilter *>(&n) ||
      dynamic_cast<const x3d::nodes::BooleanToggle *>(&n) ||
      dynamic_cast<const x3d::nodes::X3DSequencerNode *>(&n))
    k |= kKindEventUtility;
  if (dynamic_cast<const x3d::nodes::X3DKeyDeviceSensorNode *>(&n)) k |= kKindKeyDeviceSensor;
  if (dynamic_cast<const x3d::nodes::X3DPickSensorNode *>(&n)) k |= kKindPickSensor;
  if (dynamic_cast<const x3d::nodes::LoadSensor *>(&n)) k |= kKindLoadSensor;
  if (dynamic_cast<const x3d::nodes::Appearance *>(&n) ||
      dynamic_cast<const x3d::nodes::X3DShaderNode *>(&n) ||
      dynamic_cast<const x3d::nodes::ShaderPart *>(&n) ||
      dynamic_cast<const x3d::nodes::ShaderProgram *>(&n))
    k |= kKindShaderAttachment;
  if (dynamic_cast<const x3d::nodes::GeneratedCubeMapTexture *>(&n)) k |= kKindGeneratedCubeMap;
  if (dynamic_cast<const x3d::nodes::X3DTextureProjectorNode *>(&n)) k |= kKindTextureProjector;
  if (dynamic_cast<const x3d::nodes::Text *>(&n)) k |= kKindText;
  if (dynamic_cast<const x3d::nodes::ParticleSystem *>(&n)) k |= kKindParticleSystem;
  if (dynamic_cast<const x3d::nodes::EspduTransform *>(&n) ||
      dynamic_cast<const x3d::nodes::ReceiverPdu *>(&n) ||
      dynamic_cast<const x3d::nodes::SignalPdu *>(&n) ||
      dynamic_cast<const x3d::nodes::TransmitterPdu *>(&n) ||
      dynamic_cast<const x3d::nodes::DISEntityManager *>(&n))
    k |= kKindDis;
  if (dynamic_cast<const x3d::nodes::Inline *>(&n) ||
      dynamic_cast<const x3d::nodes::InlineGeometry *>(&n))
    k |= kKindInline;
  if (dynamic_cast<const x3d::nodes::TouchSensor *>(&n) ||
      dynamic_cast<const x3d::nodes::GeoTouchSensor *>(&n))
    k |= kKindTouchSensor;
  if (dynamic_cast<const x3d::nodes::Anchor *>(&n)) k |= kKindAnchor;
  if (dynamic_cast<const x3d::nodes::X3DUrlObject *>(&n)) k |= kKindUrlObject;
  if (dynamic_cast<const x3d::nodes::HAnimMotion *>(&n)) k |= kKindHAnimMotion;
  if (dynamic_cast<const x3d::nodes::HAnimHumanoid *>(&n)) k |= kKindHAnimHumanoid;
  if (dynamic_cast<const x3d::nodes::X3DBindableNode *>(&n)) k |= kKindBindable;
  if (dynamic_cast<const x3d::nodes::StaticGroup *>(&n)) k |= kKindStaticGroup;
  if ((k & (kKindGeoLOD | kKindHAnimHumanoid | kKindRenderedTexture | kKindPickSensor | kKindLoadSensor)) ||
      t == "TransformSensor" || t == "Collision" || t == "CollisionSensor" || t == "MetadataSet" ||
      t == "GeoMetadata" || t == "RigidBodyCollection" || t == "CollisionCollection")
    k |= kKindSpecialEdges;
  return k;
}

} // namespace

std::uint64_t nodeKind(const X3DNode *n) {
  if (!n) return 0;
  // A small table keeps repeated sequences of types off the hash lookup path.
  // The full cache handles collisions and classifies each type once per thread.
  thread_local std::array<KindEntry, 64> recent{};
  const std::type_info *type = &typeid(*n);
  const auto index = (reinterpret_cast<std::uintptr_t>(type) >> 3) % recent.size();
  auto &entry = recent[index];
  if (entry.type == type) return entry.kind;
  thread_local std::unordered_map<const std::type_info *, std::uint64_t> cache;
  auto it = cache.find(type);
  if (it == cache.end()) it = cache.emplace(type, classify(*n)).first;
  entry = {type, it->second};
  return entry.kind;
}

} // namespace x3d::runtime
