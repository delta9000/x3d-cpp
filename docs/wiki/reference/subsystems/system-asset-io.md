---
title: Asset resolution
summary: AssetResolver carries URL bytes and status through a host callback, with local-file and libcurl HTTP/FTP implementations.
tags: [subsystem, seam, asset-resolver, io, libcurl, file, ftp]
updated: 2026-12-24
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

`AssetResolver` maps `(url, AssetKind)` to `AssetResult`: bytes, an optional
final URL and one of `Ready`, `Pending`, or `Failed`. Its definition is in
`runtime/AssetResolver.hpp`. The host owns loading policy.

- `AssetResolverWithBase(url, kind, baseUrl)` is an optional contextual
  callback on `SessionOptions` (`assetResolverWithBase`), `attachLoadSensors`,
  and `LoadSensorSystem`.
- The URL stays as authored. `baseUrl` is the source base of the requesting
  node, with the configured base as fallback when the node has no recorded
  provenance.
- A session's `ScriptSystem` also uses it, with `AssetKind::Script`, unless
  `SessionOptions::scripts.resolver` is set.
- `AssetResult::finalUrl` names where the bytes came from when that differs
  from the request, such as the end of a redirect chain. X3D documents, glTF
  models and 3D Tiles content resolve their own relative URLs against it. The
  curl resolver sets it after a redirect. Other kinds ignore it.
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

## autoRefresh

§9.3.2 `autoRefresh` > 0 reloads a url node's content every that many seconds,
until `autoRefreshTimeLimit` has passed since the load that opened the refresh
window (0 = no limit). `load` FALSE, an empty url, or `autoRefresh` 0 refresh
nothing; a url change or `load` FALSE closes the window and the next load opens
a new one. Both fields are read live each tick. `UrlRefreshTimer`
(`runtime/events/UrlRefreshSystem.hpp`) holds this rule for one node.

`UrlRefreshSystem` runs it for every url node except Script and Anchor
(an Anchor's url is a link). `attachStandardRuntime` installs it ahead of the
loaders (`attachUrlRefresh(scene, ctx)` alone). It loads nothing: a due refresh
bumps `generation(node)` and `revision()`, and marks the node `DirtyField`. Its
window opens when it first sees the node with `load` TRUE and a url. Each
loader then asks its resolver again, from the top of the url list:

| Node | Loader | On a refresh |
|---|---|---|
| Script | `ScriptSystem` (own `UrlRefreshTimer`, window opened by a successful load) | Shuts down, loads and re-initializes ([Script](system-script.md)). |
| Inline, InlineGeometry | `InlineRuntimeSystem` | Unloads the content and loads the url again; a Pending answer leaves it unloaded until Ready, as for a url change. |
| AudioClip, BufferAudioSource (url), MovieTexture audio | `SoundSystem` | Decodes again and rewires the receivers to the new Buffer; the old Buffer plays while the fetch is Pending and stays when it fails. |
| ImageTexture, ImageTexture3D, ImageCubeMapTexture | `SceneExtractor` | Re-resolves the url through the TextureResolver and publishes the material as updated; the previous surface stays while the answer is Pending or Failed. |
| MovieTexture video | host | `TextureRef::refreshGeneration` changes, and the material is published as updated: a host that decodes the movie opens it again. |
| ShaderPart, ShaderProgram, PackagedShader | `SceneExtractor`, `ShaderSystem` | Re-selects the shaders of the Appearances using the node, fetching their part urls again, and re-reports validity. |
| FontLibrary | host font backend | `FontLibraryDesc::refreshGeneration` changes, so `StbttFontLibrary::update` loads the library again. |

A host that caches by url needs to know that a request wants newer bytes.
During such a request `extract::RefreshScope::current()`
(`runtime/AssetResolver.hpp`) is a number above 0, larger for a later refresh of
any node and the same each time one refresh asks again. For every other request
it is 0. The cache fetches the url again when the number is above the one its
bytes were fetched for, and answers `Pending` meanwhile. The documents an Inline loads
while it is refreshed carry its number. A C resource handler
calls `x3d_resource_reply_refresh`, and a texture decoder reads
`x3d_texture_pixels.refresh`. `TextureRef::refresh` (C: `x3d_texture_data.refresh`)
is the number for a host that loads a texture's url itself.

`TextureRef::refreshGeneration` (C: `x3d_texture_data.refresh_generation`)
is set on every url texture, so a host that caches decoded images by url can
tell a refresh apart.

## Scheme routing

`makeSchemeRouter` in `runtime/extract/SchemeRouter.hpp` dispatches by URL
scheme. Unknown schemes use the configured fallback or fail. Register the
schemes your application permits; routing does not add transport support.

## File resolver

`runtime/io/file/FileResolver.hpp` confines reads to a configured root. It
canonicalizes paths and checks containment, including symlink resolution.
It reads regular files only, up to `maxBytes` (256 MiB, the last argument of
each `make…` function); a larger file answers `Failed`. The default parse
helpers apply the same confinement and also skip anything that is not a regular
file, under `ParseLimits::maxInputBytes`.

## HTTP and FTP

Enable `X3D_CPP_BUILD_CURL` to build `x3d_curl`.
`runtime/io/curl/HttpResolver.hpp` exposes `makeHttpResolver()` and
`makeFtpResolver`. Both perform synchronous requests through libcurl.

HTTP permits HTTP/HTTPS only, including redirects; FTP has a separate protocol
allowlist. Both take an `HttpResolverOptions`: `maxBytes` (256 MiB) per
response, `timeoutSeconds` (30) per transfer, `maxRedirects` (5) and
`allowPrivateNetworks` (false). Addresses are checked after DNS resolution. With `allowPrivateNetworks=false`, environment proxies
are disabled and connections to classified private or reserved addresses fail.
Opting into private networks also permits environment proxies.

A request blocks its caller for up to `timeoutSeconds`, and a url list or a
scene with many urls repeats that. A host that ticks on a frame thread fetches
in the background and answers `Pending`
([how-to](../../how-to/supply-resources.md#load-slowly-without-blocking)).

## Consumers and evidence

The CPU reference host composes file, HTTP, HTTPS, and FTP routes with the
stb byte decoder. `runtime/io/tests/asset_resolver_swap_test.cpp` checks HTTP
fixture bytes and missing assets. `runtime/io/tests/file_resolver_test.cpp` checks confined files;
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
