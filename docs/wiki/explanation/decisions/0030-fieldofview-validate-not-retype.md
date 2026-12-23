---
title: "ADR-0030: Validate fieldOfView as a Fixed 4-Tuple, Do Not Retype"
summary: OrthoViewpoint.fieldOfView stays an MFFloat, and both fieldOfView fields are validated as four ordered values.
tags: [adr, validation, fieldofview, classicvrml, conformance]
updated: 2026-12-23
related:
  - 0003-throw-on-range.md
  - ../architecture.md
---

# ADR-0030: Validate fieldOfView as a Fixed 4-Tuple, Do Not Retype

## Status

Accepted (2026-06-25)

## Context

`OrthoViewpoint.fieldOfView` and `TextureProjectorParallel.fieldOfView` both mean
`min_x min_y max_x max_y`. The object model types the first as MFFloat and the
second as SFVec4f. MFFloat accepts wrong counts such as `[1 2 3]`.

Retyping the first field would break files. ClassicVRML requires brackets around an
MFFloat with more than one value and forbids them around an SFVec4f, so every
existing ClassicVRML OrthoViewpoint would stop parsing. X3D 4.1 keeps MFFloat for
this reason.

## Decision

- Keep the MFFloat type and the vendored object model unchanged.
- Range validation reports a value that is not four numbers (`FOV_TUPLE_ARITY`)
  and one whose minimum is not below its maximum (`FOV_EXTENT_ORDER`), for both
  nodes. Both are warnings and leave the value alone
  ([ADR-0003](0003-throw-on-range.md)).

## Consequences

- ClassicVRML and VRML content keeps parsing.
- Callers still see a variable-length value on OrthoViewpoint and an SFVec4f on
  TextureProjectorParallel.

## Related

- [Architecture](../architecture.md)
