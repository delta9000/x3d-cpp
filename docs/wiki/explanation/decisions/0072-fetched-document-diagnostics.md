---
title: "ADR-0072: Fetched document diagnostics"
summary: Warnings from files that a scene loads reach the host with the url of the file they came from.
tags: [adr, inline, proto, diagnostics]
updated: 2026-12-23
related:
  - 0079-resource-requests-and-typed-diagnostics.md
  - ../../reference/subsystems/parse-readers.md
  - ../../reference/subsystems/inline-expand.md
---

# ADR-0072: Fetched document diagnostics

## Status

Accepted. [ADR-0079](0079-resource-requests-and-typed-diagnostics.md) adds typed
diagnostics to the same lists.

## Context

Loading an Inline or EXTERNPROTO returned only its content. The warnings from
parsing that file were dropped, and an Inline refused because of a cycle gave no
reason.

## Decision

- Warnings from a loaded file join the parent document's `inlineWarnings` or
  `protoWarnings` as `SourceWarning`, with the file's url in front. Nested loads keep
  the whole chain.
- Several instances of one EXTERNPROTO report its file's warnings once.
- Only the file that was used reports. A failed url that a later one replaced stays
  silent.
- An Inline refused as a cycle records a `Cycle` warning with the url.
- `RuntimeSession::tick` adds warnings from loads at run time to
  `session.document().inlineWarnings`.

## Consequences

- Hosts read one list, before and after the scene starts running, and remember how
  far they have read. Unloading an Inline removes no warnings.
- A host that calls the asset loader's Inline callback itself has to catch
  `InlineCycleError`.

## Related

- [Parse readers](../../reference/subsystems/parse-readers.md)
- [Inline expansion](../../reference/subsystems/inline-expand.md)
