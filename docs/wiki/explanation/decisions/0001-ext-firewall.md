---
title: "ADR-0001: External-Code Firewall"
summary: Third-party and binary-format code lives in runtime/ext, behind a build option and a one-way dependency; the core never includes it.
tags: [adr, ext-firewall, binary, geometry, externproto]
updated: 2026-12-23
related:
  - 0057-scene-owned-author-fields.md
  - 0083-native-extension-registration.md
  - ../architecture.md
  - ../../reference/subsystems/ext-firewall.md
---

# ADR-0001: External-Code Firewall

## Status

Accepted (2026-06-19). Extended by [ADR-0057](0057-scene-owned-author-fields.md) and
[ADR-0083](0083-native-extension-registration.md), which replaced the
process-global clone hook with factories held by each resolver.

## Context

ISO/IEC 19775-1 §4.4.5.1 lets an implementation resolve EXTERNPROTO
declarations by its own mechanism. X3D has no portable node for typed binary
meshes, and CAVE hosts need one. Generated bindings, golden files and
conformance checks must still describe standard X3D only.

Earlier browsers added native nodes for this (InstantReality `BinaryGeometry`,
X3DOM `BufferGeometry`), so their files parse nowhere else.

## Decision

Non-standard nodes and foreign-format codecs that add nodes live behind four
rules.

| Rule | Detail |
|---|---|
| Separate code | `runtime/ext/`, namespace `x3d::runtime::ext`, written by hand. `ext` may include core headers; core never includes `ext` |
| Off by default | `X3D_CPP_BUILD_EXT` gates every `ext` target and test |
| Visible in the file | A scene that uses an extension declares it with an `ExternProtoDeclare` whose url is a `urn:x3d-cpp-gen:ext:` name |
| Outside the gates | Extension nodes never enter the golden files, the conformance audit or the profile table |

A host opts in at run time as well: `x3d::runtime::ext::install()` wraps the
`ProtoDeclarationResolver` it passes to the parser. The binary STL writer stays
in core because it writes core mesh data and adds no node.

## Consequences

**Positive:**

- A default build contains no extension code, and `scripts/layers.json` checks
  the include direction.
- A new extension needs no change to the parser or the generated bindings.
- A parser without the extension still reads the file and keeps the
  declaration.

**Trade-offs / costs:**

- A host must both build the layer and install its resolver.
- Other browsers cannot draw `ExternalGeometry`. The url list can name a
  portable `.x3d` fallback, which exists for the CAVE nodes
  (`runtime/ext/protos/cave-fallbacks.x3d`) but not for geometry.

## Related

- [Architecture](../architecture.md)
- [Ext firewall](../../reference/subsystems/ext-firewall.md)
- [ADR-0083: Native extension registration through EXTERNPROTO resolvers](0083-native-extension-registration.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-19-binary-geometry-extension-design.md)
