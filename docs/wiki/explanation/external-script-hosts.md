---
title: External Script hosts
summary: Why a Script program can run in another process or a browser Worker, and how it still takes part in the event cascade.
tags: [explanation, script, x3drc, java, wasm]
updated: 2026-12-25
related:
  - tick-model.md
  - x3drc.md
  - ../reference/script-host-wire.md
  - ../how-to/run-java-scripts.md
  - decisions/0094-x3drc-control-protocol.md
  - decisions/0111-page-engine-scripts.md
---

# External Script hosts

Some Script programs cannot run inside the runtime. A Java Script
(`url "Spinner.class"`) needs a Java virtual machine, and linking one in would make
every host carry it. A web page may prefer the browser's own JavaScript engine to a
second one. Such programs run in a separate process or Worker and talk to the runtime
over a message wire.

[Run Java Scripts](../how-to/run-java-scripts.md) covers use. Messages, the Java API and
limits are in [Script host wire](../reference/script-host-wire.md).

## Why an ordinary X3DRC client is not enough

An [X3DRC](x3drc.md) client sees events after the tick has settled, and its writes take
effect in a later tick. A Script written that way would break ISO/IEC 19775-1 §29.2:

| Rule | What an X3DRC client does instead |
|---|---|
| Outputs carry the timestamp of the event that caused them | They carry the next tick's timestamp |
| A chain Sensor → Script → Interpolator → … settles in one cascade | Each external Script in the chain adds a tick of lag |
| `eventsProcessed` runs after the last input of the cascade, and its outputs join that cascade | It runs a tick late |
| A handler can read and write the scene in the middle of the event | Reads see the end of the previous tick |

## How it works

To the runtime, the external host is one more script engine. `ProxyScriptEngine` turns
each engine call into a request and waits for the reply inside the event cascade.
While it waits, the program can ask for field values or change the scene, and those
requests are answered at once from the live scene.

```mermaid
sequenceDiagram
  participant C as Cascade (runtime thread)
  participant P as ProxyScriptEngine
  participant H as Java host
  C->>P: invoke(set_in, value, t)
  P->>H: script.invoke {field, value, time: t}
  H->>P: sai.getField {call, at: "$n-4-1", field}
  P->>C: SaiContext::getField (live value)
  P-->>H: {value}
  H-->>P: {outputs: [{field: "out", value}]}
  P->>C: SaiContext::setField(self, out) at t
  C->>C: ROUTEs fan out at t
```

The Script's outputs come back with the reply and enter the cascade at the timestamp of
the event that caused them. A chain of Scripts and interpolators therefore settles in
one tick, wherever each Script runs. A Script has the same rights as an in-process one:
`directOutput` decides whether it may change other nodes.

One scene can mix engines. Each Script runs on the first engine that can load an entry
of its `url`, so `url ["Spinner.class" "ecmascript:..."]` uses Java where it is
available and ECMAScript elsewhere
([ADR-0097](decisions/0097-script-engine-per-url-entry.md)).

## When a program misbehaves

Waiting inside the cascade means a slow program could hold up the host's frame, so
every wait has a limit.

- A call that takes too long fails, and the tick goes on without it.
- A program that stays stuck is killed and restarted, and so is one that crashes. Its
  Scripts start again with fresh state.
- After a few restarts in a short time, the host stays down and its Scripts do nothing.

By default all Scripts of one engine share a process, so a crash restarts all of them.
A host can give each Script its own.

## What it costs

Measured with an optimized build on a 4-core cloud machine and JDK 21, one event per
tick:

| Case | Mean call | Whole tick |
|---|---|---|
| A ROUTE instead of the Script | none | 4 µs |
| Script with no scene reads | 58 µs | 140 µs |
| Script with one scene read | 110 µs | 190 µs |

Each event costs two round trips in Java, because the interface always has
`eventsProcessed`. A scene read adds about one more. Occasional calls above 1 ms come
from scheduling and pauses of the Java machine.

## Related

- [Why X3DRC](x3drc.md)
- [The tick model](tick-model.md)
- [ADR-0094: External control through the X3DRC wire protocol](decisions/0094-x3drc-control-protocol.md)
- [ADR-0111: Scripts on the page's engine](decisions/0111-page-engine-scripts.md)
