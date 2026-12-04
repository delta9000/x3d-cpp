---
title: External Script hosts
summary: How a Script program can run in another process (a Java VM) and still take part in the event cascade, over the X3DRC wire. Prototype.
tags: [explanation, script, x3drc, prototype]
updated: 2026-12-04
related:
  - tick-model.md
  - ../reference/x3drc.md
  - ../reference/subsystems/x3drc-server.md
  - decisions/0094-x3drc-control-protocol.md
---

# External Script hosts

A Script node whose program is Java (`url "java:Name"` or `"Name.class"`) needs a JVM. Linking
one into the runtime would make every host carry it, so the program runs in a separate process
and the runtime talks to it over the X3DRC wire. This page explains how that works without
breaking Script timing, what the prototype in `adapters/x3drc` proves, and what is left before
it is part of X3DRC.

Status: prototype. The code is `ProxyScriptEngine` (`adapters/x3drc/include/x3drc/script_host.hpp`)
and a minimal Java host (`adapters/x3drc/java/`), tested by `x3drc_script_host_test`. None of it
is in the X3DRC 0.1 contract.

## Why a plain X3DRC client is not enough

An X3DRC 0.1 client sees a Script's input in an `events.frame` after the tick settles, and its
`update.submit` is applied at the start of a later tick. A Script written that way breaks three
rules of ISO/IEC 19775-1 §29.2:

| Rule | What a 0.1 client does instead |
|---|---|
| Outputs carry the timestamp of the event that caused them | They carry the next tick's timestamp |
| A chain Sensor → Script → Interpolator → … settles in one cascade | Each external Script in the chain adds a tick of lag |
| `eventsProcessed` runs after the last input of the cascade, and its outputs join that cascade | It runs a tick late |
| A handler can read and write the scene in the middle of the event | Reads see the end of the previous tick |

## How it works

`ProxyScriptEngine` is an ordinary `runtime::ScriptEngine`, so `ScriptSystem`, the cascade and
`SaiContext` are unchanged. Each engine call becomes a request to the host, and the engine
blocks inside the cascade until the reply arrives.

```mermaid
sequenceDiagram
  participant C as Cascade (runtime thread)
  participant P as ProxyScriptEngine
  participant H as Java host
  C->>P: invoke(set_in, value, t)
  P->>H: script.invoke {field, value, time: t}
  H->>P: sai.getField {at: "Probe", field}
  P->>C: SaiContext::getField (live value)
  P-->>H: {value}
  H-->>P: {outputs: [{field: "out", value}]}
  P->>C: SaiContext::setField(self, out) at t
  C->>C: ROUTEs fan out at t
```

