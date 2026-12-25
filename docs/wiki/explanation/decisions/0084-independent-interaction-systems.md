---
title: "ADR-0084: Independent interaction systems"
summary: Install pointer behavior independently, share target resolution with hosts, and hand off Anchor URLs with their source provenance.
tags: [adr, pointing, anchor, navigation, embedding]
updated: 2026-12-25
related:
  - 0064-pointing-without-navigation.md
  - 0079-resource-requests-and-typed-diagnostics.md
  - ../../reference/runtime-session.md
  - ../../reference/subsystems/system-pointing.md
---

# ADR-0084: Independent interaction systems

## Status

Accepted.

## Context

[ADR-0064](0064-pointing-without-navigation.md) lets a host retain pointing
sensors while it owns navigation. A CAVE host that also wants SDK Anchor
activation still has to attach the Anchor system itself and repeat its pick
path traversal before deciding who should handle a trigger. An Anchor in an
Inline child can author a relative URL that the host needs to resolve against
the child document. The original callback carries the URL list without that
source information.

## Decision

Pointing sensor, Anchor and navigation installation are independent choices.
Compose them in sensor, Anchor, navigation order through one set of options,
`SessionOptions::interaction`. Use the same target resolvers for a
host's fresh-press query and the systems' activation checks. An Anchor
counts as a sensor under §20.2.1: it hides the sensors in the groups above it, a
sensor in a group below it has priority, and a sensor directly in it is tied with
it, so a press activates both.

Use [ADR-0079](0079-resource-requests-and-typed-diagnostics.md) provenance for
each authored URL in an Anchor handoff. Report missing in-scene viewpoint
targets through the typed diagnostic channel while continuing candidate
selection.

## Consequences

A host can arbitrate a fresh press using an existing pick and let the SDK
dispatch sensors and Anchors while retaining its own navigation. The result
borrows scene nodes and describes the current pick, so the host must repeat
the query after changes that affect the pick or target selection. External URL
resolution, confinement, world loading, back history and window policy belong
to the host. The new fields extend `SessionOptions`, so native consumers must
rebuild.

## Related

- [RuntimeSession and SessionOptions](../../reference/runtime-session.md)
- [Pointing-device sensors](../../reference/subsystems/system-pointing.md)
