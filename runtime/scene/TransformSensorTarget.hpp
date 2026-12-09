#ifndef X3D_RUNTIME_TRANSFORM_SENSOR_TARGET_HPP
#define X3D_RUNTIME_TRANSFORM_SENSOR_TARGET_HPP

#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DShapeNode.hpp"

namespace x3d::runtime {

// §22.4.2: targetObject takes an X3DGroupingNode or X3DShapeNode.
inline bool isTransformSensorTarget(const nodes::X3DNode &node) {
  return dynamic_cast<const nodes::X3DGroupingNode *>(&node) ||
         dynamic_cast<const nodes::X3DShapeNode *>(&node);
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TRANSFORM_SENSOR_TARGET_HPP
