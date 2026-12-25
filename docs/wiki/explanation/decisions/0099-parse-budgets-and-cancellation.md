---
title: "ADR-0099: Work budgets and caller cancellation"
summary: "One set of limits bounds all the work of a parse, and a caller's deadline or cancel flag stops parsing, ticks, extraction and export."
tags: [adr, parse, security, limits]
updated: 2026-12-25
related:
  - ../../reference/subsystems/parse-readers.md
  - ../../reference/subsystems/asset-loader-policy.md
  - 0037-graph-walk-traversal-budget.md
---

# ADR-0099: Work budgets and caller cancellation

## Status

Accepted

## Context

`ParseLimits` bounded input bytes and include depth only. A small document can
still demand unbounded work: a few PROTOs that each instance the previous one
four times expand to millions of nodes within the 32-level expansion depth, and
thousands of Inlines of one small file reparse it each time. A host serving
untrusted input had no way to stop a parse, a tick, an extraction or an export
other than killing the process. Render extraction shared one walk budget
between light collection, LocalFog collection and the geometry walk, so a
wide flat scene could spend it all before any geometry and return an empty
delta indistinguishable from an empty scene.

## Decision

- `ParseLimits` also bounds work: `maxNodes` (built-in nodes created by readers,
  PROTO clones and Inline groups), `maxProtoInstances` (expansions, nested ones
  per outer expansion), `maxInlineLoads` (load attempts), `maxFieldElements`
  (tokens of one field value, or characters of a string) and
  `maxClonedFieldBytes` (field data PROTO expansion copies, in total: the node
  count alone does not bound large arrays times many instances). Defaults are far above
  any legitimate document in the corpus. Exceeding one throws
  `ParseResourceLimitError` naming it.
- `x3d::Budget` (`runtime/ResourceBudget.hpp`) is a caller-owned deadline and
  `std::atomic<bool>` cancel flag. `ParseLimits::budget` is checked at every
  charge and at each nested document. A stop throws `x3d::OperationCancelled`.
- `OperationCancelled` derives from `ParseResourceLimitError`. Every lenient
  path that already re-throws resource exhaustion (Inline and EXTERNPROTO
  candidate fallback, PROTO expansion) therefore re-throws cancellation without
  a second catch clause. Callers that need the difference catch
  `OperationCancelled` first; `LoadResult` reports it as `Cancelled`.
- Counting uses one thread-local meter owned by the outermost parse, like the
  existing input session, so nested parses driven by resolvers share it and
  independent parses start fresh.
- One top-level parse reads each file path or asset URL once and reparses the
  cached bytes for later uses. Each use still produces its own nodes and counts
  as a load and as input bytes.

## Consequences

- A PROTO bomb or an Inline fan-out fails quickly with a named limit, and a host
  can bound wall time or cancel from another thread at every stage with one
  exception type.
- A partial render view is never silent.
- The counts are exposed as `X3DDocument::parseStats`.
- Custom `InlineResolver` callbacks that return scenes are not cached; the
  per-parse cache covers the default file resolvers and `assetResolversFrom`.
- `SessionOptions::budget` is checked by `RuntimeSession::create` before and
  between the scene builds and runtime attachment, and by `tick` before the
  tick changes anything, so a cancelled tick leaves the session as it was. It
  also governs the extractor unless `MeshBuildOptions::budget` is set.
- `MeshBuildOptions::budget` is checked on every walk visit (`WalkBudget`).
  Cancelling mid-walk throws from `fullSnapshot()`/`delta()`; the host calls
  `fullSnapshot()` to re-baseline.
- Light collection, LocalFog collection and the geometry walk each get their
  own `maxWalkVisits` budget. `RenderDelta::truncated` is set when any walk
  hits its cap or a geometry is dropped for `MeshBuildOptions::maxMeshVertices`
  or `maxSceneVertices`, the total of the distinct meshes a session keeps
  (`SceneExtractor::droppedForSize()`).
- `GltfWriteOptions::budget` is checked per exported item, and
  `GltfWriteOptions::maxBytes` caps the output with `ParseResourceLimitError`.

## Related

- [Parse readers](../../reference/subsystems/parse-readers.md)
- [Asset loader policy](../../reference/subsystems/asset-loader-policy.md)
- [ADR-0037: Graph-Walk Traversal Budget for Acyclic Fan-Out](0037-graph-walk-traversal-budget.md)
