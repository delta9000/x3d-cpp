from jinja2 import Environment, FileSystemLoader
import os
from pathlib import Path
from typing import Dict
from x3d_cpp_gen.parser import X3DNode
from x3d_cpp_gen.backends.cpp_header import CppHeaderBackend, TEMPLATES_DIR

from x3d_cpp_gen.emit.naming import cpp_comment
from x3d_cpp_gen.emit.naming import cpp_str as _cpp_str  # noqa: F401
from x3d_cpp_gen.emit.defaults import (  # noqa: F401
    tokenize_mfstring, cpp_string_literal,
)

# Mapping from X3D field types to C++ types.
from x3d_cpp_gen.fieldtypes import FIELD_TYPE_MAPPING, XS_TYPES  # noqa: F401


# Special structs to generate
SPECIAL_STRUCTS = [
    "SFVec2d", "SFVec2f", "SFVec3d", "SFVec3f", "SFVec4d", "SFVec4f",
    "SFQuaternion",
    "SFColor", "SFColorRGBA",
    "SFRotation", "SFMatrix3d", "SFMatrix3f", "SFMatrix4d", "SFMatrix4f", "SFImage"
]

# Coverage assertion: every SPECIAL_STRUCTS entry (except SFImage's documented gap)
# must have a corresponding _STRUCT_ARITY entry in defaults.py, or default_expr_for
# will silently emit invalid C++ struct literals for fields with spec defaults.
# This assertion fires at import time, before any code generation can proceed.
def _assert_struct_arity_coverage():
    from x3d_cpp_gen.emit.defaults import struct_arity_names
    covered = struct_arity_names()
    expected_gap = {"SFImage"}
    missing = [name for name in SPECIAL_STRUCTS
               if name not in covered and name not in expected_gap]
    assert not missing, (
        f"SPECIAL_STRUCTS entries with no _STRUCT_ARITY coverage: {missing}. "
        f"A field of this type with a spec default will silently emit an "
        f"unbraced token list instead of a valid struct literal."
    )

_assert_struct_arity_coverage()

def generate_special_structs() -> str:
    """Generates C++ struct definitions for special field types."""
    structs = {
        "SFVec2d": """
    struct SFVec2d {
        double x, y;
        bool operator==(const SFVec2d&) const = default;
    };
""",
        "SFVec2f": """
    struct SFVec2f {
        float x, y;
        bool operator==(const SFVec2f&) const = default;
    };
""",
        "SFVec3d": """
    struct SFVec3d {
        double x, y, z;
        bool operator==(const SFVec3d&) const = default;
    };
""",
        "SFVec3f": """
    struct SFVec3f {
        float x, y, z;
        bool operator==(const SFVec3f&) const = default;
    };
""",
        "SFVec4d": """
    struct SFVec4d {
        double x, y, z, w;
        bool operator==(const SFVec4d&) const = default;
    };
""",
        "SFQuaternion": """
    // X3D 4.1: a double-precision quaternion, components in x y z w order
    // (the UOM's tupleSize 4; default 0 0 0 0).
    struct SFQuaternion {
        double x, y, z, w;
        bool operator==(const SFQuaternion&) const = default;
    };
""",
        "SFVec4f": """
    struct SFVec4f {
        float x, y, z, w;
        bool operator==(const SFVec4f&) const = default;
    };
""",
        "SFColor": """
    struct SFColor {
        float r, g, b;
        bool operator==(const SFColor&) const = default;
    };
""",
        "SFColorRGBA": """
    struct SFColorRGBA {
        float r, g, b, a;
        bool operator==(const SFColorRGBA&) const = default;
    };
""",
        "SFRotation": """
    struct SFRotation {
        float x, y, z, angle;
        bool operator==(const SFRotation&) const = default;
    };
""",
        "SFMatrix3d": """
    struct SFMatrix3d {
        double matrix[3][3];
        bool operator==(const SFMatrix3d&) const = default;
    };
""",
        "SFMatrix3f": """
    struct SFMatrix3f {
        float matrix[3][3];
        bool operator==(const SFMatrix3f&) const = default;
    };
""",
        "SFMatrix4d": """
    struct SFMatrix4d {
        double matrix[4][4];
        bool operator==(const SFMatrix4d&) const = default;
    };
""",
        "SFMatrix4f": """
    struct SFMatrix4f {
        float matrix[4][4];
        bool operator==(const SFMatrix4f&) const = default;
    };
""",
        "SFImage": """
    struct SFImage {
        int width, height, numComponents;
        std::vector<unsigned char> data;
        bool operator==(const SFImage&) const = default;
    };
"""
    }
    structs_code = (
        "// Special structs. Equality is exact member-wise comparison (C++20\n"
        "// defaulted operator==, which also synthesizes !=). Vocabulary, not\n"
        "// math: no epsilon, no arithmetic (ADR-0012).\n"
    )
    for struct in SPECIAL_STRUCTS:
        structs_code += structs.get(struct, f"// Struct for {struct} not defined.\n")
    structs_code += "\n"
    return structs_code

