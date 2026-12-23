---
title: Measure tick phases
summary: Time a scene with the benchmark tools, compare two revisions, or read phase timings in your own host.
tags: [how-to, execution, performance]
updated: 2026-12-23
related:
  - ../reference/benchmarks.md
  - ../reference/native-host-contract.md
---

# Measure tick phases

Run these from the checkout. The tools, their options and every output field are
in [Benchmark tools](../reference/benchmarks.md).

## Build the tools

The `bench` preset is a Release build with frame pointers kept and tests off:

```sh
cmake --preset bench
cmake --build --preset bench --target x3d_runtime_tick_profile x3d_cave_bench
```

The `dev` preset with `-DX3D_CPP_BUILD_EXAMPLES=ON` builds them too, but it is
unoptimized: use it to read the split between phases, not to compare timings.

## Time each tick of your scene

Pass a scene and a number of ticks:

```sh
./build-bench/x3d_runtime_tick_profile /path/to/scene.x3d 91
```

It prints one CSV row per tick and ends with the total and mean tick time.

## Time an immersive frame loop

```sh
./build-bench/x3d_cave_bench /path/to/scene.x3d --frames 600 --hz 90 --tracker-hz 1000 --walk 40
```

It prints one JSON object. Compare the p99 of `tracker_to_feed_ms` with
`frame_budget_ms`. For six walls and two eyes, pass `--cave` instead of the rate
options and compare the p99 of `cave_frame_ms` with 11.11 ms
([12-view CAVE frame](../reference/benchmarks.md#12-view-cave-frame)):

```sh
./build-bench/x3d_cave_bench /path/to/scene.x3d --cave --frames 600
```

## Compare two revisions

1. Build the `bench` preset for each revision in its own tree, for example a
   `git worktree`.
2. Write the [generated scenes](../reference/benchmarks.md#generated-scenes).
   Name the ones you want, because `cad300` alone is about 240 MB:

    ```sh
    python3 scripts/gen_bench_scenes.py bench-scenes city100 b10
    ```

3. Run each scene three times or more with the options its row in that table
   gives, alternating between the two builds:

    ```sh
    for run in 1 2 3; do
      ./build-bench/x3d_cave_bench bench-scenes/b10.x3d --frames 600 --no-wand --no-pick > b10-$run.json
    done
    ```

4. Report the median of the per-run values, with the revision, compiler and
   machine.

## In your own host

With `x3d/sdk.hpp` included and `namespace sdk = x3d::sdk;` declared,
pass a `TickTimings` to the session tick:

```cpp
sdk::X3DExecutionContext::TickTimings timings;
session->tick(now, &timings);
```

Read `systemsAndCascadeMs`, `postCascadeMs`, `transformsMs`, and
`boundsMs` from `timings`. Omit the argument to skip phase timing.

[The tick model](../explanation/tick-model.md) describes the phases, and the
[native host contract](../reference/native-host-contract.md) the session API.
