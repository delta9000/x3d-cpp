---
title: "ADR-0042: Slim Authoring Target & Ingestion Pipeline"
summary: "Programs that only build and write scenes link x3d_cpp::authoring, which a symbol scan keeps free of the parser and runtime."
tags: [adr, authoring, footprint, assets, cmake, CLI]
updated: 2026-12-23
related:
  - 0078-mesh-import-in-the-sdk.md
  - ../architecture.md
  - ../../reference/subsystems/authoring.md
  - ../../reference/subsystems/asset-import.md
---

# ADR-0042: Slim Authoring Target & Ingestion Pipeline

## Status

Accepted. Amended by [ADR-0078](0078-mesh-import-in-the-sdk.md), which moved the
importer into the SDK. The authoring target stands.

## Context

A converter that builds a scene and writes it to a file needs nodes, the document
and the writers. It does not need the parser, events, scripts, sound or physics,
and should not pay for them in build time or size.

## Decision

- `x3d_cpp::authoring` exposes the document model, the writers, node reflection and
  range validation, and nothing else.
- `scripts/authoring-footprint.sh` links a small program against that target and
  fails if a symbol of an excluded subsystem appears in it. There is no size limit.
- Nodes are plain C++ objects with setters. The target does not implement the
  interface-based C++ binding of ISO/IEC 19777-4, which serves browser access and
  suits offline tools badly.

## Consequences

- Exporters link a small library, and an accidental dependency fails CI.
- Code written for the ISO C++ binding does not port directly. Node and field names
  do match the standard.

## Related

- [Architecture](../architecture.md)
- [Authoring and SceneBuilder](../../reference/subsystems/authoring.md)
- [Mesh import](../../reference/subsystems/asset-import.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-07-01-asset-import-authoring-target-design.md)