def gen_types_header() -> str:
    """Generates the header file for the X3D types."""
    header = """#pragma once

#include <atomic>
#include <compare>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::core {

using nodes::X3DNode;

// Node declarations need only references to the reflection records.
struct FieldInfo;
class NodeVisitor;
struct RangeDiagnostic;
using FieldTable = std::vector<FieldInfo>;

/**
 * @brief An X3D specification version, e.g. {4, 1}.
 * @details The bindings are generated from the newest UOM, so they hold
 *          every node and field of every version up to it. Each node
 *          type and field carries the earliest version that defines it
 *          (X3DNode::introducedIn(), FieldInfo::since) so readers and
 *          validators can tell when a document needs a newer version
 *          than it declares (ADR-0077).
 */
struct X3DVersion {
    int major = 3;
    int minor = 0;
    friend constexpr auto operator<=>(const X3DVersion&,
                                      const X3DVersion&) = default;
    std::string str() const;
};

/**
 * @brief The stored value of a node field that can be large.
 * @details Copies share one allocation until one of them is written
 *          (ADR-0132). Null reads as an empty value. Concurrent use of
 *          two copies is safe; one copy needs the caller's own locking.
 */
template <class T> class SharedField {
public:
    SharedField() noexcept = default;
    SharedField(T value) : value_(std::make_shared<T>(std::move(value))) {}

    const T& get() const {
        static const T empty{};
        return value_ ? *value_ : empty;
    }
    SharedField& operator=(const T& value) { return write(value); }
    SharedField& operator=(T&& value) { return write(std::move(value)); }

private:
    template <class V> SharedField& write(V&& value) {
        if (writable()) *value_ = std::forward<V>(value);
        else value_ = std::make_shared<T>(std::forward<V>(value));
        return *this;
    }
    // Writing in place keeps the capacity of a field that changes every tick.
    bool writable() const {
#if defined(X3D_CPP_MOVE_WRITTEN_FIELDS)
        return false; // Sanitizer builds: catch a borrowed value read after a write.
#else
        if (value_.use_count() != 1) return false;
        // Pair with the release of the last other owner, maybe on another thread.
        std::atomic_thread_fence(std::memory_order_acquire);
        return true;
#endif
    }

    std::shared_ptr<T> value_;
};

"""

    # Generate special structs
    header += generate_special_structs()

    # Generate the type definitions. Skip tautological self-typedefs
    # (typedef X X;) which are ill-formed for struct names and redundant.
    # SFNode/MFNode point at the nodes-namespace X3DNode.
    for field_type, cpp_type in FIELD_TYPE_MAPPING.items():
        if cpp_type == field_type:
            continue
        if field_type == "SFNode":
            header += "using SFNode = std::shared_ptr<nodes::X3DNode>;\n"
            continue
        if field_type == "MFNode":
            header += "using MFNode = std::vector<std::shared_ptr<nodes::X3DNode>>;\n"
            continue
        header += f"typedef {cpp_type} {field_type};\n"

    for item in XS_TYPES:
        if XS_TYPES[item][1] == XS_TYPES[item][0]:
            continue
        header += f"typedef {XS_TYPES[item][1]} {XS_TYPES[item][0]};\n"

    header += "\n"
    header += "\n} // namespace x3d::core\n"
    return header

