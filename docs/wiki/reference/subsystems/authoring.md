---
title: Authoring and SceneBuilder
summary: The footprint-gated x3d_cpp::authoring target and SceneBuilder, the checked way to build or edit an X3D document in code.
tags: [subsystem, authoring, scenebuilder, cmake]
updated: 2026-12-12
related:
  - ../../explanation/decisions/0042-authoring-target.md
  - ../../how-to/build-a-scene-in-code.md
  - sdk-facade.md
---

# Authoring and SceneBuilder

## Authoring target

`x3d_cpp::authoring` and `x3d/authoring.hpp` provide node construction, document
containers, range checks, and writers. They exclude parser, execution, and
extraction libraries. `scripts/authoring-footprint.sh` builds
`x3d_authoring_link_contract` (`examples/embed_minimal/authoring.cpp`, linked
against `x3d_cpp::authoring` only) and rejects excluded subsystem symbols in
it; it has no byte-size budget. [Mesh import](asset-import.md) builds on the
same runtime and links no parser either.

## SceneBuilder

`x3d::authoring::SceneBuilder` builds an `X3DDocument` and checks each edit
through reflection. It supports every generated node type. Link
`x3d_cpp::authoring` or `x3d_cpp::sdk` for the compiled builder.

| Call | Does | Throws `std::invalid_argument` when |
|---|---|---|
| `b.add<T>()`, `b.add("Type")`, `b.create<T>()` | Creates a root node, or a detached one. | The type name is unknown. |
| `node.add<C>(field = "")`, `node.add("Type", field)`, `node.add(child, field)` | Attaches a child; an empty `field` means the child's default containerField. SFNode fields are replaced, with the same cleanup of names and statements as `remove`, and MFNode fields appended. A node attached a second time (or already in a continued document) is shared: one with no DEF gets a generated `_Type<n>` DEF, so the writers emit DEF/USE. | The parent has no such field, or it is not a node field. |
| `node.set(field, "text")` | Parses the text as the field's XML attribute value: an SFString is raw (`set("description", "Front door")`), an MFString is quoted (`set("url", "\"a.png\" \"b.png\"")`); without quotes the text is one string. | The field is unknown or a node field, the text has the wrong arity or a bad number (not finite, or outside float range for a float-typed field), or an enum token is unknown (SFEnum and MFEnum). |
| `node.set(field, value)` | Stores a typed value. | `value` is not the field's exact C++ type. |
| `node.with(fn)` | Runs `fn(T&)` for the typed setters. | |
| `node.def(name)` | Sets the DEF and registers it; a rename follows into routes that name the node, including a parsed document's. | The name is not an XML Name (`isValidDefName`), or it is bound to another node. |
| `b.route(from, f, to, g)` | Adds a ROUTE; an endpoint with no DEF gets a generated `_Type<n>` name. `set_x` and `x_changed` resolve to inputOutput `x`. | An endpoint is not reachable from a root of this builder's document (a detached node, or another builder's), a field is unknown, the source is not an output, the destination is not an input, or the field types differ. |
| `b.routeUnchecked(...)` | Adds a ROUTE without field checks, for Script and shader author fields and ProtoInstance interfaces. | An endpoint is null or not in this builder's document. |
| `b.find(def)`, `b.document()`, `b.take()` | Looks up a node, borrows the document, or moves it out. | `find`: the DEF is unknown. |
| `b.insert(parent, field, index, child)` | Inserts at an index of `parent.field` (npos appends; SFNode slots ignore it), or of the root nodes when `parent` is null. An empty `field` means the child's default containerField. Shares a node already in the document, as `add` does. | The field is unknown or not a node field, an SFNode slot already holds a node, or `child` contains `parent`. |
| `b.remove(parent, field, index)` | Takes the node at an index out of `parent.field` (or the roots) and returns it. Nodes below it that are in the scene nowhere else lose their DEF bindings (they keep the name, so inserting them again binds it again), and the ROUTEs, EXPORTs and IMPORTs naming them are deleted. | The field is unknown or not a node field, or the index holds no node. |
| `b.unroute(index)` | Deletes a ROUTE. | The index is past the end. |
| `b.undefine(node)` | Drops the node's DEF name. | A ROUTE names the node, or it is used in more than one place. |

`NameAllocator::make(wanted, fallback)` (`runtime/DefName.hpp`) turns any text
into a valid DEF name that it has not returned before: characters outside the
grammar become `_`, a leading digit or `-` gains a `_`, and repeats get `_2`,
`_3`. The mesh importer names its nodes with it. `isValidDefName` is the same
grammar the validator's `def` check uses.

The writers skip outputOnly fields (`isBound`, `isActive`, `pickedGeometry`):
they are runtime results, not authored content.

Not checked: whether a child's node type is legal in the slot (node fields are
untyped in the bindings) and value ranges: `collectRangeWarnings(b.document().scene.rootNodes, out)`
(`x3d::runtime`, re-exported in `x3d::authoring` and `x3d::sdk`) reports them. A
call that throws from `b.add<T>().def(...)` has already added the root.
`SceneBuilder(doc)` takes the document by value and continues it; its existing
content is not re-checked. Test: `include/x3d/tests/authoring_builder_test.cpp`.

## Key files

| Source | Role |
|---|---|
| `include/x3d/authoring.hpp` | Authoring façade |
| `runtime/SceneBuilder.hpp` | Builder interface and typed `Node<T>` handles |
| `runtime/SceneBuilder.cpp` | Field checks, graph edits, ROUTE validation and explicit template instantiations |
| `runtime/DefName.hpp` | DEF-name grammar and `NameAllocator` |
| `scripts/authoring-footprint.sh` | Symbol gate |

## Related

- [ADR-0042: Slim Authoring Target & Ingestion Pipeline](../../explanation/decisions/0042-authoring-target.md)
- [Build a scene in code](../../how-to/build-a-scene-in-code.md)
- [SDK facade](sdk-facade.md)
