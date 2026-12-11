---
title: "ADR-0115: Reuse the initial scene walk and defer duplicate mesh copies"
summary: "Session construction shares a verified preorder across consumers. The first item read gives an equal primitive its own immutable mesh."
tags: [adr, execution-context, extract, performance]
updated: 2026-12-11
related:
  - ../../reference/subsystems/execution-context.md
  - ../../reference/subsystems/dirty-bounds-transform.md
  - ../../reference/subsystems/extract.md
  - 0045-shared-mesh-instancing.md
---

# ADR-0115: Reuse the initial scene walk and defer duplicate mesh copies

## Status

Accepted

## Context

The session constructor owns the document from graph construction through
system attachment. In an ordinary tree, membership, spatial indexing, layer
zero and attachment visit the same nodes in the same order. Once the host
gets the session it can edit the document directly, even before its first
snapshot. A topology revision alone cannot detect those edits.

Within a snapshot, two Box nodes with equal inputs yield the same mesh
bytes. Each has its own geometry identity and can change independently.
Copying every vertex stream during the walk charges the host for every
distinct node before it has read an item.

## Decision

Reuse the initial preorder and unit marks within session construction.
Keep the original edges with weak ownership until the first structural
diff needs mutable adjacency tables. Take a fresh census and read live
fields for each full snapshot.

Freeze primitive mesh bytes during extraction. When another geometry node
matches the same primitive inputs, give its placements a shared slot for
their own copy. Fill that slot on the first item read. Keep the internal
mesh identity as the key for texture baking and version assignment.

## Consequences

Ordinary animation uses the initial matrices and boxes immediately. The
first structural diff on a tree pays for expanding its original edges,
including edges to nodes that have since expired. Shared graphs retain the
general index builders.

Reading every item still pays for the distinct mesh allocations and can
raise peak memory after the snapshot returns. An item read can now allocate
and propagate `std::bad_alloc`. It requires no live field reads or new
tessellation. The order in which a host requests items cannot change
geometry versions, mesh bytes or the next delta.

## Related

- [Session construction](../../reference/subsystems/execution-context.md)
- [Transform indexing](../../reference/subsystems/dirty-bounds-transform.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
- [ADR-0045 on shared mesh instancing](0045-shared-mesh-instancing.md)