def write_types_header(output_dir: str) -> None:
    """Writes the X3D types header file to the output directory."""
    types_header = gen_types_header()
    output_file = os.path.join(output_dir, "X3Dtypes.hpp")
    with open(output_file, 'w') as f:
        f.write(types_header)
    print(f"Generated X3D types header file at {output_file}")


def gen_enums_header(enum_defs) -> str:
    """Generate X3Denums.hpp: one ``enum class`` per bounded SimpleType.

    ``enum_defs`` maps SimpleType name -> ``EnumDef``. Emitted in sorted order
    for deterministic output. Always emits a valid header, even for a model
    without bounded enums.
    """
    lines = [
        "#pragma once",
        "",
        "// Auto-generated C++ 'enum class' definitions for the bounded X3D",
        "// SimpleType enumerations (closed vocabularies) in the UOM spec.",
        "",
        "#include <cstddef>",
        "#include <string>",
        "",
        "namespace x3d::core {",
        "",
    ]
    for name in sorted(enum_defs):
        ed = enum_defs[name]
        if ed.description:
            lines.append(f"// {ed.cpp_name}: {cpp_comment(ed.description)}")
        lines.append(f"enum class {ed.cpp_name} {{")
        for m in ed.members:
            lines.append(f"    {m.cpp_name},  // \"{m.value}\"")
        lines.append("};")
        lines.append("")

    # Per-enum token <-> value conversions. These let node-agnostic codecs
    # serialize/parse an enum-class field by its X3D token (the raw spec value)
    # without compile-time knowledge of the concrete enum type: each node's
    # reflection FieldInfo binds these via string-form thunks. The X3D token is
    # the enumeration's raw spec spelling (quotes/whitespace stripped).
    lines.append("// X3D-token <-> enum-value conversions for the bounded enums above.")
    lines.extend(_enum_conversions(enum_defs, header=True))

    # Every token of each enum, in specification order, for reflection.
    lines.append("// The X3D tokens of each bounded enum, in specification order.")
    lines.append("template <class E> struct EnumTokens;")
    for name in sorted(enum_defs):
        ed = enum_defs[name]
        tokens = ", ".join(_cpp_str_literal(_enum_token(m.value)) for m in ed.members)
        lines.append(f"template <> struct EnumTokens<{ed.cpp_name}> {{")
        lines.append(f"    static constexpr const char *values[] = {{{tokens}}};")
        lines.append("};")
    lines.append("")

    lines.extend(_respelling_functions(enum_defs))
    lines.append("} // namespace x3d::core")
    lines.append("")
    return "\n".join(lines)


def gen_enums_source(enum_defs) -> str:
    """Emit the compiled token conversions in the node library."""
    return "\n".join([
        '#include "x3d/core/X3Denums.hpp"',
        "",
        "namespace x3d::core {",
        "",
        *_enum_conversions(enum_defs, header=False),
        "} // namespace x3d::core",
        "",
    ])


def _enum_conversions(enum_defs, *, header: bool) -> list[str]:
    """Share signatures and token spelling between declarations and definitions."""
    lines = []
    for name in sorted(enum_defs):
        ed = enum_defs[name]
        cpp = ed.cpp_name
        # Keep two-value choices inline. Compile the longer conversions once.
        inline = len(ed.members) <= 2
        encode = f"std::string to_string({cpp} value)"
        decode = f"bool from_string(const std::string& token, {cpp}& out)"
        if header and not inline:
            lines.extend([encode + ";", decode + ";", ""])
            continue
        if inline and not header:
            continue
        prefix = "inline " if inline else ""
        lines.append(prefix + encode + " {")
        lines.append("    switch (value) {")
        for m in ed.members:
            token = _enum_token(m.value)
            lines.append(f"    case {cpp}::{m.cpp_name}: return {_cpp_str_literal(token)};")
        lines.append("    }")
        lines.append("    return \"\";")
        lines.append("}")
        lines.append("")
        # from_string: X3D token string -> enum value (returns false if unknown).
        lines.append(prefix + decode + " {")
        for m in ed.members:
            token = _enum_token(m.value)
            lines.append(
                f"    if (token == {_cpp_str_literal(token)}) {{ out = {cpp}::{m.cpp_name}; return true; }}")
            for legacy, _ in m.legacy:
                lines.append(
                    f"    if (token == {_cpp_str_literal(legacy)}) {{ out = {cpp}::{m.cpp_name}; return true; }}")
        lines.append("    return false;")
        lines.append("}")
        lines.append("")

    return lines


