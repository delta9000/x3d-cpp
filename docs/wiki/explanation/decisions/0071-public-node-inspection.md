---
title: "ADR-0071: Public node inspection"
summary: Hosts can visit every node and read fields by name through the public SDK.
tags: [adr, sdk, reflection]
updated: 2026-12-23
related:
  - sdk::X3DNode *node
  - ../../reference/subsystems/execution-context.md
  - 0049-zero-copy-field-reads.md
  - ../../reference/subsystems/sdk-facade.md
---

# ADR-0071: Public node inspection

## Status

Accepted

## Context

A viewer needs the list of viewpoints and their labels, and
`NavigationInfo.headlight`. These were reachable only through internal functions.

## Decision

```cpp
sdk::forEachNode(scene, [&](sdk::X3DNode *node) { /* inspect */ });
auto description = sdk::readField<x3d::core::SFString>(*view, "description")
                       .value_or("");
```

- **`forEachNode`** visits each node once, parents first, including unchosen Switch
  children and loaded Inlines. It loads nothing and does not enter uninstantiated
  PROTO bodies.
- **`readField<T>`** returns a copy of a generated field, or `nullopt` if the name
  or type is wrong. It does not convert.

## Consequences

- Hosts need no internal header to inspect a scene.
- A read copies the value, which suits occasional inspection.
- Fields declared by a Script are read through the
  [execution context](../../reference/subsystems/execution-context.md).

## Alternatives rejected

- **Exposing `FieldRef`.** Its borrowed value is easy to misuse
  ([ADR-0049](0049-zero-copy-field-reads.md)).

## Related

- [SDK façade](../../reference/subsystems/sdk-facade.md)
