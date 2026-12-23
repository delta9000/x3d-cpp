---
title: The tick model
summary: Why the runtime is single-threaded, host-driven and pull-based, and what that means for deltas.
tags: [explanation, execution, embedding]
updated: 2026-12-02
related:
  - architecture.md
  - ../reference/native-host-contract.md
---

# The tick model

The runtime never runs on its own. It has no thread, no timer and no event
loop. The host calls `tick(now)` when it wants the scene to advance and pulls
what changed afterwards. This page explains that shape; the exact rules are in
the [native host contract](../reference/native-host-contract.md), and the
layers are in [Architecture](architecture.md).

## One thread, one direction

A loaded document has one `X3DExecutionContext` and one `SceneExtractor`, and
one thread drives both. Each frame runs in the same order: the host pushes
input, ticks once, then takes one delta. `RuntimeSession` packages the three
objects, but the order is the same if you hold them yourself.

Keeping it synchronous makes a tick a closed unit. Inside it the runtime
advances the clock, updates every registered `System`, drains the ROUTE event
cascade until nothing more fires, then propagates dirty transforms and bounds.
When `tick` returns, the pull surface (world transforms, bounds, the view
matrix, the bound nodes, picking) is consistent with that one instant. A host
never sees half a cascade.

## Time belongs to the host

`now` is seconds on whatever monotonic clock the host chooses. The runtime
doesn't read a clock, which is what lets the same scene run in real time, in
fixed simulation substeps, or frame by frame in an offline renderer. Repeating
a `now` value is allowed.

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

## Callbacks run on your thread

Resource callbacks run synchronously inside the call that needed them, so slow
IO blocks the host's thread. Where an interface supports `Pending`, the host
can start asynchronous work and return before it completes. Returning
`Pending` does not start that work: the host owns its scheduling, timeout and
cancellation. Later ticks or extraction calls retry the request according to
the interface's contract.

This keeps resource scheduling under the same host control as time and input.
[Seams, ports and backends](seams.md) explains that boundary;
[Supply resources through the seams](../how-to/supply-resources.md#load-slowly-without-blocking)
shows how to use it.
