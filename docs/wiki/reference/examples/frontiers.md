---
title: SDK integration report
summary: Measurements, reproduction steps and recommendations from 50 integrations across 21 groups of applications.
tags: [reference, examples, runtime]
updated: 2026-12-26
related:
  - index.md
  - explorations.md
  - extremes.md
---

# SDK integrations 111–160

This report records the results at 160 programs. The [full integration
report](coverage.md) covers all 210 and includes the latest format checks.

The 50 additions bring this collection to 160 runnable C++ applications.
They exercise scripting, metrology, particle transport, audio graphs, authoring
and other areas that the earlier examples touched lightly or missed.
The new programs parsed **79 distinct node types** whose exact names
were absent from the first 110 programs. All 160 passed five consecutive
runs. A separate serialization experiment exposed a change in effective
audio settings even when the public fields survived intact. We also found
a joint name that passed validation and silently prevented a pose from
moving the intended limb.

## Findings to act on first

### 1. Make Convolver initialization independent of attribute order

**Investigate as a potential SDK defect.** In `canyon_delay.cpp`, two
convolvers have identical field values. In the first, the buffer captures
the requested normalization. In the second, the buffer uses the default.
The validator accepts both. A host comparing the coefficients and
`getNormalize()` alone misses the difference.

```xml
<Convolver normalize="true" buffer="0.25 0.75"/>
<Convolver buffer="0.25 0.75" normalize="true"/>
```

| Source order | Public flag | Effective on input | XML reload | JSON reload | ClassicVRML reload |
|---|---|---|---|---|---|
| Flag first | True | True | False | False | False |
| Buffer first | True | False | False | False | False |

The three reload columns show `bufferNormalization()`. All writers in this
build emit the buffer first. A buffer write records the then-current flag
in `generated_cpp_bindings/x3d/nodes/Convolver.cpp`.
`runtime/sound/SoundSystemProcessing.cpp` reads that recorded flag.
The measured discrepancy concerns the setting supplied to the backend.
This experiment did not render audio or measure an audible difference.

**Workaround.** Compare the effective flag with the intended setting,
copy the coefficients and call `setBuffer` after setting `normalize`.
The controlled reload in this example goes from 1 to 0 and back to 1.
For a fix, test both attribute orders and all three writers. Apply initial
fields before committing the first response. Keep the existing behavior for
a later live edit, where changing the flag takes effect on the next buffer write.

### 2. Use the same joint names in HAnim validation and pose filtering

**Investigate an SDK inconsistency.** In `puppetry.cpp`, the humanoid
is named `doll`. Its skeleton and pose both refer to `doll_r_knee`.
The validator accepts the joint. The cue starts and finishes, yet at
articulation level 1 the eyelet stays put. In a control run, changing both
names to `r_knee` and keeping level 1 restores all 160 mm of string travel.

| Joint name | Pose level | Initial length | Length after 2 s | Take-up |
|---|---:|---:|---:|---:|
| `doll_r_knee` | 1 | 560 mm | 560 mm | 0 mm |
| `r_knee` | 1 | 560 mm | 400 mm | 160 mm |
| `doll_r_knee` | −1 | 560 mm | 400 mm | 160 mm |

`runtime/hanim/HAnimNames.cpp` looks for an exact match and then tries
removing the humanoid prefix. The level check in
`runtime/hanim/HAnimPoseSystem.hpp` looks up the full name directly.
Share the validator's lookup for level filtering and test prefixed and
unprefixed names at the same level. Preserve exact matches first. For now,
use canonical names where they are unambiguous. Setting the pose level to
−1 bypasses **all** level filtering, which can activate other joints too.

### 3. Make the observation time explicit for sensors

**Document the sampling boundary.** In `train_clearance.cpp`, raising the
load by 250 mm changes a pass into a failure. The movement tick still reports
100 mm of free space. The next tick reports a 150 mm overrun.
`PickSensorSystem::beginTick` evaluates the target before queued movement
is processed in `runtime/events/X3DExecutionContextCascade.cpp`.
Associate a measurement with the scene state the sensor saw. A regression
test should record the clearance on both ticks and after the wagon leaves.

In `border_ferry.cpp`, the berth ends 30 m east of the origin. The crossing
time is 45 s, while the accompanying fix is 45 m east at 50 s.
`runtime/events/ViewDependentSystem.cpp` computes the boundary time along
the previous motion segment and emits coordinates from the current pose.
Use the time directly for dwell. Interpolate the position at that time
to avoid a 15 m location error. Document the two clocks together and test
a segment long enough that the difference matters.

### 4. Expose when sampling can change a decision

**Numerical limit.** The casting has four empty voxels in a 4 × 4 × 8 grid.
At the default step the ray through two isolated pores samples their faces
at 0.5 and misses the 0.4 threshold. A half step finds four crossings
there and six across all columns. Count transitions independently at the
voxel centres, then repeat the trace at two step sizes. Include both a
single-voxel feature and a wider void in the volume-tracing examples.
A half step solved this fixture. Other spacings and thresholds need their
own convergence checks.

