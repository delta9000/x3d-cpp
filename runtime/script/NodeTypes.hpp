// NodeTypes.hpp — what a Script can ask about a node's type (ISO/IEC 19777-1
// 7.6.5 SFNode, 7.9.13 X3DConstants): its name, the abstract types it
// implements, and the names of the constants.
#ifndef X3D_RUNTIME_NODE_TYPES_HPP
#define X3D_RUNTIME_NODE_TYPES_HPP

#include "CoreTypes.hpp"

#include <string>
#include <vector>

namespace x3d::runtime {
class ProtoInstance;
class Scene;
} // namespace x3d::runtime

namespace x3d::runtime::node_types {

/// The PROTO instance `node` is the primary node of, in `scene` or a loaded
/// Inline of it; null for a node of a built-in type.
const ProtoInstance *protoInstanceOf(const Scene *scene, const X3DNode &node);

/// The node type name; for a PROTO instance the declaration's name
/// (ISO/IEC 19775-2 6.6.2).
std::string typeName(const Scene *scene, const X3DNode &node);

/// The abstract types `node` implements, then its own type, or
/// "X3DProtoInstance" for a PROTO instance. Each is one of constantNames().
std::vector<std::string> typesOf(const Scene *scene, const X3DNode &node);

/// Every X3DConstants name. A constant's value is its position, from 1.
const std::vector<std::string> &constantNames();

} // namespace x3d::runtime::node_types

#endif // X3D_RUNTIME_NODE_TYPES_HPP
