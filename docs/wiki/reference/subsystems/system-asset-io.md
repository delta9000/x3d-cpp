---
title: Asset resolution
summary: AssetResolver carries URL bytes and status through a host callback, with local-file and libcurl HTTP/FTP implementations.
tags: [subsystem, seam, asset-resolver, io, libcurl, file, ftp]
updated: 2026-12-04
related:
  - ../../explanation/architecture.md
  - ../seam-matrix.md
  - ../../explanation/decisions/0023-assetresolver-second-backend-swap-test.md
  - ../../explanation/decisions/0022-scriptengine-second-backend-swap-test.md
  - extract.md
  - ext-firewall.md
  - ../runtime-session.md
---

# Asset resolution

`AssetResolver` maps `(url, AssetKind)` to `AssetResult`: bytes and one of
`Ready`, `Pending`, or `Failed`. Its definition is in
`runtime/extract/AssetResolver.hpp`. The host owns loading policy.

- `AssetResolverWithBase(url, kind, baseUrl)` is an optional contextual
  callback on `SessionOptions` (`assetResolverWithBase`), `attachLoadSensors`,
  and `LoadSensorSystem`.
- The URL stays as authored. `baseUrl` is the source base of the requesting
  node, with the configured base as fallback when the node has no recorded
  provenance.
- A session's `ScriptSystem` also uses it, with `AssetKind::Script`, unless
  `SessionOptions::scripts.resolver` is set.
- LoadSensor prefers this callback over the plain resolver, including for
  movie URLs it watches, and its Ready memo keys on base, URL, and asset kind.
- `RuntimeSession` adapts the preferred byte callback for its external geometry
  resolver. [External geometry contract](extract-geometry.md#external-geometry)
- Hosts that fetch movie frames themselves can read `TextureRef::baseUrl`; the
  SDK has no movie fetch loop.
- The paired parse-time loaders keep passing source-relative resolved URLs to
  the plain callback.
- See [ADR-0063](../../explanation/decisions/0063-resolver-base-urls.md).

## Resource requests

`ResourceRequest` is the provenance-carrying request shape for new consumers
([ADR-0079](../../explanation/decisions/0079-resource-requests-and-typed-diagnostics.md)).

| Field | Meaning |
|---|---|
| `url` | One authored entry, verbatim; never joined with the base |
| `baseUrl` | Directory of the document that authored the entry |
| `kind` | `AssetKind` of the request |
| `source`, `field` | Authoring node (borrowed for the call) and field name |
| `candidate`, `candidates` | Position in the authored list, and its size |

`AssetKind::Anchor` marks a candidate included in a host navigation handoff.
The SDK never fetches it through `AssetResolver` or `ResourceResolver`. See
[Anchor activation](../runtime-session.md#anchor-activation).

| Helper | Behaviour |
|---|---|
| `ResourceResolver` | `AssetResult(const ResourceRequest &)`; the same Ready/Pending/Failed contract as the request's kind |
| `resourceResolverFrom(AssetResolverWithBase)` / `(AssetResolver)` | Adapts an older callback; null in, null out |
| `resolveCandidates` | Tries non-empty entries in authored order; first Ready or Pending wins; a null resolver answers Pending |

`ResourceDiagnostic` is the typed failure report: `reason` (`Unresolved`,
`Pending`, `Malformed`, `Unsupported`, `Cycle`, `Source`), `sourceUrl`, `url`,
`nodeType`, `nodeDEF` and `field`. Inline and PROTO warnings and external
geometry refusals carry one. Anchor viewpoint misses appear in the session's
`anchorDiagnostics()` list.
[Inline expansion](inline-expand.md#fetched-and-runtime-diagnostics) ·
[External geometry](extract-geometry.md#external-geometry)
`StbttFontLibrary` sends FontLibrary urls as ResourceRequests with
`AssetKind::Font` and reports failures as ResourceDiagnostics
([Font metrics](system-font-metrics.md#fontlibrary-x3d-41)).

## Invocation contracts

Render-time callers can receive `Pending` and retry later. Document loads
treat it by kind: a pending Inline stays unloaded and a session asks again on a
later tick ([Pending content](inline-expand.md#pending-content)); a pending
EXTERNPROTO makes its Inline pending, or in the top-level document makes the
load report `Status::Pending`; a pending Script url is offered again on a later
tick. `Failed` tries the next URL. Do not
turn a pending result into permission to use another resolver.

`runtime/parse/AssetDocumentResolvers.hpp` composes paired Inline and
EXTERNPROTO loaders. The pair preserves resolver policy and fetched-source
bases through nested loading and declaration caching. See
[recursive asset loader policy](asset-loader-policy.md).

## Scheme routing

`makeSchemeRouter` in `runtime/extract/SchemeRouter.hpp` dispatches by URL
scheme. Unknown schemes use the configured fallback or fail. Register the
schemes your application permits; routing does not add transport support.

## File resolver

`runtime/io/file/FileResolver.hpp` confines reads to a configured root. It
canonicalizes paths and checks containment, including symlink resolution.
The default parse helpers also apply local-path confinement.

## HTTP and FTP

Enable `X3D_CPP_BUILD_CURL` to build `x3d_curl`.
`runtime/io/curl/HttpResolver.hpp` exposes `makeHttpResolver()` and
`makeFtpResolver`. Both perform synchronous requests through libcurl.

HTTP permits HTTP/HTTPS only, including redirects; FTP has a separate protocol
allowlist. The adapters apply byte and time bounds, a redirect cap, and
post-DNS address checks. With `allowPrivateNetworks=false`, environment proxies
are disabled and connections to classified private or reserved addresses fail.
Opting into private networks also permits environment proxies.

## Consumers and evidence

The CPU reference host composes file, HTTP, HTTPS, and FTP routes with the
stb byte decoder. `runtime/io/tests/asset_resolver_swap_test.cpp` checks HTTP
fixture bytes and missing assets. Despite its historical name, it is an HTTP
contract test. `runtime/io/tests/file_resolver_test.cpp` checks confined files;
`runtime/io/curl/tests/` checks HTTP address and transport policy.

For conformance status, see the [findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml).
The [decision record](../../explanation/decisions/0023-assetresolver-second-backend-swap-test.md)
contains the transport decision and its amendment.

## Related

- [Architecture](../../explanation/architecture.md)
- [Seam matrix](../seam-matrix.md)
- [ADR-0022: Second ScriptEngine Backend (QuickJS) + Behavioral Swap-Test as the Genericity Proof](../../explanation/decisions/0022-scriptengine-second-backend-swap-test.md)
- [Extraction pipeline](extract.md)
- [Ext firewall](ext-firewall.md)