The die in `candy_nozzle.cpp` has a related failure mode. Default sampling
lowers the star tip by about 0.667 mm and changes the predicted portion
from 4.000 g to 4.074 g. Sampling the corners explicitly recovers the
known area. Geometry consumers should also filter the 128 collapsed
triangles at the closed pole of `lantern_shade.cpp` before measuring flux.

### 5. Distinguish a successful request from a completed operation

**Host integration.** In `spice_blend.cpp`, input delivery succeeds without
an engine, leaving an empty dispenser. In `fossil_gallery.cpp`, a registered
engine can request an exhibit, but a callback must handle navigation.
In `security_monitor.cpp`, the camera continues refreshing after its two
scheduled stills finish. Check the routed result, queued request or actual
capture flag. Setup examples should exercise both the missing service and
the working configuration.

**Preserve intentional contracts.** The embroidery example accepts a raw
line width factor of −2 while the line type rejects zero. The existing
`runtime/extract/tests/scene_extractor_snapshot_test.cpp` test for
`LineProperties` explicitly expects that behavior. Assign a physical fallback
width in the application. Likewise, `property_tour.cpp` demonstrates that a
hidden entry can remain selectable. Build a visitor tour from the listed
viewpoints, and keep private content out of visitor scenes.

### 6. Preserve each input when a field can lose information

**Keyboard events.** Sending T and H together in `stenography.cpp`
produces just H at the listener. The code in
`runtime/events/KeyDeviceSensorSystem.hpp` retains one press and one
release per update. The final transition supplies `isActive`. Preserve
each key edge in the host before sending it to the scene, or tick separately
at the recorded timestamps. A useful test would hold one key during another
key's release and inject one auto-repeat. The example recovers two strokes
at 85 and 126 ms while ignoring the repeat for the transcript.

**Telemetry.** In `telemetry_words.cpp`, a 32-bit payload declaration
accompanies only two bytes. The send path in
`runtime/events/DisSystem.cpp` copies the bit count, then narrows each
integer entry separately to a byte. The application must pack its two
16-bit readings into four bytes. Validate both element ranges and the
declared bit count at the boundary. Add a diagnostic for a declared length
that exceeds the supplied bits. The test used in-process loopback.

**Mesh attributes.** An apparently complete output array can hide missing
source data. The loom receives two zero matrices at repeated corners and
underestimates warp coverage by 22.23 percentage points at the displayed
precision. A welded seam mixes 150 cm² of glaze in the mosaic.
`runtime/geometry/MeshBuilderComposed.cpp` deliberately forces per-vertex
colour for the triangle and quad sets. Check source attribute counts and
split vertices where a material changes. A diagnostic for incomplete
attribute arrays would help exporters catch the first error before upload.

## How the results were measured

The baseline is the 110 sources at `26386c47` in this integration branch.
The SDK comes from `delta9000/x3d-cpp` at `643551eb`. The 110 earlier
source files are unchanged. The tests used the development configuration
on Debian 13 x86-64 with Clang 19.1.7.
GCC 14 checked syntax for the new hosts. The Clang checks also compiled them
without the CMake integration group's shared SDK precompiled header.

| Observation | First 110 | New 50 | Combined |
|---|---:|---:|---:|
| Independent executables | 110 | 50 | 160 |
| Successful runs over five passes | 550 | 250 | 800 |
| Programs with observed direct document parses | 104 | 50 | 154 |
| Direct document parses in one instrumented run | 128 | 68 | 196 |
| Distinct types seen in parsed documents | 107 | 113 | 186 |

The audit linked a second executable from each eligible program's object
files. A wrapper intercepted direct `parseDocument` calls. Each call used the SDK's own
parser and the original resolvers and limits. The audit read live nodes
from `scene.nodeBaseUrls` immediately after parsing and collected
`nodeTypeName()` values. This includes scenes assembled from strings.
The instrumented direct runs had to produce the same output as the
ordinary executables.

We saw 79 node types in the new parses that were absent from the
previous parses. We also checked every exact name against all words in
the 110 earlier source files, including comments. 79 types survived
both checks across 48 of the new hosts. The two other programs exercised new APIs.
`backstage_tree` uses `RuntimeSession::outline` and `SceneTreeRow`, while
`ergonomics` uses `validateHAnim` and `standardSiteNames`. Both sets of
calls were absent from the earlier hosts. This conservative test
can miss new uses. A host may build nodes directly, use a loader, add nodes
during a tick or mention a name without instantiating it. These counts
describe the integration corpus. They cannot establish SDK branch coverage
or novelty relative to upstream tests.

### New node types observed

