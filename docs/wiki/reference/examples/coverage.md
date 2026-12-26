---
title: Node coverage at 210 programs
summary: Measured results across 210 offline X3D applications, including 50 new probes of the remaining node types.
tags: [reference, examples, runtime]
updated: 2026-12-26
related:
  - index.md
  - explorations.md
  - extremes.md
  - frontiers.md
---

# Node coverage at 210 programs

This report records the earlier node survey. The [full integration report](workflows.md)
includes 200 additional programs and a comparison of authored fields.

All **210 C++ programs passed five runs each**. The 50 new programs
extended the observed inventory from 186 to 266 concrete node
types. The remaining generated type, `ProtoInstance`, has a different
lifecycle. The rack example checks the generated class and the expanded
runtime object separately.

Start with the DEF allocator if you import supplier data. For a renderer,
compare the incomplete colour and tangent arrays. For an event recorder,
the mat and mirror examples show why a retained value can look like a
fresh measurement even within a single frame.

## Findings to act on first

### 1. Validate the fallback as carefully as the main label

**Candidate SDK defect, reproducible without a renderer.** A lab uses
a supplier's display name when a rack order has no part label.
`NameAllocator::make` promises a valid, unique DEF. The same label takes
two paths in `instrument_rack.cpp`.

```cpp
x3d::authoring::NameAllocator names;
auto first = names.make("Scope A", "Part");
auto second = names.make("", "Scope A");
```

| Call | Returned name | `isValidDefName` |
|---|---|---|
| Label supplied | `Scope_A` | True |
| Same text supplied as fallback | `_Scope A` | False |

`runtime/DefName.hpp` replaces the space in the main label. It inserts
the fallback later and prepends an underscore, leaving the space intact.
Pass a known valid token as the fallback and verify allocated names.
For an SDK fix, sanitize whichever input supplies the final text before
checking uniqueness. Include empty labels, whitespace, leading digits
and a collision between a sanitized label and its fallback in the test.

We reproduced the result with just the header. Substituting `A/B` also
leaves the invalid slash in `_A/B`. Repeating the original request gives
`_Scope A_2`. The allocator preserves uniqueness but the output still
fails its own validity test. For a minimal reproduction, see lines 33–41
of the header and the six inputs in the archive's allocator control.

### 2. Keep authoring identity separate from runtime identity

**Integration contract.** Resolving the rack's `Scope` DEF yields a
`Transform`. A cast to the generated `ProtoInstance` and the lookup
`instanceAtPlacement` both return null on that expanded object.
`scene.expandedSources` connects the placement to the original prototype.
The lab changes the scope from two units to three and exports only that
placement. Reopening the order yields one 133.35 mm module, with its
declaration and without the adjacent meter. Test the isolated export,
including the number of declarations and the delivered dimensions.

**Inventory blind spot.** A `Contact` in a Script's `SFNode` field is
available through `defs.at("Limit")` in `crash_mat.cpp`. Scanning
`nodeBaseUrls` alone misses it. The audit therefore also reads the named
nodes. A general inspector must consider author fields and unnamed children
too. Neither map alone provides a full scene traversal.

### 3. Check freshness before combining sensor outputs

**Timing and state.** The landing mat backend supplies two contact points
on the same pair of objects. The sensor reports one point, the deeper
one. After lift-off `isActive` becomes false and the last contact remains
readable. Logging each nonempty contact array would invent another impact.
Gate the reading on the active state and retain backend samples when the
application needs both points.

On a polished mirror, a collapsed row of the surface emits a position
without a new normal. A cached normal from the previous sample would aim
the polishing head in the wrong direction. Clear the observations for
each input and consume the pair only when both arrive. The regular grid
produced 72 reflected rays within 15 nm of the target at a 500 mm focus.

### 4. Inspect the source attributes before using the extracted mesh

**Different fallback behavior for different attributes.** A missing clear
swatch becomes opaque white on two triangles in the parasol. The extracted
colour array still has the expected length, and estimated shade rises
from 4.667 to 6 m². In the ramp, five tangent vectors for six vertices
cause every tangent to disappear while the four triangles and normals stay.
Validate swatch and tangent counts against the original indices, then
check `hasTangents` on the delivered mesh. A useful SDK diagnostic would
name the attribute, required count and actual count at extraction.

### 5. Keep pixel filtering out of physical estimates

**Numerical convention.** The meteor's vertical dispersion is 100 m.
A camera crop 1,000 pixels across gives a raw estimate of 148.324 m.
At 2,000 pixels the same track measures 114.018 m.
`runtime/extract/SplatProjection.hpp` adds 0.3 square pixels to the
projected covariance before inversion. In this fixture, invert the conic,
subtract that variance and convert the remaining standard deviation to
metres. Both resolutions then recover the original 100 m. Apply this
correction only to a projection that uses the same filter.

### 6. Check what the host contributes to rendering and playback

**Host services.** A parsed directional light leaves the chamber black
when the trace has no supplied lights. Resolve the placement's light
indices and pass the lights through `VolumeTraceOptions`. The synthetic
transmission is then 8.77915%. The debate relay has the opposite trap.
A disabled stream still delivers 480 silent frames to the sink. Check
whether the destination is enabled before treating a callback as a
dispatch. Neither check requires a display, audio device or network.

### 7. Pin the validation policy to a document version

**Version-dependent diagnostics.** The shaker table uses a custom
`PeriodicWave` with three real coefficients and two imaginary coefficients.
Under 4.0 the shaker graph produces both a length error and a separate
version diagnostic for the oscillator field. Under 4.1 neither appears.
The host checks the lengths and appends the missing zero before use.

To isolate the field check, we removed the oscillator and tested the wave
alone. We also ran the same experiment on two unrelated node types. Each
row compares a one-node scene with a corrected copy. The version string
is the only difference between the two runs of each scene.

