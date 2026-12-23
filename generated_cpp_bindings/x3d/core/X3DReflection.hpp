// X3DReflection.hpp
// Auto-generated runtime reflection support shared by every X3D node.
#pragma once

#include "x3d/core/X3Dtypes.hpp" // FieldTable, X3DVersion
#include <any>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

namespace x3d::core {

/**
 * @brief Runtime tag for an X3D field's value type.
 * @details Mirrors the model X3DType enum so a node-agnostic codec can
 *          switch on a field's type to decide how to format/parse its
 *          std::any value. SFEnum/MFEnum cover bounded enum-class fields.
 */
enum class X3DFieldType {
    SFBool,
    SFColor,
    SFColorRGBA,
    SFDouble,
    SFFloat,
    SFImage,
    SFInt32,
    SFMatrix3d,
    SFMatrix3f,
    SFMatrix4d,
    SFMatrix4f,
    SFNode,
    SFQuaternion,
    SFRotation,
    SFString,
    SFTime,
    SFVec2d,
    SFVec2f,
    SFVec3d,
    SFVec3f,
    SFVec4d,
    SFVec4f,
    MFBool,
    MFColor,
    MFColorRGBA,
    MFDouble,
    MFFloat,
    MFImage,
    MFInt32,
    MFMatrix3d,
    MFMatrix3f,
    MFMatrix4d,
    MFMatrix4f,
    MFNode,
    MFQuaternion,
    MFRotation,
    MFString,
    MFTime,
    MFVec2d,
    MFVec2f,
    MFVec3d,
    MFVec3f,
    MFVec4d,
    MFVec4f,
    SFEnum,
    MFEnum,
};

/**
 * @brief X3D field access category (mirrors the spec accessType).
 */
enum class AccessType {
    InitializeOnly,  // "initializeOnly"
    InputOnly,       // "inputOnly"
    OutputOnly,      // "outputOnly"
    InputOutput,     // "inputOutput"
};

/**
 * @brief A borrowed, type-tagged pointer to a field's stored value.
 * @details `data` points at the node's member; `type` is the member's
 *          C++ type (the same type `get` boxes). The pointer stays valid
 *          while the node lives and the field is not written.
 *          Both are null when the field has no stored value to borrow.
 */
struct FieldView {
    const void* data = nullptr;
    const std::type_info* type = nullptr;
};

/**
 * @brief The reflection accessors' downcast from a node base to its generated
 *        class `T`.
 * @details Equivalent to `dynamic_cast<T&>(n)`. Node classes inherit their
 *          bases virtually, so that cast walks the RTTI graph on every field
 *          read. When `n`'s dynamic type is exactly `T`, the distance between
 *          the two subobjects is fixed for the type, so it is measured once
 *          and reused. Any other dynamic type (an extension subclass) still
 *          takes the dynamic_cast, and so does a mismatched node, which throws
 *          std::bad_cast as before.
 */
template <class T, class N> T& nodeCast(N& n) {
    using Byte = std::conditional_t<std::is_const_v<T>, const char, char>;
    static std::atomic<std::ptrdiff_t> offset{PTRDIFF_MIN};
    if (typeid(n) == typeid(T)) {
        std::ptrdiff_t delta = offset.load(std::memory_order_relaxed);
        if (delta == PTRDIFF_MIN) {
            delta = reinterpret_cast<Byte*>(&dynamic_cast<T&>(n)) -
                    reinterpret_cast<Byte*>(&n);
            offset.store(delta, std::memory_order_relaxed);
        }
        return *reinterpret_cast<T*>(reinterpret_cast<Byte*>(&n) + delta);
    }
    return dynamic_cast<T&>(n);
}

/**
 * @brief A field accessor: a plain function pointer for captureless callables
 *        (every generated accessor), std::function for stateful ones (dynamic
 *        Script and PROTO fields).
 * @details The generated tables hold about fifteen thousand accessors; as
 *          std::function each one costs a vtable, RTTI name and thunks, which
 *          dominated binary size (ADR-0093). Call it like a function; it
 *          converts to bool like std::function.
 */
template <class Sig> class FieldAccessor;
template <class R, class... A> class FieldAccessor<R(A...)> {
public:
    FieldAccessor() = default;
    FieldAccessor(std::nullptr_t) {}
    template <class F, class = std::enable_if_t<!std::is_same_v<std::decay_t<F>, FieldAccessor>>>
    FieldAccessor(F f) {
        if constexpr (std::is_convertible_v<F, R (*)(A...)>) fp_ = f;
        else fn_ = std::move(f);
    }
    R operator()(A... a) const {
        return fp_ ? fp_(std::forward<A>(a)...) : fn_(std::forward<A>(a)...);
    }
    explicit operator bool() const { return fp_ != nullptr || static_cast<bool>(fn_); }
    friend bool operator==(const FieldAccessor &f, std::nullptr_t) { return !f; }

private:
    R (*fp_)(A...) = nullptr;
    std::function<R(A...)> fn_;
};

/**
 * @brief Type-erased, node-agnostic description of one X3D field.
 * @details `get`/`set` are thunks bound by each node that read/write the
 *          field's strongly-typed member through the node's existing
 *          getX()/setX() accessors. The value is carried in a std::any whose
 *          concrete type is the field's C++ type (e.g. SFVec3f, std::string,
 *          std::vector<std::shared_ptr<X3DNode>>). Switch on `type` to know
 *          how to interpret it. `get` is empty for write-only (inputOnly)
 *          fields. In generated tables `set` is the runtime write path for
 *          every access type: inputOutput and initializeOnly store the value
 *          (constrained fields without the range check), inputOnly delivers
 *          it to the node's event handler, and outputOnly emits it (the
 *          node's output, not an author write); it is empty only where no
 *          such path exists. Author fields (DynamicFieldStore) have `set` for
 *          inputOnly and inputOutput only. Use `access` to decide whether a
 *          caller may write a field.
 *          `view` reads the same value without boxing or copying it; it is
 *          null where `get` is empty and for fields with no stored member
 *          (e.g. synthesized author fields), so fall back to `get` there.
 */
struct FieldInfo {
    std::string x3dName;
    X3DFieldType type;
    AccessType access;
    // For SFNode/MFNode fields, the default containerField slot; empty otherwise.
    std::string containerField;
    // Reads the field's value from a node, boxed in std::any (empty fn if none).
    FieldAccessor<std::any(const X3DNode&)> get;
    // Writes a boxed value into a node: stores, delivers or emits it by `access`.
    FieldAccessor<void(X3DNode&, const std::any&)> set;
    // For SFEnum/MFEnum fields ONLY: token-string access so a node-agnostic
    // codec can read/write the enum value without knowing its concrete
    // enum-class type. getEnumString returns the field's X3D token(s)
    // (single token for SFEnum; space-separated tokens for MFEnum).
    // setEnumString parses token(s) back; it silently ignores unknown
    // tokens. Both are empty for non-enum fields.
    FieldAccessor<std::string(const X3DNode&)> getEnumString;
    FieldAccessor<void(X3DNode&, const std::string&)> setEnumString;
    // Zero-copy read of the stored value (null if there is none to borrow).
    // A plain function pointer: no std::function call overhead.
    FieldView (*view)(const X3DNode&) = nullptr;
    // Earliest X3D version that defines this field on this node type.
    X3DVersion since{};
    // For SFEnum/MFEnum fields ONLY: every X3D token the field accepts, in
    // specification order. Empty for other fields.
    std::span<const char *const> enumTokens{};

