---
title: "ADR-0082: Text presentation contract"
summary: Reuse font extents from the glyph callback and make glyph preparation and atlas invalidation explicit host operations.
tags: [adr, text, font-metrics, extraction, atlas]
updated: 2026-12-02
related:
  - 0025-fontmetrics-second-backend-swap-test.md
  - ../../reference/subsystems/extract-text.md
  - ../../reference/subsystems/system-font-metrics.md
---

# ADR-0082: Text presentation contract

## Status

Accepted.

## Context

[ADR-0025](0025-fontmetrics-second-backend-swap-test.md) established a glyph
callback for the SDK's headless §15 layout and extraction path. A renderer
building its own glyph atlas needs to prepare it before extraction, bind the
correct atlas for each mesh, and refresh only the meshes with stale UVs after
an atlas rebuild. The callback already supplies a font's ascent and descent.
Fixed vertical proportions in layout kept those values from reaching line
placement and bounds.

## Decision

Layout takes a line's font extents from its first Ready glyph. Every glyph in
the resolved face supplies the same font-wide extents, so the SDK can reuse a
lookup it already performs for advance. A line with no Ready glyph tries the
family's usual probe before using stub extents. This keeps the callback
signature and gives layout, bounds, and glyph cells a common source.

The SDK façade exposes glyph requests for a scene or a single `Text` using
the same family selection and UTF-8 decoder as extraction. The host assigns
atlas IDs and explicitly invalidates an ID when its UVs change. A `Text` mesh
binds a single atlas. Conflicting IDs suppress its geometry while retaining
layout and the dependencies needed to retry it.

## Consequences

- Hosts can prepare glyphs on a loader thread using requests from a stable
  scene. The host owns font discovery and files, rasterization, signed-distance
  field generation and atlas allocation, uploads, and antialiasing.
- A host using more than one atlas must keep the textured glyphs in each `Text`
  on a single atlas and notify each extractor that uses a revised atlas.
  Explicit notification keeps unrelated Text meshes out of the delta.

## Related

- [ADR-0025: Second FontMetrics Backend (FreeType) + Advance Swap-Test as the Genericity Proof](0025-fontmetrics-second-backend-swap-test.md)
- [Text extraction](../../reference/subsystems/extract-text.md)
- [Font metrics](../../reference/subsystems/system-font-metrics.md)
