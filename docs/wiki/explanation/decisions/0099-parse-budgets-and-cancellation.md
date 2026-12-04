---
title: "ADR-0099: Parse work budgets and caller cancellation"
summary: ParseLimits bounds the work of one top-level parse (nodes, PROTO instances, Inline loads, field size) as well as its input, and a caller-owned Budget (deadline, cancel flag) stops parsing with a distinct error.
tags: [adr, parse, security, limits]
updated: 2026-12-04
related:
  - ../../reference/subsystems/parse-readers.md
  - ../../reference/subsystems/asset-loader-policy.md
  - 0037-graph-walk-traversal-budget.md
---

# ADR-0099: Parse work budgets and caller cancellation

## Status

Accepted

## Context

`ParseLimits` bounded input bytes and include depth only. A small document can
still demand unbounded work: a few PROTOs that each instance the previous one
four times expand to millions of nodes within the 32-level expansion depth, and
thousands of Inlines of one small file reparse it each time. A host serving
untrusted input had no way to stop a parse other than killing the process.

## Decision

- `ParseLimits` also bounds work: `maxNodes` (built-in nodes created by readers,
  PROTO clones and Inline groups), `maxProtoInstances` (expansions, nested ones
  per outer expansion), `maxInlineLoads` (load attempts) and `maxFieldElements`
  (tokens of one field value, or characters of a string). Defaults are far above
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
  can bound wall time or cancel from another thread.
- The counts are exposed as `X3DDocument::parseStats`.
- Custom `InlineResolver` callbacks that return scenes are not cached; the
  per-parse cache covers the default file resolvers and `assetResolversFrom`.
- Runtime ticks, render extraction and glTF export take the same `Budget` in a
  later change.
