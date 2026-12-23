---
title: "ADR-0009: sim Uses Snapshot-Diff Field Tracing"
summary: "x3d sim finds changed fields by comparing snapshots after each tick and leaves the cascade's only observer slot to dirty tracking."
tags: [adr, sim, snapshot-diff, field-tracer, cascade-observer]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/cli-suite.md
  - ../../reference/subsystems/event-cascade.md
---

# ADR-0009: sim Uses Snapshot-Diff Field Tracing

## Status

Accepted (2026-06-20)

## Context

`x3d sim` prints the fields that change on each tick. The event cascade offers
one observer slot, and `X3DExecutionContext` uses it to feed dirty tracking. A
tracer that took the slot would leave transforms and bounds stale.

## Decision

After each tick `x3d::sim::FieldTracer` reads every readable non-node field
through reflection and reports the values that differ from the last snapshot.
Nodes are named by DEF, or by type and document-order index, so a trace is the
same on every run.

## Consequences

**Positive:**

- The tracer needs no access to runtime internals.
- Sensor and interpolator outputs appear without special handling, because the
  cascade stores them in fields.

**Trade-offs / costs:**

- Each tick formats every watched field, which suits a test tool and not a
  frame loop.
- Two changes to one field within a tick appear as one, and state that a System
  keeps outside node fields is not shown.

## Related

- [Architecture](../architecture.md)
- [CLI suite](../../reference/subsystems/cli-suite.md)
- [Event cascade](../../reference/subsystems/event-cascade.md)
- `tools/x3d-cli/sim_tracer.hpp`
