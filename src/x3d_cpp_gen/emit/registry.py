# src/x3d_cpp_gen/emit/registry.py
"""Generation of X3DInterfaceRegistry.hpp/.cpp: a node-type-name -> transitive
interface-set lookup.

Behaviors must ask "does this node implement interface X" without dynamic_cast
or string-name sniffing. The registry answers that from the SAME inheritance
data the headers are generated from: every abstract node type and mixin
object-type becomes an InterfaceId; every node (concrete + abstract) maps to the
TRANSITIVE CLOSURE of its abstract ancestors. Emitted centrally (one .hpp/.cpp
pair, like X3DNodeFactory) so the per-node golden headers are untouched.
"""
from typing import Dict, List

from x3d_cpp_gen.parser import X3DNode, resolve_inheritance_chain


def interface_ids(nodes: Dict[str, X3DNode]) -> List[str]:
    """Sorted names of every abstract node type + mixin object-type.

    These are the InterfaceId enumerators. Sorting gives deterministic output
    (required for the golden gate)."""
    return sorted(n.name for n in nodes.values() if n.is_abstract)


def interfaces_of(node_name: str, nodes: Dict[str, X3DNode],
                  graph: Dict[str, List[str]]) -> List[str]:
    """Transitive-closure abstract ancestors of ``node_name`` (sorted).

    resolve_inheritance_chain already walks primary + additional bases
    recursively and de-dupes; we keep only the ABSTRACT ones (the interfaces)."""
    abstract = {n.name for n in nodes.values() if n.is_abstract}
    chain = resolve_inheritance_chain(node_name, graph, set())
    return sorted(b for b in chain if b in abstract)


def child_rules(nodes: Dict[str, X3DNode]):
    """The node types each node field of a concrete node accepts.

    Returns ``(lists, rows)``: the distinct (node names, interface names) pairs
    and ``(node, field, index into lists)``, both sorted. A field that takes any
    node (no acceptableNodeTypes, or X3DNode) has no row."""
    abstract = {n.name for n in nodes.values() if n.is_abstract}
    found = {}
    for node in nodes.values():
        if node.is_abstract:
            continue
        for field in node.fields:
            types = set(field.acceptable_node_types or ())
            # IS, field and fieldValue are statements, not nodes.
            if field.type not in ("SFNode", "MFNode") or not types & set(nodes) or "X3DNode" in types:
                continue
            found[node.name, field.x3d_name] = (tuple(sorted(types - abstract)),
                                                tuple(sorted(types & abstract)))
    lists = sorted(set(found.values()))
    return lists, [(node, field, lists.index(types)) for (node, field), types in sorted(found.items())]


def gen_interface_registry_header(nodes: Dict[str, X3DNode]) -> str:
    ids = interface_ids(nodes)
    lines: List[str] = []
    lines.append("// X3DInterfaceRegistry.hpp")
    lines.append("// Auto-generated: node-type-name -> transitive interface set.")
    lines.append("#pragma once")
    lines.append("")
    lines.append("#include <cstdint>")
    lines.append("#include <span>")
    lines.append("#include <string>")
    lines.append("#include <string_view>")
    lines.append("#include <vector>")
    lines.append("")
    lines.append("namespace x3d::nodes {")
    lines.append("")
    lines.append("class X3DNode;")
    lines.append("")
    lines.append("/// One enumerator per X3D abstract node type / mixin object-type.")
    lines.append("enum class InterfaceId : uint16_t {")
    for name in ids:
        lines.append(f"    {name},")
    lines.append("};")
    lines.append("")
    lines.append("/**")
    lines.append(" * @brief Queryable node-type -> interface-set registry (replaces dynamic_cast")
    lines.append(" *        / string-name type tests). Definitions live in the .cpp.")
    lines.append(" */")
    lines.append("class X3DInterfaceRegistry {")
    lines.append("public:")
    lines.append("    /// Transitive interface set for a node-type name (empty if unknown).")
    lines.append("    static std::span<const InterfaceId> interfacesOf(const std::string& nodeTypeName);")
    lines.append("    /// True if the named node-type implements ``iface`` (O(k), k = its #interfaces).")
    lines.append("    static bool nodeImplements(const std::string& nodeTypeName, InterfaceId iface);")
    lines.append("    /// Convenience overload: resolves the type name from a live node.")
    lines.append("    static bool nodeImplements(const X3DNode* node, InterfaceId iface);")
    lines.append("    /// All node-type names implementing ``iface`` (built once, sorted).")
    lines.append("    static const std::vector<std::string>& nodesImplementing(InterfaceId iface);")
    lines.append("    /// Whether the X3D node definitions let ``child`` stand in this node field. True for a")
    lines.append("    /// field that takes any node, and when either type or the field is not theirs.")
    lines.append("    static bool acceptsChild(const X3DNode& parent, std::string_view field, const X3DNode& child);")
    lines.append("};")
    lines.append("")
    lines.append("} // namespace x3d::nodes")
    lines.append("")
    return "\n".join(lines)


