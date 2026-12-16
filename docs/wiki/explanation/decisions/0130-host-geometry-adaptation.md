---
title: "ADR-0130: Adapt foreign geometry in the C host"
summary: "C hosts can map private geometry syntax to ExternalGeometry and decode it through the existing C callbacks."
tags: [adr, c-api, ext-firewall, geometry]
updated: 2026-12-16
related:
  - ../../reference/c-api/render-feed.md
  - ../../reference/subsystems/ext-firewall.md
  - ../../reference/seam-matrix.md
---

# ADR-0130: Adapt foreign geometry in the C host

## Status

Accepted. Uses existing C ABI types and functions.

## Context

CAVEOS reads X3DOM and InstantReality `BinaryGeometry`. Its XML adapter
used to insert a private EXTERNPROTO and install a native declaration and
clone factory inside the C adapter. Its decoder used the runtime's document
base to find one XBGF asset or several typed buffers. Both operations must
also work in documents fetched after the initial load.

Since #562 the single C++ `MeshBuildOptions::externalGeometryResolver`
takes an `ExternalGeometryRequest`. The C adapter already forwards the
source base, type name, URLs and content type and accepts a packed mesh.
The C request omits private attributes such as `coordType` and `index`.
Session field reads from the callback return `X3D_ERR_BUSY`. A host can
keep those attributes itself.

## Decision

Support [host document adaptation](../../reference/c-api/render-feed.md#host-document-adaptation)
as a composition of existing hooks. Transform the bytes the host owns at
the top level and in its load and session resource handlers. Use the
[extension loader](../../reference/subsystems/ext-firewall.md#c-abi) to
expand the built-in geometry URN. Carry a host descriptor key in the
instance's `url`. Resolve the original buffers and return the mesh from
`external_geometry`.

This keeps dialect syntax and codecs outside core
([ADR-0001](0001-ext-firewall.md)). The runtime owns expansion, source
provenance, pending retries and mesh validation. C only marshals their
inputs and outputs ([ADR-0122](0122-api-roles.md)). The
[seam matrix](../../reference/seam-matrix.md) already covers host byte
resolution. STL and the host triangle decoder exercise the existing
geometry contract. There is no second backend requiring a parser plugin.

| Alternative | Trade-off |
|---|---|
| Keep it host-side with a patched loader | Staging private C++ files ties the host to each internal refactor. A host-side byte transform works with the installed C library ([ADR-0127](0127-install-ships-the-c-abi.md)). |
| Add a document filter or a C native-node registry | A filter repeats the host's access to its bytes. A registry would need a stable field model, clone and lifetime rules for a single dialect. |
| Leave a private EXTERNPROTO unresolved | Useful for simple geometry instances, but depends on resolution failing and can produce diagnostics. The built-in URN expands normally inside fetched PROTO bodies and composes with the CAVE nodes. |
| Bake standard geometry into the document | Portable for interchange, but would require all buffers before parsing, expand binary data to text and lose lazy mesh delivery. |

## Consequences

No ABI increment, installed C++ headers, new version node or generated
node is required. The original attribute table and byte cache belong to
one host world. A document saved with private keys requires those
descriptors to reload. A host that needs portable output must export the
geometry or save its original source. Custom decoding replaces the default
STL handler for that session. Native registration of arbitrary node
behavior remains C++ only.
