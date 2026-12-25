---
title: "ADR-0129: Serve X3DRC on a live C session"
summary: "The C session owns an optional loopback listener and services clients on the host's ticks."
tags: [adr, c-api, x3drc]
updated: 2026-12-25
related:
  - ../../reference/c-api/sessions.md
  - ../../reference/subsystems/x3drc-server.md
---

# ADR-0129: Serve X3DRC on a live C session

## Status

Accepted (C ABI 6.7)

## Context

An out-of-tree renderer needs a second process to control the very scene
it displays. A host that stages and edits the C adapter to reach its
`RuntimeSession` depends on a private layout and a particular tick implementation.
[ADR-0127](0127-install-ships-the-c-abi.md) ships only the C boundary for embedding.

## Decision

Let each [C session](../../reference/c-api/sessions.md#x3drc) own one optional
[X3DRC server](../../reference/subsystems/x3drc-server.md) and loopback WebSocket
listener. Require an explicit token policy, as a file or as text. The existing server handles
admission, subscriptions and retained ingress. Its tick forwards phase
timings to the same runtime that processes local events. Only transport
queues cross threads. The host still serializes calls and supplies time
([ADR-0125](0125-caller-synchronized-sessions.md)).

| Alternative | Cost |
|---|---|
| Keep it host-side | A C host cannot attach the C++ server to an opaque session. A separate `x3drc-serve` would own a different world. |
| Export a runtime pointer or a general tick callback | A pointer would expose a C++ ABI. A callback would put ordering, fault handling and the single advance in each host, with no second use for that seam. |
| Reimplement control over C field operations | This would duplicate the protocol's per-tick submission and outcome rules, contrary to [ADR-0098](0098-retire-sai-sdk.md) and [ADR-0122](0122-api-roles.md). |

## Consequences

The host links only the C library. A failed replacement leaves the old
listener intact. A submission that throws after the tick advanced fails the
session, as a local tick does: there is no rollback, so the world is in an unknown
state. The failure records the submission, tick and exception. Disconnect stays
available, so the host can release clients before it replaces the world. Shutdown joins the transport before removing observers and
freeing the runtime. Calls that wait for a reply need the host to keep
ticking. Each listening session costs a socket and an I/O thread.

The entry points exist in every build, following the additive version rule in
[ADR-0089](0089-c-api-abi.md). Builds without the adapter report the
missing feature. Remote binding, stdio and explicit service between ticks
remain options for hosts building the C++ adapter from source.