    bool isNode() const {
        return type == X3DFieldType::SFNode || type == X3DFieldType::MFNode;
    }
    bool isEnum() const {
        return type == X3DFieldType::SFEnum || type == X3DFieldType::MFEnum;
    }
    bool isReadable() const { return static_cast<bool>(get); }
    bool isWritable() const { return static_cast<bool>(set); }
    bool isViewable() const { return view != nullptr; }
};

/**
 * @brief One out-of-range value kept by the lenient read path.
 * @details Range constraints (SFColor [0,1], numeric min/maxInclusive)
 *          are enforced by the typed set<Name>() but NOT by the lenient
 *          reflection write path, so out-of-range authored values are
 *          kept. validateRanges()/collectRangeWarnings() recover them as
 *          structured diagnostics. Range constraints ONLY (not enum/type).
 */
struct RangeDiagnostic {
    std::string nodeType;   // e.g. "Material"
    std::string defName;    // DEF name if known, else ""
    std::string fieldName;  // e.g. "specularColor"
    std::string detail;     // e.g. "specularColor.r is 2, must be at most 1"
    std::uint32_t line = 0; // line of the node in the parsed file, 0 if unknown
    /// `Type.field: detail`, then the DEF name and line that are known.
    std::string message() const;
};

/// "<label> is <value>, <rule>", the detail of a generated range check.
std::string rangeDetail(const char* label, double value, const char* rule);

/**
 * @brief Visitor over X3D nodes for hand-written codecs.
 * @details Nodes dispatch via X3DNode::accept(). The generic enter/leave
 *          pair brackets a node and exposes its reflected field table so a
 *          codec needs no per-node code.
 */
class NodeVisitor {
public:
    virtual ~NodeVisitor() = default;
    // Called when entering a node. Return false to skip descending into it.
    virtual bool enter(const X3DNode& node) { (void)node; return true; }
    // Called when leaving a node (always paired with a true-returning enter).
    virtual void leave(const X3DNode& node) { (void)node; }
};

// Whitespace/comma-delimited token split for MFEnum wire values.
std::vector<std::string> parseEnumTokens(const std::string& s);

/**
 * @brief Drop a node's references to its child nodes without recursion.
 * @details Generated node destructors call these on their SFNode/MFNode
 *          members. A child whose last owner is the dropped reference is
 *          queued and destroyed by the outermost call's loop, so tearing
 *          down or removing a node chain of any depth uses constant stack.
 */
void releaseNodeRefs(std::shared_ptr<X3DNode>& node) noexcept;
void releaseNodeRefs(std::vector<std::shared_ptr<X3DNode>>& nodes) noexcept;

} // namespace x3d::core