| Input | 4.0 diagnostics | 4.1 diagnostics | Corrected input | Both versions |
|---|---:|---:|---|---:|
| Custom wave with 3 real and 2 imaginary values | 1 | 0 | 3 of each | 0 |
| Scalar interpolator with 2 keys and 1 value | 1 | 0 | 2 of each | 0 |
| Group bounding box `-1 2 3` | 1 | 0 | `1 2 3` | 0 |

These checks sit inside the `x3d40` branch at line 874 of
`runtime/validate/ValidateScene.cpp`. Treat the version as part of
the validation policy. Before relying on a clean result, compare the
two versions on bad inputs relevant to the application. Confirm which
constraints should carry over to 4.1 before calling this a conformance
defect. The archive includes the twelve test inputs and diagnostic log.

### 8. Separate the simulation step from display refresh

**Decisions near a threshold.** The label cutter must be within 0.75 mm
of the target at 400 ms. Its second-order texture coordinate damper has
a time constant of 100 ms. With all four corners initialized identically
across runs, changing the simulation step changed the decision.

| Display interval | Simulation step | Worst error at 400 ms | Decision |
|---:|---:|---:|---|
| 100 ms | 100 ms | 0.646 mm | Cut |
| 25 ms | 25 ms | 0.831 mm | Hold |
| 100 ms | 25 ms | 0.831 mm | Hold |

The two exponential stages update in order at each tick. The example
checks the residual against a formula for that discrete update. Fix the
simulation step and compare at the same instant. A display that samples
less often can still show the first acceptable frame later.

**Wraparound matters too.** Moving a weather display from 358° to 2°
via `ScalarDamper` sends the cursor through 180°. For a 100 km radius,
the midpoint is 200 km from the intended position. Sending 362° and
wrapping the displayed value fixes the path. A packaging press sees the
same issue in texture space. Unwrap the film advance before chasing the
coordinates and let the sampler handle the repeating pattern.

### 9. Verify what a pick or a size measurement represents

**Volume tests.** A 20 mm strip across four one-metre sample trays
intersects two flush trays and one protruding tray. In `core_archive`
the `GEOMETRY` mode returns just the two flush trays. The third passes
right through the strip without leaving any corner inside it. At line 747
of `runtime/events/PickSensorSystem.cpp` the volume sensor explicitly
tests target vertices. For these aligned boxes, `BOUNDS` gives the correct
occupancy count of three. On irregular objects use bounds to collect
candidates and run a separate intersection test for precision.

**Font metrics.** In `multilingual_menu`, a cached typeface becomes
available after the first layout. A new glyph request resolves the font,
but the mesh stays unchanged until the host invalidates the text. The
mesh then changes in the same tick and the reported line width changes
one tick later. A label initially measured at 100 mm now spans 200 mm
and overflows its column by 50 mm. Wait for both updates before making
a layout decision.

### 10. Preserve the earlier regression controls

Two earlier tests remain particularly useful for a maintainer. In
`canyon_delay`, setting `normalize` before `buffer` yields a normalized
response. The XML, JSON and ClassicVRML writers put the buffer first.
On reload the public flag is true but the effective setting is false.
Reinstalling the coefficients restores it. Check both attribute orders
and the effective flag, including after saving a live edit.

In `puppetry`, the HAnim validator accepts the prefixed joint name
`doll_r_knee`. The level-one pose filter skips that name. The canonical
name `r_knee` restores 160 mm of string travel at the same level.
Use canonical names where possible. The level lookup should use the
same prefix handling as validation, preserving exact matches first.

## How the results were measured

The baseline is the 160 integration sources at `4ef8d68f`. The SDK is
`delta9000/x3d-cpp` at `643551eb`. The new cases extend the examples,
tests and documentation. No SDK implementation or earlier integration
source was changed.

| Measurement | Earlier 160 | Latest 50 | All programs |
|---|---:|---:|---:|
| Executables | 160 | 50 | 210 |
| Successful test executions | 800 | 250 | 1,050 |
| Hosts with a direct document parse | 154 | 50 | 204 |
| Direct parser calls during one run | 196 | 63 | 259 |
| Distinct node types after parsing | 186 | 125 | 266 |
| Host and format comparisons | 462 | 150 | 612 |

The development build used Clang 19.1.7 on Debian 13 x86-64. Each host
uses synthetic data, prints results and fails with a nonzero exit code
when a check fails. We reran all hosts five times, checked the new
sources with GCC 14 for syntax and tested the build target and CTest
selections. The mechanical examples use recording and replay backends.
Tests of light, shaders and sound examine CPU calculations, commands or
descriptors. The results do not certify a renderer, physical model, sound
device, live network or safety system.

### What counts as a new type

The inventory starts with the 267 concrete generated node implementation
files in `generated_cpp_bindings/x3d/nodes/`, excluding names starting
with `X3D`. Each instrumented program links its normal CMake object
files with a small wrapper around the SDK parser. The wrapper records
the type names in the parsed document's provenance map and DEF table.
It preserves the original resolvers, limits and input. Its direct run
must produce the same output as the normal executable.

We found 80 types in the new parses that were absent from the previous parses. 78
were also absent as exact words across the earlier source files. Normal and
Tangent appeared in earlier source text. The new ramp supplies actual Normal and
Tangent nodes and checks the extracted data. The rack example separately
instantiates the generated ProtoInstance class. Its parsed scene contains the
prototype's concrete body instead.

