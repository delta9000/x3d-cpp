---
title: "ADR-0079: Resource requests and typed resource diagnostics"
summary: One provenance-carrying request shape for every asset consumer, and a typed diagnostic on the existing warning channels.
tags: [adr, io, inline, proto, diagnostics, sdk]
updated: 2026-12-02
related:
  - ../../reference/subsystems/system-asset-io.md
  - ../../reference/subsystems/inline-expand.md
  - 0063-resolver-base-urls.md
  - 0072-fetched-document-diagnostics.md
---

# ADR-0079: Resource requests and typed resource diagnostics

## Status

Accepted.

## Problem

[ADR-0063](0063-resolver-base-urls.md) gave textures and LoadSensor a base URL,
but each consumer grew its own callback shape (`TextureResolverWithBase`,
`AssetResolverWithBase`), and external geometry and Anchor still see a bare
URL. The CAVEOS trial confines every read to an operator-chosen root, so it
needs the authoring document's base, the authoring node and field, and the
candidate's place in the authored fallback list for every request.

[ADR-0072](0072-fetched-document-diagnostics.md) forwards fetched-document
warnings as prose. A host that counts failures by cause (unresolved, cycle,
child-document warning) has to parse that prose.

## Decision

`runtime/extract/AssetResolver.hpp` defines:

| Type | Role |
|---|---|
| `ResourceRequest {url, baseUrl, kind, source, field, candidate, candidates}` | One authored URL candidate with its provenance. `url` is verbatim; the SDK never joins it with `baseUrl`. `source` is borrowed for the call only |
| `ResourceResolver` | `AssetResult(const ResourceRequest &)`; same Ready/Pending/Failed contract as `AssetResolver` for the request's kind |
| `resourceResolverFrom(...)` | Adapts an `AssetResolverWithBase` or `AssetResolver` |
| `resolveCandidates(resolver, urls, request, &chosen)` | Asks each non-empty entry in authored order, stopping at the first Ready or Pending |
| `ResourceDiagnostic {reason, sourceUrl, url, nodeType, nodeDEF, field}` | Typed resource failure; `reason` is `Unresolved`, `Pending`, `Malformed`, `Unsupported`, `Cycle` or `Source` |

New consumers (external geometry, Anchor activation) take `ResourceRequest`.
Existing callbacks keep their signatures; the adapters cover hosts that wrote
them.

`InlineWarning` and `ProtoWarning` gain a `resource` member. Every Inline
warning and every `UnresolvedExtern` or `SourceWarning` PROTO warning fills it.
A warning forwarded from a fetched child document is typed `Source` with the
fetched URL, unless it was itself a typed resource failure in that child: then
it keeps its own reason, node and source base, so a cycle three documents deep
still reads as `Cycle`. `detail` keeps the prose it always had.
`InlineCycleError` carries the rejected URL.

`RuntimeSession::newInlineWarnings(cursor)` returns the Inline warnings
appended since a host-kept index, so a host consumes deferred-load reports
after each tick without re-reading the whole list.

## Boundaries

The SDK reports provenance; the host decides roots, canonicalization, network
denial and formats. A Pending or Failed answer never lets the SDK try a wider
root or another resolver.

## Verification

`inline_diagnostics_test.cpp` covers typed unresolved, cycle, source and nested
reasons, the EXTERNPROTO case, the `newInlineWarnings` cursor across a deferred
load, and `resolveCandidates` order, skipping and adapters.

## Related

- [Asset resolution](../../reference/subsystems/system-asset-io.md)
- [Inline expansion](../../reference/subsystems/inline-expand.md)
- [ADR-0063: Resolver base URLs](0063-resolver-base-urls.md)
- [ADR-0072: Fetched document diagnostics](0072-fetched-document-diagnostics.md)
