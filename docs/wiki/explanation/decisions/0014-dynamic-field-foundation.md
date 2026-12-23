---
title: "ADR-0014: Dynamic Field Foundation for Script Author Fields"
summary: Fields that an author declares on a Script live in a side table keyed by node, and effectiveFields() joins them with the generated fields.
tags: [adr, dynamic-fields, script, effective-fields, author-fields]
updated: 2026-12-23
related:
  - 0057-scene-owned-author-fields.md
  - ../architecture.md
  - ../../reference/subsystems/system-script.md
  - ../../reference/subsystems/routes.md
---

# ADR-0014: Dynamic Field Foundation for Script Author Fields

## Status

Superseded in part by [ADR-0057](0057-scene-owned-author-fields.md): each scene
owns its table, where this decision used one per process. The rest stands.

## Context

A Script's fields are declared in the document. The generated reflection table
is static and shared by every node of a type, so it cannot hold them. Without
another channel, readers dropped `<field>` elements and ROUTEs to them failed.

Adding a per-instance table to the generated `X3DNode` base was considered. It
would change every generated file for a feature that few nodes use.

## Decision

- Every reader reports an author field as an `AuthorFieldDecl`: name, type,
  access and initial value.
- `DynamicFieldStore` (`runtime/DynamicField.hpp`) keeps the values per node and
  builds a `FieldInfo` for each that obeys the normal reflection rules.
- `effectiveFields(node, store)` returns the generated fields followed by the
  author fields. ROUTE resolution, Script access and the codecs use it. Code
  that only handles geometry or appearance nodes keeps using `fields()`.
- A write whose value has the wrong type is dropped and counted.

## Consequences

**Positive:**

- The cascade delivers to author fields as it does to any other field.
- All encodings share one path, so author fields survive conversion.

**Trade-offs / costs:**

- `effectiveFields()` builds a new table on each call.
- An entry must be tied to its node's lifetime. The store tracks nodes weakly,
  so a reused address does not inherit another node's fields.

## Related

- [Architecture](../architecture.md)
- [Script runtime](../../reference/subsystems/system-script.md)
- [ROUTEs](../../reference/subsystems/routes.md)
