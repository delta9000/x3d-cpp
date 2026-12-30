---
title: Why X3DRC
summary: Why x3d-cpp controls running scenes through the X3DRC wire protocol rather than an in-process SAI layer, and how its tick model, security model and limits work.
tags: [explanation, x3drc, control, sai, design]
updated: 2026-12-25
related:
  - ../reference/x3drc.md
  - tick-model.md
  - external-script-hosts.md
  - decisions/0094-x3drc-control-protocol.md
  - decisions/0098-retire-sai-sdk.md
---

# Why X3DRC

X3DRC is how one program controls an X3D scene that another program runs. This page explains
why it is a wire protocol, how it fits the runtime's tick, and what it guards. The contract is
the [X3DRC 0.2 reference](../reference/x3drc.md).

## Two kinds of program

| Program | Examples | How it uses x3d-cpp |
|---|---|---|
| A host | A renderer, a game engine plug-in, a simulator, the CLI | Links the runtime, owns the frame loop, calls the [C++ SDK](../reference/subsystems/sdk-facade.md) or the [C API](../reference/c-api/index.md) on its own thread |
| A controller | An operator console on a tablet, a notebook, a test harness, an AI agent, a dashboard | Attaches to a scene a host already runs, from another process, often another language or machine |

A host needs a library API. A controller needs a protocol: it cannot share the host's thread,
build or memory, and it should not be able to crash the host or see more than it is allowed.

## What SAI was for, and where that went

The Scene Access Interface (ISO/IEC 19775-2) defines the services code outside the scene
graph uses: read and write fields, watch events, add routes, query the browser. It serves two
audiences, and x3d-cpp serves each one differently.

| SAI audience | In x3d-cpp |
|---|---|
| Script nodes, code inside the scene | The runtime implements the SAI services a Script calls: `SaiContext` for ECMAScript, and the `org.web3d.x3d.sai` binding for Java Scripts ([External Script hosts](external-script-hosts.md)) |
| External applications that drive a browser | A native host already has the C++ and C APIs, which reach every node directly. An out-of-process controller uses X3DRC |

The repository once carried a portable in-process SAI SDK (`sai/`) with a native provider.
For a host it repeated what the C++ and C APIs already give, over a smaller node subset; for a
controller it still required linking the runtime. It was retired
([ADR-0098](decisions/0098-retire-sai-sdk.md)). X3DRC kept the semantics that SDK had settled
and put them on a wire:

