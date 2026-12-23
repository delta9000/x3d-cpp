---
title: "ADR-0044: Asset-Import Backend Selection — Priority Registry + cgltf glTF Path"
summary: Import backends register with a priority per file, so several can read one format and the best match wins.
tags: [adr, asset-import, backends, gltf, cgltf, seam]
updated: 2026-12-23
related:
  - 0078-mesh-import-in-the-sdk.md
  - ../../reference/subsystems/asset-import.md
  - 0022-scriptengine-second-backend-swap-test.md
  - 0042-authoring-target.md
  - 0043-usd-material-portable-glsl-seam.md
---

# ADR-0044: Asset-Import Backend Selection — Priority Registry + cgltf glTF Path

## Status

Accepted. Amended by [ADR-0078](0078-mesh-import-in-the-sdk.md), which moved the
registry into the SDK and made the glTF backend part of every build.

## Context

The importer chose a backend from the file extension, one per type. Reading glTF
with cgltf, a single MIT-licensed header, as well as with Assimp gave one extension
two backends.

## Decision

- **A registry with priorities** (`BackendRegistry` in
  `runtime/import/ImportSource.hpp`). Each backend returns a score for a path, and
  the highest positive score wins. `--backend <name>` overrides the choice.
- **The built-in glTF backend outranks Assimp for glTF.** Assimp reads other
  formats.
- **Registration is explicit.** `builtinBackends()` returns the built-in set, and a
  host adds others with `addAssimpBackend()` and `addUsdBackend()`. Nothing depends
  on static initialization order.
- **A comparison test** loads one glTF file through both backends and requires the
  same triangle, camera and light counts and the same material factors. It ignores
  vertex order and material names. It also ignores the material count, because
  Assimp adds a default material.

## Consequences

- glTF import needs no external library.
- A new backend is one registration, with no dispatch code to edit.
- A regression in either glTF reader fails the comparison.

## Related

- [Mesh import](../../reference/subsystems/asset-import.md)
- [ADR-0022: Second ScriptEngine backend](0022-scriptengine-second-backend-swap-test.md)
- [ADR-0042: Authoring target](0042-authoring-target.md)
- [ADR-0043: USD materials](0043-usd-material-portable-glsl-seam.md)
