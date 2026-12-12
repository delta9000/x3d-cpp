---
title: "ADR-0115: Reuse the initial scene walk and defer duplicate mesh copies"
summary: "Session construction shares a verified preorder. Mesh publication completes duplicate primitive copies and triangle-list crease normals from frozen inputs."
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

For an already triangulated IndexedFaceSet, the flat normals, source
indices and crease angle determine the final normals. Neither placement
selection nor bounds need the smoothed values. A texture bake does need
them because it copies the raw mesh.

## Decision

Reuse the initial preorder and unit marks within session construction.
Keep the original edges with weak ownership until the first structural
diff needs mutable adjacency tables. Take a fresh census and read live
fields for each full snapshot.

A tree can include a single level of mounted Inline scenes when every
source uses implicit units. Visit each child document after the Inline's
reflected fields and record its unit marks in that document. Check that
the walk reached every mount. The bindable list follows this order, but
only the containing world supplies initial stack entries.

After a batch of deferred loads, capture the current tree again for
membership, transforms, bounds and layer zero. Keep the live stacks and
install the new routes and handlers. Standard systems apply their
attachment type filters to arriving nodes as well. Each bounds entry
holds its own parent and child edges, including every distinct parent
of a shared node.

Freeze primitive mesh bytes during extraction. When another geometry node
matches the same primitive inputs, give its placements a shared slot for
their own copy. Fill that slot on the first item read. Keep the internal
mesh identity as the key for texture baking and version assignment.

For validated triangle lists with generated normals, freeze all corners,
source indices and the crease angle during extraction. Complete smoothing
once per raw mesh before its first item read or texture bake. Until then
the extractor owns the unpublished normal stream. Polygon triangulation
retains face ordinals and completes smoothing during the build.

Apply the simple primitive checks at the Shape, including in scenes with
mounted Inlines. Only the Inline node adds implicit child-scene edges.
Placement traversal still establishes the scope of each instance.

## Consequences

Ordinary animation uses the initial matrices and boxes immediately. The
first structural diff on a tree pays for expanding its original edges,
including edges to nodes that have since expired. Shared graphs retain the
general index builders.

Resolution still runs for each Inline. Equal URLs can yield different
documents, and each instance has its own field values, names and routes.
Nested mounts, substituted geometry and explicit unit conversions retain
the general source walk. A RenderedTexture requires the field-aware
binding walk to identify its private scene.

The default local-file resolver keeps a parsed child document for the rest
of one `expandInlines` pass and answers each later request for the same
confined path with a deep clone. Each mount still gets its own nodes, DEF
table, ROUTEs, provenance and authored-field marks, and the resolver is
still called for every Inline. The cache ends with the pass, so a later
tick or session reads the file again. Documents whose read result lives
partly outside node fields are parsed for every use.

Inline and PROTO expansion use typed copies generated from the same UOM
descriptors as reflection. Each concrete class copies its stored fields in
reflection order without boxing them. The runtime registers the destination
before following node references, so every USE in the copy reaches the same
destination. Dispatch checks the exact C++ type because a subclass can
inherit a built-in name and supply a different field table. Extensions and
opaque nodes retain the generic copy path.

Reading every item pays for the distinct mesh allocations and any remaining
crease passes. Peak memory can rise after the snapshot returns. An item
read can allocate and propagate `std::bad_alloc`. It requires no live field
reads or new tessellation. The order in which a host requests items cannot
change geometry versions, mesh bytes or the next delta.

## Related

- [Session construction](../../reference/subsystems/execution-context.md)
- [Transform indexing](../../reference/subsystems/dirty-bounds-transform.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
- [ADR-0045 on shared mesh instancing](0045-shared-mesh-instancing.md)
