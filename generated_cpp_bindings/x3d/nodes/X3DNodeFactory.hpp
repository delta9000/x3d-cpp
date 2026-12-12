// X3DNodeFactory.hpp
// Auto-generated: maps an X3D node-type name to a fresh node instance.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace x3d::nodes {

class X3DNode;

/**
 * @brief Registry of concrete X3D node constructors, keyed by X3D type name.
 * @details X3DNodeFactory.cpp registers the creators. Include X3DNode.hpp
 *          to access the base interface or the concrete node's own header
 *          to use its typed members.
 */
class X3DNodeFactory {
public:
    using Creator = std::function<std::shared_ptr<X3DNode>()>;
    /// The full name -> creator map (built once).
    static const std::unordered_map<std::string, Creator>& registry();
    /// Create a node by X3D type name, or nullptr if the name is unknown.
    static std::shared_ptr<X3DNode> create(const std::string& typeName);
};

/// Convenience free function mirroring X3DNodeFactory::create.
std::shared_ptr<X3DNode> createX3DNode(const std::string& typeName);

} // namespace x3d::nodes