def _respelling_functions(enum_defs) -> list:
    """Token respelling between X3D versions, from each member's ``legacy``
    spellings. ``enumTokensForVersion`` writes the spelling a document of an
    older version uses; ``canonicalEnumTokens`` maps an older spelling to the
    current one. Both take one token or a space-separated MFEnum list."""
    rows = []  # (current, legacy, (major, minor)), oldest version first
    for name in sorted(enum_defs):
        for m in enum_defs[name].members:
            for legacy, until in m.legacy:
                rows.append((_enum_token(m.value), legacy, until))
    currents = {}
    for cur, legacy, until in rows:
        prior = currents.setdefault((cur, until), legacy)
        if prior != legacy:
            raise ValueError(f"enum token {cur!r} has two {until} spellings: "
                             f"{prior!r} and {legacy!r}")
    lines = [
        "// Tokens an earlier X3D version spells differently (X3D 4.1 replaced",
        "// hyphens and run-together words with underscores). from_string accepts",
        "// both spellings. Each row is: current spelling, earlier spelling, and the",
        "// last version that used the earlier one.",
        "struct EnumRespelling {",
        "    const char* current;",
        "    const char* legacy;",
        "    int lastMajor;",
        "    int lastMinor;",
        "};",
        "inline constexpr EnumRespelling kEnumRespellings[] = {",
    ]
    for cur, legacy, (ma, mi) in rows:
        lines.append(f"    {{{_cpp_str_literal(cur)}, {_cpp_str_literal(legacy)}, {ma}, {mi}}},")
    if not rows:
        lines.append("    {\"\", \"\", 0, 0},")
    lines += [
        "};",
        "",
        "namespace enum_detail {",
        "template <class F>",
        "inline std::string mapTokens(const std::string& tokens, F&& one) {",
        "    std::string out;",
        "    std::size_t i = 0;",
        "    while (i < tokens.size()) {",
        "        const std::size_t j = tokens.find(' ', i);",
        "        const std::size_t end = j == std::string::npos ? tokens.size() : j;",
        "        out += one(tokens.substr(i, end - i));",
        "        if (j == std::string::npos) break;",
        "        out += ' ';",
        "        i = j + 1;",
        "    }",
        "    return out;",
        "}",
        "} // namespace enum_detail",
        "",
        "/// The spelling a document declaring X3D major.minor uses for each token.",
        "inline std::string enumTokensForVersion(const std::string& tokens, int major,",
        "                                        int minor) {",
        "    return enum_detail::mapTokens(tokens, [&](const std::string& t) {",
        "        for (const auto& r : kEnumRespellings)",
        "            if (t == r.current && (major < r.lastMajor ||",
        "                                   (major == r.lastMajor && minor <= r.lastMinor)))",
        "                return std::string(r.legacy);",
        "        return t;",
        "    });",
        "}",
        "",
        "/// Each token in its current spelling.",
        "inline std::string canonicalEnumTokens(const std::string& tokens) {",
        "    return enum_detail::mapTokens(tokens, [](const std::string& t) {",
        "        for (const auto& r : kEnumRespellings)",
        "            if (t == r.legacy) return std::string(r.current);",
        "        return t;",
        "    });",
        "}",
        "",
    ]
    return lines