`Analyser`, `AudioDestination`, `Billboard`, `BlendedVolumeStyle`,
`BoundedPhysicsModel`, `CADAssembly`, `CADFace`, `CADLayer`, `CADPart`,
`ChannelMerger`, `ChannelSelector`, `ChannelSplitter`, `CollidableShape`,
`CollisionCollection`, `ColorDamper`, `ComposedCubeMapTexture`,
`ComposedVolumeStyle`, `ConeEmitter`, `Contour2D`, `ContourPolyline2D`,
`Convolver`, `CylinderSensor`, `Delay`, `DynamicsCompressor`, `EaseInEaseOut`,
`EnvironmentLight`, `FillProperties`, `Gain`, `GeneratedCubeMapTexture`,
`GeoLocation`, `GeoMetadata`, `GeoProximitySensor`, `GeoTouchSensor`,
`GeoViewpoint`, `HAnimPose`, `IndexedQuadSet`, `IntegerTrigger`,
`IsoSurfaceVolumeData`, `KeySensor`, `LinePickSensor`, `LineProperties`,
`LoadSensor`, `Matrix3VertexAttribute`, `NavigationInfo`, `NurbsCurve2D`,
`NurbsSweptSurface`, `NurbsSwungSurface`, `NurbsTrimmedSurface`,
`OpacityMapVolumeStyle`, `PickableGroup`, `PlaneSensor`, `PointPickSensor`,
`PolylineEmitter`, `PositionDamper2D`, `PrimitivePickSensor`, `ProgramShader`,
`ProjectionVolumeStyle`, `ReceiverPdu`, `RenderedTexture`, `RigidBody`,
`RigidBodyCollection`, `ScalarChaser`, `ScreenFontStyle`, `ScreenGroup`, `Script`,
`SegmentedVolumeData`, `ShaderProgram`, `SignalPdu`, `SingleAxisHingeJoint`,
`SphereSensor`, `SquadOrientationInterpolator`, `StaticGroup`,
`StreamAudioSource`, `SurfaceEmitter`, `TextureBackground`, `TransformSensor`,
`TransmitterPdu`, `ViewpointGroup`, `WindPhysicsModel`.

### Exchange and validation

For each new program with a direct parse, a second experiment wrote and
reparsed the scene before the domain calculation. Each format ran in its
own process. We compared exit status, printed output and diagnostics against
the direct run. 150 conversion runs completed. 49 programs printed identical results in all three
encodings. Only `canyon_delay` changed output, in all three. Its check detected
the effective flag change and verified the recovery. All converted runs returned
success. No validation diagnostics were recorded during the new direct or
converted parses.

A second scan extracted 153 complete scene literals from C++ raw strings,
including 49 in this group. The scan checked root, DEF and ROUTE counts and ran
validation before and after each conversion. These counts held for all extracted
literals. Only four older programs produced standalone diagnostics. Three need
assets supplied by the application (`rail_yard`, `design_library`,
`road_marking`). The `restoration_cutaway` scene deliberately tests a plane range
warning. This scan excludes scenes assembled from fragments.

The fixtures are small and synthetic. The examples run offline and check
calculations, descriptors, event delivery and state transitions. They do
not certify physical models, graphics quality, audio fidelity, network
interoperability or safety. Particle counts refer to the tested seed and
implementation. The conveyor and hinge examples use a recording backend
and encoder replay. They do not simulate rigid-body dynamics.
Printed equality covers only the observed quantities and their displayed precision.

## Running the integrations

From the repository root, use Git, Ninja, CMake 3.21 or newer and a C++20
compiler. The default configuration includes QuickJS. Disabling it omits
`spice_blend` and `fossil_gallery`, leaving 48 in this group and 208 total.

```sh
cmake --preset dev
cmake --build build --target x3d_frontiers --parallel 4
ctest --test-dir build -L frontier -V
cmake --build build --target x3d_integrations --parallel 4
ctest --test-dir build -L integration --repeat until-fail:5 --output-on-failure
```

Each case below names a source in `examples/integrations/`. Prefix the
filename without its extension with `x3d_integration_` to run just that case.

```sh
cmake --build build --target x3d_integration_canyon_delay
./build/x3d_integration_canyon_delay
```

## Case directory

| Application area | Sources |
|---|---|
| Recipe automation and collection tours | `spice_blend.cpp`, `fossil_gallery.cpp` |
| Interactive machines | `pottery_wheel.cpp`, `canal_sluice.cpp`, `planet_globe.cpp` |
| Industrial and earth imaging | `casting_voids.cpp`, `glacier_tomography.cpp`, `parcel_scanner.cpp` |
| Assembly and metrology | `turbine_service.cpp`, `train_clearance.cpp`, `auction_gavel.cpp` |
| Process displays | `dye_bath.cpp`, `coffee_roaster.cpp`, `calligraphy.cpp` |
| Tooling and ornamental craft | `porthole.cpp`, `candy_nozzle.cpp`, `lantern_shade.cpp` |
| Sound engineering | `translation_booth.cpp`, `canyon_delay.cpp`, `compressor_meter.cpp` |
| Location-aware services | `orchard_map.cpp`, `border_ferry.cpp`, `coastal_atlas.cpp` |
| Particle transport | `grain_chute.cpp`, `pollen_drift.cpp`, `waterfall.cpp` |
| Drawing and notation | `embroidery.cpp`, `zoning_hatch.cpp` |
| Display surfaces | `security_monitor.cpp`, `wayfinding.cpp` |
| Human navigation | `canyon_walk.cpp`, `property_tour.cpp` |
| Environmental lighting | `jewel_case.cpp`, `sky_dome.cpp` |
| Motion transitions | `tram_braking.cpp`, `camera_dolly.cpp` |
| Input and resource readiness | `stenography.cpp`, `freight_manifest.cpp` |
| Spatial selection | `fruit_grader.cpp`, `chess_reach.cpp` |
| Radio simulation | `radio_studio.cpp`, `telemetry_words.cpp` |
| Mesh attributes | `ceramic_tiles.cpp`, `loom_shader.cpp` |
| Live scene authoring | `festival_stalls.cpp`, `backstage_tree.cpp` |
| Mechanical simulation | `baggage_belt.cpp`, `bell_hinge.cpp` |
| Pose interchange | `puppetry.cpp`, `ergonomics.cpp` |

