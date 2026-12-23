---
title: "ADR-0096: Scene suite assertions come from the specification, recordings only detect change"
summary: "End-to-end scenes carry assertions written from the standard's text before the scene is first run."
tags: [adr, testing, conformance, scene-suite, event-cascade]
updated: 2026-12-23
related:
  - ../../reference/scene-suite.md
  - ../../how-to/add-a-scene-to-the-suite.md
  - ../../reference/subsystems/event-cascade.md
  - 0009-sim-snapshot-diff.md
---

# ADR-0096: Scene suite assertions come from the specification, recordings only detect change

## Status

Accepted

## Context

The generated bindings fix structure, and the archive sweep shows every valid
file parses. Neither says a node behaves as ISO/IEC 19775-1 requires: event
timing, cascades, sensors, and what the render feed exposes. A scene per
behaviour with a golden output would cover that, but a golden captured from the
runtime records its bugs as expected values. The risk grows when many scenes
are written quickly.

`x3d sim` already traces field changes by snapshot-diff
([ADR-0009](0009-sim-snapshot-diff.md)). That trace cannot see an event that
repeats a value, nor the order of events in a tick, and its runtime wiring is a
hand-kept list that differs from `attachStandardRuntime`.

## Decision

- Each scene under `tests/scenes/` has two kinds of expectation, kept apart.
  Assertions in `<name>.yaml` are derived from clause text and each cites its
  clause. `<name>.recorded.json` is captured from the runtime and only detects
  change.
- Assertions are written before the scene is run. `scene_suite.py lint` needs
  no build, so an author can work without a runner.
- A failed assertion is settled against the clause text: correct the
  assertion, or record a finding and mark the assertion with `finding: ID`.
  A marked assertion that starts to hold fails the check, so a fix removes its
  marker.
- A mutation check rejects a scene whose assertions all hold with its ROUTEs
  removed, its inputs dropped and its clock frozen.
- `x3d_scene_run` drives a `RuntimeSession`, the path an embedder uses, and
  reads events through `EventCascade::addDeliveryTap`: a list of read-only
  taps called for each admitted delivery. The field-observer slot stays with
  dirty tracking.

## Consequences

- A recorded file can be regenerated freely; a reviewer reads assertion
  changes, not recordings.
- An author needs the clause text at hand. An assertion written from memory
  of the specification is not evidence.
- The tap adds one empty-vector loop per delivery when no tap is installed.
- A system that writes a field with `writeField` appears in the field trace
  and not in the event log.
- `x3d sim` and its goldens are unchanged.

## Related

- [Scene suite](../../reference/scene-suite.md)
- [Add a scene to the suite](../../how-to/add-a-scene-to-the-suite.md)
- [Event cascade](../../reference/subsystems/event-cascade.md)
