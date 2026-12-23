---
title: "ADR-0032: HAnimDisplacer Produces a Routable Derived coord.point"
summary: Superseded plan for HAnimDisplacer to publish displaced vertices through coord.point.
tags: [adr, hanim, displacer, events, headless, conformance]
updated: 2026-12-23
related:
  - 0055-hanim-skinning-descriptor.md
  - ../../reference/subsystems/hanim.md
---

# ADR-0032: HAnimDisplacer Produces a Routable Derived coord.point

## Status

Superseded by [ADR-0055](0055-hanim-skinning-descriptor.md) (2026-09-27).
Displacement is applied to the extracted mesh. `coord.point` keeps the authored
values and no `point_changed` is sent.

## Context

Neither ISO/IEC 19775-1 §26.3 nor ISO/IEC 19774 says whether an HAnimDisplacer
changes the Segment's `coord.point` or only what is drawn. X_ITE applies it in the
shader, so routed values never show it.

## Decision

The plan was a System that kept the neutral points internally, returned the
displaced points as the field's current value and sent `point_changed`. It was
never built.

## Related

- [H-Anim](../../reference/subsystems/hanim.md)
