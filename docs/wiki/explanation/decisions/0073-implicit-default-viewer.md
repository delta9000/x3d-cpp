---
title: "ADR-0073: Unbound viewer head tracking"
summary: Preserve the unbound world origin while making head tracking effective.
tags: [adr, viewpoint, host]
updated: 2026-12-02
related:
  - ../../reference/subsystems/execution-context.md
  - ../../reference/subsystems/system-viewdependent.md
---

# ADR-0073: Unbound viewer head tracking

## Status

Superseded in part by
[ADR-0106](0106-unbound-viewer-default-pose.md): the unbound base is now the
Viewpoint default pose (0 0 10), not the origin. Head tracking composing after
the base, the absolute override, and creating no node still hold.

## Problem

Without a bound Viewpoint, `viewMatrix()` returns identity before consulting
the stored head pose. Thus `setHeadPose` has no effect on camera position,
extraction, or viewer-dependent behavior. CAVEOS inserts a synthetic Viewpoint
before session construction to avoid this case.

## Decision

Keep the existing unbound camera-to-world base at the world origin with identity
orientation. Compose relative head translation and rotation after that base,
as for a Viewpoint explicitly placed at the origin. Identity head tracking
therefore preserves the previous identity view. An absolute `setViewerWorldPose`
override still wins; clearing it resumes the latest stored head pose.

Create no node. `boundViewpoint()` stays null, roots and serialization are
unchanged, and `boundViewpointWorldPose()` stays identity to indicate the
absence of an authored pose. Per-viewpoint navigation offsets require a bound
node; the unbound viewer gets no navigation. A later
authored bind uses the usual path.

This makes input effective immediately, including before low-level scene
wiring. A warning alone would leave head tracking ineffective on valid scenes
without an authored viewpoint.

## Compatibility and host migration

Using the generated Viewpoint default at `(0, 0, 10)` would change sound
attenuation and GeoLOD results in existing scenes without Viewpoints, whose
fixtures encode the runtime's origin-based camera and listener contract. Moving
every such scene is unnecessary to make head tracking effective, so the origin
is kept.
Do not claim an unbound viewer is a synthetic default X3D Viewpoint. The
deviation from the spec default position is recorded as conformance finding
`BIND-UNBOUND-ORIGIN` (`docs/conformance/findings.yaml`).

Hosts that supply no head tracking keep their existing framing, listener
position, and LOD selection. Hosts that explicitly supply head tracking now
get the requested movement/rotation instead of ignored input. Bound-viewpoint
behavior and absolute overrides stay unchanged.

A host that inserted a synthetic Viewpoint only to make tracking work can drop
it. A host-chosen start pose such as `(0, 1.7, 0)` is presentation policy:
keep it through an explicit node or `setViewerWorldPose`.

## Verification

`Unbound viewer: origin is preserved and head tracking is effective`, registered
in `x3d_extract_tests` through `default_viewer_test.cpp`, checks identity before
input and compares tracked results to an explicit origin Viewpoint. It covers
translation/rotation, extractor output, override/clear behavior, later binding,
and a context before wiring. A second case checks tracking changes LOD selection
from the origin. The pre-existing unbound override-clear expectation remains
identity; sound and GeoLOD expectations are unchanged.

## Related

- [Execution Context](../../reference/subsystems/execution-context.md)
- [View-Dependent System](../../reference/subsystems/system-viewdependent.md)