The audit counts distinct types. A parsed node may contribute metadata
or act as a configuration object. Presence says nothing about how many
fields, algorithms, error paths or optional backends were exercised.
Runtime-created nodes, anonymous author fields and calls hidden behind
other loaders can escape the count. The six earlier programs without
a direct parse were `design_library`, `gallery_ingest`, `mobius_band`, `muon_chamber`, `sculpture_scan`, `ship_log`. All six ran in the ordinary suite.

### Types added since 160

`Arc2D`, `AudioClip`, `BallJoint`, `BiquadFilter`,
`BoundaryEnhancementVolumeStyle`, `BufferAudioSource`, `CartoonVolumeStyle`,
`CollidableOffset`, `CollisionSensor`, `CollisionSpace`, `ColorChaser`,
`ColorInterpolator`, `ColorRGBA`, `Cone`, `Contact`, `CoordinateChaser`,
`CoordinateDamper`, `DISEntityManager`, `DISEntityTypeMapping`,
`DoubleAxisHingeJoint`, `EdgeEnhancementVolumeStyle`, `ExplosionEmitter`,
`FogCoordinate`, `FontLibrary`, `GaussianSplats`, `GeoTransform`,
`ImageCubeMapTexture`, `ImageTexture3D`, `IndexedTriangleFanSet`, `LOD`,
`LayoutGroup`, `ListenerPointSource`, `Matrix4VertexAttribute`, `MetadataBoolean`,
`MicrophoneSource`, `MotorJoint`, `MultiTextureCoordinate`, `Normal`,
`NormalInterpolator`, `NurbsOrientationInterpolator`, `NurbsPositionInterpolator`,
`NurbsSet`, `NurbsSurfaceInterpolator`, `NurbsTextureCoordinate`,
`OrientationDamper`, `PackagedShader`, `PeriodicWave`, `PointProperties`,
`Polyline2D`, `Polypoint2D`, `PositionChaser`, `PositionChaser2D`,
`PositionDamper`, `QuadSet`, `ScalarDamper`, `ShadedVolumeStyle`,
`SilhouetteEnhancementVolumeStyle`, `SliderJoint`, `SpatialSound`,
`SplinePositionInterpolator2D`, `StreamAudioDestination`, `Tangent`,
`TexCoordChaser2D`, `TexCoordDamper2D`, `TextureCoordinate3D`,
`TextureCoordinate4D`, `TextureCoordinateGenerator`, `TextureProperties`,
`TextureTransform3D`, `TextureTransformMatrix3D`, `ToneMappedVolumeStyle`,
`TriangleFanSet`, `TriangleSet2D`, `TriangleStripSet`, `TwoSidedMaterial`,
`UniversalJoint`, `Viewport`, `VolumeEmitter`, `VolumePickSensor`, `WaveShaper`.

### Conversion results

For each eligible program we ran three more processes. Every direct
parse was followed by a write and a reload in the selected encoding
before the host resumed its calculation. We compared exit status, output
and diagnostics with the direct run. Rewriting multiple documents in
one program still counts as one run per format.

The 612 host and format comparisons covered 777 individual scene conversions. Of
those 612 runs, 606 printed identical results, including all 150 from the latest
50 programs. The earlier canyon example changed its effective normalization in
three runs. The other three changes were source line numbers in the restoration
cutaway's diagnostic. The measured cut did not change. All conversions completed
with a zero exit code. For each direct parse the recorded set of node types stayed
the same in each encoding. Validation messages matched after ignoring source line
numbers. A zero exit code allows a change the host detects and compensates for.
Equal printed values establish agreement only at the precision and on the outputs
the host checked.

A separate scan extracted 200 complete scene literals, including 47 from this
group. It checked root, DEF and ROUTE counts and ran validation before and after
each conversion. The counts held across the scan. Three older scenes require
assets supplied by their programs (rail_yard, design_library and road_marking).
The restoration_cutaway fixture deliberately tests a plane range diagnostic.
Scenes assembled from fragments were outside this literal scan.

### What remains untested

The next useful comparisons would pair the recorded physics commands
with a live Jolt backend, run sound through a device at multiple block
sizes, exercise the optional CAVE extensions, and compare CPU geometry
with actual GPU output. Test the installed SDK and host adapters on other
operating systems before assuming portability. These are follow-up
experiments outside the current Linux build.

## Running the integrations

From the repository root, use Git, Ninja, CMake 3.21 or newer and a C++20
compiler. The default configuration includes QuickJS. With QuickJS
disabled, all 50 additions remain and the two earlier script hosts are
omitted, leaving 208.

```sh
cmake --preset dev
cmake --build build --target x3d_coverage_cases --parallel 4
ctest --test-dir build -L node-coverage -V
cmake --build build --target x3d_integrations --parallel 4
ctest --test-dir build -L integration --repeat until-fail:5 --output-on-failure
```

A single program uses the source filename without its extension,
prefixed by `x3d_integration_`.

```sh
cmake --build build --target x3d_integration_instrument_rack
./build/x3d_integration_instrument_rack
```

## The 50 new integrations

