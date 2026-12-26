---
title: Generated bindings
summary: The committed, golden-locked generated C++ node bindings that are the output artifact of the generator pipeline.
tags: [subsystem, generated, bindings, golden, namespace]
updated: 2026-12-26
related:
  - ../../explanation/architecture.md
  - generator.md
  - reflection.md
  - scene-graph.md
  - ../../explanation/decisions/0005-golden-files-in-git.md
  - ../../explanation/decisions/0006-compiled-static-lib.md
  - ../../explanation/decisions/0039-generated-binding-namespaces.md
  - ../../explanation/decisions/0132-shared-field-storage.md
  - ../gates.md
---

# Generated bindings

## Purpose

`generated_cpp_bindings/` is the committed C++ output of the generator pipeline. It provides a typed C++ class for every X3D 4.1 node (a superset of 3.0 to 4.0, each type and field tagged with the version that introduced it; ADR-0077), a full runtime reflection layer (type-erased `FieldInfo` tables with get/set thunks), a node factory, an interface registry, and the shared field-type and enumeration headers.

## Behavior

- Every other runtime subsystem — parse readers, codec writers, the event
  cascade, the extraction pipeline, and the SDK façade — depends on this layer
  as its only representation of X3D nodes.
- A write through a base interface is visible through the concrete node,
  the field table and the writers. For example, setting `visible` through
  `X3DBoundedObject` changes the same value returned by
  `X3DGroupingNode::getVisible()`. Registering an `addChildren` handler
  through `X3DGroupingNode` also handles events dispatched to a `CADPart`.
  The part still restricts its children to `CADFace`.
- Rebuild C++ consumers when updating to the shared storage layout.
  The [C ABI](../api-stability.md) uses opaque node handles.
