---
title: "ADR-0114: Typed animation delivery in the event cascade"
summary: "Carry common animation values inline through the same FIFO, timestamp guards and observer order as reflected events."
tags: [adr, event-cascade, performance]
updated: 2026-12-11
related:
  - ../../reference/subsystems/event-cascade.md
  - 0107-directoutput-writes-are-input-events.md
---

# ADR-0114: Typed animation delivery in the event cascade

## Status

Accepted

## Context

A looping TimeSensor driving position and orientation produces nine field
writes on an ordinary tick. The cascade already binds ROUTE destinations to
endpoint indexes. It still boxes the values, validates the same generated
fields and dispatches through reflection on each pass. A vector or rotation
can require a heap allocation even when no listener reads it.

The order of those writes is observable. A handler can read an earlier value,
post another event, drain the queue or replace a ROUTE. Evaluating a whole
chain as a unit would let a later write overtake events already in the queue.
Compiling every edge at graph construction would also need to account for
author fields and per-instance extension tables that can change independently
of the ROUTEs.

## Decision

Specialize individual deliveries on the existing FIFO. Carry the concrete
clock and interpolator values inline and bind the generated setter and short
fan-out when an endpoint first receives an event. Check the graph revision
and concrete node type again at delivery. Use the ordinary delivery path
whenever those checks or the field's admission conditions require it.

## Consequences

The two representations share the field and ROUTE stamps for the whole
timestamp. The installed input handler still reads live keys. A listener
receives the value that was admitted, even if a nested drain has since
changed storage. The cascade checks eligibility on every arrival. A graph
edit costs a fresh binding on the next use of each affected delivery path.

Instances share generated field metadata by concrete type and canonical
name. Both delivery paths use one ordered list of edge indexes per bound
source. On the B10 grid, 30,000 endpoints use 12 generated field records.
The endpoint and dispatch records together occupy 120 bytes per endpoint,
down from 208 bytes on x86-64.

The 50 × 50 grid drives each Transform from its own looping TimeSensor
and two interpolators. The CAVE benchmark ran at 90 Hz with picking and
wand input off. Each measurement is the median of three Release runs on
a Ryzen 9 3900X. Steady tick time excludes delta and uses the per-run
median of 600 frames after 30 warm-up frames.

| B10 measurement | Original typed delivery | Shared bindings |
|---|---:|---:|
| First tick including delta | 25.26 ms | 19.46 ms |
| Steady tick | 3.8243 ms | 3.8381 ms |
| Peak RSS | 65.6 MiB | 63.1 MiB |

## Related

- [Event cascade](../../reference/subsystems/event-cascade.md)
- [ADR-0107 on Script direct outputs](0107-directoutput-writes-are-input-events.md)
