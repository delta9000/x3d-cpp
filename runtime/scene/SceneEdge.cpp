#include "SceneEdge.hpp"

#include "FieldRead.hpp"
#include "NodeKind.hpp"

namespace x3d::runtime {

using x3d::core::AccessType;
using x3d::core::FieldInfo;
using x3d::core::X3DFieldType;
using x3d::nodes::X3DNode;

namespace {

bool displaysTiles(const X3DNode &geoLod) {
  const auto *children = findField(geoLod, "children");
  if (!children) return false;
  const FieldRef<std::vector<std::shared_ptr<X3DNode>>> tiles(geoLod, *children);
  return tiles && !tiles->empty();
}

} // namespace

SceneEdge sceneEdge(const X3DNode &node, const FieldInfo &field) {
  const auto &name = field.x3dName;
  if (name == "metadata") return SceneEdge::Metadata;
  if (reportsOnly(field)) return SceneEdge::Reported;
  if (name == "viewport" && field.type == X3DFieldType::SFNode) return SceneEdge::Region;
  const auto kind = nodeKind(&node);
  if (!(kind & kKindSpecialEdges)) return SceneEdge::Placed;
  if (kind & kKindGeoLOD)
    return name == "rootNode" && displaysTiles(node) ? SceneEdge::Replaced : SceneEdge::Placed;
  if (kind & kKindHAnimHumanoid)
    return name == "skeleton" || name == "skin" ? SceneEdge::Placed : SceneEdge::Named;
  if (kind & kKindRenderedTexture) return name == "children" ? SceneEdge::OwnScene : SceneEdge::Placed;
  if (kind & kKindPickSensor) return name == "pickTarget" ? SceneEdge::Named : SceneEdge::Placed;
  if (kind & kKindLoadSensor) return name == "children" ? SceneEdge::Named : SceneEdge::Placed;
  const std::string type = node.nodeTypeName();
  if (type == "TransformSensor") return name == "targetObject" ? SceneEdge::Named : SceneEdge::Placed;
  if (type == "Collision") return name == "proxy" ? SceneEdge::Proxy : SceneEdge::Placed;
  if (type == "CollisionSensor") return name == "collider" ? SceneEdge::Physics : SceneEdge::Placed;
  if (type == "MetadataSet") return name == "value" ? SceneEdge::Metadata : SceneEdge::Placed;
  if (type == "GeoMetadata") return name == "data" ? SceneEdge::Metadata : SceneEdge::Placed;
  return SceneEdge::Physics; // RigidBodyCollection, CollisionCollection
}

} // namespace x3d::runtime
