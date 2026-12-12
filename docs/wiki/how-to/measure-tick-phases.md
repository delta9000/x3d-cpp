---
title: Measure tick phases
summary: Get per-phase tick timings from the profile tool or from your own host.
tags: [how-to, execution, performance]
updated: 2026-12-12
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
| `load` | Parse, session create, first snapshot and first tick (with its delta) milliseconds; item count; `rss_parse_mb` and `rss_loaded_mb`, the process's peak resident set (`getrusage` high-water mark) after parse and after the first snapshot, not its current size |
| `pose_push_us` | The frame's batch of pose pushes divided by the number of poses, microseconds. Each pose includes generating the synthetic head pose and, with the wand on, its `setPointer` ray; the batch also includes `setPointerPresent` and `setPointerButton` |
| `tick_ms`, `delta_ms` | Per-frame `tick` and `delta`, milliseconds |
| `tracker_to_feed_ms` | Synthetic input-batch + tick + delta CPU wall time: the frame's batch of pose pushes (`--tracker-hz` / `--hz` synthetic head poses, each with a wand ray), then `tick` and `delta`. It measures the SDK's CPU cost per frame inside this benchmark loop, not the tracking-to-display latency of an application |
| `host_pick_ms` | Wand pick plus pointing-sensor dispatch |
| `phases_ms` | `TickTimings` phases per frame |
| `delta_totals` | Added, removed and updated placements over the run |
| `rss_end_mb` | Peak resident set at the end of the run |

Each timing has mean, p50, p95, p99 and max. Compare `tracker_to_feed_ms` p99
with `frame_budget_ms`. Stereo eyes and CAVE walls are renderer views of the
same delta: the SDK cost per frame does not grow with the number of views.

## Reproduce the runtime benchmarks

The runtime performance work is measured on five generated scenes.
`scripts/gen_bench_scenes.py` writes them deterministically: the same
arguments give byte-identical files. The scenes reconstruct the workloads
described in earlier performance work; they are not byte-identical copies of
the original fixtures, so timings from before the generator existed are not
directly comparable. They give reproducible baselines from the revision that
added them onward: compare revisions on the same generated files. The suite
measures loading and steady ticking only; it does not reproduce the late
Inline mount or structural-edit experiments.

| Scene | Shape | Bench options |
|---|---|---|
| `city100` | 10,000 primitive Shapes on a 100 x 100 grid, no ROUTEs | `--frames 600 --no-wand --no-pick` |
| `lodfield60` | 3,600 three-level LODs on a 60 x 60 grid along the walk | `--frames 600 --no-wand --no-pick --walk 180` |
| `b10` | 2,500 Boxes, each animated by its own looping TimeSensor (cycle 2 + 0.01 i seconds) and five-key Position and Orientation interpolators | `--frames 600 --no-wand --no-pick` |
| `cad300` | 300 IndexedFaceSets of 20k-60k triangles, creaseAngle 0.5, half with per-vertex colour indices, every third a USE, Groups six deep; about 240 MB | `--frames 60 --no-wand --no-pick` |
| `inline80` | 80 Inlines over 20 child files of 50-200 Shapes, each child with Viewpoints and an animated ROUTE | `--frames 600 --no-wand --no-pick` |

Build the `bench` preset (Release, frame pointers kept, tests off) at the
revision to measure, write the scenes, and keep each run's JSON:

```sh
cmake --preset bench
cmake --build --preset bench --target x3d_cave_bench
python3 scripts/gen_bench_scenes.py bench-scenes
for run in 1 2 3; do
  ./build-bench/x3d_cave_bench bench-scenes/b10.x3d --frames 600 --no-wand --no-pick > b10-$run.json
done
```

Report the median of the per-run values, with the revision, compiler and
machine. To compare two revisions, build each in its own tree (for example a
`git worktree`) and alternate their runs. The `dev` preset is unoptimized:
use it to read the phase split, not to compare timings.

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
