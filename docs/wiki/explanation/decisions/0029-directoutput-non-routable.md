---
title: "ADR-0029: directOutput Writes Are Non-Routable (SAI §4.5.2 Governs)"
summary: "Superseded rule that a Script's directOutput write changes a field without sending an event."
tags: [adr, scripting, event-cascade, sai, directoutput, conformance]
updated: 2026-12-23
related:
  - 0107-directoutput-writes-are-input-events.md
  - ../../reference/subsystems/system-script.md
---

# ADR-0029: directOutput Writes Are Non-Routable (SAI §4.5.2 Governs)

## Status

Superseded by [ADR-0107](0107-directoutput-writes-are-input-events.md): a
directOutput write is an input event in the current cascade.

## Context

Two parts of the standard disagree about a Script that writes another node's field
through `directOutput`. ISO/IEC 19775-1 §29.2.6 says the write is an input event in
the current cascade. ISO/IEC 19775-2 §4.5.2 says it generates no event. Reports
from X3DOM and other implementations matched the second reading.

## Decision

The runtime followed 19775-2: the write changed the stored value and fired no
ROUTE. Only the Script's own output fields sent events.

## Consequences

A write to a field such as `translation` fired no ROUTE, and a write to another
Script's input never ran that Script. ADR-0107 returned to the §29.2.6 reading.

## Related

- [Script runtime](../../reference/subsystems/system-script.md)
