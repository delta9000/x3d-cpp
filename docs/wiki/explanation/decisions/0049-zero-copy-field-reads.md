---
title: "ADR-0049: Zero-Copy Field Reads"
summary: Getters return references and reflection offers a borrowed view, so reading a field copies nothing.
tags: [adr, reflection, codegen, performance, api]
updated: 2026-12-23
related:
  - 0132-shared-field-storage.md
  - ../../reference/subsystems/reflection.md
  - ../../reference/subsystems/generated-bindings.md
  - 0014-dynamic-field-foundation.md
  - 0039-generated-binding-namespaces.md
---

# ADR-0049: Zero-Copy Field Reads

## Status

Accepted. [ADR-0132](0132-shared-field-storage.md) states how long a returned
reference is valid.

## Context

Generic code read fields through `FieldInfo::get`, which returns a copy. For an
MFNode that copied the list and touched every child's reference count. The scene
walks for transforms, bounds, picking, lights and extraction all did this, several
of them every tick. Most typed getters also returned copies.

## Decision

- **Every generated getter returns `const T&`.** The reference is valid until the
  field is written or the node is destroyed.
- **`FieldInfo::view`** returns a field's address and type without copying. It is
  null for `inputOnly` fields and for fields with no stored member, such as Script
  author fields.
- **Helpers in `runtime/FieldRead.hpp`** use it: `fieldPtr<T>` borrows a value,
  `FieldRef<T>` borrows or falls back to a copy, and `forEachChildNode` visits
  child nodes.

`FieldInfo::get` and `set` are unchanged for code that wants its own copy.

## Consequences

- Walking an 82,001-node scene went from 11.7 ms to 7.0 ms.
- `const auto &x = n.getX();` now sees later writes to the field. `auto x` still
  copies.
- Code must not write a field while it holds a borrowed view of it.
- A test checks that every generated field has a view of the right type.

## Related

- [Reflection](../../reference/subsystems/reflection.md)
- [Generated bindings](../../reference/subsystems/generated-bindings.md)
- [ADR-0014: Dynamic fields](0014-dynamic-field-foundation.md)
- [ADR-0039: Binding namespaces](0039-generated-binding-namespaces.md)
