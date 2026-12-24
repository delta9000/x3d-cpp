---
title: Reflection layer
summary: Field descriptors, reflection thunks, and the node factory/registry that enable generic traversal and codec IO without per-node code.
tags: [subsystem, reflection, descriptors, factory, registry, codegen]
updated: 2026-12-12
related:
  - ../../explanation/decisions/0093-field-accessor-function-pointers.md
  - ../../explanation/architecture.md
  - generated-bindings.md
  - generator.md
  - codecs-writers.md
  - parse-readers.md
  - routes.md
  - ../../explanation/decisions/0003-throw-on-range.md
  - ../../explanation/decisions/0005-golden-files-in-git.md
  - ../../explanation/decisions/0014-dynamic-field-foundation.md
  - ../../explanation/decisions/0049-zero-copy-field-reads.md
---

# Reflection layer

## Purpose

The reflection layer is the glue between the strongly-typed generated C++ node bindings and every piece of code that must operate on nodes generically — codecs, parse readers, route resolution, the Script/SAI runtime, and extraction.

## Behavior

It answers three questions at runtime without requiring per-node code in the caller:

1. What fields does this node have, and how do I read or write them? — answered by the `FieldTable` / `FieldInfo` mechanism emitted into every node's `.cpp`.
2. What abstract interfaces does a named node type implement? — answered by `X3DInterfaceRegistry` (transitive closure of abstract ancestor types).
3. Given a type name, how do I instantiate a node? — answered by `X3DNodeFactory`.

The layer is split across the Python generator (`src/x3d_cpp_gen/emit/`) and the generated artifacts committed in `generated_cpp_bindings/`. The Python side computes every decision (C++ type, accessor name, default expression, constraint body, thunk routing); the generated side is the compiled truth that the runtime links against. Nothing in the runtime hand-codes per-node behavior — it always goes through the reflection surface.

## Key files