| Application area | Programs | Added types observed |
|---|---|---|
| Image reconstruction and fabrication orders | `meteor_trail`, `instrument_rack` | `GaussianSplats` |
| Mechanical articulation | `prosthetic_socket`, `printing_press`, `jib_crane` | `BallJoint`, `SliderJoint`, `UniversalJoint` |
| Volume classification | `fresco_layers`, `agate_slice`, `cloud_chamber` | `BoundaryEnhancementVolumeStyle`, `CartoonVolumeStyle`, `EdgeEnhancementVolumeStyle`, `ShadedVolumeStyle`, `SilhouetteEnhancementVolumeStyle`, `ToneMappedVolumeStyle` |
| Precision curves and surfaces | `thread_guide`, `mirror_polish`, `sail_cut` | `NurbsOrientationInterpolator`, `NurbsPositionInterpolator`, `NurbsSet`, `NurbsSurfaceInterpolator`, `NurbsTextureCoordinate` |
| Motion and contact instrumentation | `wind_tunnel`, `solar_tracker`, `crash_mat` | `CollidableOffset`, `CollisionSensor`, `CollisionSpace`, `Contact`, `DoubleAxisHingeJoint`, `MotorJoint` |
| Audio graph boundaries | `oral_history`, `sonar_log`, `debate_hall` | `AudioClip`, `BufferAudioSource`, `ListenerPointSource`, `MicrophoneSource`, `SpatialSound`, `StreamAudioDestination` |
| Surface construction | `parasol`, `tent_panels`, `skateboard_ramp` | `ColorRGBA`, `IndexedTriangleFanSet`, `Normal`, `Tangent`, `TriangleFanSet`, `TriangleStripSet`, `TwoSidedMaterial` |
| Feedback displays | `aquarium_ph`, `cable_car`, `sextant` | `ColorChaser`, `ColorInterpolator`, `OrientationDamper`, `PositionChaser`, `PositionDamper` |
| Planar drafting | `crop_circle`, `constellation_card`, `pastry_box` | `Arc2D`, `Polyline2D`, `Polypoint2D`, `QuadSet`, `TriangleSet2D` |
| Signal processing | `vibration_table`, `podcast_filter` | `BiquadFilter`, `PeriodicWave`, `WaveShaper` |
| Three-dimensional texture sampling | `wood_grain`, `crystal_optics` | `ImageTexture3D`, `TextureCoordinate3D`, `TextureCoordinate4D`, `TextureTransform3D`, `TextureTransformMatrix3D` |
| Shader interchange | `lenticular_sign`, `hologram_film` | `Matrix4VertexAttribute`, `MultiTextureCoordinate`, `PackagedShader`, `TextureCoordinateGenerator`, `TextureProperties` |
| Particle distributions | `confetti_drop`, `firefly_census` | `ExplosionEmitter`, `VolumeEmitter` |
| Deforming surfaces | `trampoline`, `river_banks` | `CoordinateChaser`, `CoordinateDamper` |
| Label stabilization | `conveyor_print`, `label_roll` | `TexCoordChaser2D`, `TexCoordDamper2D` |
| Two-dimensional control | `sewing_path`, `radar_cursor` | `PositionChaser2D`, `ScalarDamper`, `SplinePositionInterpolator2D` |
| Mapping and visibility | `cable_survey`, `cliff_beacon` | `FogCoordinate`, `GeoTransform`, `LOD` |
| Screen composition | `scoreboard`, `multilingual_menu` | `FontLibrary`, `LayoutGroup`, `Viewport` |
| Distributed exhibits and field sampling | `flock_registry`, `core_archive` | `DISEntityManager`, `DISEntityTypeMapping`, `MetadataBoolean`, `VolumePickSensor` |
| Material inspection | `foil_stamp`, `starlight_print` | `Normal`, `NormalInterpolator`, `PointProperties` |
| Atmospheric cues and reflection | `shop_window`, `sand_timer` | `Cone`, `ImageCubeMapTexture`, `TextureTransform3D` |

## Image reconstruction and fabrication orders

### Meteor trail (`meteor_trail.cpp`)

**GaussianSplats, projectSplats, requiredVersion**

Reconstruct the 8 km segment of a meteor wake with three complete samples and one
clipped wing. Both resolutions recover 100 m of vertical dispersion.

The same centreline gives a raw width of 148.324 m at 1000 pixels and 114.018 m at
2000 pixels. The projection adds 0.3 square pixels to both diagonal terms before
inversion. Invert the conic and subtract that variance before converting to
metres.

### Instrument rack (`instrument_rack.cpp`)

**ProtoInstance, NameAllocator, writeScene**

Revise a two-unit scope to three units, increasing the total rack height from
133.35 to 177.8 mm. Reopen a 133.35 mm order containing just the scope.

An empty main label makes the fallback Scope A produce the invalid DEF _Scope A.
Supply a validated fallback. Resolving the ticket's DEF returns a Transform. The
typed ProtoInstance cast and instanceAtPlacement both return null after expansion.
Match the generated ticket's name against expandedSources, then pass the placement
to writeScene to retain its declaration without exporting the adjacent meter.

## Mechanical articulation

### Prosthetic socket (`prosthetic_socket.cpp`)

**BallJoint**

Check a synthetic 14.25 mm radius ball in a 15 mm radius socket. A 1 mm centre
offset turns 0.75 mm of radial clearance into 0.25 mm of interference.

Place the ball and anchor together at x = 40 mm and leave body2 empty. The two
anchor outputs read 0 and 40 mm on X even when the ball is centred. Transform the
first reading from the ball’s initial frame into world coordinates before
measuring the offset.

### Printing press (`printing_press.cpp`)

**SliderJoint**

Replay three proof impressions under a 300 N drive on 1 mm stock. The centred 0.2
mm impression passes, while a 0.5 mm registration error and a 0.4 mm impression
each fail.

Shift the platen 0.3 mm in X and 0.4 mm in Z at the same printing height. The
slider still reports 11.2 mm of separation along its vertical axis. Read the
platen’s position after the tick and test lateral registration against the bed
separately.

### Jib crane (`jib_crane.cpp`)

**UniversalJoint**

Track the hook of a level 6 m jib through half a turn. Its ground coordinates move
from (2, −5) m through (−4, 1) m to (2, 7) m.

Remove body2Axis from forceOutput after the first reading and slew 90 degrees. The
pin’s XZ reading stays at (1, 0) through the turn. Request both axes again and
advance the clock before taking their cross product to locate the hook.

## Volume classification

### Fresco layers (`fresco_layers.cpp`)

