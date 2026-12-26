---
title: "ADR-0063: Resolver base URLs"
summary: Optional resolver callbacks receive the base URL of the file a node came from, so hosts need not rewrite urls.
tags: [adr, textures, io, sdk]
updated: 2026-12-26
related:
  - ../../reference/subsystems/extract-textures.md
  - ../../reference/subsystems/system-asset-io.md
  - ../../reference/seam-matrix.md
---

# ADR-0063: Resolver base URLs

## Status

Accepted

## Context

A relative url means something different in each source file. The resolver callbacks
received only the url, so a host had to rewrite every url before creating a session
and again for each Inline that loaded later. The scene already records where each
node came from.

## Decision

- `TextureResolverWithBase(url, baseUrl)` and
  `AssetResolverWithBase(url, kind, baseUrl)` are optional session settings. Where
  given, they replace the plain callback, which is unchanged.
- The url arrives as authored. The base is the node's entry in
  `Scene::nodeBaseUrls`, even if empty, and otherwise the session's `baseUrl`.
  A document the host parses without a base has an unknown one, which counts as
  no entry.
- Results are remembered per base and url.
- `TextureRef` also exposes `baseUrl`, for hosts that fetch movies themselves.
- The host still joins urls, performs I/O and confines paths. A base does not make a
  path safe.

## Consequences

- Hosts can load relative urls correctly, including those of Inlines that load
  later.
- Existing callbacks keep working.

## Related

- [Texture, material and light extraction](../../reference/subsystems/extract-textures.md)
- [Asset resolution](../../reference/subsystems/system-asset-io.md)
- [Seam matrix](../../reference/seam-matrix.md)