## Recipe automation and collection tours

### Spice blend (`spice_blend.cpp`)

**Script, ScriptOptions.engines**

Scale 101 g into 51 g of salt, 30 g of cumin and 20 g of pepper. Reject a 1,001 g
request, then scale a 250 g batch.

Posting the 101 g order succeeds even when the engine list is empty. All three
scales still show zero after the tick. Link QuickJS and register the engine before
creating the session, then verify the routed output as well as the write result.

### Fossil gallery (`fossil_gallery.cpp`)

**BrowserRequest, ScriptOptions.browserHandler**

Run an offline fossil tour twice. One run displays a warning, and the other
selects the second of two exhibit names and opens the Jurassic card.

With QuickJS running and no browser handler, Browser.loadURL throws inside the
script. A handler receives the requested names in order, but the active world
still has no exhibit card. Select a locally available name and open its scene in a
separate session.

## Interactive machines

### Pottery wheel (`pottery_wheel.cpp`)

**CylinderSensor**

Paint a stripe around an 80 mm radius cup on a potter's wheel and verify 502.655
mm of brush travel across two grips.

After a 270 degree overhead drag, the sensor saved an offset of −90 degrees.
Another 90 degree stroke returned the offset to zero despite a complete turn under
the brush. Sample at intervals shorter than half a turn and accumulate signed
changes in the cup's bearing with std::remainder.

### Canal sluice (`canal_sluice.cpp`)

**PlaneSensor**

Lift a two-metre-wide sluice to a 1.2 m² opening, lower it to 0.3 m² and close it
against the sill.

Dragging diagonally past the stop left trackPoint_changed at (0.4, 1.1) m in the
guide plane while the handle stopped at (0, 0.6) m. Route translation_changed to
both moving parts and start the next grip at the saved offset. Measure clearance
from the bottom edge of the gate.

### Planet globe (`planet_globe.cpp`)

**SphereSensor**

Drag a classroom globe tilted 23.44 degrees right and then up to centre the
crosshair at 36.2122° S, 53.4932° W.

Moving the pointer from x = 0.6 to x = 1.4 on the unit globe left isActive true
and trackPoint_changed at (0.6, 0, 0.8). Check isOver before displaying a cursor
location. For a fixed crosshair, pick its own ray and convert the hit to globe
coordinates with the inverse world transform.

## Industrial and earth imaging

### Casting voids (`casting_voids.cpp`)

**IsoSurfaceVolumeData, OpacityMapVolumeStyle**

Count CT voxels and trace 16 columns through a casting to measure 4 mm³ of voids,
3.125% porosity and six axial interfaces.

At the default stride, the ray through two isolated pores returned zero opacity.
The interpolated value at each voxel face was 0.5, above the 0.4 isosurface
threshold. Setting VolumeTraceOptions.stepScale to 0.5 sampled the pore centres
and recovered all four crossings in that column.

### Glacier tomography (`glacier_tomography.cpp`)

**SegmentedVolumeData**

Trace ice and bedrock separately at eight stations and check the profiles against
core lengths and soundings, yielding 171,875 m³ of ice.

With segmentEnabled set to false true for air and ice, a bare bedrock column still
returned 0.96 opacity. Segment 2 defaults to enabled when the list ends at segment
1. Supplying false true false brought the exposed bedrock reading down to zero in
the ice view.

### Parcel scanner (`parcel_scanner.cpp`)

**ProjectionVolumeStyle, ComposedVolumeStyle, BlendedVolumeStyle**

Locate two payload columns by peak intensity and isolate the outer 20 mm layers to
flag one missing rear cushion at x = 10 mm.

Applying the binary layer mask directly to single-channel voxels gave the empty
rear pad an alpha of 1. The zero intensity sample still had an opaque alpha
channel. Placing OpacityMapVolumeStyle before BlendedVolumeStyle converted
intensity to opacity and gave the gap an alpha of zero.

## Assembly and metrology

### Turbine service (`turbine_service.cpp`)

**CADAssembly, CADLayer, CADPart, CADFace**

Size a turbine lifting fixture by isolating the 370 mm rotor inside a 420 mm
casing, then verify that hiding both layers leaves no measurable span.

Hide the casing with CADLayer.set_visible and call tick and delta. The delta
removes all three placements and adds both blades back, even though only the
casing disappeared. Read sceneWorldBounds from the refreshed extractor and discard
the old placement handles.

### Train clearance (`train_clearance.cpp`)

**LinePickSensor, PickableGroup**

Scan a loaded wagon beneath a 4.4 m gauge. Packing blocks turn 100 mm of headroom
into a 150 mm overrun, and the fixed gantry produces no return after departure.