**BoundaryEnhancementVolumeStyle, EdgeEnhancementVolumeStyle**

Measure a 3 mm patch of detached plaster in an 8 mm fresco section and distinguish
one red sidewall column.

Counting all rays above 0.25 opacity gave a width of 4 mm. Forward differences
also picked up the solid column just left of the gap, where two sidewall samples
produced a combined opacity of 0.75. Limiting traceVolume to the first millimetre
isolated the bond line and recovered the 3 mm width.

### Agate slice (`agate_slice.cpp`)

**CartoonVolumeStyle, SilhouetteEnhancementVolumeStyle**

Classify eight agate facets as three flat, two sloped, two grazing and one
reversed, with mean slope opacity 0.434319.

The fifth sample was fully opaque in the voxel grid but disappeared when viewed
from +Z. CartoonVolumeStyle suppressed its back face even with
silhouetteRetainedOpacity set to 0.2. Tracing from the opposite side recovered a
red facet with opacity near 0.2 and distinguished it from a hole.

### Cloud chamber (`cloud_chamber.cpp`)

**ShadedVolumeStyle, ToneMappedVolumeStyle**

Compare four lamp-facing droplet surfaces with four reverse faces and measure
8.77915% direct transmission through six samples.

Tracing with default options returned black at one-third opacity in both views
despite the parsed DirectionalLight. Resolving each lightsOf index against
snapshotLights and passing the resulting lights through VolumeTraceOptions
restored a near-side signal of 0.799988 and a far-side signal of 0.0702321.

## Precision curves and surfaces

### Thread guide (`thread_guide.cpp`)

**NurbsPositionInterpolator, NurbsOrientationInterpolator**

Follow a winding guide through a 180° reversal. The bore stayed tangent through 65
poses, with 30 mm of peak advance and 79.9923 mm of sampled travel on an 80 mm
bend.

Send 0.5 to both set_fraction inputs on a curve whose knots span 2 to 6. The guide
clamps to the start at 0 mm and points along positive Z. Map controller progress t
to 2 + 4t so the midpoint reaches 30 mm and the bore points along positive X.

### Mirror polish (`mirror_polish.cpp`)

**NurbsSurfaceInterpolator**

Check a polished parabolic sector with 10 mm of peak sag. All 72 reflected rays
landed within 15 nm of the target on the 500 mm focal plane.

Probe (0.5, 0) after a regular sample on the sector. The collapsed row emits
position_changed at the centre without normal_changed, so retaining the previous
normal would tilt the head. Clear both observations before each tick and trace a
ray only when both arrive.

### Sail cut (`sail_cut.cpp`)

**NurbsSet, NurbsTextureCoordinate**

Match printed registration marks across a curved sail seam on a 2 m square cutting
bed. A shared grid gave 13 matching marks and 0.6945 mm of maximum horizontal cut
error.

Give the two panels two and three vertical spans respectively. Their print
coordinates agree with the drawing but only the endpoints align, and straight cuts
stray by up to 25 mm. Reference both panels in a NurbsSet with tessellationScale 3
so the widest count of four yields twelve spans on each axis.

## Motion and contact instrumentation

### Wind tunnel (`wind_tunnel.cpp`)

**DoubleAxisHingeJoint**

Estimate axial dynamic pressure for a probe in a 40 m/s stream. It falls from 960
Pa head-on to 60 Pa at 60° pitch and yaw, then to zero broadside.

Yaw the probe through 90° while keeping the pitch drive at 0.2 rad/s. The world X
component of angular velocity falls to zero as the pitch axis turns with the
probe. Request hinge1AngleRate in forceOutput to measure the rate about that
moving axis.

### Solar tracker (`solar_tracker.cpp`)

**MotorJoint**

Test a 400 W solar array at four headings. A 20° pointing error in either
direction yields 375.88 W and a corrective torque of +2 or −2 N·m.

With autoCalc enabled, replay a shaft angle of 190° and a sun bearing of 170°. The
motor1Angle output reads −170°, so simple subtraction requests a 340° turn. Take
the remainder modulo 360° with std::remainder before computing torque to obtain
the short −20° correction.

### Crash mat (`crash_mat.cpp`)

**CollisionSensor, CollisionSpace, CollidableOffset, Contact**

Replay heel and toe contacts on a gymnastics mat with a 60 mm reference depth.
Heel penetration leaves 15 mm of margin before the toe exceeds the limit by 8 mm.

Supply two points for the same shoe and mat, then drain an empty frame. The sensor
reports only the deeper point and retains that contact after lift-off. Check
isActive before counting a landing and use the backend points if both depths
matter.

## Audio graph boundaries

### Oral history (`oral_history.cpp`)

**AudioClip, SpatialSound**

A one-headset kiosk chose between two interviews at six visitor stops. It resolved
a tie at 3 m and returned to the pilot when the welder’s four-second clip ended.

Set both priorities to 0.75 and start the welder one second later. The newer
interview wins at a relative level of 0.2 even with the pilot at 1. Set both
priorities to 0.5 for selection by proximity at equal gain.

### Sonar log (`sonar_log.cpp`)

**BufferAudioSource, ListenerPointSource**

An eight-frame sonar log at 8 kHz showed a 250 µs port delay across a 0.75 m
array. The contact lay 30° to starboard on a bearing of 120°.

Enable trackCurrentView while the archived boat faces east and the chart faces
north. The panner takes its forward vector from the chart and the calculated
bearing shifts from 120° to 30°. Leave tracking off when reconstructing the survey
heading.

### Debate hall (`debate_hall.cpp`)

**MicrophoneSource, StreamAudioDestination**

A mock debate relay requested three microphone IDs over four 10 ms intervals. The
host excluded recess and counted 30 ms eligible for dispatch without opening any
devices.

