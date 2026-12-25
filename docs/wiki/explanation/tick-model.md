---
title: The tick model
summary: Why the host drives the runtime one tick at a time and pulls the changes, and what that means for threads and deltas.
tags: [explanation, execution, embedding]
updated: 2026-12-25
related:
  - architecture.md
  - ../reference/native-host-contract.md
  - decisions/0125-caller-synchronized-sessions.md
---

# The tick model

The runtime never runs on its own. It has no thread, no timer and no event
loop. The host calls `tick(now)` when it wants the scene to advance and pulls
what changed afterwards. This page explains that shape; the exact rules are in
the [native host contract](../reference/native-host-contract.md), and the
layers are in [Architecture](architecture.md).

## One caller at a time

A `RuntimeSession` holds a document, its execution context and its extractor.
Each frame runs in the same order: the host pushes input, ticks once, then takes
one delta. Any thread may make these calls, as long as only one does at a time
([ADR-0125](decisions/0125-caller-synchronized-sessions.md)). A host can load a
scene on one thread and hand it to its frame loop.

Keeping it synchronous makes a tick a closed unit. Inside it the runtime
advances the clock, updates every registered `System`, drains the ROUTE event
cascade until nothing more fires, then propagates dirty transforms and bounds.
When `tick` returns, the pull surface (world transforms, bounds, the view
matrix, the bound nodes, picking) is consistent with that one instant. A host
never sees half a cascade.

## Time belongs to the host

`now` is seconds on a clock the host chooses, and it never goes back. The runtime
doesn't read a clock, which is what lets the same scene run in real time, in
fixed simulation substeps, or frame by frame in an offline renderer. Repeating
a `now` value is allowed.

X3D defines time as seconds since 1970, and the desktop browser and the web viewer
pass that. A host may start at 0 instead, and then a TimeSensor with the default
`startTime` runs as the world opens
([time origin](../reference/subsystems/system-time.md#time-origin-absolute-epoch-vs-application-relative)).

A host that holds the scene's time can still let the user look around:
`advanceViewer` moves the viewer and nothing else.

## Deltas describe one tick

Each tick prepares the dirty set that feeds extraction. The delta describes
the changes settled by that tick.

- When a host skips the delta of a tick that changed the scene, the next
  `delta()` replaces every item.
- After the first `delta()` for a tick, subsequent calls can consume only
  [explicit glyph atlas invalidations](../reference/subsystems/extract-text.md#glyph-atlas-meshes).
  The scene-dirty guard keys on a tick counter, so repeated `now` values are
  safe.

The first settled `delta()` returns the snapshot if it needs a baseline.
The [delta contract](../reference/subsystems/extract.md#one-delta-per-tick-contract)
describes how pending field writes affect a pull.

## Callbacks run on the calling thread

Resource callbacks run synchronously inside the call that needed them, so slow
IO blocks that thread. Where an interface supports `Pending`, the host
can start asynchronous work and return before it completes. Returning
`Pending` does not start that work: the host owns its scheduling, timeout and
cancellation. Later ticks or extraction calls retry the request according to
the interface's contract.

This keeps resource scheduling under the same host control as time and input.
[Seams, ports and backends](seams.md) explains that boundary;
[Supply resources through the seams](../how-to/supply-resources.md#load-slowly-without-blocking)
shows how to use it.

## Related

- [Architecture](architecture.md)
- [Native host contract](../reference/native-host-contract.md)
