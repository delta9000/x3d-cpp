---
title: "ADR-0080: Revisioned background value and light frames"
summary: The bound background and the per-placement light sets are published as values with revisions that move exactly when they change.
tags: [adr, extract, lights, background, sdk]
updated: 2026-12-02
related:
  - ../../reference/subsystems/extract.md
  - ../../reference/native-host-contract.md
  - 0069-selection-deltas-and-cheap-ticks.md
---

# ADR-0080: Revisioned background value and light frames

## Status

Accepted.

## Problem

The CAVEOS trial host draws the sky itself and shades each placement with its
own light set on worker threads. It had to:

- read the bound Background's world rotation separately and compare face
  descriptors itself, because `backgroundChanged` was set on every delta and
  `BackgroundDesc` carried neither the node nor its orientation;
- reconcile `lightsOf(id)`, which indexes `snapshotLights()`, against a freshly
  collected `lights()` list, and copy numeric light sets to its workers with no
  guarantee the two views matched.

## Decision

`BackgroundDesc` gains `node`, `orientation` (world rotation with translation,
scale and shear removed, per §24.2.1) and `revision`. The extractor keeps the
last published value; `revision` advances only when the value differs,
including a rotation-only ancestor edit, a binding change and a face turning
Ready. `RenderDelta::backgroundChanged` becomes exact: it compares revisions.
A USE'd bindable node resolves through its first path, as the bound Viewpoint
does.

`SceneExtractor::lightFrame()` returns `shared_ptr<const LightFrame>`:
`lights`, the distinct light-index `sets`, `setOf[RenderItemId]` and a
`revision` that moves exactly when any of them changes. A frame never changes
after publication, so workers can hold it. It is rebuilt only after a delta
that could change it (light refresh, selection change, added or removed
placements) and compared with the previous frame before taking a new revision.

`lightFalloff(light, point)` implements the §17.2.2.4 `on × attenuation ×
spot` factor so renderers can check shader code against the CPU.

## Consequences

- `delta()` now computes the background value each advancing tick. Faces go
  through the texture memo, so a Ready face costs a lookup; a Pending face is
  asked again each tick, which is the texture contract anyway.
- Camera and fog flags are set on snapshots and advancing deltas.
- `lightsOf()` and `snapshotLights()` are unchanged; the frame is a coherent
  copy of them.

## Verification

`background_desc_test.cpp` covers identity, orientation without translation or
scale, rotation-only, colour, unbinding and Pending-to-Ready revisions and the
exact delta bit. `scene_extractor_light_scope_test.cpp` covers frame identity
across unrelated animation, a scalar light edit, a placement joining a scoped
set, removed slots, and `lightFalloff` radius, attenuation and spot values.