Disable the stream destination for recess and call renderStreams. The output sink
still receives 480 silent stereo frames even though isActive is false at the next
tick. Check the destination’s enabled field in the callback before dispatching a
packet.

## Surface construction

### Parasol (`parasol.cpp`)

**IndexedTriangleFanSet, ColorRGBA**

Integrate fabric opacity over the ground beneath a pitched parasol in overhead
sun. An 8 m² footprint gives 4.667 m² of equivalent opaque shade.

Omit the fifth RGBA swatch from a canopy with five coordinates. The color array
still matches the expanded positions, but the missing clear corner becomes opaque
white in two triangles and the estimate rises to 6 m². Check the original swatch
count against the highest referenced coordinate and restore the clear swatch
before extraction.

### Tent panels (`tent_panels.cpp`)

**TriangleFanSet, TwoSidedMaterial**

Check the outward winding of two tent panels and order coatings by exposed area.
The 15 m² fly needs 2.1 L of orange sealant outside and 1.2 L of white paint
inside.

Specify a white backDiffuseColor and leave separateBackColor at its default. The
extracted material is double-sided but has no distinct backMaterial, so both sides
call for orange sealant and the order doubles to 4.2 L. Send set_separateBackColor
with true and consume the material update after ticking the session.

### Skateboard ramp (`skateboard_ramp.cpp`)

**TriangleStripSet, Normal, Tangent**

Model a board entering a straight ramp at 6 m/s with rolling resistance. The
predicted lip speed is 2.147 m/s and the horizontal range at lip height is 0.451
m.

Supply five Tangent vectors for a six-vertex strip with six normals. Extraction
keeps all four triangles and their normals but clears the entire tangent array and
reports hasTangents as false. Check that flag before projecting motion and provide
a four-component tangent for every source vertex.

## Feedback displays

### Aquarium pH (`aquarium_ph.cpp`)

**ColorChaser, ColorInterpolator**

Four simulated readings drove a one-second lamp fade. The scale clipped pH 9 to
blue and mapped pH 7.5 to cyan and pH 6.5 to yellow.

Start at the red pH 6 endpoint and send a reading above the blue pH 8 endpoint.
Halfway through the fade the lamp shows RGB (0.50, 0, 0.50), even though the
midpoint of the HSV scale is green. Use the probe value for alarm thresholds and
reserve the RGB fade for the display.

### Cable car (`cable_car.cpp`)

**PositionChaser, PositionDamper**

Both markers travelled 7.5 m in plan by 1 s. At 3 s the chaser reached the station
while the damper still had 5.625 m to go.

Send the far station fix at 1 s while both markers are climbing toward the
support. At 1.5 s the chaser sits 1.464 m below the cable and the damper sits
2.929 m below it. Project each marker onto the route in plan and recompute its
height from the local grade.

### Sextant (`sextant.cpp`)

**OrientationDamper**

A sextant sight of a lighthouse 30 m above eye level came within one arcminute at
2 s and settled at a horizontal range of 51.962 m.

Enter the index mirror tilt as 345° about negative Z. After 250 ms the output
angle reads 350.518° about negative Z while the sight elevation is only 18.964°.
Transform the mirror edge, take its signed angle with atan2 and double that angle
to obtain the elevation.

## Planar drafting

### Crop circle (`crop_circle.cpp`)

**Arc2D, Polyline2D**

An 80 m centre pivot covers 5026.55 m² on a quarter turn and needs 40212.39 L for
an 8 mm watering pass.

Join the arc from 270° to 0° to the two radial gates and sum the enclosed
triangles. The 16 straight chords cover only 5018.48 m², leaving the water order
64.57 L short. Check the endpoint joins within a millimetre and sum each chord’s
signed angle at the pivot to recover the swept area.

### Constellation card (`constellation_card.cpp`)

**Polypoint2D, TriangleSet2D**

Sliding the finder window one degree east exposed seven of ten stars, including a
star on the rim but excluding one 0.1 mm beyond it.

Test each catalogue point against both triangles of the diamond, including their
edges. Three stars lie on the common diagonal, so the two triangles report ten
hits for seven visible stars. Transform both meshes into card coordinates and
count each point once if either triangle contains it.

### Pastry box (`pastry_box.cpp`)

**QuadSet**

A 240 by 160 by 50 mm taped pastry carton uses 37.376 g of board and needs 1040 mm
of scoring across five folds.

Match edges by position on the six flat panels and eleven edges occur twice. Six
of those edges are diagonals introduced by triangulation. Divide each
sourceCoordIndex by four using integer division to identify its panel, then score
a shared edge only when the panel IDs differ.

## Signal processing

### Vibration table (`vibration_table.cpp`)

**PeriodicWave, WaveShaper**

Calibrate a 5 Hz shaker at four crank angles. The recorded graph predicts 2.8,
-0.9, -1.8 and -0.9 mm of displacement after interpolation.

Give a CUSTOM wave three real coefficients and two imaginary coefficients.
Validation reports one length error under 4.0 and none under 4.1 for the same
graph. Compare the array lengths directly and append the missing zero before
attaching the graph.

### Podcast filter (`podcast_filter.cpp`)

**BiquadFilter**

Check a podcast presence control at 48 kHz. A 6 dB boost at 3 kHz predicts
0.616429 dB at 1.5 kHz, and bypass leaves both frequencies flat.

Omit gain on a PEAKING filter. The recording backend receives the default 1, which
gives a 1 dB boost at the center frequency. Set gain explicitly to 0 for a flat
starting preset.

## Three-dimensional texture sampling

### Wood grain (`wood_grain.cpp`)

**TextureCoordinate3D, TextureTransform3D, ImageTexture3D**

