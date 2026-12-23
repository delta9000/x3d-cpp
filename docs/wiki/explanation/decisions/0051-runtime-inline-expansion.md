---
title: "ADR-0051: Deferred Inline expansion uses the parse resolver and live runtime enrollment"
summary: Inlines load and unload while a scene runs, through the same resolver the parser uses.
tags: [adr, inline, networking, immersive]
updated: 2026-12-23
related:
  - 0115-session-load.md
  - ../../reference/subsystems/inline-expand.md
  - 0017-inline-expansion-parse-time.md
---

# ADR-0051: Deferred Inline expansion uses the parse resolver and live runtime enrollment

## Status

Accepted. [ADR-0115](0115-session-load.md) narrows the extraction work after a load.

## Context

The parser expands an Inline through an `InlineResolver`, keeps its DEF names
separate and records its scene for IMPORT. An Inline whose `load` becomes TRUE later
has to give the same content, although the runtime has already built its indices,
routes and systems.

## Decision

**Loading.** `attachStandardRuntime` takes the resolver and base URL used for
parsing. `InlineRuntimeSystem` expands the Inline, connects IMPORT names and the
child's ROUTEs, and attaches the new nodes to every system. The next delta contains
the new shapes.

**Unloading.** `load` FALSE or any write to `url` removes the old content while its
nodes still exist:

1. Remove its routes and queued events, and block later events to its nodes.
2. Detach each node from its systems, binding stacks and indices, inner Inlines
   first.
3. Drop IMPORT names and release the child scene.

A changed url then loads through the resolver used the first time.

**Extraction** compares the shapes before and after. Old paths are removed before
new ones are added, because a new node can reuse a freed address.

## Consequences

- A host that wants run-time Inlines passes the resolver and base URL when it
  attaches the runtime.
- Nested Inlines load through the same resolver.
- Sound and physics stop using removed nodes at once. Handles inside those engines
  are freed with the engine.

## Related

- [Inline expansion](../../reference/subsystems/inline-expand.md)
- [ADR-0017: Inline expansion while parsing](0017-inline-expansion-parse-time.md)
