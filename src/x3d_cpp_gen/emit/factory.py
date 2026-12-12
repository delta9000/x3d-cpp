"""Generation of ``X3DNodeFactory.hpp``: a name -> node instance registry.

A codec parsing an X3D document reads an element name (the node type) and needs
to instantiate the matching C++ node. The factory maps each CONCRETE node's X3D
type name to a ``std::shared_ptr<X3DNode>`` builder. Abstract node types and the
mixin object-types are intentionally absent — they are never instantiated
directly.

The factory is a small singleton-backed free function ``createX3DNode(name)``
returning ``nullptr`` for an unknown name, plus ``X3DNodeFactory::registry()``
exposing the full map for callers that want to enumerate creatable types.
"""

from typing import Dict, List

from x3d_cpp_gen.parser import X3DNode


def gen_node_factory_header(nodes: Dict[str, X3DNode]) -> str:
    """Render the declarations-only ``X3DNodeFactory.hpp`` (no node includes)."""
    lines: List[str] = []
    lines.append("// X3DNodeFactory.hpp")
    lines.append("// Auto-generated: maps an X3D node-type name to a fresh node instance.")
    lines.append("#pragma once")
    lines.append("")
    lines.append('#include "x3d/core/X3Dtypes.hpp"')
    lines.append("#include <functional>")
    lines.append("#include <memory>")
    lines.append("#include <string>")
    lines.append("#include <unordered_map>")
    lines.append("")
    lines.append("namespace x3d::nodes {")
    lines.append("")
    lines.append("class X3DNode;")
    lines.append("")
    lines.append("/**")
    lines.append(" * @brief Registry of concrete X3D node constructors, keyed by X3D type name.")
    lines.append(" * @details Definitions live in X3DNodeFactory.cpp (compiled into the node")
    lines.append(" *          library) so consumers do not parse every node header.")
    lines.append(" */")
    lines.append("class X3DNodeFactory {")
    lines.append("public:")
    lines.append("    using Creator = std::function<std::shared_ptr<X3DNode>()>;")
    lines.append("    /// The full name -> creator map (built once).")
    lines.append("    static const std::unordered_map<std::string, Creator>& registry();")
    lines.append("    /// Create a node by X3D type name, or nullptr if the name is unknown.")
    lines.append("    static std::shared_ptr<X3DNode> create(const std::string& typeName);")
    lines.append("};")
    lines.append("")
    lines.append("/// Convenience free function mirroring X3DNodeFactory::create.")
    lines.append("std::shared_ptr<X3DNode> createX3DNode(const std::string& typeName);")
    lines.append("")
    lines.append("""namespace factory_detail {
// The runtime owns the graph walk. Bind each new node before copying its edges.
struct Remap {
    virtual void bind(const X3DNode& source, const core::SFNode& copy) = 0;
    virtual core::SFNode clone(const core::SFNode& node) = 0;

    core::SFNode operator()(const core::SFNode& node) {
        return node ? clone(node) : nullptr;
    }
    core::MFNode operator()(const core::MFNode& nodes) {
        core::MFNode copies;
        copies.reserve(nodes.size());
        for (const auto& node : nodes) copies.push_back((*this)(node));
        return copies;
    }
protected:
    ~Remap() = default;
};

// Null for types outside the generated set, including extension subclasses.
core::SFNode tryClone(const X3DNode& source, Remap& remap);
} // namespace factory_detail
""")
    lines.append("} // namespace x3d::nodes")
    lines.append("")
    return "\n".join(lines)


def gen_node_factory_source(nodes: Dict[str, X3DNode]) -> str:
    """Render ``X3DNodeFactory.cpp`` using per-node creator functions."""
    concrete: List[str] = sorted(
        n.name for n in nodes.values() if not n.is_abstract
    )
    lines: List[str] = []
    lines.append("// X3DNodeFactory.cpp")
    lines.append("// Auto-generated: the registry definition (compiled once into the node lib).")
    lines.append('#include "x3d/nodes/X3DNodeFactory.hpp"')
    lines.append('#include "x3d/nodes/X3DNode.hpp"')
    lines.append("")
    lines.append("namespace x3d::nodes {")
    lines.append("")
    lines.append("namespace factory_detail {")
    for name in concrete:
        lines.append(f"std::shared_ptr<X3DNode> create{name}();")
    lines.append("")
    for name in concrete:
        lines.append(f"core::SFNode clone{name}(const X3DNode&, Remap&);")
    lines.append("")
    lines.append("core::SFNode tryClone(const X3DNode& source, Remap& remap) {")
    lines.append("    using Clone = core::SFNode (*)(const X3DNode&, Remap&);")
    lines.append("    static const std::unordered_map<std::string, Clone> clones = {")
    for name in concrete:
        lines.append(f'        {{"{name}", &clone{name}}},')
    lines.append("    };")
    lines.append("    auto it = clones.find(source.nodeTypeName());")
    lines.append("    return it == clones.end() ? nullptr : it->second(source, remap);")
    lines.append("}")
    lines.append("} // namespace factory_detail")
    lines.append("")
    lines.append("const std::unordered_map<std::string, X3DNodeFactory::Creator>&")
    lines.append("X3DNodeFactory::registry() {")
    lines.append("    static const std::unordered_map<std::string, Creator> reg = {")
    for name in concrete:
        lines.append(
            f'        {{"{name}", &factory_detail::create{name}}},'
        )
    lines.append("    };")
    lines.append("    return reg;")
    lines.append("}")
    lines.append("")
    lines.append("std::shared_ptr<X3DNode> X3DNodeFactory::create(const std::string& typeName) {")
    lines.append("    const auto& reg = registry();")
    lines.append("    auto it = reg.find(typeName);")
    lines.append("    return it == reg.end() ? nullptr : it->second();")
    lines.append("}")
    lines.append("")
    lines.append("std::shared_ptr<X3DNode> createX3DNode(const std::string& typeName) {")
    lines.append("    return X3DNodeFactory::create(typeName);")
    lines.append("}")
    lines.append("")
    lines.append("} // namespace x3d::nodes")
    lines.append("")
    return "\n".join(lines)