| File / directory | Role |
|---|---|
| `src/x3d_cpp_gen/emit/reflection.py` | Emits `X3DReflection.hpp` with the `X3DFieldType` and `AccessType` enums, `FieldInfo`, `RangeDiagnostic` and the `NodeVisitor` base class |
| `src/x3d_cpp_gen/emit/descriptors.py` | Computes `FieldDescriptor` per field: C++ type, accessor names, default literal, constraint-check body, range-collect body, enum handling, `inherited_from` base-qualification |
| `src/x3d_cpp_gen/emit/registry.py` | Emits `X3DInterfaceRegistry.hpp/.cpp`: one `InterfaceId` enumerator per abstract node type; per-node transitive-closure table; `interfacesOf` / `nodeImplements()` / `nodesImplementing` queries |
| `src/x3d_cpp_gen/emit/factory.py` | Emits `X3DNodeFactory.hpp/.cpp`: concrete-node-only `create(typeName)` free function and `registry()` map |
| `src/x3d_cpp_gen/emit/naming.py` | `pascal()` and `sanitize_field_name()` — the canonical naming rules shared by the parser and all emitters |
| `generated_cpp_bindings/x3d/core/X3Dtypes.hpp` | Defines `X3DVersion` and the `FieldTable` alias. Forward-declares `FieldInfo`, `RangeDiagnostic` and `NodeVisitor` for node headers. |
| `generated_cpp_bindings/x3d/core/X3DReflection.hpp` | Node implementations and callers that inspect field records, collect diagnostics or implement visitors include this header for the complete types. |
| `generated_cpp_bindings/x3d/nodes/X3DNodeFactory.hpp` / `.cpp` | Committed golden: the factory definition (compiled into `x3d_cpp_nodes`) |
| `generated_cpp_bindings/x3d/nodes/X3DInterfaceRegistry.hpp` / `.cpp` | Committed golden: the interface-id enum and membership tables |
| `generated_cpp_bindings/x3d/nodes/<NodeName>.cpp` | Per-node golden: the `fields()` static (lambda-initialized `FieldTable`) and `accept()` double-dispatch body |
| `runtime/FieldRead.hpp` | Reads of reflected values. Zero-copy: `fieldPtr<T>` (borrow a generated field's member through `FieldInfo::view`), `FieldRef<T>` (borrow when possible, else box through `get`, e.g. for author fields) and `forEachChildNode` (walk a node's SFNode/MFNode children without copying a vector or bumping a refcount; ADR-0049). Exception-free: `fieldValueAs<T>` (pointer-form `any_cast`; empty → null, a present value of the wrong type asserts in debug) and `enumToken` (an SFEnum/MFEnum field's token via `getEnumString`). Use these instead of `any_cast` inside `try`/`catch (...)`, which also swallows unrelated errors. |
| `runtime/DynamicField.hpp`, `runtime/DynamicField.cpp` | `DynamicFieldStore` holds per-instance author fields. `effectiveFields(node, store)` builds the combined table and `findEffectiveField(node, store, name)` looks up one field. |
| `runtime/X3DRangeValidate.hpp`, `runtime/X3DRangeValidate.cpp` | Runtime helper: `x3d::runtime::collectRangeWarnings()` (re-exported in `x3d::authoring` and `x3d::sdk`) walks a scene (iteratively, each node once however many USE sites reach it, so cycles and doubling DAGs stay linear) calling `validateRanges()` on each node (the per-node `validateRanges()` is generated), then checks cross-element rules such as non-decreasing Background and TextureBackground sky/ground angles and emits `BACKGROUND_ANGLE_ORDER` warnings. |

## Interfaces and seams

### Exposed interface

The generated reflection types come from `X3Dtypes.hpp` and `X3DReflection.hpp`.

```cpp
// X3Dtypes.hpp
struct FieldInfo;
using FieldTable = std::vector<FieldInfo>;
struct X3DVersion { int major = 3; int minor = 0; };

// X3DReflection.hpp
// Field-type tag — derived from X3DType so it stays in sync with the spec model.
enum class X3DFieldType { SFBool, SFColor, ..., SFEnum, MFEnum };

// Field access category.
enum class AccessType { InitializeOnly, InputOnly, OutputOnly, InputOutput };

// Type-erased per-field descriptor held in a node's FieldTable.
struct FieldInfo {
    std::string x3dName;
    X3DFieldType type;
    AccessType access;
    std::string containerField;          // non-empty for SFNode/MFNode fields
    FieldAccessor<std::any(const X3DNode&)>          get;
    FieldAccessor<void(X3DNode&, const std::any&)>   set;
    FieldAccessor<std::string(const X3DNode&)>       getEnumString;   // SFEnum/MFEnum only
    FieldAccessor<void(X3DNode&, const std::string&)> setEnumString;  // SFEnum/MFEnum only
    FieldView (*view)(const X3DNode&) = nullptr;  // zero-copy read (ADR-0049)
    X3DVersion since{};  // earliest X3D version defining this field on this node type (ADR-0077)
    std::span<const char *const> enumTokens{};  // SFEnum/MFEnum only: every accepted token
    bool isNode() const;   bool isEnum() const;
    bool isReadable() const; bool isWritable() const; bool isViewable() const;
};

// Borrowed pointer to a field's stored member plus its C++ type (ADR-0049).
struct FieldView { const void* data; const std::type_info* type; };

// Out-of-range diagnostic (lenient read path; see ADR-0003).
struct RangeDiagnostic { std::string nodeType, defName, fieldName, detail; std::uint32_t line; std::string message() const; };

// Visitor for node-agnostic codec traversal.
class NodeVisitor {
public:
    virtual ~NodeVisitor() = default;
    virtual bool enter(const X3DNode& node) { return true; }  // default: visit all
    virtual void leave(const X3DNode& node) {}                 // default: no-op
};
```

Every generated node satisfies:

```cpp
class SomeNode : public ... {
    std::string nodeTypeName() const override;       // e.g. "Box"
    std::string defaultContainerField() const override;
    const FieldTable& fields() const override;       // function-local static
    void accept(NodeVisitor& visitor) const override;
    void validateRanges(std::vector<RangeDiagnostic>& out) const override;
};
```

The factory interface (`X3DNodeFactory.hpp`):

```cpp
class X3DNodeFactory {
public:
    using Creator = std::function<std::shared_ptr<X3DNode>()>;
    static const std::unordered_map<std::string, Creator>& registry();
    static std::shared_ptr<X3DNode> create(const std::string& typeName); // nullptr if unknown
};
std::shared_ptr<X3DNode> createX3DNode(const std::string& typeName);
```

The interface registry (`X3DInterfaceRegistry.hpp`):

```cpp
enum class InterfaceId : uint16_t { X3DChildNode, X3DGeometryNode,..., X3DViewpointNode };

class X3DInterfaceRegistry {
public:
    static std::span<const InterfaceId> interfacesOf(const std::string& nodeTypeName);
    static bool nodeImplements(const std::string& nodeTypeName, InterfaceId iface);
    static bool nodeImplements(const X3DNode* node, InterfaceId iface);  // convenience
    static const std::vector<std::string>& nodesImplementing(InterfaceId iface);
    // Whether the SFNode or MFNode field takes the node (the acceptable node types
    // of the X3D UOM). True for a type or field that the model does not describe.
    static bool acceptsChild(const X3DNode& parent, std::string_view field, const X3DNode& child);
};
```

### Seam points

- `FieldInfo::get` / `FieldInfo::set` thunks — bound by each node's generated `fields()` implementation. The thunks call the strongly-typed getter and unchecked setter (`getSize()`, `setSizeUnchecked()`) via `dynamic_cast` to the concrete node type, boxing/unboxing the value as `std::any`. Constrained `inputOutput` fields route their set thunk through the `set<Name>Unchecked()` path (the lenient read path); range enforcement stays in the public `set<Name>()`. `initializeOnly` fields also use the unchecked path (no public setter). An `inputOnly` field's `set` delivers the value to the node's event handler and an `outputOnly` field's `set` emits it (`emit<Name>()`), so every generated field has a `set`; check `access` before an author-level write. Author fields (`DynamicFieldStore`) have `set` for `inputOnly` and `inputOutput` only.
- Range checks cover the UOM's `minInclusive`/`maxInclusive` and `minExclusive`/`maxExclusive` bounds (e.g. `Sphere.radius > 0`). `validateRanges()` fills each `RangeDiagnostic` with the node's DEF name, source line and the value found.

- `FieldAccessor<R(A...)>` — the type of the four accessors. It holds a plain function pointer for a captureless callable (every generated accessor) and a `std::function` otherwise (author-declared Script and PROTO fields). It is callable, tests as `bool` and compares with `nullptr` ([ADR-0093](../../explanation/decisions/0093-field-accessor-function-pointers.md)).
- `FieldInfo::enumTokens` — for an SFEnum or MFEnum field, every X3D token the field accepts, in specification order (`X3Denums.hpp` emits one `EnumTokens<E>::values` array per enum). A tool can list or check tokens without a scratch node; X3DRC's `scene.describe` and admission use it. Empty for other fields and for author fields.
- `FieldInfo::view` thunk — a plain function pointer emitted for every readable generated field.
    - It returns the address of the member (through the field's `const T&` getter) and `&typeid(T)`, so `fieldPtr<T>` can hand out a type-checked `const T*` with no `std::any`, no copy and no accessor call.
    - It is null for `inputOnly` fields and for fields with no stored member: synthesized author fields (`DynamicFieldStore`) and the hand-written `ExternalGeometry` table.
    - `FieldRef<T>` falls back to `get` there.
    - A borrowed pointer is valid while the node lives and nothing writes the field (ADR-0049, ADR-0132).

- `FieldDescriptor::inherited_from` — when a field is inherited through a diamond base (`X3DNode`, `X3DGeometryNode`, etc.), `descriptors.py` records the ancestor in `inherited_from`. The thunk generator emits base-qualified calls (`X3DNode::getMetadata()`) to resolve the ambiguity, making the generated `.cpp` compile cleanly despite `public virtual` multiple inheritance.

- `SFEnum` / `MFEnum` tags + `getEnumString` / `setEnumString` — a bounded enum field's C++ type is a generated `enum class`, opaque to a generic codec. The two string-typed thunks let codecs round-trip the token without knowing the concrete type. Emitted by `descriptors.py._build_enum_descriptor()`.

- `effectiveFields(node, store)` (`runtime/DynamicField.cpp`) builds a `FieldTable` from generated fields and the owner’s author declarations. A Script declaration can shadow a built-in field added in a later X3D version. ROUTE resolution, `SaiContext::findField`, dirty classification, event type checks and delivery use `findEffectiveField()` to look up one field without copying the generated table. Callers that need author fields, including shader extraction, must pass the owning scene or declaration’s store. Call `node.fields()` for generated fields alone.

- `NodeVisitor` double-dispatch — a codec or traversal implements `NodeVisitor` and calls `node.accept(v)`. The generated `accept()` calls `visitor.enter(*this)` (returning false skips children) then `visitor.leave(*this)`. Node children are not descended into automatically — the codec visits them explicitly via the `SFNode`/`MFNode` fields in the `FieldTable`.

- `X3DNodeFactory::create()` — parse readers call this to instantiate a node from its type-name string. Only concrete node types are registered; abstract types return `nullptr`. `XmlReader` calls `X3DNodeFactory::create()` directly (via `XmlReaderAdapter` wrapping `codec::XmlReader`); `Vrml97Reader`, `ClassicVrmlReader`, and `JsonReader` route through the `NodeBuilder` helper.

- `X3DInterfaceRegistry::nodeImplements()` — some runtime systems that need type tests without `dynamic_cast` (e.g. `BindingSystem`) call this. `PickSystem` uses `node->nodeTypeName()` string comparisons rather than `nodeImplements()`. The membership tables are built once from the same UOM inheritance data used to generate the headers, so generation uses the same inheritance model for both.

## Related

- [ADR-0049: Zero-Copy Field Reads](../../explanation/decisions/0049-zero-copy-field-reads.md)
- [ADR-0003: Throw on Range](../../explanation/decisions/0003-throw-on-range.md)
- [ADR-0005: Golden Files in Git](../../explanation/decisions/0005-golden-files-in-git.md)
- [ADR-0014: Dynamic Field Foundation](../../explanation/decisions/0014-dynamic-field-foundation.md)
- [Architecture](../../explanation/architecture.md)
- [Generated bindings](generated-bindings.md)
- [Generator](generator.md)
- [Codecs / Writers](codecs-writers.md)
- [Parse / Readers](parse-readers.md)
- [ROUTEs](routes.md)