Post the crate translation and read pickedPoint immediately after the movement
tick. Clearance still reads 100 mm until the next tick. Advance one more frame and
take the first crossing of the downward scan because CLOSEST returns both the roof
and the underside of the crate.

### Auction gavel (`auction_gavel.cpp`)

**TransformSensor**

Replay two approaches to a rotated sounding block and record one gavel strike at
0.20 s during a 150 ms visit.

Stop the gavel 15 mm above the block and isActive is already true. The sensor
reports a 15 mm local height even though the detection box is centred 10 mm above
the block. Compare position_changed against the block surface and count only the
first contact per visit.

## Process displays

### Dye bath (`dye_bath.cpp`)

**ColorDamper**

The rendered fabric met a 0.01 per-channel tolerance at 2.25 s, the RGB distance
limit at 2.50 s and the exact target at 2.75 s.

Sample the first-order bath every 250 ms. At 2.25 s the largest channel error is
0.008332 but RGB distance is still 0.010392. At 2.50 s RGB distance drops to
0.006303 while isActive stays true for one more sample. Measure the required error
on the rendered material and keep ticking until the final colour arrives.

### Coffee roaster (`coffee_roaster.cpp`)

**ScalarChaser**

A two-second probe spike peaked at 198.142 °C on the dial. A sustained rise first
registered above 200 °C at 11 s.

Send 204 °C at 8 s and repeat it at 9 and 10 s with a four-second duration. Both
dials reach 204 °C at 12 s, but the repeated readings keep isActive true until 14
s. Compare each packet with the last probe reading and post only changes to avoid
extending the transition.

### Calligraphy (`calligraphy.cpp`)

**PositionDamper2D**

Resetting and retargeting the nib moved it 3.161 mm along a second stroke in 25 ms
with zero sideways drift.

Interrupt the first stroke at 50 ms and send only set_value to plant the nib at
(9, 12) mm. The nib moves 6.321 mm sideways in the next 25 ms and returns to the
old endpoint (3, 4) mm. Send set_destination for the new endpoint (13, 9) mm in
the same tick as set_value.

## Tooling and ornamental craft

### Porthole (`porthole.cpp`)

**NurbsTrimmedSurface, Contour2D, ContourPolyline2D**

Cut a 0.14 m² octagonal porthole into a bulkhead and verify that the remaining
0.82 m² blocks a ray near the bevel while leaving the centre clear.

Reverse the single clockwise contour and the mesh retains only the 0.14 m² offcut.
The centre ray now hits metal and the bevel ray misses. Trace the opening
clockwise in the surface’s 12 by 8 knot domain and check both rays.

### Candy nozzle (`candy_nozzle.cpp`)

**NurbsSweptSurface, NurbsCurve2D**

Size a four-point star die for a 200 mm candy stick. A 16 mm² opening gives a 4 g
portion at 1.25 g/cm³.

Leave tessellation at zero on the nine-point closed outline. The sweep produces 18
outlet edges, shortens the upper tip from 4 to 3.333 mm and predicts 4.074 g. Set
tessellation to eight so each sample lands on a corner and sum the signed areas
along the uncapped rim.

### Lantern shade (`lantern_shade.cpp`)

**NurbsSwungSurface**

Measure direct light escaping a conical shade over a 1000 lm isotropic lamp. A 90
mm radius vent passes 99.971 lm and the closed shade intercepts the full 500 lm
upper hemisphere.

Set the upper profile radius to zero with 128 trajectory segments. The mesh
retains 128 triangles with two corners at the pole. Skip coincident corners before
summing the solid angles of the remaining faces.

## Sound engineering

### Translation booth (`translation_booth.cpp`)

**ChannelMerger, ChannelSplitter, ChannelSelector, StreamAudioSource**

Audit a headset with two input feeds. The French interpreter stays on channel 1
when the floor feed disconnects, and switching to channel 0 reveals a vacant slot.

Clear the first entry of ChannelMerger.children and tick. RecordingBackend still
shows two edges into the merger because SoundSystem assigns each slot its own gain
node. Follow the current edges one step farther upstream to find the slot with no
source.

### Canyon delay (`canyon_delay.cpp`)

**Delay, Gain, Convolver**

Estimate canyon wall ranges from a delay and a synthetic reflection model at 8
kHz. The strongest return comes from 21.335 m, and both returns together carry
15.625% of the incident impulse energy.

Set normalize before buffer and then reverse the XML attributes. Both fields read
true, yet only the first buffer uses normalization. All three writers put buffer
first. Reapply a copy of the coefficients after loading if bufferNormalization()
disagrees with getNormalize().

### Compressor meter (`compressor_meter.cpp`)

**DynamicsCompressor, Analyser, AudioBackend::measurements**

Check a 512-bin broadcast meter with synthetic level readings. The 4 to 1
compressor brings −6 dBFS down to −15 dBFS and leaves −30 dBFS unchanged.

Withhold AudioMeasurements.reduction for a tick after reporting a gain change of
−9 dB. The scene still reports 9 dB of attenuation, so the field alone cannot
indicate whether a reading is fresh. Track missing measurements in the host and
send an explicit zero when the input returns to threshold.