def _enum_token(raw: str) -> str:
    """The X3D wire token for an enumeration value: raw spec spelling, with any
    surrounding quotes and whitespace stripped (some UOM values are quoted)."""
    return (raw or "").strip().strip('"')


def _cpp_str_literal(s: str) -> str:
    """A fully-quoted C++ string literal for ``s``."""
    return f'"{_cpp_str(s)}"'


def write_enums_header(output_dir: str, enum_defs) -> None:
    """Write X3Denums.hpp to the output directory."""
    output_file = os.path.join(output_dir, "X3Denums.hpp")
    with open(output_file, 'w') as f:
        f.write(gen_enums_header(enum_defs))
    print(f"Generated X3D enums header file at {output_file}")

def write_reflection_header(output_dir: str) -> None:
    """Write the runtime reflection support header X3DReflection.hpp."""
    from x3d_cpp_gen.emit.reflection import gen_reflection_header
    output_file = os.path.join(output_dir, "X3DReflection.hpp")
    with open(output_file, 'w') as f:
        f.write(gen_reflection_header())
    print(f"Generated X3D reflection header file at {output_file}")


def write_node_factory(output_dir: str, nodes: Dict[str, X3DNode]) -> None:
    """Write X3DNodeFactory.hpp (declarations) + X3DNodeFactory.cpp (registry)."""
    from x3d_cpp_gen.emit.factory import (
        gen_node_factory_header, gen_node_factory_source,
    )
    nodes_dir = Path(output_dir) / "x3d" / "nodes"
    nodes_dir.mkdir(parents=True, exist_ok=True)
    # Changing the set of registered nodes must not invalidate header consumers.
    for filename, kind, render in (
        ("X3DNodeFactory.hpp", "header", gen_node_factory_header),
        ("X3DNodeFactory.cpp", "source", gen_node_factory_source),
    ):
        path = nodes_dir / filename
        content = render(nodes).encode("utf-8")
        if not path.exists() or path.read_bytes() != content:
            path.write_bytes(content)
        print(f"Generated X3D node factory {kind} file at {path}")


def write_interface_registry(output_dir: str, nodes: Dict[str, X3DNode],
                             dependency_graph) -> None:
    """Write X3DInterfaceRegistry.hpp/.cpp (the interface membership tables)."""
    from x3d_cpp_gen.emit.registry import (
        gen_interface_registry_header, gen_interface_registry_source,
    )
    nodes_dir = os.path.join(output_dir, "x3d", "nodes")
    os.makedirs(nodes_dir, exist_ok=True)
    hdr = os.path.join(nodes_dir, "X3DInterfaceRegistry.hpp")
    with open(hdr, "w") as f:
        f.write(gen_interface_registry_header(nodes))
    print(f"Generated X3D interface registry header at {hdr}")
    src = os.path.join(nodes_dir, "X3DInterfaceRegistry.cpp")
    with open(src, "w") as f:
        f.write(gen_interface_registry_source(nodes, dependency_graph))
    print(f"Generated X3D interface registry source at {src}")


def generate_cpp_bindings(nodes: Dict[str, X3DNode], dependency_graph,
                          output_dir: str, templates_dir=None,
                          clang_format: str = "clang-format",
                          enum_defs=None, spec_version=None) -> None:
    """Thin orchestrator: delegate per-node header emission to the backend.

    Type decisions live in emit.descriptors and the backend renders the
    thin template; this function just wires the backend up with the requested
    templates dir / clang-format / enum definitions and runs it.

    Node classes use the fixed x3d::nodes namespace.
    """
    backend = CppHeaderBackend(templates_dir=templates_dir,
                               clang_format=clang_format, enum_defs=enum_defs,
                               spec_version=spec_version)
    backend.emit(nodes, dependency_graph, output_dir)