A quarter turn registered four timber cross sections with pith offsets of 35, 45,
55 and 65 mm.

Probe the board at 400 mm, one slice past the last scan. Passing true for repeatR
to sampleVolume puts the pith back at 35 mm, an apparent 30 mm jump. Set
repeatR="false" on ImageTexture3D and pass the extracted wrap flags to hold the
final 65 mm position.

### Crystal optics (`crystal_optics.cpp`)

**TextureCoordinate4D, TextureTransformMatrix3D**

A crystal facet with three clear corners showed an inclusion at normalized depth
0.675 under its centre.

Average the three extracted texcoords3 with equal weights and the projected depth
is 0.46875, missing the inclusion. The mesh stores coordinates already divided by
their fourth component. Pass texcoordWeights through texcoordBarycentric before
interpolating and applying the matrix.

## Shader interchange

### Lenticular sign (`lenticular_sign.cpp`)

**PackagedShader, Matrix4VertexAttribute**

A two-metre coffee advert flipped from 0% to 100% tea at the four-metre viewing
line. At two metres the same panel showed 25%, 50% and 75% tea across three eye
positions.

Put a GLSL PackagedShader before an inline ComposedShader and post set_eye to the
package. The SDK leaves the package unselected but delivers its eye_changed event.
Route that event into the selected fallback and read its uniform after tick and
delta. The host can then check the switch line using the four successive columns
of each extracted lens matrix.

### Hologram film (`hologram_film.cpp`)

**MultiTextureCoordinate, TextureCoordinateGenerator, TextureProperties**

A synthetic security foil showed blue at the 30-degree mirror boundary and yellow
at both positive and negative 60 degrees. The ink mask stayed black at all six
tilts.

Set repeatS to false on the ramp and MIRRORED_REPEAT on its TextureProperties. The
extracted repeatS becomes true, which alone cannot distinguish mirrored wrapping
from ordinary repetition. Read extSampler.boundaryModeS and fold the transformed
camera-space normal about the mirror boundary. Sample the ink separately with the
first channel’s explicit UVs.

## Particle distributions

### Confetti drop (`confetti_drop.cpp`)

**ExplosionEmitter**

Measure confetti overlap with a projected stage title. Half a second into the cue,
534 of 2048 confetti centres overlapped a 0.5 m title strip, close to the
predicted 512.

Let the one-second cue expire and toggle createParticles off and on across two
ticks. The next frame still has zero pieces. Toggle the ParticleSystem enabled
field off and on instead to replay the cue with all 2048 pieces.

### Firefly census (`firefly_census.cpp`)

**VolumeEmitter**

Estimate how many lights a camera sees through a 1 m square window on a 2 m cube.
Of 4096 flying fireflies, 1046 were visible and 541 fell within the central metre
of focus.

Leave speed at zero with internal true and tick from 0 to 2 s. All lights stay
within 0.1 mm of a face, leaving 328 visible and none in focus. Set direction to 1
1 1 and speed to the square root of three metres per second before emission so
each axis covers a full side during the two-second lifetime.

## Deforming surfaces

### Trampoline (`trampoline.cpp`)

**CoordinateChaser**

Measure pad clearance during a trampoline bounce. Restarting the return at takeoff
leaves 150 mm clear, with all four rim anchors fixed.

Send a flat set_destination halfway through a 0.5 s dip of 0.8 m. The two motions
overlap and the knot passes 15.685 mm into the pad at 0.375 s, 125 ms after
takeoff. Post the halfway pose through set_value before the flat destination in
the same tick to cancel the unfinished dip.

### River banks (`river_banks.cpp`)

**CoordinateDamper**

Extend a river survey by one cross-section. Both runs settle at 10 m wide and 420
square metres of mapped water, but after one second the mapped areas differ by 145
square metres.

Append both banks at station 40 m to a survey ending at 20 m. The damper starts
both points at the last right bank, so after one half-life the new section appears
at station 30 m with a width of only 5 m. Seed both bank offsets at station 40 m
via set_value before set_destination to keep the section in place and obtain an
interim width of 11 m.

## Label stabilization

### Conveyor print (`conveyor_print.cpp`)

**TexCoordChaser2D**

On a 128 mm packaging film repeat, two encoder readings reached the same final
mark but differed by 64 mm halfway through the move.

Send the 120 mm to 8 mm rollover directly to set_destination with repeatS enabled.
The routed mesh UVs travel 112 mm backward even though the press advanced 16 mm.
Count complete turns before chasing the texture coordinates and leave wrapping to
the sampler.

### Label roll (`label_roll.cpp`)

**TexCoordDamper2D**

At 400 ms a label cutter measured 0.646 mm of corner error with 100 ms steps and
0.831 mm with 25 ms steps, changing the decision at a 0.75 mm limit.

Tick the order-two damper once per display frame with tau set to 0.1 s. The slower
display clears the cut while the faster display holds it at the same instant.
Advancing the damper every 25 ms independently of display refresh reproduces the
hold on both displays.

## Two-dimensional control

### Sewing path (`sewing_path.cpp`)

**PositionChaser2D, SplinePositionInterpolator2D**

Trace a 16 mm curved seam at 16 needle drops per second. Reducing the feed from 64
to 32 mm/s cut peak vertical error from 0.25 to 0.0625 mm, within the 0.1 mm
tolerance.

Stop at the tick that sends set_fraction equal to 1. The spline has reached the
endpoint, but the needle still has 6 mm to travel at the faster feed and 3 mm at
the slower one. Stop sending fractions and keep ticking until isActive clears, two
more drops for this 125 ms chase.

### Radar cursor (`radar_cursor.cpp`)

**ScalarDamper**

Move a weather radar cursor across north on the 100 km ring. Halfway through the
change, the two cursors were 200 km apart. The short arc left 127.885 m of error
after one second and settled at 1.25 s.

