// SceneEdge.hpp — what a node field holds, for every walk of the scene graph.
// A node-valued field does not always place its value below the node: a pick
// sensor names what it tests, a RenderedTexture holds a scene of its own. Walks
// ask sceneEdge() and choose which kinds they follow, so a field has one
// meaning for the feed, lights, fog, picking, collision, sensors and frames.
// namespace x3d::runtime.
#ifndef X3D_RUNTIME_SCENE_EDGE_HPP
#define X3D_RUNTIME_SCENE_EDGE_HPP

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <cstdint>

namespace x3d::runtime {

enum class SceneEdge : std::uint8_t {
  /// Placed below the node. Also every appearance, geometry and other
  /// component field; those hold nothing that has a placement.
  Placed,
  /// GeoLOD.rootNode while loaded tiles are displayed in its place (§25.3.5).
  Replaced,
  /// Collision.proxy: collided with, never rendered (§23.4.2).
  Proxy,
  /// RenderedTexture.children: a scene of its own (§18.4.7).
  OwnScene,
  /// Names nodes the scene places elsewhere: what a TransformSensor, pick
  /// sensor or LoadSensor watches (§22.4.2, §38.3.2, §9.4.3) and
  /// HAnimHumanoid's fields other than skeleton and skin (§26.3.2), including
  /// the HAnimPose definitions in its children and poses.
  Named,
  /// An outputOnly field reporting nodes placed elsewhere, such as a pick
  /// sensor's pickedGeometry. GeoLOD.children holds the displayed tiles and is
  /// Placed.
  Reported,
  /// A rigid body model's bodies, joints and collidables, drawn where the
  /// transformation hierarchy places them (§37.4.11).
  Physics,
  /// A layer's or LayoutGroup's viewport: a region, not content (§35.4.3).
  Region,
  /// Metadata, which describes nodes.
  Metadata,
};

SceneEdge sceneEdge(const x3d::nodes::X3DNode &node, const x3d::core::FieldInfo &field);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_EDGE_HPP
