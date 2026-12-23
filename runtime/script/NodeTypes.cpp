#include "NodeTypes.hpp"

#include "X3DScene.hpp"
#include "ProtoNameMaps.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/X3DAppearanceChildNode.hpp"
#include "x3d/nodes/X3DAppearanceNode.hpp"
#include "x3d/nodes/X3DBackgroundNode.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChaserNode.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include "x3d/nodes/X3DColorNode.hpp"
#include "x3d/nodes/X3DComposableVolumeRenderStyleNode.hpp"
#include "x3d/nodes/X3DComposedGeometryNode.hpp"
#include "x3d/nodes/X3DCoordinateNode.hpp"
#include "x3d/nodes/X3DDamperNode.hpp"
#include "x3d/nodes/X3DDragSensorNode.hpp"
#include "x3d/nodes/X3DEnvironmentTextureNode.hpp"
#include "x3d/nodes/X3DEnvironmentalSensorNode.hpp"
#include "x3d/nodes/X3DFogObject.hpp"
#include "x3d/nodes/X3DFollowerNode.hpp"
#include "x3d/nodes/X3DFontStyleNode.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DInfoNode.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include "x3d/nodes/X3DKeyDeviceSensorNode.hpp"
#include "x3d/nodes/X3DLayerNode.hpp"
#include "x3d/nodes/X3DLayoutNode.hpp"
#include "x3d/nodes/X3DLightNode.hpp"
#include "x3d/nodes/X3DMaterialNode.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DNBodyCollidableNode.hpp"
#include "x3d/nodes/X3DNBodyCollisionSpaceNode.hpp"
#include "x3d/nodes/X3DNetworkSensorNode.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNormalNode.hpp"
#include "x3d/nodes/X3DNurbsControlCurveNode.hpp"
#include "x3d/nodes/X3DNurbsSurfaceGeometryNode.hpp"
#include "x3d/nodes/X3DOneSidedMaterialNode.hpp"
#include "x3d/nodes/X3DParametricGeometryNode.hpp"
#include "x3d/nodes/X3DParticleEmitterNode.hpp"
#include "x3d/nodes/X3DParticlePhysicsModelNode.hpp"
#include "x3d/nodes/X3DPickSensorNode.hpp"
#include "x3d/nodes/X3DPickableObject.hpp"
#include "x3d/nodes/X3DPointingDeviceSensorNode.hpp"
#include "x3d/nodes/X3DProductStructureChildNode.hpp"
#include "x3d/nodes/X3DProgrammableShaderObject.hpp"
#include "x3d/nodes/X3DRigidJointNode.hpp"
#include "x3d/nodes/X3DScriptNode.hpp"
#include "x3d/nodes/X3DSensorNode.hpp"
#include "x3d/nodes/X3DSequencerNode.hpp"
#include "x3d/nodes/X3DShaderNode.hpp"
#include "x3d/nodes/X3DShapeNode.hpp"
#include "x3d/nodes/X3DSingleTextureCoordinateNode.hpp"
#include "x3d/nodes/X3DSingleTextureNode.hpp"
#include "x3d/nodes/X3DSingleTextureTransformNode.hpp"
#include "x3d/nodes/X3DSoundChannelNode.hpp"
#include "x3d/nodes/X3DSoundDestinationNode.hpp"
#include "x3d/nodes/X3DSoundNode.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include "x3d/nodes/X3DTangentNode.hpp"
#include "x3d/nodes/X3DTexture2DNode.hpp"
#include "x3d/nodes/X3DTexture3DNode.hpp"
#include "x3d/nodes/X3DTextureCoordinateNode.hpp"
#include "x3d/nodes/X3DTextureNode.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"
#include "x3d/nodes/X3DTextureTransformNode.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"
#include "x3d/nodes/X3DTouchSensorNode.hpp"
#include "x3d/nodes/X3DTriggerNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include "x3d/nodes/X3DUrlOutputObject.hpp"
#include "x3d/nodes/X3DVertexAttributeNode.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include "x3d/nodes/X3DViewportNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include "x3d/nodes/X3DVolumeRenderStyleNode.hpp"

