---
title: "ADR-0004: Virtual Mixins for AbstractObjectTypes"
summary: Generated classes inherit every base as public virtual, so mixins such as X3DBoundedObject keep their real fields and exist once per node.
tags: [adr, virtual-mixins, abstract, multiple-inheritance, bindings]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/generated-bindings.md
---

# ADR-0004: Virtual Mixins for AbstractObjectTypes

## Status

Accepted (2026-06-02)

## Context

The X3D object model has two kinds of abstract type. Every node has one
primary abstract node type. Some also mix in abstract object types such as
`X3DBoundedObject` and `X3DUrlObject`, which carry real fields.

Copying the mixin fields into each node would avoid multiple inheritance, at
the cost of duplicated fields and no common type for them. Plain inheritance
creates diamonds: `LayoutGroup` reaches `X3DNode` through two paths and its
accessors become ambiguous.

## Decision

- The generator emits every base, primary or mixin, as `public virtual`.
- Mixins keep their fields and accessors.
- Only classes that reach `X3DNode` declare the reflection methods. A mixin has
  none, so each concrete node has one set.
- The reflection table reaches an inherited field through the ancestor that
  declares it, for example `static_cast<X3DBoundedObject*>(this)->getBboxCenter()`.

## Consequences

**Positive:**

- Each mixin field exists once per node and the C++ types mirror the standard's
  abstract types.
- A new mixin in a later object model needs no generator change.

**Trade-offs / costs:**

- Virtual bases add pointer adjustment and per-object overhead.
- A pointer to a virtual base cannot be `static_cast` down to the node; code
  that goes down uses `dynamic_cast`.
- The generator must find each field's declaring ancestor and drop the fields
  the object model says are inherited from a class that never declares them.

## Related

- [Architecture](../architecture.md)
- [Generated bindings](../../reference/subsystems/generated-bindings.md)
- `src/x3d_cpp_gen/backends/cpp_header.py`, `src/x3d_cpp_gen/emit/descriptors.py`