Send 2 degrees directly to a first-order damper starting at 358 degrees. It passes
through 180 degrees because the scalar field treats the step as a decrease of 356
degrees. Add the signed shortest angular difference to the start, send 362 degrees
and wrap the output for display.

## Mapping and visibility

### Cable survey (`cable_survey.cpp`)

**GeoTransform**

Correct the heading and vertical scale of a submarine cable survey. The splice
stays 1000.125 m deep while the cable length rises from 15.863 to 18 m and the
trench reaches 1004.125 m.

Keep the GeoOrigin on GeoTransform and remove its USE from GeoCoordinate. The
recorded length still looks right at 15.863 m, but the splice reads 0 m deep and
the endpoint jumps to 6377137.5 m east. Share the datum explicitly on both nodes
and check an absolute station alongside the span lengths.

### Cliff beacon (`cliff_beacon.cpp`)

**LOD and FogCoordinate**

Integrate contrast along a 12 m cliff light strip in sea mist. Its equivalent
clear length is 5.5 m up close, 5.25 m at the 50 m slant threshold and 6 m at 104
m.

Jump the boat from 96 to 24 m offshore with forceTransitions enabled. The first
tick still shows the intermediate profile at 5.25 m even though the slant range is
under 50 m. Tick again with the boat stationary and check level_changed before
recording the fine profile at 5.5 m.

## Screen composition

### Scoreboard (`scoreboard.cpp`)

**LayoutGroup, Viewport**

Check a split scoreboard showing 75 to 50. At 1280 by 720 the score bars span 480
and 320 pixels.

Resize to 1920 by 1080 while keeping the 960-pixel LayoutLayer mask. The two
viewports scale independently of that mask, which clips both bars to 480 pixels
and makes the score look tied. Intersect each viewport with the layer clip to
detect the loss, then widen the mask to 1920 pixels to restore the 720 and 480
pixel bars.

### Multilingual menu (`multilingual_menu.cpp`)

**FontLibrary**

Fit Spanish and Korean labels in a 150 mm menu column with synthetic font metrics.
The Spanish label stays at 100 mm while the Korean one grows to 200 mm,
overflowing by 50 mm.

Enable the cached second font candidate after the first snapshot. A fresh
textGlyphRequest resolves TeaHouse but the next delta has no geometry changes.
Calling invalidateText and delta in the same tick updates the mesh while
lineBounds still reports 100 mm. Advance the session one tick before reading the
new 200 mm width.

## Distributed exhibits and field sampling

### Flock registry (`flock_registry.cpp`)

**DISEntityManager, DISEntityTypeMapping**

Replay four synthetic bird sightings on loopback. Two local tracks remained at 42
and 87 m, falling to one at 87 m after the crane departed.

Omit country="225" on the crane mapping while retaining category="4". Both birds
then receive bird.x3d because the default zero ends the matching prefix before
category. Set all preceding fields to nonzero matching values to select crane.x3d
for tag 11.

### Core archive (`core_archive.cpp`)

**MetadataBoolean, VolumePickSensor**

Audit a 20 mm strip across four rock core trays. Two fronts were flush and three
trays occupied the strip. B needed sealing and C needed a log entry.

Move a metre-long tray 50 mm forward through the strip. GEOMETRY misses it because
neither end has a vertex in the strip. Compare against BOUNDS on the same strip to
find the protruding tray and read its metadata.

## Material inspection

### Foil stamp (`foil_stamp.cpp`)

**NormalInterpolator**

Trace reflections from the two bevels of an embossed foil stamp. The beams moved
from ±30° to ±45° at quarter stroke and reached ±90° at full stroke, even with 10%
overtravel.

Start with a flat Normal and route a NormalInterpolator whose first key tilts the
bevels by 15°. A tick at time zero leaves both reflections at 0° because
initializing the interpolator fires no ROUTE. Post 0.f to set_fraction and tick
before reading the proof to obtain ±30°.

### Starlight print (`starlight_print.cpp`)

**PointProperties**

Size three stars on a 254 dpi planetarium print. The size limits give diameters of
2, 1.2 and 0.2 mm, covering 4.30398 mm² of paper.

Aim an orthographic pick ray 2.75 pixels from the center of the two-pixel star. It
still hits, while a ray 3.25 pixels away misses because the picker uses a minimum
three-pixel radius. Compute the print diameter from the material’s point scale,
attenuation and size limits and reserve picking for selection.

## Atmospheric cues and reflection

### Shop window (`shop_window.cpp`)

**ImageCubeMapTexture**

Find when a shop window reflects a red sign into a shopper’s eyes. Turning the
pane from 22 to 23 degrees moved the panorama bearing from 134 to 136 degrees and
raised the red channel from 16 to 255.

Put a flat preview first in the cube map URL list and return Ready for its single
layer. The SDK selects the preview and skips the six-layer fallback, but
cubeFacesOf returns no faces. Check the layer count in the resolver and return
Failed for the flat image so the street panorama loads.

### Sand timer (`sand_timer.cpp`)

**Cone**

Calibrate two piles in an eight-second sand timer by summing signed tetrahedron
volumes. The mesh held 25.123 mL in total, with 12.561 mL per chamber at four
seconds.

Scale the lower pile up from zero at one second or shrink the upper pile to zero
at eight seconds. Each transition replaces the entire render set with reason
ZeroScale, so reading only updatedTransform misses the visible sand. Discard the
old placements and read added on each replacement.

## Earlier applications

The [original ten](index.md#domain-integrations), [domain explorations](explorations.md),
[extreme cases](extremes.md) and [SDK integrations 111–160](frontiers.md)
have dedicated case notes. The counts and comparisons above include all four groups.
