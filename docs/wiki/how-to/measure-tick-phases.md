---
title: Measure tick phases
summary: Get per-phase tick timings from the profile tool or from your own host.
tags: [how-to, execution, performance]
updated: 2026-12-10
related:
  - ../reference/native-host-contract.md
---

# Measure tick phases

## With the profile tool

From the checkout, enable the examples, build `x3d_runtime_tick_profile`,
and run it with a scene and a positive tick count. Replace the example path
with the scene you want to measure:

```sh
cmake --preset dev -DX3D_CPP_BUILD_EXAMPLES=ON
cmake --build --preset dev --target x3d_runtime_tick_profile
./build/x3d_runtime_tick_profile /path/to/scene.x3d 91
```

The tool parses the scene, creates a standard `RuntimeSession`, takes a full
snapshot and advances from zero at 30 Hz with a fixed authored viewer and no
pointer.

| Output | Contents |
|---|---|
| First lines | Parse, session and snapshot milliseconds |
| CSV rows, one per tick | Systems and cascade, post-cascade hooks, transforms, bounds, total tick, delta |
| Same rows | Added and removed placements, geometry, material and transform update counts, `lights_changed` |
| Last line | Total tick time, total delta time, and mean tick time in milliseconds |

It fails if the extraction walk budget is exhausted.

## With the CAVE benchmark

`x3d_cave_bench` drives a scene the way an immersive host does: tracker poses
arrive faster than frames, a wand ray moves every frame, and each frame runs one
tick and one delta. The room origin is the bound Viewpoint, so the head starts
at the authored eye point and walks along the room's -Z.

```sh
cmake --preset dev -DX3D_CPP_BUILD_EXAMPLES=ON
cmake --build --preset dev --target x3d_cave_bench
./build/x3d_cave_bench /path/to/scene.x3d --frames 600 --hz 90 --tracker-hz 1000 --walk 40
```

| Option | Default | Effect |
|---|---|---|
| `--frames N` | 600 | Measured frames, after 30 warm-up frames |
| `--hz F` | 90 | Frame rate; scene time advances by 1/F per frame |
| `--tracker-hz T` | 1000 | Head poses pushed per second (`setViewerWorldPose`) |
| `--walk M` | 0 | Metres the head walks over the measured frames |
| `--no-wand` | wand on | No pointer ray |
| `--no-press` | presses on | No trigger press (one second of every three) |
| `--no-pick` | picks on | No host pick and pointing-sensor dispatch |

It prints one JSON object.

| Key | Contents |
|---|---|
| `load` | Parse, session create, first snapshot and first tick milliseconds; item count; resident memory after parse and after load |
| `pose_push_us` | One `setViewerWorldPose` call, microseconds |
| `tick_ms`, `delta_ms` | Per-frame `tick` and `delta`, milliseconds |
| `tracker_to_feed_ms` | Last pose push through tick and delta: the SDK's part of tracker-to-photon latency |
| `host_pick_ms` | Wand pick plus pointing-sensor dispatch |
| `phases_ms` | `TickTimings` phases per frame |
| `delta_totals` | Added, removed and updated placements over the run |

Each timing has mean, p50, p95, p99 and max. Compare `tracker_to_feed_ms` p99
with `frame_budget_ms`. Stereo eyes and CAVE walls are renderer views of the
same delta: the SDK cost per frame does not grow with the number of views.

## In your own host

With `x3d/sdk.hpp` included and `namespace sdk = x3d::sdk;` declared,
pass a `TickTimings` to the session tick:

```cpp
sdk::X3DExecutionContext::TickTimings timings;
session->tick(now, &timings);
```

Read `systemsAndCascadeMs`, `postCascadeMs`, `transformsMs`, and
`boundsMs` from `timings`. Omit the argument to skip phase timing.

## Reading the numbers

Use the same build settings when comparing runs. See
[The tick model](../explanation/tick-model.md) for the phases and the
[native host contract](../reference/native-host-contract.md) for the session API.
