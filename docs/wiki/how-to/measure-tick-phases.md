---
title: Measure tick phases
summary: Get per-phase tick timings from the profile tool or from your own host.
tags: [how-to, execution, performance]
updated: 2026-12-02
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
