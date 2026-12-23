---
title: "ADR-0012: No External Math Library in the Core"
summary: The runtime uses its own small math module on the generated field types. Hosts convert to their math library at the API.
tags: [adr, math, no-glm, no-eigen, sf-native]
updated: 2026-12-23
related:
  - 0128-portable-floating-point.md
  - 0053-geo-projection-seam.md
  - ../architecture.md
  - ../../reference/subsystems/math.md
---

# ADR-0012: No External Math Library in the Core

## Status

Accepted (2026-06-13)

## Context

The runtime needs matrices, quaternions, boxes and ray tests. Its field types
(`SFVec3f`, `SFRotation`) are generated, so a library such as GLM or Eigen
would add a conversion at every use. Eigen's aligned types are also unsafe
inside the `std::any` values that reflection passes. Every host would inherit
the dependency, whichever math library it already uses.

## Decision

- `runtime/math/` holds the math the core needs and works on the field types.
  The core links no math library.
- The conventions at the API are fixed: column-major matrices, radians,
  axis-angle rotations, right-handed Y-up coordinates.
- A numeric subsystem may use Eigen privately if it needs one. None does.

## Consequences

**Positive:**

- There is no conversion inside the runtime and no version to pin for the host.
- The same arithmetic runs on every platform
  ([ADR-0128](0128-portable-floating-point.md)).

**Trade-offs / costs:**

- The project maintains its own intersection and matrix code.
- `Mat4` stores `float`. Geospatial code computes in `double` and converts after
  moving to a local origin ([ADR-0053](0053-geo-projection-seam.md)).

## Related

- [Architecture](../architecture.md)
- [Math](../../reference/subsystems/math.md)