- Extension nodes are separate from the generated core.
- A class that stores SFNode/MFNode members defines a destructor that passes
  them to `x3d::core::releaseNodeRefs`. A child whose last owner is the
  dropped reference is queued; the outermost call destroys the queue in a
  loop. Tearing down or removing a node chain of any depth (a Script can build
  one past every parser's nesting cap) therefore uses constant stack. Node
  references held elsewhere (author-field stores, a Script's created-node
  list) reach a node destructor and take the same path.
- MF data fields (not MFNode or MFEnum) and SFImage are stored in a
  `x3d::core::SharedField<T>`. A copied node (PROTO instance, Inline copy)
  points at its source's value; the first write to either gives that node its
  own ([ADR-0132](../../explanation/decisions/0132-shared-field-storage.md)).
  `share<Name>(source)` is that copy for one field. Getters and setters keep
  their types.

The bindings are not built by hand and not re-generated at compile time. They are generated once by the Python generator (`mise run gen`) and then committed to git. That commit is the golden artifact; the `mise run golden` gate detects any generator-or-template drift before it lands.

## Namespaces and header layout (ADR-0039)

The generated types live in two namespaces, mirrored by two header subdirectories under
`generated_cpp_bindings/`:

- `x3d::core` → `generated_cpp_bindings/x3d/core/` — the value/reflection vocabulary
  (`X3Dtypes.hpp`, `X3Denums.hpp`, `X3DReflection.hpp`): `SF*/MF*` types, `FieldInfo`/
  `FieldTable`/`NodeVisitor`/`RangeDiagnostic`/`X3DFieldType`/`AccessType`, and the bounded enums.
- `x3d::nodes` → `generated_cpp_bindings/x3d/nodes/` — the `X3DNode` base, every abstract
  `X3D*Node`, all concrete node classes, the node factory, and the interface registry.

- Headers use `#pragma once` and include each other (and are included by
  consumers) with a uniform in-tree-and-installed spelling: `#include
  "x3d/core/X3Dtypes.hpp"`, `#include "x3d/nodes/Transform.hpp"` (the in-tree
  include base is `generated_cpp_bindings/`).
- The one cross-namespace seam is `x3d::core::SFNode =
  std::shared_ptr<x3d::nodes::X3DNode>`.
- No header contains `using namespace`. Each generated node header declares
  the `x3d::core` names its code uses (`using x3d::core::SFVec3f;`); the
  runtime and codec headers take theirs from `runtime/CoreTypes.hpp`, an
  explicit list of using-declarations in `x3d::runtime` and `x3d::codec`. A
  name added to `x3d::core` enters those namespaces only when it is listed.
  Node types are named `x3d::nodes::Foo`, through a per-file
  `namespace xn = x3d::nodes;` alias, or through using-declarations for the
  specific classes a header needs. A `.cpp` file or test may use
  `using namespace x3d::core;`. `tests/test_header_using_directives.py` gates
  this.
- `ctest x3d_namespace_taxonomy` pins this.

## Key files

| File / directory | Role |
|---|---|
| `x3d/core/X3Dtypes.hpp` | Defines the `SF*` and `MF*` field types, `SharedField`, `X3DVersion` and the `FieldTable` alias. The value structs use C++20 defaulted equality for exact member-wise comparison (ADR-0012). |
| `x3d/core/X3DFieldStorage.hpp` | Internal virtual bases for `description` and `isActive` on nodes that implement multiple interfaces declaring the same field. |
| `x3d/core/X3Denums.hpp` | Defines the bounded enums, their token lists and inline conversions for enums with at most two values. MF vocabularies listed as tuples in the UOM use one enumerator per distinct token (ADR-0081). |
| `x3d/nodes/X3Denums.cpp` | Defines the `x3d::core::to_string` and `from_string` overloads for enums with more than two values. |
| `x3d/core/X3DReflection.hpp` | Defines `X3DFieldType`, `AccessType`, `FieldInfo`, `RangeDiagnostic` and `NodeVisitor`. Declares `releaseNodeRefs`, defined in `X3DNode.cpp`. |
| `x3d/nodes/X3DNode.hpp` / `.cpp` | (`namespace x3d::nodes`) Base class for all instantiable nodes: `metadata`, `DEF`/`USE`/`class`/`id`/`style` fields; virtual `nodeTypeName()`, `defaultContainerField()`, `fields()`, `accept()`, `validateRanges()` |
| `x3d/nodes/<NodeName>.hpp` | Declares the node's methods, including range validators and accessors for permitted node types. Field getters return `const T&` (ADR-0049). Getters and simple assignments are inline. |
| `x3d/nodes/<NodeName>.cpp` | Defines the throwing `validate<Name>(value)` helpers and the static lists of permitted node types returned by `acceptable<Name>NodeTypes()`. Also defines field defaults, event dispatch, `fields()` and its thunks, `accept()`, `validateRanges()` and the non-throwing `checkRanges<Name>` helpers. |
| `x3d/nodes/X3D<AbstractName>.hpp` / `.cpp` | Abstract nodes and mixins such as `X3DGeometryNode`, `X3DBoundedObject` and `X3DGroupingNode` follow the same split. Derived classes inherit their bases with `public virtual`. |
| `x3d/nodes/X3DNodeFactory.hpp` / `.cpp` | (`namespace x3d::nodes`) Name-to-constructor registry: `X3DNodeFactory::create(typeName)` and free function `createX3DNode(typeName)` |
| `x3d/nodes/X3DInterfaceRegistry.hpp` / `.cpp` | (`namespace x3d::nodes`) Queryable node-type → transitive interface set: `InterfaceId` enum, `X3DInterfaceRegistry::interfacesOf()`, `nodeImplements()`, `nodesImplementing()` |

The golden tree contains 352 headers and 350 source files, including 267 concrete node pairs and 80 abstract node and mixin pairs.

## Interfaces and seams

### Exposed interface

Every concrete node class publicly inherits (directly or transitively) from `X3DNode`:

```cpp
// X3DNode.hpp — base of every generated node
class X3DNode {
public:
    virtual std::string nodeTypeName() const;
    virtual std::string defaultContainerField() const;
    virtual X3DVersion introducedIn() const;       // e.g. {4, 1} for EnvironmentLight
    virtual const FieldTable& fields() const;      // FieldTable = std::vector<FieldInfo>
    virtual void accept(NodeVisitor& visitor) const;
    virtual void validateRanges(std::vector<RangeDiagnostic>& out) const;
    // plus: getMetadata/setMetadata, getDEF/setDEF, getUSE/setUSE, getClass_/setClass_,
    //       getId/setId, getStyle/setStyle, getIS/setIS  // IS: SFNode (X3DNode base)
};
```

`X3Dtypes.hpp` aliases `FieldTable` to `std::vector<FieldInfo>`. Include
`X3DReflection.hpp` to access the members of `FieldInfo`.

```cpp
struct FieldInfo {
    std::string x3dName;
    X3DFieldType type;       // SFBool .. MFEnum (44 values)
    AccessType access;       // InitializeOnly | InputOnly | OutputOnly | InputOutput
    std::string containerField;  // non-empty for SFNode/MFNode fields
    FieldAccessor<std::any(const X3DNode&)> get;
    FieldAccessor<void(X3DNode&, const std::any&)> set;
    // enum-only string-round-trip thunks:
    FieldAccessor<std::string(const X3DNode&)> getEnumString;
    FieldAccessor<void(X3DNode&, const std::string&)> setEnumString;
    FieldView (*view)(const X3DNode&);  // zero-copy read
    X3DVersion since;                   // earliest version defining this field here
    bool isNode() const; bool isEnum() const;
    bool isReadable() const; bool isWritable() const;
};
```

Factory:

```cpp
// X3DNodeFactory.hpp
class X3DNodeFactory {
public:
    static const std::unordered_map<std::string, Creator>& registry();
    static std::shared_ptr<X3DNode> create(const std::string& typeName);
};
std::shared_ptr<X3DNode> createX3DNode(const std::string& typeName);
```

Interface registry (replaces `dynamic_cast` for type-membership queries):

```cpp
// X3DInterfaceRegistry.hpp
class X3DInterfaceRegistry {
public:
    static std::span<const InterfaceId> interfacesOf(const std::string& nodeTypeName);
    static bool nodeImplements(const std::string& nodeTypeName, InterfaceId iface);
    static bool nodeImplements(const X3DNode* node, InterfaceId iface);
    static const std::vector<std::string>& nodesImplementing(InterfaceId iface);
};
```

### Two write paths — typed setters never seed the event cascade

- The generated typed setters are the data layer, not the behavior layer.
- `transform->setTranslation(v)` just assigns the member: no change event, no
  cascade seed.
- Generated setters are appropriate for initial authoring.
- They do not notify the event cascade or dirty tracker.
- For live changes, use context input events or `writeField` and check its
  result.
- Raw setter writes can leave cached bounds and extracted data stale.
- See [Execution context](execution-context.md).

### Seam points

- Reflection write path (lenient) — codec readers and the event cascade write field values via the reflection `set` thunk, which routes through a generated `set<Name>Unchecked()` that skips the range check. The typed public `setX()` accessor still throws `std::out_of_range` for out-of-range values; the lenient path keeps authored out-of-range values and surfaces them later via `RangeDiagnostic` (see [`docs/superpowers/specs/2026-06-07-lenient-read-range-warnings-design.md`](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-07-lenient-read-range-warnings-design.md)). This is the binding between the generated layer and every codec reader.

- `NodeVisitor` provides generated enter/leave double dispatch through `accept()`. The built-in writers traverse field tables directly.

- `X3DNodeFactory` registry — parse readers call `X3DNodeFactory::create(typeName)` (or the free function `createX3DNode`) to instantiate any X3D node by name without including its header. The factory definitions live in `X3DNodeFactory.cpp` compiled into the `x3d_cpp_nodes` library.

- `X3DInterfaceRegistry` — runtime subsystems that need to test node type membership without `dynamic_cast` (e.g. "is this node an `X3DGeometryNode`?") call `X3DInterfaceRegistry::nodeImplements(node, InterfaceId::X3DGeometryNode)`.

- `runtime/DynamicField.hpp` declares the runtime extensions to the generated `FieldInfo` and `FieldTable` interfaces. `effectiveFields()` builds a table that includes Script author fields. The cascade, ROUTE resolution and `SaiContext` use `findEffectiveField()` to look up one field. The store and name lookup are implemented in `runtime/DynamicField.cpp`.

### CMake targets

`x3d_cpp::headers` supplies generated declarations. `x3d_cpp::nodes` supplies
compiled field tables and registries; the runtime libraries supply parser,
writer, and execution definitions. `x3d_cpp::sdk` links the full runtime.
The generated node and runtime libraries are shared by default in a top-level
build outside Windows and static otherwise. `X3D_CPP_SHARED_NODES=OFF` builds
them all as static libraries. See `cmake/x3d/libraries.cmake`.

## Related

- [ADR-0005: Golden Files in Git](../../explanation/decisions/0005-golden-files-in-git.md)
- [ADR-0006: Compiled Static Lib](../../explanation/decisions/0006-compiled-static-lib.md)
- [Generator pipeline](generator.md)
- [Reflection](reflection.md)
- [Scene graph](scene-graph.md)
- [Architecture](../../explanation/architecture.md)
- [Gate System](../gates.md)
- [ADR-0039: Generated Bindings Live in x3d::core + x3d::nodes](../../explanation/decisions/0039-generated-binding-namespaces.md)
