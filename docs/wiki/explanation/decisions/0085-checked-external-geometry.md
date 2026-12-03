---
title: "ADR-0085: Checked external geometry"
summary: Pass document provenance into host mesh resolution and validate packed layout at the extraction boundary.
tags: [adr, extract, external-geometry, diagnostics]
updated: 2026-12-02
related:
  - 0001-ext-firewall.md
  - 0079-resource-requests-and-typed-diagnostics.md
  - ../../reference/subsystems/extract-geometry.md
---

# ADR-0085: Checked external geometry

## Status

Accepted.

## Context

External geometry URLs can be authored in different documents in one scene.
The renderer needs the authoring base to apply its asset policy, the cause
when a geometry is omitted, and a checked way to inspect returned slabs on
the CPU. The extension firewall keeps format-specific code at the seam.
[ADR-0001](0001-ext-firewall.md)

## Decision

Prefer a contextual external geometry callback using the resource request and
diagnostic contract from ADR-0079, and keep the existing callback as a fallback
for older hosts. Validate Ready packed meshes in the extractor before publishing
them, expose the same validation and typed access through `PackedMeshView`, and
use `RenderItem::geometry_ext.is_packed()` to select packed geometry.
[ADR-0079](0079-resource-requests-and-typed-diagnostics.md)

## Consequences

- Hosts retain control of file resolution, format decoding, and whether to
  convert the slabs to an AoS mesh or upload them directly.
- Invalid descriptors reach the host as per-node diagnostics. Validation does
  a linear pass over the index slab before an indexed mesh can be published.
- Existing consumers can still dereference `RenderItem::mesh`. A consumer
  that handles packed geometry uses the explicit representation switch.

## Related

- [External geometry contract](../../reference/subsystems/extract-geometry.md#external-geometry)