## Location-aware services

### Orchard map (`orchard_map.cpp`)

**GeoTouchSensor**

Pick west row 2 bay 5 and east row 4 bay 2 from geographic fixes, then cancel a
third work order over a 4 m lane.

Press 5 m east of the stake and release over the lane. The hitGeoCoord_changed
field still gives the last tree longitude of -77.99995510 degrees while isOver is
false and touchTime stays at 4 s. Check isOver and require a fresh touchTime
before dispatching the crew.

### Border ferry (`border_ferry.cpp`)

**GeoProximitySensor**

Replay a date-line crossing through a 60 m inspection berth. Entry at 5 s and
departure at 45 s give 40 s of dwell including a stop, averaging 1.50 m/s.

Move from 15 m east at 40 s to 45 m east at 50 s. The sensor interpolates exitTime
to 45 s but geoCoord_changed reports the 50 s fix at 45 m east, beyond the 30 m
boundary. Use the event times for dwell and interpolate between the receiver fixes
if the log needs crossing positions.

### Coastal atlas (`coastal_atlas.cpp`)

**GeoViewpoint, GeoLocation, GeoMetadata**

Zoom a 1000 px coastal map from 250 m to 500 m altitude. The reef marker moves
from x = 1167.89 px off the map to x = 833.95 px with the label C17 Sable Reef.

Add a private sheetCode beside title in GeoMetadata.summary. The extractor's
geoMetadata() result includes the title but omits sheetCode. Read the original
MFString summary with sdk::readField to recover C17 and use the record's data
reference to match the marker.

## Particle transport

### Grain chute (`grain_chute.cpp`)

**ConeEmitter, BoundedPhysicsModel**

Size a grain chute impact plate for a 0.3 rad half-angle. Of 511 grains, 252
rebounded within a measured radius of 0.463974 m against a geometric limit of
0.464004 m.

Set the cone angle to zero and send grains straight down from 1.5 m at 3 m/s. At
nominal contact the closest grain already travelled upward and sat 10 micrometres
above the plate. Count rebounds by vertical velocity and allow a small clearance
when checking height.

### Pollen drift (`pollen_drift.cpp`)

**SurfaceEmitter, WindPhysicsModel**

Estimate pollen crossing the east edge of a metre-wide meadow strip in a steady 2
m/s wind. With an upward-facing surface, 1191 of 2048 grains passed the edge above
ground.

Set solid to false on the emitting IndexedFaceSet. The surface then launched 1035
grains below ground and only 586 crossed the edge above ground. Use solid true
with upward winding and keep any two-sided display mesh separate.

### Waterfall (`waterfall.cpp`)

**PolylineEmitter**

Split a 6 m waterfall lip around a 2 m walkway. The 1 m and 3 m openings carried
540 and 1508 streaks respectively, leaving the walkway dry.

Omit coordIndex and list the four endpoints in order. The emitter connects the
middle pair too, placing 649 of 2048 streaks over the walkway. Send 0 1 -1 2 3 -1
to set_coordIndex before the first emission to separate the openings.

## Drawing and notation

### Embroidery (`embroidery.cpp`)

**LineProperties**

An 18.5 mm border exposed 12.5 mm of thread in four dashes, 7.5 mm in fifteen dots
and the full 18.5 mm with the pattern disabled.

Write 0 to linetype and −2 to linewidthScaleFactor. The first write returns
Filtered, but the second returns Ok and material.line still carries −2 after tick
and delta. Substitute the shop’s standard thread width for nonpositive factors
before computing the stitch spacing.

### Zoning hatch (`zoning_hatch.cpp`)

**FillProperties**

The print proof identified 200 m² of housing, 400 m² pending review and 600 m² of
green belt. Suppressing the green hatch left 600 m² blank.

Set hatched to false on an unfilled green belt. The delta updates one material and
removes no parcels, so a geometry tally still counts the whole district. Check
both filled and hatched before counting a symbol, and distinguish the white
hatching of an empty FillProperties node from the solid fill when the node is
absent.

## Display surfaces

### Security monitor (`security_monitor.cpp`)

**RenderedTexture**

Track a sliding dock gate through a 640 × 360 camera at 4 Hz. The 2 m gate spans
60 px and its displayed left edge advances from 380 to 410 px in 0.5 s.

Set maxNumberFrames to 2 with singleFrame false and request numbered stills every
0.25 s. At 0.125 s isActive is true while render is false. At 0.5 s isActive is
false while render is true. Refresh the monitor from render and queue stills only
on output.write.

### Wayfinding (`wayfinding.cpp`)

**Billboard, ScreenGroup, ScreenFontStyle**

Keep a lift sign level under a 90 degree camera roll. At 1 pixel per point the
label stays 54 px wide as the viewer moves from 5 to 15 m.

Raise pixelsPerPoint from 2 to 2.5 with a 15 point label inside a 128 px
ScreenGroup panel. LEVEL2 grows from 108 to 135 px and overhangs each edge by 3.5
px. Measure the projected glyphs after changing surface density and send L2 to
set_string to restore 41.5 px of clearance per side.

## Human navigation

