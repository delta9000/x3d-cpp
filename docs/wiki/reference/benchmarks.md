---
title: Benchmark tools
summary: What the tick profile and CAVE benchmark tools measure, their options, their output fields and the generated scenes.
tags: [reference, performance, benchmark]
updated: 2026-12-25
related:
  - ../how-to/measure-tick-phases.md
  - native-host-contract.md
---

# Benchmark tools

To run them, see [Measure tick phases](../how-to/measure-tick-phases.md). Both
print their options with `--help` and exit 0 when done, 1 on a usage error and 2
when the scene cannot be read or the run fails.

## x3d_runtime_tick_profile

`x3d_runtime_tick_profile FILE TICKS` parses the scene, creates a standard
`RuntimeSession`, takes a full snapshot and advances from zero at 30 Hz with a
fixed authored viewer and no pointer.

| Output | Contents |
|---|---|
| First lines | Parse, session and snapshot milliseconds |
| CSV rows, one per tick | Systems and cascade, post-cascade hooks, transforms, bounds, total tick, delta |
| Same rows | Added and removed placements, geometry, material and transform update counts, `lights_changed` |
| Last line | Total tick time, total delta time, and mean tick time in milliseconds |

It fails if the extraction walk budget is exhausted.

## x3d_cave_bench

`x3d_cave_bench FILE [options]` drives a scene the way an immersive host does:
tracker poses arrive faster than frames, a wand ray moves every frame, and each
frame runs one tick and one delta. By default the room origin is the bound
Viewpoint, so the head starts at the authored eye point and walks along the
room's -Z.

| Option | Default | Effect |
|---|---|---|
| `--cave` | off | Run the [12-view CAVE frame](#12-view-cave-frame) |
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
| `replacements` | Frames whose delta was a [replacement](subsystems/extract-deltas.md#replacement-deltas), counted by reason; empty when there were none |
| `rss_end_mb` | Peak resident set at the end of the run |

Each timing has mean, p50, p95, p99 and max. Compare `tracker_to_feed_ms` p99
with `frame_budget_ms` for the default loop.

### 12-view CAVE frame

Use `--cave` to measure the host CPU work for six walls and two eyes.
The benchmark advances simulated time at 90 Hz without sleeping. All walls share
one feed with [LOD and Billboard selection](subsystems/system-viewdependent.md#multiple-views)
for the tracked viewer. The benchmark pushes
one scripted head pose per frame, disables the wand and always picks one
pixel. These settings override the rate, wand and pick options. The walk
moves the whole room while sway and yaw move the eyes inside it.

For every [generated scene](#generated-scenes) except `tracks50`, both CAVE tools
start near the grid center with a cube diagonal normal to the grid. This
lets even a flat grid cross all six walls. Other filenames use the bound
Viewpoint. Leave walk at zero for the comparison since walking along the
tilted room axis can leave the field. On the first warmup both tools print
visible item counts to stderr in left/right eye pairs for front, back,
left, right, ceiling and floor. Counts reflect frustum visibility before
occlusion.

`animated50` generates the same scene as `b10`. Read the following JSON
fields in frame order. Each includes p50 and p99 over the measured frames.

| Field | Work per frame |
|---|---|
| `pose_push_us` | Generate the head pose and call `setViewerWorldPose` (microseconds) |
| `view_volumes_ms` | Build 12 world-to-clip matrices with `offAxisProjection * offAxisView` and submit them with eye poses and 1024 × 1024 surfaces via `setViews` using `ClipDepth::ZeroToOne`. The cube is 2 m across and the eyes are 64 mm apart. Forward depth spans 0.05 to 1000 m |
| `tick_ms`, `delta_ms` | One shared tick and delta |
| `visible_placements_ms` | Size the reusable mask buffer and call `visiblePlacements` once for all 12 views |
| `host_pick_ms` | One `pickPixel` sweeping the front wall for the left eye |

`tracker_to_feed_ms` includes view submission and ends at delta. Compare
`cave_frame_ms` p99 (the sum of the timed phases per frame, including
visibility and picking) with the 11.11 ms budget. GPU drawing and display
latency are outside this measurement.

## Generated scenes

`scripts/gen_bench_scenes.py` writes its scenes deterministically: the same
arguments give byte-identical files, so timings from two revisions on the same
files compare directly. They measure loading and steady ticking, not a late
Inline mount or a structural edit.

| Scene | Shape | Bench options |
|---|---|---|
| `city100` | 10,000 primitive Shapes on a 100 x 100 grid, no ROUTEs | `--frames 600 --no-wand --no-pick` |
| `lodfield60` | 3,600 three-level LODs on a 60 x 60 grid along the walk | `--frames 600 --no-wand --no-pick --walk 180` |
| `b10` | 2,500 Boxes, each animated by its own looping TimeSensor (cycle 2 + 0.01 i seconds) and five-key Position and Orientation interpolators | `--frames 600 --no-wand --no-pick` |
| `tracks50` | 2,500 Boxes in turn animated by scalar, color, spline, eased and scale tracks on 20 clocks, with 250 IntegerSequencer and IntegerTrigger pairs | `--frames 600 --no-wand --no-pick` |
| `cad300` | 300 IndexedFaceSets of 20k-60k triangles, creaseAngle 0.5, half with per-vertex colour indices, every third a USE, Groups six deep; about 240 MB | `--frames 60 --no-wand --no-pick` |
| `deep6x5` | Six Transform levels with five branches each, alternating X and Y offsets, 15,625 Box leaves | `--frames 600 --cave` |
| `inline80` | 80 Inlines over 20 child files of 50-200 Shapes, each child with Viewpoints and an animated ROUTE | `--frames 600 --no-wand --no-pick` |

`shadows` (900 Shapes under a DirectionalLight with shadows), `lines` (one
LineSet of 300,000 points) and `splats` (200,000 Gaussian splats) load the
GPU, for the [window timing](examples/wgpu-host-checks.md#window-timing) of the wgpu host.
