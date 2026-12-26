---
title: Domain explorations
summary: Run 50 headless SDK integrations and reproduce the practical limits they expose.
tags: [reference, examples, runtime]
updated: 2026-12-26
related:
  - index.md
  - ../runtime-session.md
---

# Domain explorations

Each row below names an independent program in `examples/integrations/`.
The hosts use small synthetic inputs, exercise real SDK calls and check a
domain result. A failed check prints a diagnostic and exits nonzero, including
in release builds. A passing check can still expose a limitation. For example,
the sail host compares two coordinate conventions against a known surface.

Start with the [findings and workarounds](#what-to-check-when-integrating)
to investigate a symptom. The tables below list the programs by application.

Run the 50 explorations from the repository root. The [full suite](index.md#domain-integrations)
also runs the ten earlier integrations, [50 extreme cases](extremes.md)
and the two groups covering [SDK integrations 111–160](frontiers.md)
and [node coverage](coverage.md).

```sh
cmake --preset dev
cmake --build build --target x3d_explorations --parallel 4
ctest --test-dir build -L exploration --output-on-failure
```

Use `-V` for the measurements. To isolate a case, take the source filename
without `.cpp` and prefix it with `x3d_integration_`.

```sh
cmake --build build --target x3d_integration_sail_loft
./build/x3d_integration_sail_loft
```

## Authoring and interchange

| Source | Task and check |
|---|---|
| `modular_housing.cpp` | Price two storeys of prefabricated flooring after a JSON round trip. Four edge panels and six standard panels cover 115.2 m². Try reusing a part name after replacing its geometry. |
| `stage_rig.cpp` | Move one of two PROTO battens over a scenery wagon. Reject a scalar cue, measure clearance down to 0.25 m of overlap and compare the live pose with the saved document. |
| `library_archive.cpp` | Migrate a VRML97 facsimile to JSON and XML. Rebase the scans, preserve the catalogue link and fallback order, and check what the legacy writer loses. |

## Motion and scheduling

| Source | Task and check |
|---|---|
| `broadcast_clock.cpp` | Hold a 25 fps broadcast wipe for four seconds. Check all 326 samples, including the last frame before the hold and the first after it. |
| `crane_motion.cpp` | Sweep a container along two splines through the same waypoints. Count clearance violations between keys for automatic and zero tangents. |
| `wind_farm.cpp` | Follow yaw telemetry through north and a mid-turn correction. Estimate energy from the resulting alignment and compare with fixed yaw. |

## Fabrication

| Source | Task and check |
|---|---|
| `pipe_shop.cpp` | Measure sheet metal for a tapered duct and outlet, checking the mesh against the developed pattern even with a repeated spine station. |
| `sail_loft.cpp` | Calculate cloth for a cylindrical NURBS sail panel under both weight conventions. Check the intended result against the analytical arc area. |
| `laser_cut.cpp` | Recover the cut perimeter and waste for a concave blank in millimetres. Exclude interior triangulation edges using source coordinate indices. |

## Asset delivery

| Source | Task and check |
|---|---|
| `travel_portal.cpp` | Activate a panorama link, wait through two pending polls and fall back to a local viewpoint after the transfer fails. Check the base directory received by the host. |
| `rail_yard.cpp` | Count usable wagon slots as sidings load. Capacity increases from 6 to 16. A missing spur produces a warning and contributes no slots. |
| `design_library.cpp` | Choose a furniture component from an EXTERNPROTO library. A pending release must wait. A failed release permits the older 1.20 m² worktop in place of the 1.44 m² revision. |

## Lighting and visibility

| Source | Task and check |
|---|---|
| `theater_lights.cpp` | Measure stage coverage for repeated targets. A backstage target inside the cone is outside the light's group, so its contribution must be zero. |
| `greenhouse_sun.cpp` | Trace three sun directions at each bench and count rays blocked by an opaque bridge. The calculation excludes glazing and indirect light. |
| `weather_fog.cpp` | Measure contrast along a scaled road under local fog and after switching to the global fog. Use the descriptor's distance transform to recover the range along the road. |

## Mobility and occupancy

| Source | Task and check |
|---|---|
| `accessible_path.cpp` | Compare a centreline ray with a finite-radius sweep through a doorway. Check first contact against the corner geometry just either side of tangency. |
| `platform_gap.cpp` | Locate platform and train edges above a continuous track bed. Measure an 80 mm gap before loading and a 55 mm gap after a suspension change. |
| `forklift_zone.cpp` | Replay a forklift path past a ProximitySensor and compare the occupancy events under sparse and interpolated sampling. |

## Motion capture and body geometry

| Source | Task and check |
|---|---|
| `dance_capture.cpp` | Jog through a four-beat HAnimMotion recording. Check the pose of a marker after a 90-degree turn and the actual frame after out-of-range seeks. |
| `sports_balance.cpp` | Trim a two-person canoe with a shared athlete model. Check total mass, inertia and the 88 mm shift in centre of mass when one seat moves 200 mm. |
| `tailoring.cpp` | Grade a skirt panel with a displacer. Measure each deformed mesh against an unchanged reference that shares the same Shape. |

## Materials and inspection

| Source | Task and check |
|---|---|
| `paint_lab.cpp` | Export two lacquers and a metallic control to GLB. Reimport and count distinct finishes after the conversion to metallic-roughness. |
| `woven_label.cpp` | Register a printed emblem to a woven texture. Measure a 3 mm phase error and check both UV sets after moving the print. |
| `weld_inspection.cpp` | Change a shader threshold, reject a mistyped edit and count hot readings using the extracted uniforms on the CPU. No shader compiler or GPU is involved. |

## Displays and typography

| Source | Task and check |
|---|---|
| `planetarium.cpp` | Aim a sky camera at two targets and empty sky while the reticle stays fixed. Route picks through the layers in display order. |
| `airport_signs.cpp` | Prepare a glyph cache for a bilingual departure sign. Reassign the gate and check whether fitting the longer code also shrinks the destination. |
| `live_scoreboard.cpp` | Update a score in place, then resize a pixel-aligned overlay across portrait and thumbnail surfaces. Check the visible crop and render item lifetime. |

## Fluids, volumes and point clouds

| Source | Task and check |
|---|---|
| `water_fountain.cpp` | Sample an upward jet at two tick rates. Compare particle counts, direction and apex with the ballistic solution and inspect the geometry updates. |
| `volcanic_cloud.cpp` | Sample a synthetic ash survey along a transect. Transform world points to voxel coordinates, apply calibration and reject out-of-volume readings. |
| `quarry_lidar.cpp` | Remove vegetation from a coloured point cloud. Compare aggregate volume from the original double-precision survey and its extracted display mesh. |

## Spatial streaming

| Source | Task and check |
|---|---|
| `district_tiles.cpp` | Refine a 3D Tiles district into GLB buildings. Withhold the new roof area while one building is pending and check the 96 m² reduction once both are ready. |
| `trail_lod.cpp` | Cross a GeoLOD threshold on a footbridge. Check the 8 m overview, 10 m surveyed route and fallback requests on re-entry. |

## Human input and dispatch

| Source | Task and check |
|---|---|
| `ticket_kiosk.cpp` | Accept station codes from a StringSensor. Test a multibyte deletion, repeated sales and invalid entries against the expected receipt of 1,000 cents. |
| `elevator_dispatch.cpp` | Transfer a call button between two lift schedules. Check the disconnected interval, reject an unknown input and account for 65 m of combined travel. |

## Optical and acoustic ranging

| Source | Task and check |
|---|---|
| `telescope_tracking.cpp` | Track a guide star across a rectangular detector with an orthographic camera. Compare sampled field exits with the analytical crossing before engaging tracking. |
| `sonar_fan.cpp` | Sound a tilted seabed at nine angles. Check slant range, transformed normal, incidence, two-way delay and misses at the survey boundaries. |

## Scan processing and infrastructure

| Source | Task and check |
|---|---|
| `sculpture_scan.cpp` | Import a binary PLY scan, project Gaussian splats and crop a wing detail to an eight-pixel grid after removing an invisible reference. |
| `road_marking.cpp` | Unpack a delayed mesh once for three road dashes. Apply each placement and estimate 0.45 L of paint, excluding two gaps. |

## Media and print

| Source | Task and check |
|---|---|
| `cinema_sync.cpp` | Simulate a MovieTexture decoder and a 24 fps proxy. Respect a pending master, report the proxy metadata and check a reverse cue from frame 95 to frame 0. |
| `print_proof.cpp` | Register white and colour films for a transparent sticker. Compare grey-alpha and RGBA coverage at every dot and verify two embedded images in GLB. |

## Editing and replay

| Source | Task and check |
|---|---|
| `kitchen_layout.cpp` | Keep the dishwasher selected while reordering cabinetry. Compare a live node ID, a named path and a stale positional path when measuring sink spacing. |
| `circuit_editor.cpp` | Reject two faulty traces and replay a connector edit on a fresh schematic. Check a 30 mm trace before editing and a 70 mm connected trace after replay. |

## Charting and gradients

| Source | Task and check |
|---|---|
| `marine_chart.cpp` | Convert a UTM gate between buoys and test two tracks for a 12 m vessel. Check the local ground distance against the projection scale. |
| `funicular_grade.cpp` | Extract a track profile from a geodetic height grid. Recover lattice positions from repeated triangle corners and compare length and grade with an independent calculation. |

## Telemetry

| Source | Task and check |
|---|---|
| `regatta_tracking.cpp` | Replay DIS updates for two racing boats without opening sockets. Compare distances to the finish as one stream falls silent, times out and resumes. |
| `substation_alarm.cpp` | Replay a synthetic current meter. Reject a brief surge, raise an alarm at two continuous seconds at or above 400 A and clear it below the threshold. |

## Asset intake and device compatibility

| Source | Task and check |
|---|---|
| `gallery_ingest.cpp` | Admit a neon design under exact byte, node and field limits. Cancel withdrawn work, test an expired deadline and measure 2 m of tubing on a successful retry. |
| `mobile_delivery.cpp` | Select a static or tappable transit marker for phones with different X3D editions, profiles and optional components. Decline delivery if neither file fits. |

## Restoration and projection

| Source | Task and check |
|---|---|
| `restoration_cutaway.cpp` | Inspect a historic door using a transformed clip plane. Move the section from 25 mm to 12 mm and check which layers remain visible after the edit. |
| `mural_projection.cpp` | Register a projected slide to survey marks. Correct a 0.4 m offset and detect the projector change independently of the ordinary light list. |

## What to check when integrating

Three areas deserve attention first. Each program below uses small, synthetic
inputs. The results describe this build and these inputs. They do not establish
an X3D conformance violation or certify equipment.

1. **Investigate scene identity and URL resolution.** In `modular_housing`
   an unreachable part can block reuse of its name. In `travel_portal` a
   known session directory can be absent from an Anchor request. Both cases
   have a working alternative. Add regression checks for the intended
   behaviour before changing how shared nodes or nested documents resolve.
2. **Guard against silent measurement errors.** Compare with a known length,
   area or volume before quoting quantities. The wrong coordinate convention
   inflates the sail estimate by 6.2% in `sail_loft`. Using display precision
   in `quarry_lidar` overstates the stockpile by 3.66%.
3. **Separate input sampling from display updates.** A four-second interval
   misses a two-second visit in `forklift_zone`. Two sales in a single tick
   can merge in `ticket_kiosk`. Test the slowest expected host cadence and
   bursts of input, including repeated values.

### Scene identity and persistence

- **An SFNode replacement can reserve a name that has disappeared from the file.**
  Run `modular_housing`. Assign a DEF to a Box under `Shape.geometry`, then use
  `add` to replace the Box with a Sphere. The old Box still resolves by name.
  Binding that name to a new Box throws, even though XML has no occurrence
  of the old Box. In a chain of calls the attachment has already happened
  when `def` throws. The example verifies that `remove` followed by `insert`
  frees the name. Review `SceneBuilder::attach` in `runtime/SceneBuilder.cpp`
  alongside the `forgetUnreachable` call in `remove`. A replacement should
  still preserve names on nodes referenced by another placement.
- **A PROTO's authored override can differ from its live value.** In
  `stage_rig`, the first cue moves the batten to 4 m. Writing the session
  document and loading it again restores 6 m. Keep a separate record of
  live cues for restarting a show. For an interface field, use the execution
  context’s `protoInterfaceField`. A lookup limited to the generated
  fields of the primary node can miss the interface.
- **A successful legacy export can lose an identifier.** In `library_archive`,
  inspect `Vrml97Writer::warnings()` and reparse the output. The VRML97
  derivative lacks the archive metadata. Keep the X3D master and make
  preservation of required fields an explicit export check.

### Loading and scheduling

- **An empty document base can mask the session directory.** In
  `travel_portal`, the first run passes an empty base to `parseDocument`, leaving
  `SessionOptions::baseUrl` set. The callback sees `ridge.x3d` with an empty
  base. The parsed node has an entry with an empty value in `nodeBaseUrls`.
  The Anchor handler in `runtime/events/X3DSceneBridge.cpp` uses the fallback
  only for an absent entry. Supply the
  base at parse time and include both the authored URL and the resolved
  directory in resource logs.
- **Pending work has different owners.** The EXTERNPROTO in `design_library`
  requires the host to retry the top-level load. The Inline in `rail_yard`
  retries on session ticks with a session resolver. The Anchor in
  `travel_portal` polls the same transfer three times. Key transfers by
  request identity and distinguish pending from failed before taking a
  fallback or counting installed capacity.
- **Pause and resume are state changes.** Add `resumeTime="7"` alongside
  `pauseTime="3"` on the clock in `broadcast_clock`. The later resume time
  supersedes the pause and wall frame 75 displays frame 75 instead of
  holding frame 74. The working example issues the resume command while
  paused.
- **Sample rate affects zone reports.** In `forklift_zone`, a four-second
  sample interval can cover the entire passage with both endpoints outside.
  Subdivide a known trajectory or test the swept path when missed crossings
  matter. Interpolation between samples assumes a path.

### Measurement conventions

- **Calibrate weighted surfaces.** In `sail_loft` the control points are
  Euclidean. Reading them as premultiplied raises the nominal 4 m top edge
  to 4.287 m and adds 0.522 m² to an 8.377 m² estimate. Both inputs parse.
  Set `meshOptions.nurbsWeightMode` for the source and test a known length.
- **A mesh needs topology checks before measurement.** The repeated station
  in `pipe_shop` produces eight zero-area triangles. Ignore them when
  classifying end plates. In `laser_cut`, identify each edge by the source
  coordinate pair to avoid billing tessellation diagonals as cut lines.
- **Keys alone do not bound the path.** In `crane_motion`, automatic spline
  tangents overshoot the corner by 2 m horizontally and 0.667 m vertically.
  The container violates the example's clearance at 168 of 241 samples.
  Zero tangents at the stops remove those sampled violations. Sampling
  alone cannot certify continuous clearance.
- **Check scope before attenuation.** The backstage meter in `theater_lights`
  receives a raw falloff of 0.4485 for a spotlight outside its group.
  Apply `lightApplies` or use the placement's scoped light list first.
- **Distance depends on the coordinate frame.** In `weather_fog` the
  descriptor's scalar range is 40, while the scaled Z range is 60 m.
  At 30 m the transformed contrast is 0.368. Substituting raw world
  distance gives 0.050. Apply `worldToFogDistance` to the displacement.

### Data shared across placements

- **Count actual placements.** Walking each DEF once in `sports_balance`
  gives 95 kg for a 170 kg crew and canoe. For mass properties use one
  `SegmentPlacement` per segment path, taking care to count a segment with
  several shapes only once. In `tailoring` the authored coordinates stay
  fixed while the mesh area increases from 0.240 to 0.252 m². Track the
  geometry updates of the graded placement separately from its reference.
- **Read back the frame after a seek.** In `dance_capture`, setting frame
  8 on a four-frame clip succeeds. The next tick samples frame 3. A request
  for −1 samples frame 0. HAnimMotion rotation channels are in degrees.

### Materials in transit

- **Two approved finishes can collapse into one.** In `paint_lab` the two
  lacquers differ only in specular tint. Both return from GLB with roughness
  0.5 and metallic 0. The physical control retains 0.2 and 0.85. Flag
  conversions that omit specular colour before using a GLB for sign-off.
- **An identity texture transform can carry information.** Remove the second
  transform in `woven_label`. The emblem repeats six times because it now
  reuses the cloth transform. Retain the identity entry and use each
  texture's channel to find its UV set.
- **Dynamic fields have a separate read path.** In `weld_inspection`,
  `readField<float>` on the node cannot see the authored shader uniform.
  Read `shaderProgram->fields` from the material. Writing `205.0` fails a
  type check, while `205.0f` changes the material and leaves the mesh intact.

### Display coordinates and type

- **A font can be rejected on a character absent from the sign.** In
  `airport_signs`, the SDK probes Latin A before collecting the code points
  in 東京 and B11. The sparse face fails the probe. Use consistent font
  metrics for preflight and extraction. Changing the gate code also shortens
  the unchanged destination from 2 m to 1.667 m because `maxExtent` applies
  to the entire block. Separate the Text nodes for independent sizing.
- **Layout can invalidate the item list.** In `live_scoreboard`, a goal
  changes one geometry. Each resize produces a replacement with reason
  `LayoutClip`. Release old items before installing new ones, even when
  the numeric IDs match. At 701 × 1233 pixels, using `viewportRegion`
  on the clip returns 161 × 39. Use `clipRegion` to recover 160 × 40.
- **Layer numbers include the default layer.** In `planetarium` the
  two-entry LayerSet has three slots with 0, 2 and 1 draws. Retain the
  mapping between draw order and layer index when aiming a pick ray.

### Scientific measurements

- **Preserve survey precision.** At northing 6,000,000 m, `quarry_lidar`
  measures 102 m³ using the display mesh and 98.4 m³ using the original
  coordinates. That is a 3.66% overestimate. Follow `sourceCoordIndex`
  back to CoordinateDouble or rebase to a local origin before converting to float.
- **Bound the sample before interpolating.** In `volcanic_cloud` a query
  beyond the survey can repeat the edge reading of 1 mg/m³. Transform the
  point to texture coordinates and explicitly reject points outside [0, 1]
  on any axis. An unknown concentration is distinct from a measured zero.
- **Geometry updates do not mark every moving particle.** In
  `water_fountain`, read `particleFrame` even when no geometry changed.
  The 64 Hz and 256 Hz runs reach 1.812 m and 1.840 m respectively for
  a theoretical apex of 1.85 m. Choose a step size from the required tolerance.

### Streaming and caching

- **A local tileset still needs a frame.** Omit the frame arguments to the
  Tileset in `district_tiles`. The overview area falls from 1,824 to 912 m²
  because the height axis becomes Z. Use `tiles::frameOf(bytes).origin` to
  orient the model. In this setup three GLBs trigger six successful reads
  across inspection and import. Cache transferred bytes by URL or pass
  already retrieved bytes into the importer.
- **Zero detail can mean waiting.** In `trail_lod`, the level is zero at
  15 m and while a child is pending at 14 m. After stepping out to 15 m
  and back, both the unavailable primary and its working backup are
  requested again. Count resolver calls alongside level changes.

### Input and routing

- **One tick can merge two confirmations.** In `ticket_kiosk`, replace the
  first `submit();` with `keys.pushTerminator();`. The two A2 submissions
  then precede one tick and only four of five confirmations arrive. The
  StringSensor coalesces each output within a tick. Queue submissions
  separately, even when the display runs more slowly than the scanner.
- **Check route endpoints before taking a button live.** In
  `elevator_dispatch`, the session rejects the misspelt input `nexxt`
  with `UnknownField`. Connecting the same typo through the lower-level
  execution context accepts the connection. Step 7 then leaves the west
  lift on floor 0 even though the button event was accepted. Use
  `RuntimeSession::addRoute` for checked live edits.

### Sensing and projection

- **An event time can lag a crossing.** In `telescope_tracking`, the
  centre leaves the detector at about 3.239 sidereal hours. With hourly
  ticks the VisibilitySensor reports the exit at hour 4. Use the same
  aspect ratio for sensor and camera, and refine the time near the boundary.
- **A distance is not always a ray parameter.** The sonar beam with
  direction (−1, −1, 0) in `sonar_fan` hits at (−16, −16, 0) m. Its distance
  is 22.627 m. Passing that value to `Ray::pointAt` moves past the hit.
  Use `PickResult.point` or normalise directions before sampling.
- **Projected splats lose the input order.** In `sculpture_scan` the
  nearest landmark is first in the PLY and second in the projection.
  Another landmark disappears behind the camera. `ProjectedSplat` lacks
  both source index and placement ID. Retain landmark identities separately
  until the projection API can return them. Convert the Y origin for a
  top-left image editor.
- **Some SDK types require another namespace.** In `road_marking` the
  SDK exposes PackedMesh but the attribute and component enums used to
  populate it are in `x3d::runtime::extract`. Once the resource arrives,
  unpack the shared payload once and calculate coverage per placement.

### Media and print

- **Reverse playback starts at a boundary.** Before duration is known,
  `cinema_sync` sees positive infinity for the requested time. The four-second
  proxy starts at exactly 4 s, which would select frame 96 of a 96-frame
  movie at 24 fps. Handle the sentinel before any integer conversion and
  clamp the endpoint to frame 95. After changing the URL to `next.mpg`,
  duration resets to −1 but width, colour depth and sound status still
  reflect the first load. Associate metadata with the URL actually opened.
- **RGB values can survive under zero alpha.** In `print_proof` the red
  patch must remain clear. Check the alpha of grey-alpha and RGBA films
  together. For an inline source read `inlinePixels` even when the separate
  URL resolution field indicates failure. Each film covers 800 mm², half the
  sheet. This is a coverage check
  without colour management or printer calibration.

### Selection and validation

- **A valid path can select the wrong object.** In `kitchen_layout` moving
  one cabinet to the end of the list changes the part at
  `/roots/0/children/1`. The old dishwasher path now returns drawers. That
  changes the measured spacing from 0.75 m to 1.35 m. Keep a NodeId while
  the session is live, refresh the path after edits and use a stable DEF
  when reopening a revised file.
- **Check counts across fields.** The first probe in `circuit_editor`
  declares a LineSet with `vertexCount="3"` but supplies only two complete
  triples. The field parser accepts them and document validation reports
  zero diagnostics. A validator check comparing the total requested vertices
  with the point count would catch the mismatch. The host rejects the
  short list before committing either endpoint.

### Chart scales and height data

- **Coordinate order belongs to each input.** In `marine_chart`, delete
  `"easting_first"` only on the receiver fixes. They still parse, but
  maximum X changes from 21 m to over 4.65 million metres. UTM defaults
  to northing first. Check a baseline as well as the local extent.
- **Scale the measured heights.** In `funicular_grade`, removing
  `yScale="0.1"` turns decimetres into metres. The lowest local Y changes
  from about −1 m to 1,160 m. The heights are absolute elevations in
  this example. Changing the third value of `geoGridOrigin` from 130 to
  zero leaves the bounds unchanged.

### Intake and delivery

- **A field budget can count scalars.** In `gallery_ingest`, four 3D
  positions need a limit of 12. Reducing the byte, node or scalar limit by
  one yields the same `LimitExceeded` status. Manual withdrawal and deadline
  expiry both yield `Cancelled`. Log the diagnostic and retain the queue's
  reason for stopping if the retry policy depends on it.
- **Match editions as well as components.** In `mobile_delivery` the basic
  file declares 3.3, even though its features fit 3.0. A viewer limited to
  3.0 cannot take the unchanged file. The enhanced 4.0 marker fits a viewer
  that extends Interchange with PointingDeviceSensor level 1. A named
  profile comparison alone would overlook this combination.

### Telemetry clocks

- **Start the receiver before sending.** In `regatta_tracking`, injecting
  the first two reports before `tick(0)` leaves the sailors at the start.
  The loopback network delivers to open channels only. Check `isActive`
  separately from marker visibility. The last estimated pose remains
  visible when the stream expires.
- **Equal sequencer outputs can retrigger a timer.** In `substation_alarm`,
  try `key="0 0.8 1" keyValue="false true true"`. At full scale the
  BooleanSequencer enters another interval and reports true again. The
  TimeTrigger resets at 5.75 s and delays the alarm. Use a single interval
  for the entire overload range or filter repeated values in the host.

### Restoration workflows

- **Check the units of a section plane.** In `restoration_cutaway`, a
  local plane of `0 0 -1 25` under a scale of 0.001 places the cut at
  25 mm. The extractor honours the cut, but validation reports a maximum
  of 1 for the fourth component. The equivalent local offset of 0.25
  under a scale of 0.1 passes. Review how the plane's range constraint is
  applied to its distance component. Normalise the world plane equation
  before using it to measure the retained thickness. Moving the section
  causes a full replacement with reason `DescriptorSource`.
- **Projectors have separate revision counters.** In `mural_projection`
  a 0.4 m correction changes the projector revision while `lightsChanged`
  remains false. Check `projectedLightRevisions()` and test
  `projectorApplies` separately from geometric coverage. The wall label
  is inside the beam but outside its scope.
