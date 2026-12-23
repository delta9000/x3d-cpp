---
title: "ADR-0033: A PROTO May Not Shadow a Built-in Node Name (Security)"
summary: "A PROTO that takes a built-in node's name is ignored with a warning, so files cannot redefine built-in nodes."
tags: [adr, prototypes, security, parsing, ext-firewall, conformance]
updated: 2026-12-23
related:
  - 0001-ext-firewall.md
  - ../architecture.md
  - ../../reference/subsystems/proto-expand.md
---

# ADR-0033: A PROTO May Not Shadow a Built-in Node Name (Security)

## Status

Accepted (2026-06-25)

## Context

§4.4.4 leaves the result undefined when a prototype has the name of a built-in node
or of an earlier prototype in the same scope. The readers looked up prototypes
before built-in nodes, so a file could redefine `Transform` for everything after
it. The extension firewall ([ADR-0001](0001-ext-firewall.md)) assumes built-in
names can be trusted. X_ITE and FreeWRL give the built-in precedence; X3DOM gives
it to the prototype.

## Decision

- A PROTO or EXTERNPROTO with a built-in name is not used. The reader records
  `ProtoWarning{Kind::BuiltinShadow}` and the scene still loads.
- An instance already bound to such a declaration becomes the built-in node, with
  its field values applied by name.
- Between two prototypes with one name, the later declaration serves the instances
  after it. Earlier instances keep the first.
- A host with stricter needs can treat the warning as fatal.

`quarantineBuiltinShadowingProtos` in `runtime/parse/X3DParse.cpp` implements this.

## Consequences

- A built-in name always means the built-in node.
- Content that overrode a built-in on purpose loses the override.
- Extension prototypes are unaffected: their names never match a built-in.

## Related

- [Architecture](../architecture.md)
- [PROTO expansion](../../reference/subsystems/proto-expand.md)