| Concern | How X3DRC handles it |
|---|---|
| Reach | Any language with JSON and a WebSocket or a pipe; the Python client is standard library only, and the console is one HTML page |
| Isolation | A controller runs in its own process; a bad message gets an error, not a crash in the host |
| Who may do what | Server-side tokens, roles, an exposed surface and a denylist ([Security model](#security-model)) |
| Consistency | Reads come from one moment between ticks; frames arrive after a tick settles |
| Writes | Composed per submission, checked whole before queueing, applied in one tick, with an outcome per op |
| Change notification | Subscriptions with `latest` or `every` delivery and explicit overflow and loss notices |
| Agents | An MCP adapter maps agent tools onto the same calls and the same policy, with pictures and clicks so that an agent can check what it made |

## The tick model

The runtime has no thread of its own: a host calls `tick(now)` and pulls results
([The tick model](tick-model.md)). The X3DRC server keeps that shape. It is a component the
host ticks in place of `session.tick`, on the same thread, and it never owns the clock.

```mermaid
sequenceDiagram
  participant C as Controller
  participant T as Transport thread
  participant S as Server (host thread)
  participant R as Runtime
  C->>T: update.submit
  T->>S: queue message
  S->>S: admission check
  S-->>C: {state: accepted}
  Note over S: host calls server.tick(now)
  S->>S: preflight queued submission
  S->>R: tick(now, ingress)
  R-->>S: outcomes, field events
  S-->>C: events.frame
  S-->>C: update.status processed
```

| Rule | Why |
|---|---|
| One submission per tick, FIFO across sessions | Each tick has one writer, so outcomes are attributable and controllers cannot interleave half-writes. Throughput is the tick rate; clients coalesce (the Python `Writer` does) |
| Admission checks everything a whole write decides | A bad value, a denied field or a broken index fails before anything is queued, so most mistakes cost nothing |
| Preflight at the submission's tick | The scene may have changed while it waited: a node deleted, a list shortened. Preflight catches that before any write and reports `effects: "none"` |
| Ops on one field compose | `set` then `setIndex` builds one candidate value; earlier ops a later one makes moot report `superseded` |
| Candidates enter the cascade together | All ops reach their fields at one timestamp, so ROUTEs and Scripts see the submission as one change |
| A failure after writes started faults the world | The server cannot undo a half-applied tick, so it stops accepting writes and ends subscriptions instead of letting controllers act on a state nobody intended |
| Reads and subscriptions run between ticks | A read never sees a cascade halfway; a frame carries the tick's settled values, Script `eventsProcessed` output included |

## Security model

The server adds a network surface to a program that may control machinery, displays or
simulations, so the defaults are closed.

| Layer | Default |
|---|---|
| Binding | Loopback only; another interface needs an explicit opt-in and a TLS proxy |
| Host and Origin checks | Only loopback names and listed hosts; browsers only from listed origins, which keeps DNS-rebinding and drive-by pages out |
| Authentication | Every TCP session needs a token; stdio sessions get the role fixed at launch |
| Roles | Assigned by the server from the token; observer and operator see only the exposed surface |
| Denylist | `url` fields, Script and shader fields and DIS network endpoints need admin, since a write there loads code or opens connections |
| Structure | Off by default; an editor's new nodes hold no code, urls or connections |
| Values | Strict codec: integer ranges, no non-finite numbers, enum tokens, policy ranges, specification ranges |

Exposing a field exposes the behaviour the scene author attached to it. A write to an exposed
field may run ROUTEs, Scripts and Systems that change other state; the policy describes what a
controller may touch, not every effect.

## Limits and back-pressure

Every queue has a budget, so a slow or hostile controller cannot grow the host's memory or
stall its tick. Frames are the only messages the server may drop: `latest` selections
coalesce, `every` frames drop with an `events.overflow` notice. Responses and statuses are
never dropped; if one cannot be queued, the connection closes with code 4008 rather than
silently losing an outcome. A connection that never says hello is closed after 5 seconds or
64 KiB. The numbers are in [Limits](../reference/x3drc.md#limits).

## Editing the structure

A second program can also add, move and remove nodes and ROUTEs. Three choices shape this part.

| Choice | Why |
|---|---|
| New nodes come as X3D text | Scene authors, tools and language models already write X3D. The server reads it with the loader's own parser, but refuses what a loader would repair, since a program can correct its text and a silent repair would hide the mistake |
| A request is all or nothing, and runs in one tick | A box with its sensor, clock and ROUTEs works from its first frame, and another client never sees half of it. When the scene changed while the request waited, nothing happens and the client is told what changed |
| Places are named by parent and sibling, not by index | Another client's insert moves the indices. A sibling stays the same node |

The task guide is [Edit and save a running scene](../how-to/x3drc-edit-a-scene.md).

An edit can do more harm than a write, so it is off until the policy turns it on. What a scene's
author wrote is not protected from an editor, who may delete it. The rules guard the host: an editor
cannot bring in code, a url to fetch or a connection, whichever way the request is put together.

## What 0.2 leaves out

Edits inside PROTO bodies and Inline content, world loads, reconnect with outcome recovery, clock
control and log streaming are not in 0.2. Each needs a runtime primitive or a decision first (for
example, a reconnecting client needs the server to keep outcomes for a session that has gone), not
only more protocol.

## The same wire for Java Scripts

X3DRC's JSON-RPC framing also carries Script programs that run in another process. A Script
whose url names a Java class runs in a JVM that talks to the runtime in X3DRC messages, with
Script-host additions outside the X3DRC contract, and calls back with `sai.*` requests during
each callback ([External Script hosts](external-script-hosts.md)).

## Related

- [X3DRC 0.2 wire protocol](../reference/x3drc.md)
- [The tick model](tick-model.md)
- [External Script hosts](external-script-hosts.md)
- [ADR-0094: External control through the X3DRC wire protocol](decisions/0094-x3drc-control-protocol.md)
- [ADR-0098: Retire the sai/ SDK and its native provider](decisions/0098-retire-sai-sdk.md)
