---
title: "ADR-0064: Pointing sensors without navigation"
summary: "A host with its own navigation can still use the runtime's pointing sensors, and can ask which sensors a pick would activate."
tags: [adr, pointing, session, consumer]
updated: 2026-12-23
related:
  - 0084-independent-interaction-systems.md
  - ../../reference/subsystems/system-pointing.md
  - ../../reference/seam-matrix.md
---

# ADR-0064: Pointing sensors without navigation

## Status

Superseded in part by [ADR-0084](0084-independent-interaction-systems.md):
`SessionOptions::interaction` replaced the `interactive` and `pointingSensors` flags,
and `attachInteraction` replaced `attachPointingSensors`. The
`RuntimeSession::pointingSensors` query stands.

## Context

A host with its own navigation could not install pointing sensors without the
runtime's navigation. Before claiming a button press for itself, it also had to
repeat the runtime's rule for finding the sensors under the pointer.

## Decision

- Pointing sensors can be installed without navigation.
- `RuntimeSession::pointingSensors(pick)` returns the sensors a new press would
  activate, using the same code as activation. It changes nothing and accepts a pick
  the host already has. It returns several nodes when several sensors tie, and none
  for a miss.

## Consequences

- A host decides who gets a press with
  `!session->pointingSensors(session->context().pick(ray)).empty()`.
- The result points into the scene. Pick again after the scene changes.

## Related

- [Pointing-device sensors](../../reference/subsystems/system-pointing.md)
- [Seam matrix](../../reference/seam-matrix.md)
