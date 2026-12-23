"""Generate X3Dtypes.hpp: the field value types every node header uses."""

from x3d_cpp_gen.emit.defaults import struct_arity_names
from x3d_cpp_gen.fieldtypes import FIELD_TYPE_MAPPING, XS_TYPES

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
