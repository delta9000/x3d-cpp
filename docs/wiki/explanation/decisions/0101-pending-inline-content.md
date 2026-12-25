---
title: "ADR-0101: Pending Inline content"
summary: An Inline or EXTERNPROTO whose bytes are still arriving stays pending without a warning and loads on a later tick.
tags: [adr, inline, asset-resolver, loadsensor, c-api]
updated: 2026-12-25
related:
  - ../../reference/subsystems/inline-expand.md
  - ../../reference/subsystems/asset-loader-policy.md
  - ../../reference/c-api/index.md
  - 0070-deferred-inline-loader-ancestry.md
  - 0079-resource-requests-and-typed-diagnostics.md
---

# ADR-0101: Pending Inline content

## Status

Accepted

## Context

Inline documents loaded through synchronous resolvers. An `AssetResolver`
could answer `Pending`, but the document loaders treated that as a failure of
the whole recursive load: the Inline got an unresolved warning and was never
asked for again. A browser cannot fetch synchronously, so a WebAssembly host
could not load any Inline. A native host with a network fetch had to block the
tick.

## Decision

`Pending` on an Inline means "not yet", not "failed".

| Piece | Behaviour |
|---|---|
| Loader | The asset Inline loader throws `InlinePendingError` when the Inline's document, or an EXTERNPROTO that document names, is pending. |
| Expansion | `expandInlines` leaves that Inline or InlineGeometry unexpanded, adds it to `Scene::pendingInlines`, and records no warning. Pending nested Inlines of a fetched document stay pending after their parent is spliced. |
| Runtime | `InlineRuntimeSystem` asks again once per tick. Content splices in on the tick it arrives; a failure is reported once and not asked again. `select` limits each pass to the Inlines that are due. |
| LoadSensor | A watched Inline with pending nested content stays loading. |
| Top-level EXTERNPROTO | The proto loader throws `ProtoPendingError`. `expandInstance` leaves the instance unexpanded with no warning and adds the URL to `Scene::pendingExternProtos`; `loadDocument` reports `LoadResult::Status::Pending` with the partial document. |
| C API | `x3d_resource_handler` returns READY, PENDING or FAILED. `x3d_load_options.resource_handler` and `x3d_session_options.resource_handler` route document fetches through it. The loader returns `X3D_PENDING` for a pending top-level EXTERNPROTO. |

The host keeps a URL's bytes after they arrive and answers the next request
from them. The runtime has no completion callback: polling once per tick keeps
loading on the session thread and inside the tick, so content arrives in the
same place in the event cascade as an Inline whose `load` turned TRUE.

## Consequences

- A browser host fetches with `fetch()` and answers from its cache, with no
  blocking and no threads.
- A pending Inline costs one handler call per tick until it resolves.
- A pending EXTERNPROTO in the top-level document holds back the whole
  document rather than splicing instances in later: instances are wired into
  ROUTEs, DEF names and Scripts at load, and a host reload once the
  declaration arrives is cheap because the host answers from its cache. Inside
  an Inline it makes the Inline pending, so the rest of the world runs.
- Text parsed at run time (`createX3DFromString`, `RuntimeSession::createNodes`)
  does not wait. An instance of a pending EXTERNPROTO is filled in once its nodes
  are in the scene.
- Parse-only callers see pending Inlines in `Scene::pendingInlines`, not in
  the warnings.

## Related

- [Inline expansion](../../reference/subsystems/inline-expand.md#pending-content)
- [Asset loader policy](../../reference/subsystems/asset-loader-policy.md)
- [C API](../../reference/c-api/index.md)
- [ADR-0070: Deferred Inline loader ancestry](0070-deferred-inline-loader-ancestry.md)
- [ADR-0079: Resource requests and typed resource diagnostics](0079-resource-requests-and-typed-diagnostics.md)
