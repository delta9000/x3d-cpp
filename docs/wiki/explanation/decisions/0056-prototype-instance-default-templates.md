---
title: "ADR-0056: Prototype Instance Templates in Node Defaults"
summary: Prototype instances used as field values are kept as template nodes in their original positions until expansion.
tags: [adr, proto, parsing]
updated: 2026-12-23
related:
  - ../../reference/subsystems/proto-expand.md
  - ../../reference/subsystems/parse-readers.md
---

# ADR-0056: Prototype Instance Templates in Node Defaults

## Status

Accepted

## Context

A PROTO's default value, or an instance's field value, can itself be a prototype
instance. Node fields hold node pointers and had no place for one, so such defaults
were lost. A separate list of instances would have needed its own record of order
and of DEF and USE names.

## Decision

`ProtoInstanceTemplate` is an `X3DNode` that carries the authored `ProtoInstance`.
It stands in the field where the author put the instance, so the node lists and the
DEF table keep deciding order and identity.

| Step | Behaviour |
|---|---|
| Expansion | Replaces each template in place. Every USE of it gets the same resulting node, and each outer instance gets its own copy |
| Overridden default | Not expanded, unless the body uses it by name |
| Writing | A template is written as `ProtoInstance`, in the scope of its DEF and USE names |
| Unresolved | The template stays in place with a diagnostic, so writers keep it and a later expansion can retry |
| Removed | A template removed from its field is not brought back |
| Added by a program | An instance with no recorded position is appended, as before |

## Consequences

- Instances survive a round trip in their authored positions.
- A template is only a record of the authored instance, not a working node. Only
  prototype expansion can turn it into one.

## Related

- [PROTO expansion](../../reference/subsystems/proto-expand.md)
- [Parse readers](../../reference/subsystems/parse-readers.md)