def _assertable_default_fields(node, enum_defs=None):
    """Fields of ``node`` that are readable AND have a spec default value.

    For each such field a default-value assertion can be emitted: the generated
    node exposes a static ``getDefault<Name>()`` (return type identical to the
    field's getter) whenever the field has a default and is not an inputOnly
    event, so the test compares ``instance.get<Name>()`` against
    ``Node::getDefault<Name>()``. This drives the assertions off the SAME
    descriptor pipeline the headers are generated from, so they can never drift.
    """
    from x3d_cpp_gen.emit.descriptors import build_descriptors
    from x3d_cpp_gen.parser import get_own_fields

    # Only the node's own fields get a getDefault<Name>()/get<Name>() emitted on
    # the class itself (inherited ones are reachable via base classes but the
    # static default lives on the declaring base). Asserting on own fields keeps
    # every emitted call resolvable on the concrete type.
    out = []
    for d in build_descriptors(get_own_fields(node), enum_defs):
        # getDefault<Name>() is emitted iff: has a default and is not an event.
        # We compare via the getter, so the field must also be readable.
        if d.has_default and not d.is_event and d.is_readable:
            out.append({
                "name_pascal": d.name_pascal,
                "getter_name": d.getter_name,
                "x3d_name": d.x3d_name,
            })
    return out


def generate_test_file(nodes: Dict[str, X3DNode], output_dir: str,
                       templates_dir=None, enum_defs=None) -> str:
    """Generates a value-asserting smoke test for the X3D nodes.

    For every concrete node the generated test instantiates a default-constructed
    instance and ASSERTS that each readable field with a spec default returns
    exactly that default (comparing the field's getter against the node's static
    ``getDefault<Name>()``). It additionally pins a handful of well-known nodes
    (e.g. Box: size=={2,2,2}, solid==true) with explicit literal assertions.
    """
    templates_dir = str(templates_dir) if templates_dir else str(TEMPLATES_DIR)
    env = Environment(loader=FileSystemLoader(templates_dir))
    test_template = env.get_template('test_template.cpp.jinja')

    # Only include concrete (instantiable) nodes in the test file
    concrete = [node for node in nodes.values() if not node.is_abstract]
    concrete_names = {n.name for n in concrete}

    nodes_ctx = [
        {
            "name": node.name,
            "default_fields": _assertable_default_fields(node, enum_defs),
        }
        for node in concrete
    ]

    # Explicit "well-known" literal pins. Only emitted for nodes that are
    # actually present + concrete in this spec, so the test always compiles.
    well_known = [
        wk for wk in _WELL_KNOWN_PINS if wk["node"] in concrete_names
    ]

    # Render the test file
    test_code = test_template.render(
        concrete_nodes=concrete,
        nodes_ctx=nodes_ctx,
        well_known=well_known,
    )
    nodes_dir = os.path.join(output_dir, "x3d", "nodes")
    os.makedirs(nodes_dir, exist_ok=True)
    test_file_path = os.path.join(nodes_dir, "test.cpp")

    with open(test_file_path, 'w') as f:
        f.write(test_code)
    print(f"Generated {test_file_path}")
    return test_file_path


# Hand-picked spec defaults pinned with explicit literal assertions, on top of
# the generic getter-vs-getDefault checks emitted for every node. Each `expr`
# is a C++ boolean expression evaluated against a default-constructed `inst`.
_WELL_KNOWN_PINS = [
    {"node": "Box", "desc": "Box.size default == {2,2,2}",
     "expr": "inst.getSize().x == 2 && inst.getSize().y == 2 && "
             "inst.getSize().z == 2"},
    {"node": "Box", "desc": "Box.solid default == true",
     "expr": "inst.getSolid() == true"},
    {"node": "Sphere", "desc": "Sphere.radius default == 1",
     "expr": "inst.getRadius() == 1.0f"},
    {"node": "Cone", "desc": "Cone.bottomRadius default == 1",
     "expr": "inst.getBottomRadius() == 1.0f"},
    {"node": "Cone", "desc": "Cone.height default == 2",
     "expr": "inst.getHeight() == 2.0f"},
    {"node": "Cylinder", "desc": "Cylinder.radius default == 1",
     "expr": "inst.getRadius() == 1.0f"},
    {"node": "Material", "desc": "Material.transparency default == 0",
     "expr": "inst.getTransparency() == 0.0f"},
]