| Piece | Behaviour |
|---|---|
| Start | The engine starts the host on the first `load` (argv from `ScriptHostOptions::command`) over a socket pair on the child's stdin and stdout. The host sends `session.hello` first, as any X3DRC client. |
| Framing, values, addresses | X3DRC 0.1: one JSON-RPC 2.0 message per line, the strict value codec over `FieldValue`, the address grammar resolved with `findByPath`. |
| Outputs | The reply's `outputs` are posted in order through `SaiContext::setField(self, …)`, so they enter the current cascade at the request's timestamp. |
| Nested calls | While a request is outstanding the host may send `sai.*` requests. They run against that Script's `SaiContext` at once, so a read sees the cascade as it is and a self-write is an event at the current timestamp. The directOutput gate applies unchanged. |
| Re-entrancy | Both sides serve requests while they wait for a response. A nested call that triggers another engine call (a write to a Script's `url`, say) nests instead of deadlocking. |
| Hooks | `script.load` returns the hooks the program implements. The engine skips `initialize`, `prepareEvents`, `eventsProcessed` and `shutdown` calls the program does not have, so a plain handler costs one round trip per event. |
| Host stdout | The Java host keeps stdout for the wire and points `System.out` at stderr, so a Script's `println` cannot corrupt the stream. |

## Wire

All of these are additions to X3DRC; none are in 0.1.

| Direction | Message | Params | Result |
|---|---|---|---|
| host → runtime | `session.hello` | 0.1 hello plus `want: ["script.host"]`, `scriptHost: {languages}` | 0.1 hello result with `role: "scriptHost"`, `granted: ["script.host"]` |
| runtime → host | `script.load` | `script`, `language`, `source`, `url`, `directOutput`, `mustEvaluate`, `fields: [{name, type, access, value?}]` | `{hooks}` |
| runtime → host | `script.initialize`, `script.prepareEvents`, `script.eventsProcessed` | `script`, `time` | `{outputs: [{field, value}]}` |
| runtime → host | `script.invoke` | `script`, `field`, `value`, `time` | `{outputs}` |
| runtime → host | `script.shutdown` | `script` | `{outputs}` (ignored) |
| runtime → host | `script.fieldChanged` (notification) | `script`, `field`, `value` | — |
| host → runtime | `sai.getField` | `script`, `at`, `field` | `{type, value}` |
| host → runtime | `sai.setField` | `script`, `at`, `field`, `value` | `{}` |
| host → runtime | `sai.addRoute`, `sai.deleteRoute` | `script`, `from: {at, field}`, `to: {at, field}` | `{}` |
| host → runtime | `sai.print` | `script`, `message` | `{}` |

`at` is an X3DRC node address or `"$self"`. Script ids are `s-1`, `s-2`, … per engine.

| Code | `data.kind` | When |
|---|---|---|
| -32012 | `denied` | directOutput FALSE and a write to another node or a route edit |
| -32013 | `not_found` | Unknown node, field or script |
| -32015 | `invalid_value` | The value does not decode as the field's type |
| -32017 | `access` | A node-valued field, or a read of an inputOnly field |
| -32025 | `not_in_callback` | A `sai.*` request for a script the runtime is not waiting on |
| -32030 | `script_error` | The program threw; the runtime logs it and the cascade goes on |

## Failure modes

| Failure | Result |
|---|---|
| The program throws | Error response; logged; the script stays loaded and gets later events |
| No reply within `callBudget()` (default 2 s) | The host is killed, its scripts go inert, the cascade goes on. A late reply cannot be applied: the cascade it answered has finished. |
| The host exits or crashes | End of input; the exit status is logged; its scripts go inert |
| A line over `maxMessageBytes` | Treated as a crash |
| Malformed JSON | Parse-error response; the wait goes on |
| `script.load` | Gets `startBudget` (default 15 s) for JVM start and class loading |

One host process serves every Script of one engine, so a crash takes all of that engine's
Scripts with it. One engine per Script isolates them at the cost of a JVM each.

## What the smoke tests show

`x3drc_script_host_test` runs a real JVM (OpenJDK 21) per world.

| Test | Shows |
|---|---|
| Chain | `Source → Adder (JVM) → Doubler (JVM) → Sink` settles in one `tick(1.5)`: Sink holds `((1+1), 2, 3) × 2`, both Scripts saw `time = 1.5`, and Adder's `eventsProcessed` output landed in the same tick. |
| Nested calls | A handler reads `Probe.translation` back and sees the value written earlier in the same cascade. With directOutput FALSE its other-node write and `addRoute` come back `denied` and a bad address `not_found`; with TRUE the write lands and the new ROUTE carries the next tick's event. `sai.print` reaches the Script's log. |
| Hang | A handler that sleeps 30 s costs one 300 ms budget; the rest of the cascade runs, and the next tick takes under 50 ms. |
| Crash | `Runtime.halt(3)` mid-event: the tick finishes in about 8 ms, the log says the host exited with status 3, later ticks are normal. |
| Latency | Below. |

Latency, 5000 events after 2000 warm-up events, 4-core cloud container, stdio over a Unix
socket pair:

| Case | Round trip p50 | p99 | Mean | Whole tick |
|---|---|---|---|---|
| No Script (a plain ROUTE) | — | — | — | 35–50 µs |
| Echo handler | 70–85 µs | 180–320 µs | ~95 µs | ~240 µs |
| Echo handler plus one nested read | 135–195 µs | 320–540 µs | ~190 µs | 290–410 µs |

So one external event costs about 0.1 ms and each nested call about the same again. A 60 Hz
frame has room for roughly a hundred external Script events. The gap between the whole tick
and baseline plus round trip (about 100 µs) is not yet accounted for.

## What is left before this is X3DRC

| Item | Detail |
|---|---|
| Server integration | The server sends `script.*` on the session that was granted `script.host` and, while it waits, reads only that `Channel`; other sessions' messages queue until the cascade finishes. `Channel` already has the inbound queue and wakeup this needs. |
| WebSocket | A host that connects in, instead of being started, over the existing listener. Who may register as a host is policy: it runs code with the Script's directOutput authority. |
| Language selection | Which engine loads which url (`java:`, `.class`) belongs to the runtime's Script language selection. The test uses an asset resolver that hands `java:` urls over as the source. |
| Node values | SFNode and MFNode travel as `null`. They need the per-session handles X3DRC already issues. |
| Browser services | `createX3DFromString`, `loadURL`, `replaceWorld` and the other Browser calls beyond fields, routes and print. |
| Restart | A killed or crashed host stays down. Restarting means reloading and re-initializing its Scripts, which loses their state. |
| Java API | The host implements a small API shaped after ISO/IEC 19777-2 (`X3DScriptImplementation`, field listeners, `Browser`). Real Java Scripts expect `org.web3d.x3d.sai`, which would be generated from X3DUOM. |
| Batching | One round trip per event. Handing the host every input of one Script at one timestamp in one request would cut it, where the spec allows (mustEvaluate FALSE). |
