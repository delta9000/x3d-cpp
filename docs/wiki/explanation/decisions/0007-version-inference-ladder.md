---
title: "ADR-0007: Version-Inference Ladder"
summary: A file without a declared version gets one from an ordered set of signals, down to a 3.0 floor; VRML97 input reads as 3.0.
tags: [adr, version-inference, vrml97, spec-version, ladder]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/parse-readers.md
---

# ADR-0007: Version-Inference Ladder

## Status

Accepted (2026-06-16). Refined 2026-07-18: readers assign the 3.0 floor and a
document built in code defaults to 4.0.

## Context

Conformance checks judge a document against its own X3D version. Many files in
the example archives declare none, and most of those date from X3D 3.x. Judging
them as 4.0 reports false errors, and skipping them hides real ones. VRML97
files carry `#VRML V2.0`, a version X3D never had, so copying it to a writer
produces an invalid `#X3D V2.0` header.

## Decision

The conformance tools (`src/x3d_cpp_gen/conformance/version_resolve.py`) take
the first signal that applies, and record which one it was.

| Order | Signal | Result |
|---|---|---|
| 1 | `version` attribute | Used as written, even when newer than the runtime |
| 2 | Cited schema or DTD, such as `x3d-3.1.xsd` | That version |
| 3 | A node introduced after 3.0 | The newest introducing version among the nodes |
| 4 | Profile | The profile's first version |
| 5 | None of these | 3.0, marked as low confidence |

In the C++ runtime:

- Every reader assigns 3.0 when the file declares nothing, and VRML97 or any
  major version below 3 reads as 3.0.
- `headerVersion()` clamps again on writing, so a document built by hand with
  version `2.0` cannot produce an invalid header.
- `X3DDocument::version` defaults to 4.0 for documents built in code.

## Consequences

**Positive:**

- Every file is checked against some version. The 133 files of the corpus sweep
  that had been skipped are validated.
- Reports can separate an inferred version from a guess.

**Trade-offs / costs:**

- The 3.0 floor applies the most permissive rules, so it can accept content that
  a later version would reject.
- Conformance reports do not say that a version came from a VRML97 header.

## Related

- [Architecture](../architecture.md)
- [Parse readers](../../reference/subsystems/parse-readers.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-13-m3-versioning-design.md)