#include <algorithm>

namespace x3d::runtime::node_types {
namespace {

struct AbstractType {
  const char *name;
  bool (*test)(const X3DNode *);
};

template <class T> bool is(const X3DNode *node) { return dynamic_cast<const T *>(node) != nullptr; }

const std::vector<AbstractType> &abstractTypes() {
#define X3D_ABSTRACT(T) {#T, &is<nodes::T>}
  static const std::vector<AbstractType> table = {
      X3D_ABSTRACT(X3DAppearanceChildNode),
      X3D_ABSTRACT(X3DAppearanceNode),
      X3D_ABSTRACT(X3DBackgroundNode),
      X3D_ABSTRACT(X3DBindableNode),
      X3D_ABSTRACT(X3DBoundedObject),
      X3D_ABSTRACT(X3DChaserNode),
      X3D_ABSTRACT(X3DChildNode),
      X3D_ABSTRACT(X3DColorNode),
      X3D_ABSTRACT(X3DComposableVolumeRenderStyleNode),
      X3D_ABSTRACT(X3DComposedGeometryNode),
      X3D_ABSTRACT(X3DCoordinateNode),
      X3D_ABSTRACT(X3DDamperNode),
      X3D_ABSTRACT(X3DDragSensorNode),
      X3D_ABSTRACT(X3DEnvironmentTextureNode),
      X3D_ABSTRACT(X3DEnvironmentalSensorNode),
      X3D_ABSTRACT(X3DFogObject),
      X3D_ABSTRACT(X3DFollowerNode),
      X3D_ABSTRACT(X3DFontStyleNode),
      X3D_ABSTRACT(X3DGeometricPropertyNode),
      X3D_ABSTRACT(X3DGeometryNode),
      X3D_ABSTRACT(X3DGroupingNode),
      X3D_ABSTRACT(X3DInfoNode),
      X3D_ABSTRACT(X3DInterpolatorNode),
      X3D_ABSTRACT(X3DKeyDeviceSensorNode),
      X3D_ABSTRACT(X3DLayerNode),
      X3D_ABSTRACT(X3DLayoutNode),
      X3D_ABSTRACT(X3DLightNode),
      X3D_ABSTRACT(X3DMaterialNode),
      X3D_ABSTRACT(X3DMetadataObject),
      X3D_ABSTRACT(X3DNBodyCollidableNode),
      X3D_ABSTRACT(X3DNBodyCollisionSpaceNode),
      X3D_ABSTRACT(X3DNetworkSensorNode),
      X3D_ABSTRACT(X3DNode),
      X3D_ABSTRACT(X3DNormalNode),
      X3D_ABSTRACT(X3DNurbsControlCurveNode),
      X3D_ABSTRACT(X3DNurbsSurfaceGeometryNode),
      X3D_ABSTRACT(X3DOneSidedMaterialNode),
      X3D_ABSTRACT(X3DParametricGeometryNode),
      X3D_ABSTRACT(X3DParticleEmitterNode),
      X3D_ABSTRACT(X3DParticlePhysicsModelNode),
      X3D_ABSTRACT(X3DPickSensorNode),
      X3D_ABSTRACT(X3DPickableObject),
      X3D_ABSTRACT(X3DPointingDeviceSensorNode),
      X3D_ABSTRACT(X3DProductStructureChildNode),
      X3D_ABSTRACT(X3DProgrammableShaderObject),
      X3D_ABSTRACT(X3DRigidJointNode),
      X3D_ABSTRACT(X3DScriptNode),
      X3D_ABSTRACT(X3DSensorNode),
      X3D_ABSTRACT(X3DSequencerNode),
      X3D_ABSTRACT(X3DShaderNode),
      X3D_ABSTRACT(X3DShapeNode),
      X3D_ABSTRACT(X3DSingleTextureCoordinateNode),
      X3D_ABSTRACT(X3DSingleTextureNode),
      X3D_ABSTRACT(X3DSingleTextureTransformNode),
      X3D_ABSTRACT(X3DSoundChannelNode),
      X3D_ABSTRACT(X3DSoundDestinationNode),
      X3D_ABSTRACT(X3DSoundNode),
      X3D_ABSTRACT(X3DSoundProcessingNode),
      X3D_ABSTRACT(X3DSoundSourceNode),
      X3D_ABSTRACT(X3DTangentNode),
      X3D_ABSTRACT(X3DTexture2DNode),
      X3D_ABSTRACT(X3DTexture3DNode),
      X3D_ABSTRACT(X3DTextureCoordinateNode),
      X3D_ABSTRACT(X3DTextureNode),
      X3D_ABSTRACT(X3DTextureProjectorNode),
      X3D_ABSTRACT(X3DTextureTransformNode),
      X3D_ABSTRACT(X3DTimeDependentNode),
      X3D_ABSTRACT(X3DTouchSensorNode),
      X3D_ABSTRACT(X3DTriggerNode),
      X3D_ABSTRACT(X3DUrlObject),
      X3D_ABSTRACT(X3DUrlOutputObject),
      X3D_ABSTRACT(X3DVertexAttributeNode),
      X3D_ABSTRACT(X3DViewpointNode),
      X3D_ABSTRACT(X3DViewportNode),
      X3D_ABSTRACT(X3DVolumeDataNode),
      X3D_ABSTRACT(X3DVolumeRenderStyleNode),
  };
#undef X3D_ABSTRACT
  return table;
}

const ProtoInstance *instanceIn(const Scene &scope, const X3DNode &node) {
  const auto found = scope.expandedSources.find(const_cast<X3DNode *>(&node));
  return found == scope.expandedSources.end() ? nullptr : &found->second;
}

} // namespace

const ProtoInstance *protoInstanceOf(const Scene *scene, const X3DNode &node) {
  // An instance whose EXTERNPROTO has not loaded is still its placeholder.
  if (const auto *waiting = dynamic_cast<const ProtoInstanceTemplate *>(&node)) return &waiting->instance;
  if (!scene) return nullptr;
  if (const auto *instance = instanceIn(*scene, node)) return instance;
  for (const auto &[_, child] : scene->expandedInlineScenes)
    if (child)
      if (const auto *instance = instanceIn(*child, node)) return instance;
  return nullptr;
}

std::string typeName(const Scene *scene, const X3DNode &node) {
  const auto *instance = protoInstanceOf(scene, node);
  return instance ? instance->name : node.nodeTypeName();
}

std::vector<std::string> typesOf(const Scene *scene, const X3DNode &node) {
  std::vector<std::string> out;
  for (const auto &type : abstractTypes())
    if (type.test(&node)) out.emplace_back(type.name);
  out.push_back(protoInstanceOf(scene, node) ? "X3DProtoInstance" : node.nodeTypeName());
  return out;
}

const std::vector<std::string> &constantNames() {
  static const std::vector<std::string> names = [] {
    std::vector<std::string> out = {
        "INITIALIZED_EVENT", "SHUTDOWN_EVENT",    "CONNECTION_ERROR", "INITIALIZED_ERROR",
        "NOT_STARTED_STATE", "IN_PROGRESS_STATE", "COMPLETE_STATE",   "FAILED_STATE",
        "inputOnly",         "outputOnly",        "inputOutput",      "initializeOnly"};
    for (int t = 0; t <= static_cast<int>(X3DFieldType::MFEnum); ++t) {
      const auto type = static_cast<X3DFieldType>(t);
      if (type != X3DFieldType::SFEnum && type != X3DFieldType::MFEnum)
        out.emplace_back(codec::fieldTypeName(type));
    }
    for (const auto &type : abstractTypes()) out.emplace_back(type.name);
    // Table 7.88 names without an interface in the node model.
    out.emplace_back("X3DGeometry3DNode");
    out.emplace_back("X3DProtoInstance");
    const auto concrete = static_cast<std::ptrdiff_t>(out.size());
    for (const auto &[name, _] : nodes::X3DNodeFactory::registry()) out.push_back(name);
    std::sort(out.begin() + concrete, out.end());
    return out;
  }();
  return names;
}

} // namespace x3d::runtime::node_types
