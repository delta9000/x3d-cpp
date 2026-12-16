---
title: "ADR-0103: Script world requests go to the host"
summary: Browser.loadURL and replaceWorld are queued and handed to the host after the tick; replaceWorld's nodes become the next world through codec::documentFromNodes, a write-and-reparse copy that shares no node with the running scene.
tags: [adr, script, runtime-session, c-api]
updated: 2026-12-05
related:
  - ../../reference/script-api.md
  - ../../reference/runtime-session.md
  - ../../reference/c-api/index.md
  - 0102-scripts-in-sessions.md
---

# ADR-0103: Script world requests go to the host

## Status

Accepted

## Context

A Script's `Browser.loadURL` and `Browser.replaceWorld` (ISO/IEC 19777-1
clause 6) end the running world. Doing that inside the runtime would mean
tearing down the scene, every system and the render feed while the event
cascade that made the call is still running, with the calling Script among
the nodes being destroyed. Loading a url is host work: the runtime does no
I/O of its own, and only the host knows whether a url is a world to load in
place or a page to open (§9.4.1 treats Anchor urls the same way).

`replaceWorld` names nodes that are still part of the running world, or that
the Script made. A new world built from those very nodes would share them,
and their field listeners, route endpoints and system registrations, with a
session that is about to be destroyed.

## Decision

| Piece | Behaviour |
|---|---|
| Queue | `ScriptSystem` records each call as a `BrowserRequest` (`runtime/script/BrowserHooks.hpp`): kind, calling Script, url and parameter lists or nodes, the Script's document directory and the scene's author-field store. At most 256 per tick |
| Hand-off | `RuntimeSession::tick` passes the requests to `ScriptOptions::browserHandler` after the tick, in call order. The C ABI forwards them to `x3d_session_options.browser_handler` |
| No handler | The calls throw in script code, so a Script can tell that nothing will act on them |
| The next world | `codec::documentFromNodes` writes the nodes as an XML document with their author fields and parses it back against the request's base url and the host's resolvers. The copy shares no node with the running scene. The C ABI exposes it as `x3d_world_document` |

The same helper serves any other caller that turns a node list into a world,
X3DRC included, so there is one replaceWorld path.

## Consequences

- The runtime never swaps worlds mid-cascade, and a host keeps one rule: a
  session's world is the document it was created from.
- ROUTEs do not survive `replaceWorld`: a node list carries none, as in the
  standard's signature.
- The copy costs one write and one parse of the new world, paid only when a
  Script replaces the world.
- `importDocument` is not provided: it takes a W3C DOM `Document`, and the
  runtime has no DOM binding.

## Related

- [Script ECMAScript API](../../reference/script-api.md#world-requests)
- [RuntimeSession and SessionOptions](../../reference/runtime-session.md#scripts-in-a-session)
- [C API](../../reference/c-api/services.md#scripts)
- [ADR-0102: Scripts in sessions and the C ABI](0102-scripts-in-sessions.md)
