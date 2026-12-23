---
title: "ADR-0057: Scene-Owned Author Fields and Scoped Clone Services"
summary: Each scene owns the fields its Scripts declare, and copies name their stores, instead of one table per process.
tags: [adr, ownership, script, proto, dynamic-fields]
updated: 2026-12-23
related:
  - 0014-dynamic-field-foundation.md
  - ../../reference/subsystems/execution-context.md
  - ../../reference/subsystems/system-script.md
  - ../../reference/subsystems/proto-expand.md
---

# ADR-0057: Scene-Owned Author Fields and Scoped Clone Services

## Status

Accepted. Supersedes the process-wide table of [ADR-0014](0014-dynamic-field-foundation.md).

## Context

Author-declared fields lived in one table for the whole process. Clearing it for one
scene removed another scene's fields, unloading an Inline erased fields of nodes
that were still in use, copying a PROTO dropped its Scripts' fields, and one
installed extension changed how every scene copied nodes.

## Decision

- **Each `Scene` owns a `DynamicFieldStore`** (`authorFields`), and so does each
  PROTO declaration. Readers, writers, the event cascade and Scripts receive the
  store they work on. There is no global fallback.
- **An Inline shares entries, not stores.** Its nodes' entries are visible to the
  parent scene while it is loaded. Removing them there leaves the child's own.
- **Entries do not keep nodes alive.** A field accessor checks that its node still
  exists before it reads.
- **Copies name their stores.** `CloneContext` carries the source store, the target
  store and an optional node factory. A PROTO's extension factory applies to that
  declaration only.
- **A context takes its scene's store.** Give `X3DExecutionContext` the scene's
  `authorFields`. A different store is refused once the context is in use.

## Consequences

**Positive:**

- Independent scenes cannot disturb each other's fields.
- A PROTO copy keeps its Scripts' fields.

**Trade-offs / costs:**

- Code that handles single nodes passes the store explicitly. Without it, writing
  one node covers generated fields and Script source only.
- A shallow copy of a `Scene` shares both nodes and store.

## Related

- [Execution context](../../reference/subsystems/execution-context.md)
- [Script runtime](../../reference/subsystems/system-script.md)
- [PROTO expansion](../../reference/subsystems/proto-expand.md)
