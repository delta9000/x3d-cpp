---
title: "ADR-0048: Script SFNode Handles Are Table Ids, Resolved to Owning References"
summary: A script holds a numeric handle for each node, never a pointer, and every call into script code is contained and limited.
tags: [adr, script, sai, memory-safety, security]
updated: 2026-12-25
related:
  - ../../reference/subsystems/system-script.md
  - 0013-js-engine-choice.md
  - 0014-dynamic-field-foundation.md
  - 0022-scriptengine-second-backend-swap-test.md
---

# ADR-0048: Script SFNode Handles Are Table Ids, Resolved to Owning References

## Status

Accepted. Amended through 2026-12-23 with error containment, call and memory
limits, field access and object identity.

## Context

A Script sees an SFNode as a JavaScript object. Both engines first stored the raw
C++ pointer on that object:

- A QuickJS script could copy or edit the stored number, so a scene file could make
  the runtime read any address.
- A node reference written by a script did not own the node, so it could dangle.
- A handle to a removed node was used without a check.

ISO/IEC 19777-1 treats an SFNode value as a reference, the same sharing DEF and USE
create.

## Decision

**Handles.** Each script has a `NodeHandleTable`. The engine object holds only a
number that indexes it, and the table holds a weak reference. Looking up a number
returns an owning reference, or nothing if the node is gone. Scripts cannot create
or read the number: Duktape keeps it under a hidden symbol, QuickJS in the opaque
slot of a native class.

**Fields.** A handle exposes the node's fields as properties. Reads and writes go
through `SaiContext`, so `directOutput` decides what a script may write. References
to one node are the same object, so `===` works.

### Engine error containment

Reading a script's result can run script code (getters, `toJSON`, a Proxy). Every
entry into an engine is protected, including lookup of the handler's name. An error
is logged, the affected field sends no event, and the script stays loaded. Duktape
is compiled to raise C++ exceptions, so C++ objects on the stack are destroyed.

### Call budget

| Limit | Default | Set with |
|---|---|---|
| Time per call into a script, including loading | 2 s | `ScriptEngine::setCallBudget` |
| Memory per script | 256 MiB | `ScriptEngine::setMemoryLimit` |
| Memory for all scripts of one engine | 1 GiB | `ScriptEngine::setTotalMemoryLimit` |
| Memory for field values scripts write and nodes they create, per scene | 512 MiB | `ScriptSystem::setNativeMemoryLimit` |
| Time all scripts together take from one tick | None | `ScriptOptions::tickBudget` |

Zero turns the first three limits off. When the tick's time is used up, the rest of
the scripts' work waits for the next tick. A script cannot catch its way out of the
time limit of a call. The
vendored engines also check the time inside long built-in calls, such as one over an
array-like with a huge `length`.
Reaching one of the first four limits is an ordinary script error, and the script stays loaded unless
it was still loading.

## Consequences

**Positive:**

- A script can only name nodes it was given.
- A script cannot crash the host with an exception, hang it with a loop or exhaust
  its memory.

**Trade-offs / costs:**

- A handle does not keep a node alive.
- The table holds an entry for each living node a script has seen. Entries of
  destroyed nodes are dropped when the table has doubled.

## Related

- [Script runtime](../../reference/subsystems/system-script.md)
- [ADR-0013: ECMAScript engine choice](0013-js-engine-choice.md)
- [ADR-0014: Dynamic fields](0014-dynamic-field-foundation.md)
- [ADR-0022: Second ScriptEngine backend](0022-scriptengine-second-backend-swap-test.md)
