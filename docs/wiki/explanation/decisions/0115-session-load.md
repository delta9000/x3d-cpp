---
title: "ADR-0115: Reuse the initial scene walk and defer duplicate mesh copies"
summary: "Session construction shares a verified preorder. Mesh publication generates triangle-list normals and texture coordinates from frozen inputs."
tags: [adr, execution-context, extract, performance]
updated: 2026-12-23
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

For an already triangulated IndexedFaceSet, corner positions and winding
determine the flat normals. The positions also determine the default
texture coordinates. Placement selection and bounds can use the positions
alone. A texture bake needs the complete streams because it copies the
raw mesh.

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

### Runtime Inline edits

For a verified layer-zero forest, capture the arriving child roots in
mount order. Start each walk at the Inline's depth plus one. Install
membership, ownership, transforms, bounds and layers for the entire batch
before calling the first system. Reuse that preorder for attachment.
Bindables join the live lists without binding defaults again. Install
child ROUTEs and bridge newly resolved IMPORT endpoints after attachment.

Keep compact transform edges per mount. A new root inherits the transform
serving its Inline. Bounds use a two-part postorder key. An arriving tree
sorts just before its Inline, with children before parents inside the
tree. Refit each affected ancestor once, leaving other positions intact.
On unload, remove those edges and bounds and refit the surviving path.
The first later child-set diff expands only the surviving compact edges.

The following cases use the general builders for the whole batch.

| Condition | Reason |
|---|---|
| Missing or stale layer-zero preorder, changed roots, a LayerSet, or transform edges already expanded for a structural edit | The initial tree no longer proves membership and placement order. |
| A containing edge or an ancestor's local matrix differs from the index | A direct host or resolver edit can change the inherited frame without a field event. |
| Pending child, selection, local transform or bounds changes in the tick | The current spatial indexes can precede those writes. |
| Inline below a Switch, LOD, GeoLOD, StaticGroup, RenderedTexture, LayerSet, another Inline or a geometry field dependency | Selection, freezing, private scenes or field dependencies need the enclosing walk. |
| New transform edges would precede existing siblings | Appending would change propagation order. |
| PROTO instances or peers, retained nodes, dynamic fields, substituted InlineGeometry, nested mounts, explicit units or field-specific unit sources | Membership, binding and conversion can depend on other scopes. |
| Missing or inconsistent mount records, shared nodes, cycles, depth limit, report-only references or H-Anim placement aliases | A single spatial parent and a complete preorder cannot be established. |
| Extension types, Text, EspduTransform or geographic nodes, or arriving Inline, LayerSet, StaticGroup or RenderedTexture nodes | Host callbacks or additional scopes can invalidate the captured order. |

The general bounds index keeps every distinct parent of a shared node.
Both paths advance the topology revision and invalidate picking. The
extractor still takes a fresh census on a structural snapshot.

### Mesh publication

Freeze primitive mesh bytes during extraction and share them with every
geometry node that has the same primitive inputs, as for other
[equal geometry](../../reference/subsystems/extract-deltas.md#geometry-content-identity).
(Until 2026-12-23 each such node got its own copy on the first item read.)
Keep the internal mesh identity as the key for texture baking and version
assignment.

For validated triangle lists with pending crease smoothing, freeze the
corner positions, winding, source indices and crease angle during extraction.
Record the default texture channel so the extractor can plan a bake.
Generate the normals and both copies of the default texture coordinates
once per raw mesh before its first item read or texture bake. Polygon
triangulation retains face ordinals and completes smoothing during the build.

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

Reading every item allocates all distinct meshes and completes normal
and texture coordinate generation. Peak memory can rise after the snapshot
returns. An item read can allocate and propagate `std::bad_alloc`. It
requires no live field reads or new tessellation. The order in which a host
requests items cannot change geometry versions, mesh bytes or the next delta.

## Related

- [Session construction](../../reference/subsystems/execution-context.md)
- [Transform indexing](../../reference/subsystems/dirty-bounds-transform.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
- [ADR-0045 on shared mesh instancing](0045-shared-mesh-instancing.md)

## Scoped structural deltas

A completed tick can identify a batch of Inline mounts, consecutive Inline
unloads or the first child appended to a grouping node. Keep the topology
revision interval with the complete edit so each extractor can check its
own baseline. Only a single-site URL swap joins an unload and a mount.
The cascade's publication of an appended list belongs to the append only
when the list is unchanged.

Use the bounds index to verify a unique path of grouping edges to each
site. Check that the paths are disjoint and inspect all arriving graphs,
including inactive choices, for state that could affect other placements.
If the old and new scopes permit the whole edit, resume the selection
walk at each parent's current world matrix. Charge the new visits against
the remaining snapshot budget. A failed check
takes the bounded replacement walk. The [extraction reference](../../reference/subsystems/extract-deltas.md#scoped-structural-deltas)
lists the conditions.

Index interned paths by their Inline, Switch and LOD ancestors. Compare
the complete path prefix before retiring a placement. Deselection keeps
the path for reuse. Unload discards even dormant paths. Only the surviving
prefix can still be read, so erase the child's dependencies by the node
identities reported at detach and advance the version floor before a new
mesh can use a recycled address.

Store the dense item table in segments. Growing the table then leaves
existing items in place. Detached slots can serve later additions because
the consumer applies removals first.
