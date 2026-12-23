---
title: "ADR-0095: One typed field value for every field type"
summary: FieldValue holds a value of any X3D type with its type tag, and a strict text codec reads and writes it.
tags: [adr, reflection, values, sdk]
updated: 2026-12-23
related:
  - 0094-x3drc-control-protocol.md
  - ../../reference/subsystems/sdk-facade.md
  - ../../reference/subsystems/codecs-writers.md
---

# ADR-0095: One typed field value for every field type

## Status

Accepted (2026-12-04)

## Context

Reflection passes values as `std::any`. Every binding written against the SDK (Python, C, a
WebAssembly viewer, a remote-control server) hand-wrote a 35-to-44-case switch to box and unbox
them, and none could tell SFTime from SFDouble or SFString from SFEnum, because each pair
shares a C++ type. Text parsing (`parseValue`) is lenient by design: it pads short tuples and
reads junk as 0, which a protocol must reject instead.

## Decision

- `x3d::runtime::FieldValue` holds one value of any `X3DFieldType`, tagged with that type. Its
  alternatives are the generated storage types, so converting to and from the thunks' `std::any`
  copies the value and does nothing else. Enum values are tokens; node values are the shared
  nodes.
- `std::any` stays as the reflection thunks' currency. `FieldValue` is added beside it, not in
  place of it: `writeField`, `postEvent`, retained ingress and `FieldEvent` keep their
  `std::any` forms, and gain `FieldValue` overloads or accessors that also check the type tag.
- Float and double tuple types are tightly packed scalars (checked by `static_assert`), so an MF
  value is viewable as one flat span without a copy.
- `parseFieldValue` and `formatFieldValue` are the strict text codec. The readers keep the
  lenient `parseValue`.
- `runtime/geometry/X3DFieldValue.hpp` stays: it is the renderer-facing shader uniform value,
  already narrowed to float and GLSL shapes, not a field value.

## Consequences

- A binding converts through one switch on `X3DFieldType`; the C API's value conversion and
  listener payloads go through `FieldValue`.
- Writing an SFDouble `FieldValue` to an SFTime field is `TypeMismatch`, which the `std::any`
  path cannot detect.
- MFBool keeps `std::vector<bool>`, the generated storage type, so it has no flat span.

## Related

- [ADR-0094: External control through the X3DRC wire protocol](0094-x3drc-control-protocol.md)
- [SDK facade](../../reference/subsystems/sdk-facade.md)
- [Codec writers](../../reference/subsystems/codecs-writers.md)
