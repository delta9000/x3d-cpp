---
title: "ADR-0003: Throw on Range Violation"
summary: "Typed setters throw std::out_of_range on a range violation; the reflection path that readers and events use keeps the value and reports it as a diagnostic."
tags: [adr, range-validation, throw, reflection, lenient-read]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/reflection.md
  - ../../reference/subsystems/validation.md
---

# ADR-0003: Throw on Range Violation

## Status

Accepted (2026-06-04)

## Context

The X3D object model gives many fields numeric bounds: colours lie in [0, 1],
`beamWidth` is at most π/2. Two callers need opposite treatment.

| Caller | Need |
|---|---|
| Application code calling a setter | A bad value is a bug and should fail at the call |
| A reader loading a file | Published files contain out-of-range values. Rejecting the file loses the scene, and clamping loses what the author wrote |

## Decision

1. `set<Name>(value)` validates and throws `std::out_of_range`.
2. Each constrained field also has `set<Name>Unchecked(value)`. The reflection
   `set` thunk uses it, so readers, codecs and the event cascade keep
   out-of-range values.
3. Each constrained node overrides `validateRanges()`. `collectRangeWarnings()`
   walks a scene and returns `RangeDiagnostic` records, and parsing stores them
   in `X3DDocument::rangeWarnings`, separate from the reader's text warnings.
4. Bounds are compared in the field's own precision. A `float` field compares
   with a `float` literal, so `beamWidth='1.570796'`, the bound as the object
   model prints it, is in range.

## Consequences

**Positive:**

- Application mistakes fail where they are made, and files with marginal values
  still load.
- Validation tools read structured diagnostics instead of parsing text.
- `collectRangeWarnings()` also checks scenes built in code.

**Trade-offs / costs:**

- The `Unchecked` setters are public in the generated headers. Only convention
  keeps applications off them.
- A renderer can receive out-of-range values and must cope with them.
- `Vrml97Reader`'s strict mode fails on reader warnings and not on range
  diagnostics.

## Related

- [Architecture](../architecture.md)
- [Reflection](../../reference/subsystems/reflection.md)
- [Validation](../../reference/subsystems/validation.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-07-lenient-read-range-warnings-design.md)