### Canyon walk (`canyon_walk.cpp`)

**NavigationInfo and NavigationSystem**

Walk 7.2 m around a rockfall for 5.7 m of downstream progress, stopping 0.30 m
from the rock and clearing the bypass walls by 0.20 m.

With forward movement held at half of the scene's 2 m/s speed, calling
setSpeedScale(0) still advanced the camera 1 m on the next one-second tick. The
zero scale was ignored. Send setMove(0, 0, 0) and release any held keys to stop.

### Property tour (`property_tour.cpp`)

**ViewpointGroup and postViewpointSelection**

Measure a 15 m apartment tour through four public panoramas, with the menu
expanding from two to four stops exactly at the doorstep.

From the doorstep, stepViewpoint(Next) selected the gas meter even though its
nested Maintenance group had displayed set to false. The viewpoint was usable but
unlisted. Filter viewpoints() by listed on each visit and pass the chosen node to
postViewpointSelection.

## Environmental lighting

### Jewel case (`jewel_case.cpp`)

**EnvironmentLight, GeneratedCubeMapTexture**

Two cabochons shared one reflection map. Four frames requested two six-face
captures of 128 × 128 texels per face, for 196,608 texels total.

Switch off the case light after its first NEXT_FRAME_ONLY capture. The probe
origin moves 5 cm to the first stone while the render flag stays false. Post
NEXT_FRAME_ONLY to the shared texture to refresh the faces at the new origin and
omit both stones using the probe’s users list.

### Sky dome (`sky_dome.cpp`)

**TextureBackground, ComposedCubeMapTexture**

After a 90° turn of the planetarium sky, red irradiance divided by π measured
0.55916 toward dawn and 0.00446 away. Uniform blue measured 0.21607 in both
directions.

Omit bottomTexture from the light’s cube while keeping all six panorama faces. The
background reports a panorama and the cube still lists six slots, but
irradianceCoefficients returns no value. Supply the missing face with
set_bottomTexture and check the coefficients again after the next tick.

## Motion transitions

### Tram braking (`tram_braking.cpp`)

**EaseInEaseOut**

A tram on a 100 m run began braking at 40 m, used 60 m to stop and held the mark
for two seconds. Its fastest quarter-second averaged 9.896 m/s.

Requesting 12 s of acceleration and 18 s of braking on a 20 s clock makes the two
ramps overlap. EaseInEaseOut rescales the fractions, moving the brake point to 8
s. The tram stayed within 0.011 mm of the explicit 8 s and 12 s plan at all 89
samples. Check that ramp durations fit the clock before using them as stopping
cues.

### Camera dolly (`camera_dolly.cpp`)

**SquadOrientationInterpolator**

A six-second dolly shot at 24 fps kept the centre ray within 0.112 m of the wall
mark across 145 samples.

Wrapping yaw keys from 170 to -170 degrees gave the same camera headings at the
four marks but moved the sightline up to 2.583 m off target between them. Unwrap
the bearings to 150, 170, 190 and 210 degrees before converting them to radians.

## Input and resource readiness

### Stenography (`stenography.cpp`)

**KeySensor, IntegerTrigger**

A practice pad transcribed TH and TKOG as “the dog” in strokes of 85 and 126 ms,
counting seven presses including one repeat.

Queue T and H with pushCharacter before the same tick and the keyPress observer
receives only H. A release also sets isActive to false while other fingers are
still down. Give each transition its own tick and track the held keys until the
last release.

### Freight manifest (`freight_manifest.cpp`)

**LoadSensor, reportTextureLoads**

Two 100 × 50 mm labels reached 50% readiness while one decoded. The depot released
a pallet at 4 dots/mm and held the 3.98 dots/mm and corrupt lots.

After both images decode, LoadSensor reports isLoaded but the lot label’s width
still reads zero immediately after reportTextureLoads. When driving the extractor
directly, forward takeTextureLoads() after fullSnapshot() and tick once more
before checking dimensions. RuntimeSession::fullSnapshot() handles the forwarding
automatically.

## Spatial selection

### Fruit grader (`fruit_grader.cpp`)

**PointPickSensor**

Grade three round fruit at 60, 70 and 80 mm diameter thresholds. Eight probes
detect the 58, 70 and 82 mm fruit, including contact at exactly 70 mm, and the
fourth pocket stays empty.

With diagonal probes, BOUNDS reports 11 hits and grades the 58 mm fruit in the 70
to 80 mm bin. Its bounding box contains two probes outside the sphere. Use
GEOMETRY and group pickedPoint by pocket position because the eight hits
correspond to only three entries in pickedGeometry.

### Chess reach (`chess_reach.cpp`)

**PrimitivePickSensor**

Scan two lanes for a white rook on a1. The rook can move to b1 or capture on c1,
while a friendly piece on a2 leaves zero moves up the file.

With a box covering b1 through h1, ALL_SORTED lists e1 before c1 because distances
start at the box centre. The second scan likewise puts a6 before a2. Order the
returned geometry names by distance along the lane from a1 before applying the
first blocker.

## Radio simulation

### Radio studio (`radio_studio.cpp`)

**TransmitterPdu, ReceiverPdu**

