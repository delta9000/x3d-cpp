---
title: "ADR-0094: External control through the X3DRC wire protocol"
summary: Programs that drive a running scene from another process use X3DRC, a JSON-RPC 2.0 protocol served by adapters/x3drc; the sai/ SDK stays in-process and is retired only when a consumer needs it gone.
tags: [adr, x3drc, sai, protocol]
updated: 2026-12-03
related:
  - 0076-fold-sai-into-x3d-cpp.md
  - 0074-sai-adopt-session.md
  - ../../reference/subsystems/execution-context.md
---

# ADR-0094: External control through the X3DRC wire protocol

- Status: Accepted
- Date: 2026-12-03
- Amended by: [ADR-0098](0098-retire-sai-sdk.md) (`sai/` retired)
- Amends: [ADR-0076](0076-fold-sai-into-x3d-cpp.md) (the `sai/` SDK is no longer the path for
  out-of-process control)

## Context

Two kinds of program drive an x3d-cpp scene. A host or renderer links the runtime and owns
the frame loop. A second program, such as an operator console on a tablet, a notebook, a web
inspector, a test harness or an AI agent, attaches to a scene another program already runs.
The consumer trials all hosted the runtime and went native; the remote-control trial was the
one case of a second program, and it needed a wire protocol, not a C++ API.

The `sai/` SDK is an in-process C++20 API. It defines the semantics a controller needs
(ticket states, one submission per turn, aggregation of writes, a second check before
execution, failure and notification rules), but a second program cannot use it without
linking the runtime, sharing its thread and matching its build.

The runtime lacked pieces any out-of-process controller needs: a retained ingress that checks
a whole batch before storing anything and reports what happened to each input, node
identities that never name a different node after a delete, and value-carrying observers.

## Decision

- Out-of-process control uses **X3DRC**, a JSON-RPC 2.0 protocol over WebSocket and stdio.
  Its 0.1 surface is nine request methods (`session.hello`, `session.close`, `session.ping`,
  `scene.query`, `scene.describe`, `scene.read`, `update.submit`, `events.subscribe`,
  `events.unsubscribe`) and four notifications (`update.status`, `events.frame`,
  `events.overflow`, `events.lost`). Writes go to non-node inputOutput fields as input
  events; subscriptions go to readable fields.
- The server lives in `adapters/x3drc/` as a component the host ticks on its owner thread.
  It does not own the clock. A standalone executable wraps it for hosts that have no loop of
  their own. The wire contract is a reference page in this wiki, not a document in the
  adapter.
- X3DRC takes `sai/`'s decided semantics instead of inventing new ones: one submission per
  tick in FIFO order, composition of writes inside a submission, a check at admission and
  another before execution, `partialOrUnknown` faulting the world, and discarding a faulted
  tick's notices. Error kinds reuse `sai/`'s names where one exists.
- The runtime gains the primitives X3DRC needs, usable by any host:
  - the retained ingress checks the whole batch first and throws before storing anything
    or advancing the tick; `tick(…, &outcomes)` reports `Applied` or `Filtered` per input;
  - `NodeId` identities with per-slot generations, released when a node is detached, and
    `NodePath` names (DEF, Inline context or position) for people and tools;
  - `FieldEvent` listeners that carry the delivered value, each registration returning a
    `ListenerId`; `observe` for one readable field; node-detach listeners.
- Policy is server-side: a token maps to one role, a policy file names the exposed surface,
  and a denylist keeps url fields, Script, shaders, EXTERNPROTO and DIS endpoint fields
  behind `admin`. Exposing a field grants its authored behaviour.
- inputOnly writes and observation, PROTO interfaces, structural edits, live ROUTE edits,
  world loads and reconnect are later versions. Each waits on a runtime primitive or a
  design decision, not on effort.
- `sai/` stays in the tree and in `ci`, unchanged. Passing X3DRC's acceptance suite is not by
  itself a reason to retire it; a later ADR decides when a consumer needs X3DRC in its place.

## Consequences

- A second program needs only a WebSocket or a child process and JSON. The Python client and
  the browser console are the reference clients; an MCP adapter maps agent tools onto X3DRC.
- One submission per tick caps throughput at the tick rate across all sessions (60 per
  second at 60 Hz). Clients coalesce writes into one submission.
- The server adds a network surface. It binds to loopback by default and requires a token on
  every TCP connection.
- The retained ingress now rejects batches it used to apply partly. The native SAI provider
  already preflights its batches, so its behaviour is unchanged.
