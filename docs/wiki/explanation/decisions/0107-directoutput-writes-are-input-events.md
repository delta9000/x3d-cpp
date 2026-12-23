---
title: "ADR-0107: directOutput writes are input events"
summary: "A Script's directOutput write is an input event of the current cascade, sent when the function returns."
tags: [adr, scripting, event-cascade, directoutput, conformance]
updated: 2026-12-23
related:
  - ../../reference/subsystems/system-script.md
  - ../../reference/script-api.md
  - 0029-directoutput-non-routable.md
---

# ADR-0107: directOutput writes are input events

## Status

Accepted. Supersedes [ADR-0029](0029-directoutput-non-routable.md).

## Context

ADR-0029 made a `directOutput` write to another node a bare value mutation
that sent no event, following SAI 19775-2 §4.5.2 over 19775-1 §29.2.6. In
practice that write reached only a static field's setter:

| Target | Under ADR-0029 |
|---|---|
| Static `inputOnly` field (`set_fraction`) | The setter ran the node's handler. |
| `inputOutput` field (`translation`) | Stored, with no event, so ROUTEs from `translation_changed` stayed silent. |
| Another Script's input author field | Stored, but that Script's function never ran. |
| Delivery taps, X3DRC observers | Saw nothing. |

§29.2.6 says a Script with direct outputs sends input events to the fields
it writes, as part of the current cascade. The ECMAScript binding (ISO/IEC
19777-1 §4.3.5.2.2) adds when: the events are sent when the script function
completes, and several assignments to one field send only the last value.
§4.5.2 of 19775-2 describes access from outside the scene, which is what the
x3dom `setFieldValue` tests ADR-0029 cited exercised. X_ITE also routes a
Script's field assignment.

## Decision

`SaiContext::setField` on another node holds the write; it does not touch
the node:

1. An unknown or `outputOnly` field, or a value of the wrong type, is dropped
   at the call. The `directOutput` gate still throws first.
2. Writes to the same field coalesce to the last value, kept in first-write
   order.
3. `ScriptSystem` calls `SaiContext::commitDirectWrites` when each script
   function returns or throws (`initialize`, `prepareEvents`, an input
   function, `eventsProcessed`, `shutdown`). Each held write becomes
   `postEvent` in the cascade that ran the function, so input filters, the
   setter, the node's handlers, another Script's input function, field
   listeners and the ROUTEs from the field all see an ordinary input event.

Until the function returns, a read of the field gives its previous value.
When a context with Scripts retires, it drops events still queued (the host
may already have destroyed their nodes), runs the scripts' `shutdown()` and
then drains the cascade once, so writes made there still arrive. A context
without Scripts delivers nothing at retirement.

A write to the Script's own fields is unchanged: it is posted at once.

## Consequences

**Positive:**

- A Script can drive an interpolator, a Transform with dependent ROUTEs, or
  another Script, as authored content expects.
- Hosts and X3DRC clients observing a field see directOutput writes.
- Every script language (Duktape, QuickJS, Java over X3DRC) shares the rule,
  because the commit happens in `ScriptSystem`.

**Trade-offs / costs:**

- A script that writes a field and reads it back in the same function sees
  the old value, as §4.3.5.2.2 requires and unlike X_ITE.
- The SAI §4.5.2 wording still disagrees with §29.2.6; this runtime follows
  §29.2.6 and 19777-1 for Scripts.

## Related

- [Script execution](../../reference/subsystems/system-script.md)
- [Script ECMAScript API](../../reference/script-api.md)