A 93.7 MHz studio monitor confirmed the main transmitter at 21 dB and 0 dB above
its threshold. It rejected a 1 dB shortfall, a spare radio and an off-frequency
carrier.

Send a ReceiverPdu for the monitor with transmitterRadioID 8 while the scheduled
tower reports radio 7. Both nodes remain active and the spare has 35 dB of margin.
Compare the reported transmitter site, application, entity and radio IDs before
confirming the broadcast.

### Telemetry words (`telemetry_words.cpp`)

**SignalPdu**

Three remote weather reports decoded to −3.5 °C at 87.5% relative humidity, 0 °C
at 100% and 26.3 °C at 52%.

Write −35 and 875 as two MFInt32 entries with dataLength set to 32. The loopback
reader reports 32 bits but receives only the low bytes 221 and 107. Split each
16-bit reading into two bytes in big-endian order and verify the byte count before
decoding.

## Mesh attributes

### Ceramic tiles (`ceramic_tiles.cpp`)

**IndexedQuadSet**

Sort a mosaic by glaze area from the four extracted triangles. Separate seam
corners gave 100 cm² of red and 150 cm² of cobalt.

Share the two seam coordinates between tiles and set colorPerVertex to false.
IndexedQuadSet still assigns colors by vertex, so both triangles of the 150 cm²
cobalt tile mix red and blue. Duplicate the seam coordinates with cobalt values
and send their indices through set_index.

### Loom shader (`loom_shader.cpp`)

**ProgramShader, ShaderProgram, Matrix3VertexAttribute**

Check a 2/1 twill preview from the extracted shader inputs without a GPU. Six
triangle corners gave 66.67% warp coverage after repair.

Supply three lift matrices for four source coordinates and reuse the fourth
coordinate on the diagonal. The extracted buffer has the expected length, but two
corners contain nine zeros each and calculated coverage falls to 44.44%. Check the
authored value count against the source coordinates and supply the missing repeat
before uploading the mesh.

## Live scene authoring

### Festival stalls (`festival_stalls.cpp`)

**StaticGroup and ManagedChildren**

Track occupied floor space from 18 m² at opening through a tea stall expansion to
24 m², leaving just the 6 m² information kiosk at closing.

Double the tea stall width from 2 to 4 m on the same booking object and call show
again. The factory stays idle and the map still shows 18 m² occupied. Give the
revised booking a new shared pointer as its key to rebuild only that stall.

### Backstage tree (`backstage_tree.cpp`)

**RuntimeSession::outline and SceneTreeRow**

Page through the rigging plan two rows at a time. Three pages account for 25 kg on
the apron and 18 kg at the rear, counting the shared drape at both positions.

Rename the FlyLine prototype and both instances to LineSet, an existing X3D
geometry type. Opening the apron in outline then shows just the two LineSet roots
with empty prototype names and the authored tree loses all three attachments. Keep
a distinct prototype name and check protoName before printing the hanging list.

## Mechanical simulation

### Baggage belt (`baggage_belt.cpp`)

**RigidBodyCollection, CollisionCollection, CollidableShape**

Project a suitcase across a level conveyor without slip. In 4 s at 1.5 m/s,
activating cross feed turns 150 mm of side clearance into 250 mm of overhang.

With surfaceSpeed set to (1.5, 0.1) and only SPEED-1 selected, the recording
backend received (1.5, 0) m/s. Add SPEED-2 to appliedParameters and advance the
physics clock. Use the active speeds passed to setContactSurface for sizing.

### Bell hinge (`bell_hinge.cpp`)

**SingleAxisHingeJoint, PhysicsBackend**

Replay six synthetic bell shaft readings through the SDK joint driver. Both stops
register zero clearance and the last sample exceeds one stop by 50 mrad.

With the bell as body2 and body1 left empty, the backend received limits of −0.65
to +0.40 rad for an authored range of −0.40 to +0.65 rad. A shaft reading of +0.30
rad produced a hinge angle of −0.30 rad. Compare the joint output against the
authored limits and use the reversed limits for the shaft encoder.

## Pose interchange

### Puppetry (`puppetry.cpp`)

**HAnimPose**

Measure the string travel for a marionette's two-second kick. The string shortens
from 560 mm to 518.278 mm halfway through the cue and 400 mm at full bend, then
returns to 560 mm on reset.

Name the humanoid doll and use doll_r_knee in both the skeleton and the pose.
validateHAnim accepts the prefix, yet at pose loa 1 the cue reports isActive while
the string stays at 560 mm throughout. Set the pose's loa to −1 before replaying
it to bypass the name filter and recover 160 mm of travel.

### Ergonomics (`ergonomics.cpp`)

**validateHAnim, standardSiteNames**

Check five wrist rests against a synthetic two-link mannequin. Both 40 and 560 mm
reach limits are attainable, the raised shelf has 60 mm to spare, and the inner
rail and side desk miss by 20 and 40 mm respectively.

Change the wrist marker on r_forearm to l_radial_styloid_pt. validateHAnim reports
no findings because both names are standard. Remove the _pt suffix, look up the
marker in standardSiteNames and compare its parent with the segment that actually
holds it.