def gen_interface_registry_source(nodes: Dict[str, X3DNode],
                                  graph: Dict[str, List[str]]) -> str:
    # Emit a row for every node (concrete + abstract) so the query works on any
    # type name. Sorted for deterministic golden output.
    names = sorted(nodes)
    lines: List[str] = []
    lines.append("// X3DInterfaceRegistry.cpp")
    lines.append("// Auto-generated: the membership tables + lookups.")
    lines.append('#include "x3d/nodes/X3DInterfaceRegistry.hpp"')
    lines.append("")
    lines.append('#include "x3d/nodes/X3DNode.hpp"')
    lines.append("")
    lines.append("#include <algorithm>")
    lines.append("#include <initializer_list>")
    lines.append("#include <unordered_map>")
    lines.append("#include <utility>")
    lines.append("")
    lines.append("namespace x3d::nodes {")
    lines.append("")
    lines.append("namespace {")
    lines.append("// Each node-type's transitive interface set, stored contiguously.")
    lines.append("const std::unordered_map<std::string, std::vector<InterfaceId>>& table() {")
    lines.append("    static const std::unordered_map<std::string, std::vector<InterfaceId>> t = {")
    for name in names:
        ifaces = interfaces_of(name, nodes, graph)
        ids = ", ".join(f"InterfaceId::{i}" for i in ifaces)
        lines.append(f'        {{"{name}", {{{ids}}}}},')
    lines.append("    };")
    lines.append("    return t;")
    lines.append("}")
    lines.append("")
    lists, rules = child_rules(nodes)
    lines.append("// What a node field accepts: these node types, and those that implement an interface.")
    lines.append("struct ChildTypes { std::vector<std::string_view> nodes; std::vector<InterfaceId> interfaces; };")
    lines.append("const std::vector<ChildTypes>& childTypes() {")
    lines.append("    static const std::vector<ChildTypes> t = {")
    for concrete, ifaces in lists:
        names = ", ".join(f'"{n}"' for n in concrete)
        ids = ", ".join(f"InterfaceId::{i}" for i in ifaces)
        lines.append(f"        {{{{{names}}}, {{{ids}}}}},")
    lines.append("    };")
    lines.append("    return t;")
    lines.append("}")
    lines.append("")
    lines.append("// Sorted by node type, then field. `types` indexes childTypes().")
    lines.append("struct ChildRule { std::string_view node, field; std::uint8_t types; };")
    lines.append("constexpr std::initializer_list<ChildRule> kChildRules = {")
    for node, field, index in rules:
        lines.append(f'    {{"{node}", "{field}", {index}}},')
    lines.append("};")
    lines.append("}  // namespace")
    lines.append("")
    lines.append("std::span<const InterfaceId>")
    lines.append("X3DInterfaceRegistry::interfacesOf(const std::string& nodeTypeName) {")
    lines.append("    static const std::vector<InterfaceId> empty;")
    lines.append("    auto it = table().find(nodeTypeName);")
    lines.append("    return it == table().end() ? std::span<const InterfaceId>(empty)")
    lines.append("                              : std::span<const InterfaceId>(it->second);")
    lines.append("}")
    lines.append("")
    lines.append("bool X3DInterfaceRegistry::nodeImplements(const std::string& nodeTypeName,")
    lines.append("                                          InterfaceId iface) {")
    lines.append("    for (InterfaceId i : interfacesOf(nodeTypeName))")
    lines.append("        if (i == iface) return true;")
    lines.append("    return false;")
    lines.append("}")
    lines.append("")
    lines.append("bool X3DInterfaceRegistry::nodeImplements(const X3DNode* node, InterfaceId iface) {")
    lines.append("    return node && nodeImplements(node->nodeTypeName(), iface);")
    lines.append("}")
    lines.append("")
    lines.append("bool X3DInterfaceRegistry::acceptsChild(const X3DNode& parent, std::string_view field,")
    lines.append("                                        const X3DNode& child) {")
    lines.append("    const std::string node = parent.nodeTypeName(), type = child.nodeTypeName();")
    lines.append("    const auto key = std::pair<std::string_view, std::string_view>(node, field);")
    lines.append("    const auto rule = std::lower_bound(kChildRules.begin(), kChildRules.end(), key,")
    lines.append("        [](const ChildRule& r, const auto& k) { return std::pair(r.node, r.field) < k; });")
    lines.append("    if (rule == kChildRules.end() || rule->node != node || rule->field != field) return true;")
    lines.append("    const auto known = table().find(type);")
    lines.append("    if (known == table().end()) return true;")
    lines.append("    const auto& accepted = childTypes()[rule->types];")
    lines.append("    return std::find(accepted.nodes.begin(), accepted.nodes.end(), type) != accepted.nodes.end() ||")
    lines.append("           std::any_of(accepted.interfaces.begin(), accepted.interfaces.end(), [&](InterfaceId i) {")
    lines.append("               return std::find(known->second.begin(), known->second.end(), i) != known->second.end();")
    lines.append("           });")
    lines.append("}")
    lines.append("")
    lines.append("const std::vector<std::string>&")
    lines.append("X3DInterfaceRegistry::nodesImplementing(InterfaceId iface) {")
    lines.append("    // Built once from the table; the immediately-invoked lambda's result")
    lines.append("    // initializes a function-local static, whose initialization C++11")
    lines.append("    // guarantees is thread-safe (no unsynchronized mutable cache).")
    lines.append("    static const std::unordered_map<InterfaceId, std::vector<std::string>> byIface = [] {")
    lines.append("        std::unordered_map<InterfaceId, std::vector<std::string>> m;")
    lines.append("        for (const auto& [name, ifaces] : table())")
    lines.append("            for (InterfaceId i : ifaces)")
    lines.append("                m[i].push_back(name);")
    lines.append("        for (auto& entry : m)")
    lines.append("            std::sort(entry.second.begin(), entry.second.end());")
    lines.append("        return m;")
    lines.append("    }();")
    lines.append("    static const std::vector<std::string> empty;")
    lines.append("    auto it = byIface.find(iface);")
    lines.append("    return it == byIface.end() ? empty : it->second;")
    lines.append("}")
    lines.append("")
    lines.append("} // namespace x3d::nodes")
    lines.append("")
    return "\n".join(lines)
