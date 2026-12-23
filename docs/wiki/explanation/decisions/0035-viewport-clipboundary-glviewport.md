---
title: "ADR-0035: Viewport.clipBoundary Uses glViewport (Remap) Semantics"
summary: Viewport.clipBoundary maps the view into the sub-rectangle and takes the aspect ratio from it, instead of only cutting the image.
tags: [adr, layering, viewport, renderer-contract, conformance]
updated: 2026-12-23
related:
  - ../architecture.md
---

# ADR-0035: Viewport.clipBoundary Uses glViewport (Remap) Semantics

## Status

Accepted (2026-12-02)

## Context

§35.4.3 defines `clipBoundary` as fractions of the render surface in which output
appears. It does not say whether the view is mapped into that rectangle or drawn
at full size and cut off. The two give different scale and aspect ratio.

## Decision

The view is mapped into the rectangle, as `glViewport` does. For a surface of
`W × H` pixels and `clipBoundary` `l r b t`, measured from the lower left:

| Value | Formula |
|---|---|
| Origin | `l·W`, `b·H` |
| Size | `(r−l)·W`, `(t−b)·H` |
| Aspect ratio | The rectangle's own width over height |

The renderer also clips drawing to the rectangle. Reversed or equal edges draw
nothing. `viewportRegion()` in `runtime/geometry/RenderItem.cpp` computes the
result, and the renderer applies it.

The node's name and the four-view CAD layouts in §35.2 both imply that each layer
frames its own view.

## Consequences

- Every renderer built on the runtime frames viewports the same way.
- X3D 4.1 does not settle the question. A different ruling would supersede this
  one.

## Related

- [Architecture](../architecture.md)
