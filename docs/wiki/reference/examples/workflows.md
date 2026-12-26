---
title: Application workflows at 410 programs
summary: Results from 410 standalone applications, including 200 new tests of the runtime, exchange formats and optional adapters.
tags: [reference, examples, runtime]
updated: 2026-12-26
related:
  - index.md
  - coverage.md
  - atlas.md
  - frontiers.md
---

# Application workflows at 410 programs

These results cover the first 410 programs. The [full integration report](atlas.md)
includes 200 more programs, the updated field inventory and new findings.

This round adds **200 new applications** to the original 210. The earlier
work already observed 266 of the 267 generated concrete node types in
parsed scenes. The remaining type, `ProtoInstance`, expands into the
prototype body in the rack example. We looked at new uses of familiar
nodes, then checked which host decisions changed when we altered inputs,
replaced assets or rewrote documents.

All 410 programs passed five ordinary executions each. The additions supplied
**445 previously unobserved fields** and **100 new child links** in parsed scenes.
Of 1,131 save-and-reload comparisons, 1,103 printed identical results. The tables
below separate output differences from changes to the authored form of a scene.

Of the 28 comparisons that differed, 18 matched on a fresh reload
and six differed only in diagnostic line numbers. **Two applications
retained a substantive difference.** The new booklet lost its page
breaks in XML. The earlier canyon simulation changed the effective
audio normalization setting in all three formats.

**For SDK maintainers**, start with the picking discrepancies in findings
11 and 16, the portrait projection in finding 1 and the extension metadata
conflict in finding 8. Each has a small control that changes one factor.
The metadata control also rules out a tempting fix that loses calibration
data.

**For application developers**, use the glider in finding 5 to test incomplete
asset loads and the booklet in finding 13 to test export fidelity. Both
produce plausible but wrong numbers if the host checks only that a scene
loaded. A passing application test can deliberately reproduce an SDK
limitation and verify how the application handles it.

## Findings to act on first

### 1. Match the camera at the first key and between keys

**Candidate importer defect.** A fashion catalogue frames a 1.8 m garment
from two metres away. The static camera and the first key carry exactly
the same vertical angle. Opening the animation doubles the visible height
on a 1:2 portrait display. The garment suddenly occupies half the expected
fraction of the screen. The problem is visible before any zoom occurs.

| Width / height | Static height | First key | First key after conversion |
|---:|---:|---:|---:|
| 0.50 | 3 m | 6 m | 3 m |
| 0.75 | 3 m | 4 m | 3 m |
| 1.00 | 3 m | 3 m | 3 m |
| 2.00 | 3 m | 3 m | 3 m |

At `runtime/import/ImportEmit.cpp` lines 1317–1320, static camera import
converts the vertical angle for a portrait viewport. At line 2428 the
`CameraYfov` animation branch forwards scalar values to `fieldOfView`.
X3D applies this angle to the shorter side. For a portrait aspect ratio
`a`, convert a vertical angle `v` to `2 * atan(a * tan(v / 2))`. Keep
the original angle when the display is square or wider.

Matching the keys alone leaves a second error. The conversion is nonlinear.
For a track that narrows the view from 3 m to 1 m, the expected midpoint
on a vertical-angle interpolation is 1.90388 m. After converting only
the keys at aspect 0.5, the view measures 1.97099 m. The difference is
67.11 mm. Evaluate the source curve first and convert each sample. With
16 equal segments the worst of 65 checks was 0.4603 mm at aspect 0.5
and 0.2342 mm at 0.75. These are sampled errors on one track.

Use `lookbook_zoom` as a first-key regression test. The four-aspect
control in the archive also checks intermediate times. For an importer
fix, share the static conversion and verify the resulting projection
throughout the track. Avoid applying the host correction twice if the
importer changes.

### 2. Keep authored intent when equal values mean different things

**Documented writer policy.** In an ordinary metre-based scene a box
with no `size` and a box with `size="2 2 2"` both measure 2 m. All
three writers omit the explicit default in this control. After a reload,
the original presence of the setting can no longer be inferred from the
parsed field table. A user interface that treats omission as permission
to inherit a product setting should retain a separate override record.

| Declared unit | Omitted size | Explicit size of 2 | Explicit size of 3 | Explicit 2 recorded after reload |
|---|---:|---:|---:|---|
| Metre | 2 m | 2 m | 3 m | No |
| Millimetre | 2 m | 2 mm | 3 mm | Yes |

All widths were stable through XML, JSON and ClassicVRML. When the unit
factor is 0.001, even the explicit one-second clock interval survives.
`runtime/codecs/UnitSerialization.hpp` deliberately preserves authored
defaults when any conversion factor differs from one. A change in field
presence does not by itself demonstrate a change in geometry or timing.

### 3. Check scene membership before reusing an ID or a cache key

**Scene editing.** The archery shop previews a wider scoring band. An
insert before removal fails the occupied-slot check. Reversing those
operations lets the preview complete without changing the board. At this
point `idOf` accepts the replacement's shared pointer, while the overload
taking its raw pointer returns no ID. After committing, the replacement
is present and the old ID stops resolving. The scoring area increases
from 150.796 to 235.619 cm². Use the scene membership query when enabling
an action on a preview and validate the edit order before applying it.

**Cache ownership.** In a serving-line design, deepening a pan by 5 cm
should raise its capacity from 64 portions to 82. A call to
`ManagedChildren` with the original key reuses the previous geometry
and still reports 64. Give each changed design a new key, then measure
the delivered dimensions before relying on the serving estimate.

### 4. Distinguish map coordinates from measurements on the ground

**Height datum.** A rain gauge reads 32.75 m above a survey benchmark if
the host omits the geoid correction. The supplied calibration brings it
to 1.25 m. Check the callback's angular units, the sign of the local
undulation and the height system of both points. A WGS84 declaration
alone cannot supply a local geoid model.

**Area.** A 100 by 100 m Web Mercator square maps to 9,933.06 m² of
ground at the equator but just 2,508.39 m² at 60° north. In the marsh
example, ordering two plugs per square metre requires 5,017 plants.
Project the corners into the local frame before measuring the triangles.

**Precision.** An equatorial target rises in four steps of 31.25 mm. At
6,378,137 m from the centre of the Earth the next representable 32-bit
float is 0.5 m away. The unshifted output therefore shows zero change
throughout. A shared `GeoOrigin` on the interpolator and viewpoint
preserves all four increments and the full 125 mm rise in camera space.


### 5. Wait for all the geometry before accepting a clearance

**Deferred external prototypes.** A glider arrives through an Inline.
The host can resolve the exported wing node while its external prototype
is still pending. The persistent node ID survives completion. At first,
only the 1 m fuselage contributes to the bounds. After the next delivery
the two visible shapes span 15 m. A 14 m opening changes from 13 m of
apparent clearance to a 1 m shortfall without the node changing identity.

In `hangar_bay` the host waits for both expected shapes. In a less
predictable scene use the resolver's completion state and check that the
required geometry contributes to the rendered bounds. Keep the measurement
provisional while any required asset is pending.

### 6. Check the selected script after a live rate change

**QuickJS source selection.** A bottle return machine should settle seven
bottles at five cents, then credit four bottles at ten cents. The host
posts a new URL list containing an invalid draft followed by the approved
program. The old program runs its shutdown handler and settles 35 cents
in both experiments. The difference appears on the next batch.

| Original script | After shutdown | After four more bottles |
|---|---|---|
| CDATA body | 35 cents settled | Still shows 35 cents settled |
| Inline URL | 35 cents settled | 35 cents settled, 40 cents due |

The archived `js_cdata` control starts with a script body that takes
precedence when the URL list changes. The `js_bottle_deposit` application
uses the URL list for both versions. Check the new handler's effect before
accepting a live configuration change. A successful event post and a
shutdown receipt are insufficient evidence that the new code is running.

### 7. Test identifiers inside referenced files as well as the top-level scene

**Encoding boundary.** Two hive drawings both contain a frame called
`Frame:2`. The editor uses `South::Frame%3A2` to select just the southern
frame. Its gap increases from 5 to 8 mm while the northern gap stays at
5 mm. The host comparison saves the top-level Inline references. It
continues to load the original referenced drawings from the same resolver.

Converting the drawing itself exposes a separate constraint. The SDK's
DEF validator accepts all four inputs below. The ClassicVRML writer
rejects two. The second column shows a single allocator reused across
these requests in order, including collisions between sanitized names.

| Input | Allocated name | XML and JSON | ClassicVRML on original |
|---|---|---|---|
| `Frame:2` | `Frame_2` | Preserved | Rejected |
| `Frame.2` | `Frame_2_2` | Preserved | Rejected |
| `Frame-2` | `Frame-2` | Preserved | Preserved |
| `Frame_2` | `Frame_2_3` | Preserved | Preserved |

Escaping the colon is appropriate for the editor's path syntax. For a
cross-format export allocate portable names, retain a mapping and update
references together. Each allocated name passed the isolated ClassicVRML
control. Also validate any fallback passed to the allocator. The earlier
`instrument_rack` test still reproduces an invalid fallback when it
contains a space.

### 8. Check extension declarations with the normal validator

**Candidate SDK defect.** The standard tracking extension exposes an
inherited metadata field. The ordinary prototype validator reserves that
name. In three otherwise minimal 4.0 scenes the supplied factory resolves
the correct target and validation reports one error. An isolated control
drops just the explicit metadata entry and its IS mapping from a fresh
copy of each declaration. The target type stays the same and the error
goes away.

| Factory | Resolved type | Default errors | Control errors |
|---|---|---:|---:|
| TrackedDeviceSensor | TrackedDeviceSensor | 1 | 0 |
| RoomFrameSensor | RoomFrameSensor | 1 | 0 |
| RoomGroup | Transform | 1 | 0 |

Compare `runtime/ext/CaveProtos.hpp` lines 41, 52 and 68 with
`runtime/validate/ValidateScene.cpp` lines 300–308. The extension
factory lists metadata, while the validator treats the name as already
claimed. The archive includes `ext_metadata.cpp` for this minimal case.

**Removing the declaration silently loses data in a second test.** The
`ext_carry.cpp` control supplies a `MetadataString` named `calibration`
with the value `measured` through a prototype field value. Each unmodified
factory delivers that value to the target. It remains available after
all nine reloads across three factories and three encodings. Removing
the metadata declaration and mapping clears the diagnostic but leaves
the calibration absent on all three original targets and all nine
reloaded targets. Keep the factory intact. A fix should preserve this
value on the resolved node and pass validation together.

A different failure comes from the input matrix. A 12 cm map ruler
represents 60 m at town scale. Stretching one axis by 10% deactivates
the room sensor. The previous 60 m reading stays visible. Restoring a
uniform street scale produces 12 m. Check both the activity flag and
warnings before displaying a retained reading as current.

### 9. Measure elapsed cycles when the host skips frames

**Event sampling.** A six-lane pitter completes twelve strokes. A jump
from 0.5 s to 2.875 s merges nine completions into one event. Counting
completion pulses credits just 24 olives instead of 72. Use differences
in `cycleCount` to compute throughput and `cycleCompleteTime` to place
the last finished stroke on the timeline.

The kite example uses two lights with one joining at 2 s. Their flashes
overlap for 2 s of every eight under 4.0 and never overlap under 4.1.
Giving both clocks a common future start at 8 s restores synchronization
in the second case. Include delayed attachment in timing tests.

### 10. Distinguish repeated resource requests from format defects

**Controlled comparison.** The first exchange experiment reloads a
document in the same process. That preserves the host's resolver, which
also preserves its counters. A three-stage check isolates this effect.
First run the original program. Next parse its original bytes twice
without any writer. Finally write the encoded document in one process
and run a new copy of the host that reads the saved bytes in place of the
original parse. The control checks the source bytes and base URI at each
call before the substitution.

For the weir, the original host reads two glTF headers while waiting
for the redirected buffer. All three in-process rewrites report three
reads, and so does the repeated read without a writer. All recover
150 mm of water at the same station. In a fresh process the count is
again two. A similar change affects the canopy's URN lookup count.

Four hosts check the precise number of resource requests. The sand
table, organ pipes, glider and hostel each fail those checks with a
second parse, including when the original bytes are reused. On a fresh
reload all twelve comparisons match. Keep these counters in the test.
They can detect repeated loading in production. Use a fresh host when
comparing the formats themselves.

### 11. Treat bounding-box hits as provisional

**Reproduced SDK defect.** A triangular rain sail covers three of four
café tables. When the picking budget can hold just one position, every
upward ray intersects the bounding box. None of the four results carries
the documented warning that the budget was exceeded. A host that counts
hits after checking only that flag offers one uncovered table.

| Position limit | Library | Hits | Confirmed triangles | Budget warnings |
|---:|---|---:|---:|---:|
| 1 | Original | 4 | 0 | 0 |
| 1 | With flag copied | 4 | 0 | 4 |
| 64 | Original | 3 | 3 | 0 |
| 64 | With flag copied | 3 | 3 | 0 |

The contract appears at `runtime/scene/PickSystem.hpp` lines 175–179.
`PickMesh::PickMesh` at `runtime/scene/PickMesh.cpp` line 95 transfers
positions and indices from `MeshData` but omits `droppedForSize`.
`PickSystem::meshOf` later consults that flag on both new and cached
meshes. In the archived `pick_control.py` test, rebuilding a temporary
copy of the library with just that flag copied restores the warnings.
The ordinary tests and packaged runtime use the original library.

For a known triangle mesh, check that `triangleIndex` differs from
`UINT32_MAX` before counting a hit. If the result is provisional,
retry with enough space and check the intersection against the actual
slope. This check is specific to triangular geometry. Analytic shapes
can return a valid hit without a triangle index.

A separate selection issue concerns the visible depth range. A stereo
view shows samples out to 2 m. A camera ray passed to `pickAll` also
hits a flake 4 m away. A ray carries an origin and direction only.
Use `pickPixel` on each registered view for visible stereo matches.

### 12. Set export precision using the final measurement

**Precision policy.** A stereo review desk compensates for scanner
drift by playing the two reels at rates 1.000125 and 1.00025. One
comes from a prototype default and the other from an instance override.
At 24 frames per second over 2,000 seconds, the intended difference
is six frames. Four significant digits in JSON collapse the two rates
into one. The start and stop timestamps remain correct. Seven digits
are the first setting from four through nine to meet the 0.02-frame
tolerance in this example. After expansion, the difference is 5.9967
frames. Compare accumulated drift at the end of the programme.

For a legacy VRML97 drawing, a projected northing of 4,500,001.125 m
produces a different failure. The writer omits the coordinate node
and issues a warning when it cannot represent the value exactly in
single precision. Subtracting a local datum before conversion preserves
the bollard widths and lets the rider identify the single passable gap
with 75 mm to spare. Read writer warnings before the next export.

### 13. Encode page breaks before crossing into XML

**Format limit.** The poetry booklet contains four form feeds in one
JSON string. Two are adjacent to mark a blank page. XML 1.0 cannot
represent U+000C, including by a character reference. The XML writer
replaces these controls with U+FFFD as documented in
`runtime/codecs/XmlLite.hpp`. The title, node type and authored field
set all survive. The number of pages does not.

| Input received by the pagination step | Pages | Blank pages | Sheets for 60 duplex copies |
|---|---:|---:|---:|
| Original JSON | 5 | 1 | 180 |
| JSON or ClassicVRML conversion first | 5 | 1 | 180 |
| XML conversion first | 1 | 0 | 60 |
| Split pages before canonical XML | 5 | 1 | 180 |

The XML failure persists with a fresh process. Parsing the original
twice produces the expected five pages. Split the text at each form
feed before XML export and store each page as one `MFString` element.
Keep the empty element between adjacent breaks. The ordinary host
verifies both the lossy path and the repair. The exchange test inserts
an extra XML conversion before that repair can run.

The race timer demonstrates the opposite risk. A vendor node produces
different warning text across encodings, but the application still
distinguishes bibs 007 and 7 and measures a 1,625 ms gap. Include a
domain result alongside any comparison of diagnostics.

### 14. Inspect what the physics backend actually receives

**Geometry.** The keg washer has a circular sleeve of radius 120 mm.
A round keg of radius 100 mm fits with 20 mm to spare. With
`CollisionSpace.useGeometry` disabled the backend receives a box.
Its corner lies 141.42 mm from the centre and the same fit test now
reports 21.42 mm of interference. Enabling the geometry changes the
descriptor to a cylinder. Disabling the collision space later leaves
one body registered, but its descriptor says it no longer collides.
For clearance checks, inspect both the geometry and the collision flag.

**Timing.** The wave tank has a piston area of 0.4 m². A 50 mm stroke
over 50 ms displaces 20 litres at 400 L/s. The next stroke moves 150 mm,
displacing 60 litres. The host was late by half a second. Dividing by
that elapsed interval would yield 120 L/s. With the step size set to
25 ms and the limit set to three steps, the motion target receives
75 ms. The rate over that interval is 800 L/s. The next tick contributes
no additional flow.

These checks install small recording implementations of `PhysicsBackend`.
The SDK creates and updates the bodies, schedules the steps and supplies
the target duration. The application computes the fit and flow from those
calls. Neither experiment measures contact forces from a live solver.

### 15. Keep a complete display through a missing update

**Text rendering.** The freezer display reads −4°C. When a replacement
font moves the degree sign to a second atlas page, the new −5°C label
has a measurable width of 35 mm but the renderer removes its mesh.
The example holds the previous four glyphs for one second. Returning
the symbol to the common page and invalidating the changed atlas adds
a complete mesh with the new digit. For a live readout, mark any held
reading as stale until the new glyphs are ready. These checks use
synthetic metrics, page identifiers and texture coordinates.

**C adapter.** At the bowling alley, one pin moves by 0.25 m. Reading
the delta immediately yields one changed transform. Allowing two changed
ticks between reads returns `X3D_REPLACEMENT_MISSED_TICK` and all three
pins appear in the additions list. Clear the previous display state
before installing that replacement or unchanged pins may appear twice.

### 16. Match picking to a deformed surface

**Reproduced disagreement between rendering and picking.** A silicone
pad starts 6 mm above the wax. The HAnim site moves its three corners
toward the wax. The extracted mesh reaches the target, while an
ordinary ray still intersects the original 6 mm plane. Each hit
identifies a triangle and no budget was exceeded. The protection
described in finding 11 does not detect this problem.

The `press_control.cpp` experiment creates six independent sessions.
At each height it compares two ways to reach the same world coordinates.
The first uses a site displacer, the second writes the resulting points
directly. The test verifies every extracted vertex. It then repeats the
ray after calling `markBoundsChanged` on the coordinate node and
advancing the session.

| Mesh height | First ray with displacer | After invalidation | First ray with direct coordinates | After invalidation |
|---:|---:|---:|---:|---:|
| 6 mm | 6 mm | 6 mm | 6 mm | 6 mm |
| 3 mm | 6 mm | 6 mm | 3 mm | 3 mm |
| 0 mm | 6 mm | 6 mm | 0 mm | 0 mm |

The error is present on the first query in each displaced session.
Rebuilding the cached pick mesh is insufficient. The extraction path
at `runtime/extract/SceneExtractor.cpp` lines 990–993 passes the
displacement owner for that placement. The ordinary pick mesh builder
at `runtime/scene/PickSystem.cpp` lines 617–648 receives the geometry
alone. For a probe on a deforming surface, intersect the updated
triangles in their world frame.

The final control, `press_shared.cpp`, places the same indexed face
on two pads 80 mm apart. At the first tick the left pad is at 0 mm
and the right pad at 6 mm. Swapping the two weights reverses the
extracted heights. Both rays still report 6 mm on both ticks. Any
repair or host cache must distinguish placements even when they share
the same geometry node.

### 17. Check how the runtime chooses a texture sample

**Age units.** A message display uses eight moving icons. An icon should
turn red after one second. With a two-second lifetime, a texture key of
0.5 and identical scene content, X3D 4.1 produces four red icons. Changing
only the version to 4.0 produces six. Two messages are flagged early.
The example checks both the age and the selected texture coordinates.

This is a version rule documented in `runtime/events/ParticleSystemSim.hpp`.
In 4.0 the key is an age in seconds. In 4.1 it is a fraction of the
individual lifetime. To preserve a one-second threshold with this fixed
two-second lifetime, convert the old key of 1 to 0.5. With varying
lifetimes, one fractional key cannot express the same absolute deadline
for every particle.

**Channel selection.** A cooktop has an infrared image rotated a quarter
turn relative to its label map. The named transforms and coordinate sets
arrive in opposite orders. The mesh contains four UV channels for the
two textures. Looking up each texture's reported channel and sampling
the resulting coordinates yields 22, 211, 22 and 175 °C at rings one
through four. The second ring is hottest. Applying the rotation again
would change which ring receives the measurement.

### 18. Sample the geometry at the dimension that decides the fit

**Tessellation.** A 200 by 24 mm rectangular louver twists 90 degrees
over one metre. The housing allows 100.4 mm on each side of the shaft.
An extrusion with sections at the start, middle and end has 0.4 mm of
apparent clearance. For a continuously twisting blade, the maximum reach
occurs where the angle is `atan(12 / 100)`. Adding a section there, about
76 mm along the shaft, gives a reach of 100.7174 mm. The blade now
interferes with the housing by 0.3174 mm. The mesh faithfully represents
the sections it was given. The application must supply the critical
section or compute a conservative bound from the intended shape.

In the vat example, the circular segment formula yields 85.6194 L of
air, 378.302 mL above the mesh estimate. At a sweep of 0.04 radians
the segment still contains 1.60 mL but the chord mesh has no triangles.
For small residual volumes, check the derived quantity against an
analytic reference before selecting a sampling resolution.

### 19. Preserve update order when a display falls behind

**Motion history.** A squash recorder consumes each 0.25 s step. It sees
two five-metre legs and measures 20 m/s over half a second. The slower
display misses the turn. Its replacement snapshot recovers the correct end
position, just 6 m from the serve. Estimating distance from those endpoints
undercounts travel by 40%. Give a recorder its own extractor and read it
on each simulation tick independently of display refreshes.

**Drawing order.** A stop-motion editor shows the current pose in blue.
When the earlier red pose becomes visible again, it receives a later ID.
The host composites the two half-transparent disks over black. Following
`placementOrder` gives 25% red and 50% blue in the overlap. Sorting IDs
gives 50% red and 25% blue. Keep IDs for lookup and use the placement
sequence for this coplanar composition.

**Data age.** A pending mudflat survey at 2 s still offers ready pixels
from the prior image. Once the refresh completes at 2.5 s, the exposed
area falls from 1,200 to 400 m². Check `refreshPending` before treating
a texture as a new observation. An application may display the earlier
image while waiting, provided it keeps the earlier measurement time.

## How the results were measured

The baseline is the 210 programs at `7f00a7e9`, built on
`delta9000/x3d-cpp` revision `643551eb`. The additional work changes
application sources, build registration, tests and documentation. The SDK
implementation and earlier application sources are unchanged.

### Ordinary runs and optional features

All 410 programs ran five times with Clang 19.1.7 on Debian 13 x86-64.
The CMake selection tests compare source names, available options,
selected CTest cases and target dependencies. The full run enabled the
C adapter, the optional extension layer and QuickJS. Configuration counts
for the smaller builds describe registrations. The execution counts below
come from the full build.

| Configuration | New programs | All programs |
|---|---:|---:|
| All three features enabled | 200 | 410 |
| Development preset with extensions off | 190 | 400 |
| Extensions and C adapter enabled, QuickJS off | 190 | 398 |
| All three disabled | 170 | 378 |

We also checked one program from each of the 20 new groups with GCC 14 in
syntax-only mode. These 20 compilation checks are separate from the Clang build
and execution totals.

### Coverage from the parser

We linked an additional copy of each eligible program with GNU ld's
`--wrap` option. The wrapper calls the real `parseDocument` using the
original input bytes, parser limits, base URI and resolvers. It examines
the returned scene before control returns to the application. Its direct
run must match the normal executable. This comparison uses fresh runs
of the earlier 210 programs with the same instrumentation.

| Measurement | Earlier 210 | New 200 | Combined |
|---|---:|---:|---:|
| Programs | 210 | 200 | 410 |
| Successful ordinary executions | 1,050 | 1,000 | 2,050 |
| Programs with direct parser calls | 204 | 173 | 377 |
| Direct parses per set of runs | 259 | 216 | 475 |
| Distinct observed node types | 266 | 174 | 274 |
| Distinct explicitly supplied fields | 626 | 731 | 1,071 |
| Distinct child links | 318 | 243 | 418 |
| Host and format comparisons | 612 | 519 | 1,131 |
| Individual scene conversions | 777 | 648 | 1,425 |

The type inventory uses the provenance map and the named DEF table.
It can miss anonymous nodes reached through other mechanisms. A field
is a distinct combination of node type and reflected field name marked
by `authoredScalarFields`. We exclude DEF and USE. A link is a readable
node-valued field and its observed child type, such as
`Shape.geometry>Box`. The scanner excludes fields flagged by
`reportsOnly`. We count sets per parser call, then take unions across
programs. Repeating an identical link does not increase the count.

This round contributed 8 type names, 445 field combinations and 100 child links
absent from the first 210 runs. 135 of the new programs supplied at least one new
field or link. The inventory includes names outside the set of 267 generated
concrete classes. The additional names are `ExternalGeometry`, `FilmGate`,
`Foliage`, `RoomFrameSensor`, `RoomGroupFrameSensor`, `TrackedDeviceSensor`,
`VendorSplit`. Across all programs we saw every one of the 267 generated names. A
pending external definition in the glider scene yielded the previously missing
name, `ProtoInstance`. The control identified the temporary object as a
`ProtoInstanceTemplate`. A cast to the generated `ProtoInstance` class returned
null. The generated class is exercised directly in `instrument_rack`.

### Which inputs still need examples

For a separate inventory, the `factory_fields` control instantiated
all 267 registry entries and read their field tables. The counts below
match those names to observations at the parser boundary. The inventory
covers `initializeOnly` and `inputOutput` fields, excluding DEF, USE, IS,
class, id, style and containerField. A child field counts once even
when the examples put multiple types of children into it. This is why
the child field count is smaller than the link count above.

| Factory inputs | Available | Earlier 210 | Added | Observed | Unobserved |
|---|---:|---:|---:|---:|---:|
| Node names | 267 | 266 | 1 | 267 | 0 |
| Value fields | 1,710 | 626 | 435 | 1,061 | 649 |
| Child fields | 584 | 184 | 61 | 245 | 339 |

Each occurrence of an inherited field on a different node type counts
separately. For example, the inventory includes 267 metadata slots.
The archive's `x3d-reflected-inputs.csv` lists unobserved fields,
their access modes and their X3D versions. Use those rows to choose
future parser tests. An unobserved field could still be set by code,
loaded by a different API or visited only by a nested resolver.

These counts describe observed inputs. They do not establish code
coverage, field-value equality, route execution or use of every
optional backend. A generated prototype instance can be replaced by
its body. The `instrument_rack` application checks that distinction
directly. Hosts that build a graph, use the C adapter, or enter through
other loaders can perform substantial work without a call intercepted
at this boundary.

### Saving and reloading

For each eligible program, three additional processes save and reload
every directly parsed document in XML, JSON or ClassicVRML before the
host uses it. The wrapper preserves any nested asset resolvers. An
individual application can parse several scenes in one run. A format
comparison covers the whole run, while each save and reload counts as a
separate scene conversion.

Of the 200 additions, 173 used the intercepted parser directly. These programs
contributed 519 comparisons, of which 497 printed the same result as the direct
run. The other 27 new programs received their ordinary application tests.

Only line numbers in printed diagnostics changed in `rain_barrel`,
`restoration_cutaway`.

Other printed output changed in `weir_crest`, `ext_canopy_light`, `canyon_delay`.

A converted host exited unsuccessfully in `ext_sand_table`, `organ_pipe_bank`,
`hangar_bay`, `hostel_bunks`, `poetry_zine`.

We repeated every comparison that failed or printed a difference, using a fresh
process for reloading. The following table accounts for all 28 follow-ups. The
original results remain in the main totals.

| First comparison | Fresh process | Comparisons | Explanation |
|---|---|---:|---|
| Check failed | Same output | 12 | Four resource request counters |
| Check failed | Check failed | 1 | XML form feeds in the booklet |
| Changed output | Same output | 6 | Two printed request counts |
| Changed output | Changed output | 3 | Effective audio normalization |
| Line number only | Line number only | 6 | Diagnostic locations |

The earlier canyon delay remains a useful control. The reloaded convolver can
report normalization enabled while its effective state is disabled. Check the
effective setting after installing the buffer. The restoration and rain barrel
controls print source line numbers that change with formatting. The underlying
dimensions and volumes agree.

The field and link checks compare sets within corresponding calls. They
can detect a change in the presence of an attribute, but they cannot
distinguish which of several nodes of the same type supplied it or count
how many children were attached. For diagnostics we ignore source line
numbers and compare the remaining messages. Printed output comparisons
are exact, with a separate classification for a change only in reported
line numbers. Results on the same program can appear in several rows.

| Observation per program and format | Earlier 210 | New 200 | Combined |
|---|---:|---:|---:|
| Same output | 606 | 497 | 1,103 |
| Line number only | 3 | 3 | 6 |
| Changed output | 3 | 6 | 9 |
| Check failed | 0 | 13 | 13 |
| Field presence differs | 142 | 241 | 383 |
| Child link sets differ | 0 | 0 | 0 |
| Node type sets differ | 0 | 0 | 0 |
| Validation messages differ | 0 | 3 | 3 |

The separate scene scan extracted 386 complete raw literals, including 186 from
the new group. It attempted XML, JSON and ClassicVRML independently, compared
root, DEF and ROUTE counts, and collected diagnostics. Only one conversion raised
an exception. ClassicVRML rejected the identifier in the referenced drawing from
`apiary_notes`. No completed conversion changed the three counts. The scan works
without application callbacks. Unresolved in-memory URLs, unregistered extensions
and intentionally invalid scenes can produce diagnostics here. A complete literal
may also be a template that its application edits before parsing. See the
individual messages in the archive.

### Scope and limits

Each example uses deterministic, synthetic inputs and checks specific
outcomes. The controls expose integration assumptions. They do not
certify physical safety, a rendering engine, precision under other
unit systems, other operating systems or a live device. The examples
can inspect commands, geometry, sample buffers or a recording backend
without a GPU, a physical tracking room, an audio device or a network
service. A subsequent comparison with those services would be useful
for projection, dynamics and timing.

## Running the integrations

From the checkout root, use Git, CMake 3.21 or newer, Ninja and a
C++20 compiler. The first build can fetch dependencies. The programs
themselves run offline.

```sh
cmake --preset dev -DX3D_CPP_BUILD_EXT=ON -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_QUICKJS=ON
cmake --build build --target x3d_workflows --parallel 4
ctest --test-dir build -L '^workflow$' -V
cmake --build build --target x3d_integrations --parallel 4
ctest --test-dir build -L '^integration$' --repeat until-fail:5 --output-on-failure
```

To run just one, prefix its source filename without `.cpp` with
`x3d_integration_`. For example, the portrait zoom is a separate build
target and executable.

```sh
cmake --build build --target x3d_integration_lookbook_zoom
./build/x3d_integration_lookbook_zoom
```

## The 200 new integrations

| Area | Programs | New fields | New links |
|---|---|---:|---:|
| Spatial streaming and cartography | `hilltop_gauge`, `marsh_plugs`, `ice_road_posts`, `dateline_buoys`, `sherd_register`, `fog_octants`, `coral_wall`, `levee_settlement`, `aurora_bands`, `radio_masts` | 1 | 0 |
| Asset conversion and interchange | `seat_blocks`, `drum_accents`, `swatch_budget`, `display_filter`, `weir_crest`, `juggling_arc`, `peacock_feather`, `lookbook_zoom`, `decal_atlas`, `ski_flex` | 4 | 0 |
| Design revisions and scene identity | `scooter_trial`, `archery_inlay`, `apiary_notes`, `soup_service`, `mask_registration`, `skylight_undo`, `rain_barrel`, `bouldering_reset`, `herb_towers`, `marble_run` | 2 | 1 |
| Room tracking and external geometry | `ext_shell_calipers`, `ext_moon_buggy`, `ext_periscope`, `ext_map_ruler`, `ext_caption_rail`, `ext_sand_table`, `ext_film_gate`, `ext_canopy_light`, `ext_roof_membrane`, `ext_medallion_die` | 14 | 1 |
| Interactive scripting | `js_bead_preview`, `js_bike_docks`, `js_bottle_deposit`, `js_darkroom`, `js_follow_spots`, `js_heron_hide`, `js_lost_property`, `js_putting_mat`, `js_skate_hire`, `js_snowman` | 6 | 1 |
| Resource loading and recovery | `lobster_creels`, `tea_withering`, `organ_pipe_bank`, `hangar_bay`, `nest_cams`, `drip_hose`, `tree_quadrat`, `wafer_retest`, `hostel_bunks`, `bank_putt` | 6 | 1 |
| C adapter and application boundaries | `cabi_camp_cache`, `cabi_conference_badge`, `cabi_freeze_frame`, `cabi_herbarium`, `cabi_panorama_join`, `cabi_piano_case`, `cabi_pinsetter`, `cabi_postmark`, `cabi_seed_trays`, `cabi_submersibles` | 0 | 0 |
| Acoustic processing and routing | `aviary_streams`, `bat_replay`, `cricket_loop`, `dark_ride_fade`, `harbor_horn`, `mill_headsets`, `pinball_mixer`, `rink_intercom`, `shutter_delay`, `zipline_doppler` | 18 | 12 |
| Clocks and event ordering | `olive_pitter`, `badger_hide`, `night_kites`, `mineral_carousel`, `wax_dipper`, `prism_sweep`, `kayak_slalom`, `ice_revue`, `squid_watch`, `fleece_scale` | 9 | 0 |
| Camera controls and navigation | `harmonica_reeds`, `drydock_cradle`, `dressage_replay`, `lanternfish_transect`, `glass_furnace`, `salt_pan_walk`, `tessera_loupe`, `parade_float`, `snowflake_stereo`, `mangrove_canopy` | 19 | 4 |
| Geometry queries and selection | `costume_pull`, `float_shell`, `seal_census`, `fm_tuner`, `sweeper_step`, `rain_sail`, `stamp_album`, `seedling_bench`, `drum_head`, `wall_locator` | 28 | 11 |
| Document fidelity and profiles | `record_turntable`, `market_coupons`, `bollard_gaps`, `lecture_overlays`, `laundry_shift`, `poetry_zine`, `stereo_reels`, `leaf_scanner`, `bmx_rollers`, `race_bibs` | 4 | 0 |
| Typesetting and human input | `crossword_drafts`, `dictation_drill`, `rowing_splits`, `hebrew_tiles`, `scroll_mount`, `aquifer_log`, `sorbet_display`, `parking_tariffs`, `weather_vane`, `photo_booth` | 23 | 1 |
| Motion, dynamics and force reporting | `croquet_exchange`, `satin_feed`, `plate_exposure`, `samara_brake`, `orbital_wheels`, `orchard_caster`, `torsion_balance`, `keg_sleeve`, `wave_piston`, `archival_foam` | 58 | 5 |
| Shader parameters and materials | `contact_plating`, `moth_wing_mask`, `teleprompter_glare`, `algae_drum`, `picket_aliasing`, `vortex_tank`, `hob_thermogram`, `balloon_haze`, `snell_window`, `drought_overlay` | 48 | 8 |
| Terrain and environmental effects | `bust_catalogue`, `caldera_uplift`, `cleanroom_wipe`, `compost_bays`, `equatorial_albedo`, `photodiode_raster`, `pool_lane_reader`, `reef_narrator`, `slate_roof`, `tram_billboard` | 52 | 9 |
| Articulated movement and ergonomics | `tactile_glove`, `visor_glint`, `lip_closure`, `stereo_mannequin`, `rope_skipping`, `semaphore_blade`, `dial_stops`, `shop_mannequin`, `seal_press`, `wing_crate` | 58 | 20 |
| Procedural surfaces and tolerances | `cider_headspace`, `louver_twist`, `foil_heater`, `mist_runway`, `spectrum_slit`, `yoyo_rims`, `miniature_tracks`, `otter_corridor`, `taco_truck`, `castle_turret` | 40 | 9 |
| Particles and volume inspection | `cloud_ceilometer`, `estuary_isohalines`, `snow_mosaic`, `plywood_moisture`, `anaglyph_fusion`, `tube_gate`, `latency_icons`, `arcade_glow`, `scrap_separator`, `shuttle_photometer` | 45 | 15 |
| Render updates and cache lifetime | `irrigation_bladder`, `campsite_pitch`, `pressroom_baffles`, `otter_collars`, `squash_replay`, `ravioli_press`, `onion_skin`, `tapestry_exposure`, `mudflat_watch`, `neon_marquee` | 49 | 5 |

## Spatial streaming and cartography

### `hilltop_gauge.cpp`

**GeoLocation, GeoOrigin, SessionOptions.geoProjection, BuiltinGeoProjection**

A local geoid calibration places the rain gauge rim 1.25 m above its GNSS
benchmark.

Using the WGS84 height token without a geoid model leaves the rim at 32.75 m above
the mark. Install a geoid callback in the session options before opening the scene
and pass the benchmark in ellipsoid metres.

### `marsh_plugs.cpp`

**GeoElevationGrid, GeoOrigin, GeoSystem WM, fullSnapshot**

A 100 by 100 m Web Mercator plot at 60 degrees north covers 2,508.39 m² of marsh
and needs 5,017 plugs at two per m².

The same map dimensions at the equator yield 9,933.06 m² of ground. Project the
corners into a local tangent frame and sum the triangle areas before ordering
stock.

### `ice_road_posts.cpp`

**Tileset.tick, viewerRequestVolume, documentOf, assetResolversWithGltf**

An ice road display loads two posts at the 50 m boundary and reuses them on the
return trip with one transfer.

Calling tick with no views clears the cached model and the next visit raises the
transfer count to two. Keep the navigation view active during detours and use the
request volume to hide distant posts.

### `dateline_buoys.cpp`

**frameOf, OriginFrame.toWorldD, toGeocentric, viewerRequestVolume**

Forecast subscriptions stay active across a 2,226.39 m crossing of the date line
and stop at 3.1 m altitude.

A wrapped region admits both 179.99 degrees east and west but excludes zero
longitude. Preserve the west and east endpoints in radians and convert each eye to
the selected world frame before polling.

### `sherd_register.cpp`

**pnts, MetadataSet, featureProperties, readField**

A trench scan resolves three returns to two distinct potsherds weighing 40 g
together.

The first and third returns share feature ID 1 and looking up row 2 returns no
record. Follow the featureIds array and count each property row once per batch.

### `fog_octants.cpp`

**implicitTiling, Limits.subtreeBits, contentAvailability, Tileset.tick**

The radar requests three occupied octants covering 3,000,000 m³ of fog cells.

A 63-bit limit rejects this two-level octree even though the root has only eight
children and no child subtrees are populated. Allow 64 flags for the subtree
boundary and reserve the first content bit for the root.

### `coral_wall.cpp`

**View.worldToClip, Tileset.tick, ADD, Content.placements**

A guide tablet shows one coral marker at a 3 px error limit while a shared
off-axis wall view brings the count to three.

The wall projects 4 px of error and keeps the parent alone at a limit of exactly 4
px. Submit both views together and lower the limit below 4 px to request the
satellite markers.

### `levee_settlement.cpp`

**AssetResult.finalUrl, Content.tilesetUri, frameOf, placedDocumentOf**

Two redirected surveys record a 250 mm drop in levee crest height.

Both archives call their layer plate.gltf and assign it group zero, so either
label alone merges the surveys. Preserve the destination URL on redirects and key
each group by its declaring tileset URI and index.

### `aurora_bands.cpp`

**Limits.requestsPerTick, Limits.inFlightRequests, Selection.pending, pnts**

Two request slots deliver the first aurora band on tick 5 and two bands by tick 8
despite a delayed red scan.

With one outstanding request allowed, a pending red channel blocks both ready
scans for all eight ticks. Budget concurrent requests separately from work per
tick and display available bands while the selection is pending.

### `radio_masts.cpp`

**i3dm, EAST_NORTH_UP, SCALE_NON_UNIFORM, placedDocumentOf**

One model decode places two radio masts 30 m apart with tips at 8.125 m and 12.125
m above the datum.

The source cylinder is 4 m tall along model Y, but instance scales of two and
three on tile Z determine the two mast heights. Apply the instance scale in tile
axes and use the placed document to measure both copies.

## Asset conversion and interchange

### `seat_blocks.cpp`

**BackendRegistry, ImportSource, importFile, PointSet**

A box office imports 19 free seats and finds two uninterrupted blocks of four
worth $160 in family passes.

The extension selector accepts matinee.SEATS but rejects the same key with a day
query attached. Separate booking parameters from the model path before selecting
the backend.

### `drum_accents.cpp`

**ImportBvh, importScene, HAnimMotion, HAnimSite**

Tracking a drumstick tip at 64 frames per second yields hits at 31.25 and 78.125
ms, including one held strike.

Setting bvhMetresPerUnit to 0.01 leaves a 0.4 m rest position unchanged when
importing an intermediate scene. Convert capture lengths to metres before filling
ImportBvh and keep rotation channels in degrees.

### `swatch_budget.cpp`

**EmbeddedTexture, planTextureUrls, urlForRef**

A trim card shares one repeat colour and requires 140 URL bytes for 70 GIF bytes,
exceeding its allowance by 12 bytes.

A 34-byte cap drops both 35-byte images, while a 35-byte cap admits both and still
ignores raw RGBA. Encode raw swatches first and total the resulting distinct URLs
separately to check the message budget.

### `display_filter.cpp`

**importGltf, KHR_materials_volume, KHR_materials_transmission, PhysicalMaterial**

A backlit sign preview passes 46.08% of the background through a 2 mm overlay and
23.04% through a 4 mm overlay.

The importer warns that volume becomes a tint and transmission becomes
transparency. Even a film with zero thickness leaves the background at 92.16%
because of the two interfaces. Retain the intermediate material for calculations
that need the optical parameters.

### `weir_crest.cpp`

**assetResolversWithGltf, Inline, AssetResult, pendingInlines**

A redirected glTF profile reveals 150 mm of water over the low point of a weir at
station 2 m.

A pending external buffer leaves the entire Inline empty and causes a second
header request on the next tick. Cache the header with its final URL so the
relative buffer still resolves inside the versioned directory.

Same process · XML — Changed output, JSON — Changed output, ClassicVRML — Changed output.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `juggling_arc.cpp`

**AnimationChannel, CubicSpline, samplesPerInterval, PositionInterpolator**

A two-second circus throw reaches 4.9 m, with a peak path error of 19.14 mm at 16
sampling intervals.

One interval reduces a throw between equal heights to a horizontal line and misses
the 4.8 m screen. Choose the interval count from the maximum allowed deviation and
check the midpoints between samples.

### `peacock_feather.cpp`

**GaussianSplats, writeGlb, importGltf, splatColor**

An illustrated feather retains 58.63% blue contrast between two viewing directions
after a GLB round trip.

Omitting one zero coefficient drops the entire first spherical harmonic degree and
the contrast falls to zero. Supply all three first-degree arrays and verify the
recovered degree before accepting the colour proof.

### `lookbook_zoom.cpp`

**ImportCamera, CameraYfov, emitDocument, verticalFov**

A portrait zoom fits a 1.8 m garment with 10 cm of margin at either end from a
distance of 2 m.

At aspect ratio 0.5 the same vertical angle frames 3 m on the static camera and 6
m on its first animated key. Check the first key against the still and convert
vertical keys to horizontal angles for this portrait track.

### `decal_atlas.cpp`

**importGltf, KHR_texture_transform, COLOR_0, TEXCOORD_0**

A racing decal with interleaved positions, colour and UV data covers 512 by 128
pixels with its opaque edge at row 64.

Passing textures set to false to the in-memory glTF importer still emits one
ImageTexture. To suppress texture references, emit the intermediate scene again
without a texture plan. Flip the extracted vertical coordinate once for a top-left
atlas.

### `ski_flex.cpp`

**ImportMesh, MorphTarget, AnimationChannel, CoordinateInterpolator**

A ski flex test measures 12 mm of central deflection while unloaded references
retain 6 mm of camber.

Four placements of one mesh produce three shapes because the flat override and the
animated profile each require separate coordinates. Track measurements per
placement and distinguish an explicit zero weight from an empty list that inherits
the mesh default.

## Design revisions and scene identity

### `scooter_trial.cpp`

**deepClone, SceneBuilder, Cylinder, placements**

Compare two scooter designs with shared front and rear tyres. A 125 mm radius
reduces wheel turns from 1591.55 to 1273.24 per km.

Cloning the axles preserves both internal USE links and the original DEF strings.
Look up the tyre in the clone map and rename the copied definitions before merging
both designs.

### `archery_inlay.cpp`

**Disk2D, checkEdits, editScene, idOf**

Preview a replacement archery band and expand its scoring area from 150.796 to
235.619 cm².

After a dry run, idOf on the detached candidate’s shared pointer returns a valid
ID while the raw pointer overload returns an empty one. Use the raw pointer
overload to test scene membership and remove the previous geometry before
inserting its replacement.

### `apiary_notes.cpp`

**Inline, parseNodePath, findByPath, formatNodePath**

Adjust frame clearance in the south hive to 8 mm while the north hive retains 5
mm.

Two Inline drawings use the same frame name and an unqualified lookup misses both.
A literal colon inside the name also fails path parsing. Preserve the Inline scope
and let formatNodePath encode that colon as %3A.

### `soup_service.cpp`

**ManagedChildren, SceneBuilder, localBounds**

Increase a soup pan’s depth by 5 cm and raise service capacity from 64 to 82
portions of 250 mL after reserving 10% headroom.

Mutating the dimensions behind an existing key leaves the previous geometry in
place and the count at 64 portions. Allocate a fresh key for each changed pan so
show rebuilds only that entry.

### `mask_registration.cpp`

**PositionInterpolator, RemoveRoute, AddRoute, AuthoredScene**

Hand an alignment dial from one lithography mask to another and measure a 10 µm
offset between them.

Connecting vector output to rotation rejects the second edit with TypeMismatch.
Keep removal and addition in one batch so the old dial still responds after
rejection, then retry with the translation input.

### `skylight_undo.cpp`

**SceneBuilder.remove, insert, route, define, XmlWriter**

Undo a skylight tint deletion, rename the material and replay transparency values
of 50%, 20% and 50% at 3, 6 and 9 seconds.

Removing the last material placement deletes its incoming route. Reinsertion
restores its DEF while leaving the animation disconnected. Save the route
endpoints before removal and reconnect them when applying undo.

### `rain_barrel.cpp`

**SceneBuilder, ScalarInterpolator, collectRangeWarnings**

Merge a late volume calibration and recover 45 L at half depth and 97 L at seven
eighths depth.

Appending the quarter-depth reading after full depth succeeds in the builder but
raises INTERPOLATOR_KEY_ORDER during range checks. Sort each key with its paired
volume and validate again before creating the display.

Same process · XML — Line number only, JSON — Line number only, ClassicVRML — Line number only.

Fresh process · XML — Line number only, JSON — Line number only, ClassicVRML — Line number only.

### `bouldering_reset.cpp`

**SceneEdit.From, changedSince, worldTransform**

Move one shared climbing hold to increase reach from 50 to 75 cm and refresh two
socket labels.

A move that names just the shared hold and destination fails with Ambiguous.
Specify the source parent, field and index, then use changedSince to identify both
sockets affected.

### `herb_towers.cpp`

**SceneEditStep.copies, editScene, placements**

Reject a 48 L planter layout and fit six pockets with 28.8 L of potting mix from
one 36 L bag.

A single insertion under nested shared groups reports only one direct placement
even though six pockets appear. Multiply each pocket volume by the edit callback’s
copies count before accepting the order.

### `marble_run.cpp`

**readNodes, SceneTextProblem, createNodes, Disk2D**

Screen supplier submissions and fit an 18 mm marble through a 20 mm opening with 1
mm radial clearance.

Misspelling radius as raduis leaves a usable sphere with the default 2000 mm
diameter and a warning on line 2. Limit proposals to one root and inspect the
diagnostics before adopting a fragment.

## Room tracking and external geometry

### `ext_shell_calipers.cpp`

**TrackedDeviceSensor, RoomFrame, installCaveInput**

A pair of tracked jaws spans 500 mm in the room and measures a 50 mm shell on a
model enlarged tenfold.

Omitting the second jaw from the next snapshot leaves its previous world position
readable and emits a device warning. Require both sensors to report isActive
before measuring their separation.

### `ext_moon_buggy.cpp`

**CaveInputSystem, DeviceSample, buttons_changed, joystick_changed**

A simulated buggy travels 2 m forward and reverses 0.5 m during a one-second
throttle test.

Skipping a submission leaves the last throttle and drive button engaged through
the next tick. Mark the timed-out sample invalid to release the button and center
the joystick.

### `ext_periscope.cpp`

**TrackedDeviceSensor, Mat4, X3DExecutionContext.pick**

A quarter turn of the room frame puts a buoy 3.5 m ahead of a head-steered
periscope.

A world pick using roomOrientation_changed hits a pier 1 m away. Pair
orientation_changed with position_changed for world rays and reserve the room
outputs for room-local content.

### `ext_map_ruler.cpp`

**RoomFrameSensor, scale_changed, ROUTE, sceneWorldBounds**

A 12 cm map ruler spans 60 m at town scale and 12 m at street scale.

Stretching one axis by 10 percent deactivates the sensor but preserves the
previous 60 m span. Check isActive before labeling the map and submit uniform
scale to restore updates.

### `ext_caption_rail.cpp`

**RoomGroup, RoomGroupWarning, RenderItem**

A caption rail stays 1.2 m above the floor while its shared copy misses the
mounting by 100 mm.

Reusing a valid root anchor beneath a translated Transform adds the parent offset
and produces one warning on the shared anchor. Check every placement path and move
local offsets inside RoomGroup.

### `ext_sand_table.cpp`

**ExternProtoDeclare, install, TrackedDeviceSensor, ROUTE**

A tracked stylus moves 35 cm across a sand table while the portable fallback
remains parked.

Omitting the version suffix sends the sensor to the base resolver, which receives
one candidate per call in this X3D 4.0 scene. Match the fallback URL even when it
arrives alone and use the versioned URN for live tracking.

Same process · XML — Check failed, JSON — Check failed, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `ext_film_gate.cpp`

**ExtensionRegistry, ExtensionNodeSpec, MetadataInteger**

Two registered film gates yield 30 s and 40 s of footage at 24 frames per second
from a reel with 2880 perforations per edge.

Adding the preferred three-perforation gate after installation leaves the existing
resolver on its four-perforation fallback. Install a new resolver from the updated
registry before parsing the reel again.

### `ext_canopy_light.cpp`

**decorateProtoResolver, assetResolversFrom, Inline**

Two native foliage layers transmit 1600 lx of the 16000 lx incident on a forest
canopy.

Installing the registry only on the top document sends two native URN requests to
the byte loader and leaves its layers unresolved. Pass decorateProtoResolver to
assetResolversFrom to carry the registry across Inline boundaries.

Same process · XML — Changed output, JSON — Changed output, ClassicVRML — Changed output.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `ext_roof_membrane.cpp`

**ExternalGeometry, makeExternalGeometryResolver, unpackMesh**

Two sloping STL triangles cover a 24 m² footprint and require 30 m² of roof
membrane.

A first candidate one byte short reports ready from the byte loader but fails to
decode, so the resolver requests the backup. Supply another complete binary STL
and inspect the decoded mesh before estimating coverage.

### `ext_medallion_die.cpp`

**ExternalGeometryRequest, makeExternalGeometryResolver, PackedMesh**

A revised medallion ridge changes die clearance from 0.20 mm to 0.15 mm of
interference in two byte loads.

Replacing STL bytes under the same base and URL leaves the resolver with its
original cached relief. Use a revision-specific base directory or create a fresh
resolver when reviewing a new proof.

## Interactive scripting

### `js_bead_preview.cpp`

**QuickJsBackend, Browser.currentFrameRate, PrimitiveQuality, RenderDelta**

A glass bead preview drops to 120 triangles at 8 fps and rises to 2208 at 32 fps.

At 16 fps the same sphere can have either triangle count because the last quality
setting persists. Read the current option and consume updatedGeometry when the
script crosses a threshold.

### `js_bike_docks.cpp`

**QuickJsBackend, MFInt32, SFImage, PixelTexture**

A bike-share map converts four station counts into 12 RGB bytes and retains the
map on a partial report.

The four packed color integers supplied to SFImage in JavaScript appear as twelve
separate bytes in C++. Check width, height and component count before comparing or
uploading the channels.

### `js_bottle_deposit.cpp`

**QuickJsBackend, syntaxError, Script.set_url, shutdown**

A bottle return machine settles 35 cents before a rate change and credits another
40 cents under the fallback program.

With the original program in CDATA, set_url ran shutdown and restarted the old
logic, leaving the display at 35 cents. Put the original program in the URL list
too so later replacements take effect.

### `js_darkroom.cpp`

**QuickJsBackend, prepareEvents, Browser.currentTime, Date.now, SpotLight**

An enlarger starts at 25 s and switches off at 28.125 s after a 3125 ms exposure.

Taking the start time in initialize left the lamp off and the display at zero on
the first tick at 25 s. Set the deadline on the first prepareEvents call and
convert seconds to milliseconds for Date.now.

### `js_follow_spots.cpp`

**QuickJsBackend, Browser.addRoute, Browser.deleteRoute, SpotLight**

A lighting desk switches one control between two beams and preserves both
direction cosines at 0.6 and −0.8 while parked.

Deleting a route stops later motion but leaves the beam at its last direction.
Keep the route object for disconnection and send a separate direction event if
parking should recenter the lamp.

### `js_heron_hide.cpp`

**QuickJsBackend, Browser.nextViewpoint, Browser.firstViewpoint, boundViewpoint**

A birdwatching tour cycles through cameras at 1, 4 and 5 m and returns to the 5 m
overview when an overlay is missing.

Advancing on absent layer 7 throws SAI_INVALID_OPERATION_TIMING. Catch that code
specifically and bind a known overview in layer 0 before resuming the tour.

### `js_lost_property.cpp`

**QuickJsBackend, currentScene.setMetaData, Browser.description, ROUTE**

Two scripts issue four pickup notices, including a cancellation after assigning
locker 42.

The lobby script cannot see the clerk's inventory global even when both use a
single engine. Publish the locker number in scene metadata and use an outputOnly
event to refresh the notice after each change.

### `js_putting_mat.cpp`

**QuickJsBackend, X3DMatrix4, multVecMatrix, MetadataInteger**

A putting replay converts four world positions to mat distances and finds two
putts within 100 mm of the cup.

Two shots both 150 mm from the cup in world space measure 75 and 150 mm on a
rotated and stretched mat. Apply the inverse with multVecMatrix before testing the
local radius.

### `js_skate_hire.cpp`

**QuickJsBackend, mustEvaluate, eventsProcessed, MFString**

A rink reissues two returned pairs in the same batch, leaving a shortfall of one
pair on a request for three.

The hire event arrives before the returns, so the rack still looks empty when the
second hire starts. Record both inputs and settle inventory once in
eventsProcessed.

### `js_snowman.cpp`

**QuickJsBackend, makeStringSceneFactory, createX3DFromString, addRootNode, removeRootNode**

A snowman retains all three shapes after an invalid hat and returns to two when
undressed.

A Beanie element triggers SAI_INVALID_X3D during scene creation. Install the scene
factory and parse the replacement before detaching the current hat.

## Resource loading and recovery

### `lobster_creels.cpp`

**AssetResult.finalUrl, Inline, ParseLimits.maxInlineLoads, parseStats**

A redirected line plan places three creels from one ClassicVRML model read and
measures 17 m of groundline.

A limit of three stops the chart even though the three relative paths resolve to
one cached model. Count the enclosing line plan and each pot placement for a
budget of four loads.

### `tea_withering.cpp`

**Inline, autoRefreshTimeLimit, RefreshScope.current**

A trough replay tracks tea leaf volume from 1,500 L to 900 L over four simulated
hours.

The refresh at the four-hour boundary still runs and a later sample stays unread.
Use the refresh stamp to advance the cached survey once per refresh and include
the boundary sample in the report.

### `organ_pipe_bank.cpp`

**InlineGeometry, ResourceDiagnostic, localBounds**

A pipe workshop calculates ideal fundamentals of 170 Hz and 340 Hz from two open
cylinders in a single catalogue.

The retired fragment produces a Malformed warning even though the catalogue bytes
arrived and the next fragment succeeds. Offer a named replacement geometry and use
the installed dimensions to calculate pitch.

Same process · XML — Check failed, JSON — Check failed, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `hangar_bay.cpp`

**InlineExternProtos.Defer, IMPORT, EXPORT, nodeById**

A glider initially appears to clear a 14 m hangar door by 13 m, then exceeds the
opening by 1 m once its wings arrive.

Deferring the external prototype exposes an imported node before the wing geometry
contributes to the bounds. Keep its node ID across the load and wait for both
shapes before assigning a bay.

Same process · XML — Check failed, JSON — Check failed, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `nest_cams.cpp`

**LoadSensor, MovieTexture, timeOut, enabled**

A stereo nest monitor reaches 50% at its 2 s deadline and synchronizes both
cameras at 4 s after a retry.

The sensor stays active exactly at the deadline, then stops polling at 2.25 s even
if the missing feed later returns. Toggle enabled across separate ticks to restart
the watch and check loadTime after success.

### `drip_hose.cpp`

**ParseLimits.maxProtoInstances, ProtoDeclare, parseStats.protoInstances**

Three irrigation laterals place 12 distinct emitters that deliver 18 L in a
45-minute run.

A budget of 14 instances rejects a plan with only 12 outlets. Include the three
enclosing lateral instances in the expansion allowance, then count distinct world
positions to size the water supply.

### `tree_quadrat.cpp`

**GeoMetadata, resolveGeoMetadata, ResourceRequest**

A forestry inventory counts four qualifying trunks in 500 m² for a density of 80
trees per hectare.

A disabled metadata link and a waiting survey both return Pending, but only the
latter selects candidate zero and polls the host. Check the chosen index against
the list size before waiting and allow fallback when the survey fails.

### `wafer_retest.cpp`

**Inline, textureResolverWithBase, TextureRef.baseUrl**

Comparing four dies across two probe sessions finds two recovered dies and one new
failure with two image decodes for four displays.

Both JSON panels ask for bin.raw and each uses the same image twice. Key the cache
by the panel base and filename to share duplicate displays without merging
separate probe runs.

### `hostel_bunks.cpp`

**ResourceDiagnostic.Reason.Cycle, findByPath, writeField**

Repairing a hostel loft reference increases capacity from two to three distinct
beds in two asset requests.

A path through the old directory resolves back to the enclosing room and triggers
a cycle warning before another fetch. Locate the nested Inline by path and write
the single-bed URL to mount the missing loft.

Same process · XML — Check failed, JSON — Check failed, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `bank_putt.cpp`

**SessionOptions.parseLimits, InlineWarning, LineSet, delta**

A miniature golf replay recovers the full 10 m bank shot from two segments after a
rejected load.

Five XYZ samples exceed the 12-element field limit during a tick and the Inline
stops before its second URL. Check the load warning and write the smaller
candidate explicitly to retain both legs of the putt.

## C adapter and application boundaries

### `cabi_camp_cache.cpp`

**x3d_doc_resource_urls, x3d_doc_write_with, Inline, Anchor**

Rewriting a campsite photo path increases offline coverage from 1 to 2 resources,
including a map reached through its second URL.

The inventory includes a disabled Inline and skips the Anchor, while the writer
handles both. Check each ordered list for a cached candidate and restrict rewrites
to known paths to preserve viewpoint links.

### `cabi_conference_badge.cpp`

**StringSensor, x3d_session_key_character, x3d_session_add_field_listener**

An edit replaces é with ë and prints 1 badge for Zoë, with no extra job after the
desk closes.

Submitting Zo as one key returns X3D_ERR_ARGUMENT. Send one UTF-8 character per
key, subscribe to finalText for completed names and remove the listener when the
printer closes.

### `cabi_freeze_frame.cpp`

**x3d_session_advance_viewer, x3d_session_nav_move, TimeSensor**

During 0.5 s of paused playback the camera moves 3 m while the wingbeat stays at
25% of its cycle.

Holding the movement stick while ticking at a fixed scene time adds no travel.
Pass elapsed viewer time before each tick and keep the original scene timestamp to
preserve the pose.

### `cabi_herbarium.cpp`

**x3d_doc_meta_count, x3d_doc_meta_at, x3d_meta_data**

A specimen printer selects a French name of 18 UTF-8 bytes from 3 translations and
uses the Latin name in a smaller slot.

A metadata record sized for only name and content leaves the language blank,
making repeated labels ambiguous. Read the full record, copy the preferred text
before freeing the document and reserve one extra byte for the printer terminator.

### `cabi_panorama_join.cpp`

**x3d_off_axis_projection**

A racing simulator places an off-centre driver's horizon marker at row 600 px on
both perpendicular panels with less than 0.001 px of vertical mismatch.

Placing the eye on the shared corner returns X3D_ERR_ARGUMENT. Check that the
tracked eye is in front of each panel and allow subpixel tolerance when comparing
projected edges.

### `cabi_piano_case.cpp`

**x3d_session_write_glb, x3d_doc_import_gltf, x3d_session_visible_bounds**

A stage piano survives a 4468-byte GLB transfer and needs 1450 mm of case width
including its socket and foam.

A 128-byte export cap returns X3D_ERR_LIMIT and an empty buffer. Keep the
extraction alive and retry with an adequate budget before measuring the imported
model.

### `cabi_pinsetter.cpp`

**x3d_session_snapshot, x3d_session_delta, x3d_delta_view**

A bowling display updates 1 pin after a 0.25 m move and redraws all 3 pins after a
missed frame.

Two changed ticks between reads produce X3D_REPLACEMENT_MISSED_TICK even though
only one pin moved. Read every changed tick or rebuild the display from the
replacement list.

### `cabi_postmark.cpp`

**PixelTexture, x3d_session_get_field, x3d_field_value_view, x3d_image**

A sorter decodes a 6-bit postmark as 60 after the terminal reuses its raster and
shuts down.

Reading the SFImage in storage order puts the bottom row first and changes the
code to 39. Retain each owned field value until sorting ends and reverse row order
for a top-down reader.

### `cabi_seed_trays.cpp`

**x3d_session_pick, x3d_pick_hit, x3d_pick_step**

A downward probe finds 650 mm and 700 mm of free space between trays, leaving 1
gap for a 675 mm seedling.

A one-slot hit buffer reports 3 placements even though it holds only the nearest
hit. Resize before iterating and use path indices to distinguish the placements
sharing a Shape.

### `cabi_submersibles.cpp`

**x3d_cancel_request, x3d_cancel_reset, x3d_session_set_field, x3d_session_visible_bounds**

Two dive consoles using the same hull model report independent keel depths of 13 m
and 1 m after one paused command resumes.

A handle from the other console returns X3D_ERR_ARGUMENT, while cancelling the
local tick leaves its command queued. Resolve the hull in each session and retry
the cancelled tick after resetting its flag without resending the command.

## Acoustic processing and routing

### `aviary_streams.cpp`

**StreamAudioSource, setAudioInputOpener, AudioMeasurements**

Synthetic nest camera probes put the owl recorder at 32,000 bytes/s and the wren
recorder at 16,000 bytes/s for 16-bit PCM.

Writing the same wren preference list twice results in just one open request. To
retry a previously unavailable feed with unchanged identifiers, reinstall the
input opener and wait for a fresh channel count.

### `bat_replay.cpp`

**BufferAudioSource, MediaTimeSystem, PlaybackRate**

Reverse playback at quarter speed stretches a 16-frame bat trace to 1,000
microseconds and places the stronger click 250 microseconds into the replay.

Writing a positive playbackRate while the reverse pass is active returns Filtered
and leaves the rate at −0.25. Schedule rate and detune changes between passes and
check the write result.

### `cricket_loop.cpp`

**AudioClip, setAssetResolver, setAudioDecoder, bufferStartFrame**

A late fallback chirp joins a 0.5 s insect loop at frame 3,000 after three
complete cycles and 375 ms of source time.

A pending first URL blocks the backup even when the synthetic chirp is ready.
Resolve the preferred entry to a definite failure before relying on fallback, and
update sound after the media clock publishes elapsedTime.

### `dark_ride_fade.cpp`

**TimeSensor, ScalarInterpolator, Gain, buildFrom**

Two complementary gain curves hold a waterfall effect through a ride stop, giving
4 s of equivalent full gain over 5 s.

With only buildSceneGraph and attachStandardRuntime, both gain values stayed at
their defaults as the car advanced. Call buildFrom and check that it registered
all four ROUTEs before measuring the fade.

### `harbor_horn.cpp`

**SpatialSound, voices, setViewerWorldPose**

A horn coverage survey finds 3 of 6 boats above −20 dB and a relative level of 0.3
at 45 degrees off axis.

With maxDistance set to 40 m, the boat at 80 m still receives the same relative
level of 0.0125 as the boat at 40 m. Apply a separate distance cutoff if the
simulation needs silence beyond the harbor.

### `mill_headsets.cpp`

**ChannelMerger, ChannelSplitter, ChannelSelector, RecordingBackend**

A grain mill swaps two monitor feeds and verifies that the north headset moves
from channel 0 to channel 1 while the south headset moves the other way.

Swapping outputs leaves retired taps in the recording log, and one tick can emit
repeated enable commands. Keep only taps that received a command this tick and use
the last value for each handle.

### `pinball_mixer.cpp`

**Switch, SpatialSound, Sound, setMaxVoices**

A two-voice pinball mix gives the rolling effect its slot back when the bonus cue
pauses at 2 s, then restores the bonus at 3 s.

Setting the voice budget to zero allows all three effects to play, including the
two bumper placements sharing a single voice. To mute an effect, disable its
emitter or hide it with a Switch.

### `rink_intercom.cpp`

**renderMix, StreamAudioDestination, setAudioOutputSink**

Simultaneous calibration pulses on two rink intercom feeds peak at +1.94 dBFS
before trimming and −1.16 dBFS afterward.

The combined output reaches 1.25 full scale even though each destination stays
below unity. Reserve headroom for coincident signals before converting the sum to
fixed-point audio.

### `shutter_delay.cpp`

**Delay, BufferAudioSource, tailTime**

A preview budget for a delayed shutter effect retains both clicks when its output
window grows from 11 to 12 frames at 8 kHz.

A three-frame tail on a four-frame delay places the last click exactly at the
excluded end of the window. Budget a tail at least as long as the effective delay
to preserve a final nonzero sample.

### `zipline_doppler.cpp`

**ListenerPointSource, SpatialSound, SourceVelocityX**

Panner velocities for a virtual zipline predict a shift from 686 Hz on approach to
658.56 Hz on departure for a 672 Hz beacon.

A 343 m jump in one second resets the reported velocity to zero and removes the
predicted shift for that tick. Distinguish scene jumps from continuous motion when
interpreting panner telemetry.

## Clocks and event ordering

### `olive_pitter.cpp`

**TimeSensor, IntegerTrigger, observe**

A six-lane pitter clears 72 olives in 12 complete strokes before stopping halfway
through the next stroke.

Skipping from 0.5 to 2.875 s combines nine completions into one cycleComplete
pulse. Counting pulses credits just 24 olives over the run. Multiply the change in
cycleCount by the lane count and read cycleCompleteTime for the last full stroke.

### `badger_hide.cpp`

**TimeSensor, BooleanFilter, PointLight, postEvent**

A second visitor restarts an eight-second blackout at a badger hide, keeping the
lamp off for 13 uninterrupted seconds.

The queue accepts set_startTime at 3 s but an active clock ignores that command
alone. Post set_stopTime followed by set_startTime with the current timestamp to
restart without flicker. Read the new elapsedTime on the following tick.

### `night_kites.cpp`

**TimeSensor, BooleanSequencer, PointLight, RuntimeSession**

Two kite lights share 2 s of illumination per eight-second pass under X3D 4.0 and
lose all overlap under 4.1 when one joins late.

A looping 4.1 sensor first sampled at 2 s starts its cycle there even with
startTime set to zero. Schedule both clocks for a common future start at 8 s to
restore synchronized flashes.

### `mineral_carousel.cpp`

**TimeSensor, IntegerSequencer, observe, writeField**

A mineral carousel shows tray 42 at 6.5 s, a delay of 2.5 s from its scheduled
change, and wraps to tray 17 at 8 s.

A pause due at 4.25 s takes effect on the 4.5 s tick and defers the earlier turn
until resumption. Setting resumeTime equal to the observed pauseTime leaves the
motor paused. Use a later resume time and log cycleCompleteTime separately from
the display event.

### `wax_dipper.cpp`

**TimeSensor, PositionInterpolator, Transform, worldOf**

A candle dipper slows from 20 to 10 mm/s and reaches 80 mm depth before a second
speed change cuts the dip short.

Doubling cycleInterval preserves phase, but shortening it to 4 s when the rescaled
cycle is already 8 s along marks the dip complete at 5 s. Defer sharp speed
increases to a cycle boundary when the withdrawal stroke must finish.

### `prism_sweep.cpp`

**TimeSensor, ScalarInterpolator, IntegerSequencer, writeField**

Reversing a four-second optical scan at 1 s jumps from 475 to 625 nm, while
reversing at the 550 nm crossover produces no jump.

Changing reverse reflects the fraction around the midpoint, so resampling the same
timestamp can switch detectors. Reverse at half phase for continuity and place the
inclusive detector first at the repeated crossover key.

### `kayak_slalom.cpp`

**BooleanFilter, BooleanToggle, observe**

Four kayak pole contacts across three touched gates incur 6 s in penalties, while
scoring flag changes alone gives 4 s.

Simultaneous hits flip the shared toggle twice and publish its original state
once. Observe the two contact outputs separately and apply one penalty per gate
with any contact.

### `ice_revue.cpp`

**SplinePositionInterpolator, keyVelocity, normalizeVelocity**

A skater crosses a loop splice at 1 m/s with automatic tangents, while opposing
endpoint directions produce a velocity change of about 10 m/s.

Explicit endpoint velocities override closed and normalization scales each
direction to the full 20 m chord sum. Match the endpoint directions or omit the
velocities and repeat the first position for automatic closure.

### `squid_watch.cpp`

**TimeSensor, writeField, observe**

A squid census camera enabled at 13 s records 5 s of an eight-second slot, while
one enabled at 19 s records nothing.

Enabling the clock late still gives 8 s of elapsedTime at the scheduled end.
Enabling it after the slot produces no activation events. Accumulate exposure
between observed isActive transitions and give a missed slot zero credit.

### `fleece_scale.cpp`

**ScalarDamper, ScalarInterpolator, postEvent**

A wool scale rebounds to 4 kg one second after a dial reset, while a full tare
keeps it at 0 kg for another 16 s.

Sending set_value alone makes isActive false, even on a repeated tick at the same
time, but the next advancing tick resumes motion toward the previous load. Set the
destination to zero before resetting the displayed value.

## Camera controls and navigation

### `harmonica_reeds.cpp`

**ViewpointGroup, retainUserOffsets, centerOfRotation, zoom, cameraRay**

Measures a reed plate through two inspection lenses after a change of station. The
grouped lens returns to a 20 mm field and the ungrouped lens returns to 40 mm.

Both lenses set retainUserOffsets to false, yet the enclosing group keeps the left
lens zoomed. Check ancestor groups when a station must always open at its
calibration distance.

### `drydock_cradle.cpp`

**Viewpoint, jump, set_bind, Transform, cameraPose**

Carries a surveyor on a rotating drydock cradle and releases the camera onto a
catwalk after a 4 m lift and 4.243 m of horizontal displacement.

Unbinding the deck with jump disabled restores the shore binding while preserving
the rotated eye on the catwalk. Use cameraPose to place the observer after
transfer and reset the view explicitly to return to the shore mark.

### `dressage_replay.cpp`

**NavigationInfo, transitionTime, advanceViewer, TimeSensor, ProximitySensor**

Moves a replay camera 12 m between judges at 4 m/s while the scoring clock stays
at 15 s.

Advancing only the viewer gives the centreline entry, exit and transition
completion the same 15 s timestamp. Record the viewer step alongside each event to
recover the order and duration of the sweep.

### `lanternfish_transect.cpp`

**NavigationInfo, headlight, visibilityLimit, Viewpoint, reverseProjection**

Switches from a lit search frame containing six fish to a dark survey frame
containing two fish at depths between 2 m and 10 m.

The dark camera binds a separate 24 m visibility limit, but its 10 m farDistance
takes precedence. Clear the override to include four fish and read the layer
headlight again after popping the camera.

### `glass_furnace.cpp`

**Collision, proxy, collideTime, pick, collide**

Counts two separate approaches to a glass furnace and measures a 1.5 m stand-off
between its door and the invisible barrier.

A pointer ray hits the visible door even while the avatar is blocked by the proxy
0.2 m from the eye. Use collide to measure the barrier and count collideTime
events to avoid repeat alarms during sustained contact.

### `salt_pan_walk.cpp`

**NavigationSystem, WALK, avatarSize, Collision, collide**

Climbs a 0.2 m bund and identifies 1 m of missing ground in ten samples over a
brine channel.

Disabling collision on the brine leaves a pickable surface but no support. WALK
maintains the previous eye height across the gap. Cast a downward collision ray at
each sample before treating the route as continuous terrain.

### `tessera_loupe.cpp`

**OrthoViewpoint, LOOKAT, cameraRay, viewObject**

Measures a mosaic loupe at 30 micrometres per pixel on one stone and 83.066
micrometres per pixel across the pair.

Requesting viewObject on a blank pixel frames the whole scene and changes the
orthographic scale. Test the ray with pick first if clicking empty space should
preserve magnification.

### `parade_float.cpp`

**Viewpoint, viewAll, farDistance, Switch, NavigationSystem**

Checks camera clearance as a parade float unfolds. Reframing increases the camera
distance from 4.583 m to 10.050 m and leaves 0.1055 m behind the float.

Leaving viewAll true while switching the rig clips the upper corner because
framing only ran on bind. Request viewAll again after deployment and read the
updated farDistance before drawing.

### `snowflake_stereo.cpp`

**reverseOffAxisProjection, offAxisView, setViews, cameraRay, pickPixel, pickAll**

Triangulates snowflakes in two camera views. Zero disparity corresponds to 1 m and
a flake at 4 m lies outside the 2 m sample depth.

Passing a camera ray to pickAll still finds the distant flake because the ray
carries no far limit. Use pickPixel on each registered view to enforce its depth
interval before accepting a stereo match.

### `mangrove_canopy.cpp`

**GeoViewpoint, GeoOrigin, speedFactor, visibilityLimit, setMove**

Spaces canopy photos 1.5 m apart by changing the capture rate from 1 Hz at 5 m
altitude to 8 Hz at 80 m.

The same movement input accelerates from 1.5 to 12 m/s despite a fixed
NavigationInfo speed, and the far clip grows from 60 to 480 m. Schedule images
from travelled distance and refresh camera limits after an altitude change.

## Geometry queries and selection

### `costume_pull.cpp`

**PrimitivePickSensor, PickableGroup, objectType, matchCriterion**

Sorts a costume rail into 1 stage garment and 2 alterations while excluding a
reserved fourth garment.

MATCH_EVERY accepts the coat with a third tag and MATCH_ONLY_ONE excludes it
because two tags overlap. Use the latter to flag partial matches for this two-tag
request and mark reserve stock unpickable.

### `float_shell.cpp`

**LinePickSensor, LineSet, pickedNormal, ALL_SORTED**

Measures two 13.5425 mm beam paths through a hollow fishing float and uses the
surface normals to recover its 10 mm radial wall.

ALL_SORTED returns both skin crossings before the nearer air entry. Keep normals
paired with their surfaces, then sort all four crossings by distance along the
beam before subtracting adjacent positions.

### `seal_census.cpp`

**PointPickSensor, IndexedTriangleSet, pickedPoint**

Checks six seal tags against overlapping aerial survey volumes. Six sightings
represent 5 distinct seals and leave 1 tag outside both surveys.

A point inside both tetrahedra appears once in pickedPoint. Query each volume
separately for a per-flight sighting count and use the combined sensor for unique
coverage.

### `fm_tuner.cpp`

**CylinderSensor, axisRotation, diskAngle, autoOffset, ROUTE**

Calibrates a front-panel dial with stops at 88 and 108 MHz. A fresh grip turns it
to 93 MHz after the upper stop.

With autoOffset disabled the next drag starts from the authored 98 MHz setting
even when the needle last indicated 108 MHz. Enable autoOffset for a persistent
dial or retain this setting for repeatable calibration strokes.

### `sweeper_step.cpp`

**collideAvatar, AvatarStepPlane, AvatarSweep**

Measures a floor sweeper stopping at 0.867712 m against a cable guard and at 2.8 m
against a kerb with a 51 mm step allowance.

On a platform 2 m above the origin the nominal 50 mm limit still catches a 50 mm
guard. Express the step plane in world coordinates and test both sides of contact
with an explicit tolerance.

### `rain_sail.cpp`

**setPickMeshLimit, TriangleSet, pick, triangleIndex, budgetExceeded**

Tests four cafe tables under a rain sail. A 64-position budget confirms 3 covered
tables against the cloth slope.

At a one-position budget all four rays hit the bounding box with budgetExceeded
false. For a known triangle mesh reject the UINT32_MAX triangle index and retry
with a larger budget.

### `stamp_album.cpp`

**interactionTargets, Anchor, TouchSensor, BooleanToggle**

Replays 3 taps in 1.5 s to save a stamp, open its card once and clear the
favourite.

Both targets list an Anchor and a sensor, yet only the direct sensor shares its
tap with the Anchor. Nest a secondary action one group deeper to prevent an
unintended card opening.

### `seedling_bench.cpp`

**VolumePickSensor, IndexedFaceSet, Layer, MATCH_EVERY**

Checks an L-shaped nursery bench and reduces 3 candidates to 2 pots requiring 250
mL of water.

The volume sensor fills the missing corner of the L with its convex hull even with
convex set to false on the faces. Check the candidate coordinates against each
bench arm before allocating water.

### `drum_head.cpp`

**CoordinateInterpolator, IndexedTriangleSet, pick, barycentric**

Tracks two probes on a flexing drumhead. A 12 mm central deflection at 5 ms moves
the probes by 6 and 3 mm.

Applying the centre vertex displacement directly at both probe sites overstates
the motion by factors of two and four. Read the triangle weights after each tick
and reject rays outside the diamond rim even inside its bounding box.

### `wall_locator.cpp`

**LayerSet, setPointerLayerRays, pickPointer, pickDistance**

Locates a hidden duct 125 mm behind the panel. Limiting inspection to 124 mm
selects the wall instead.

The hidden services layer can still win the pointer query when pickable is true.
Pass a zero range to exclude it or include the 1 m camera offset when setting the
inspection limit.

## Document fidelity and profiles

### `record_turntable.cpp`

**RigidBody.inertia, torques, RuntimeSession, JsonWriter**

A turntable with a 2 kg platter reaches 45 rpm in 0.942478 s both before and after
JSON export.

Dividing the raw inertia by the raw torque overstates the spin-up time by a factor
of 1,000 because their unit conversions differ. Read both fields from the runtime
session on each load, including after writing a normalized scene.

### `market_coupons.cpp`

**Meta.lang, Meta.dir, VrmlWriter**

A market assigns left stubs to 75 Arabic coupons and right stubs to 180 English
coupons, holding 30 for a missing translation.

Removing ClassicVRML comment lines leaves both captions intact but strips their
language and direction tags, putting all 285 coupons on hold. Preserve the
comments preceding META or carry those attributes in XML.

### `bollard_gaps.cpp`

**CoordinateDouble, Vrml97Writer, Vrml97WriteWarning**

A cargo trike fits one of three gaps between bollards with 75 mm of clearance to
spare.

A northing of 4,500,001.125 m cannot be represented exactly in single precision,
so the VRML97 writer omits the entire coordinate node. Inspect warnings before
reusing the writer and subtract a local datum in double precision before export.

### `lecture_overlays.cpp`

**ScreenGroup, profileShortfalls, hostPrerequisiteShortfalls**

A lecture caption display needs 448 KiB of decoder modules, allowing nine updates
within a 4 MiB transfer quota.

Layout level 2 covers the scene but exposes further dependencies over three rounds
of the X3D 4.0 host audit. Repeat the audit after adding each set of missing
modules. Treat the absent 4.1 table as an unknown result.

### `laundry_shift.cpp`

**EXPORT, aliasConflict, versionUsesAbove, TimeSensor**

Reassigning a duplicate dryer station increases scheduled laundry from 80 to 144
kg in two hours.

Both EXPORT statements survive ClassicVRML conversion but only the first can claim
the shared alias. Check aliasConflict separately from version diagnostics, assign
a distinct name and validate the reloaded dashboard.

### `poetry_zine.cpp`

**WorldInfo.info, MFString, CanonicalXmlWriter**

Preserving an intentional blank page gives a five-page poetry booklet that uses
180 duplex sheets for 60 copies.

Form feeds in the JSON text become replacement characters in canonical XML,
collapsing all five pages into one. Split the text into MFString elements before
writing and retain the empty element between adjacent page breaks.

Same process · XML — Check failed, JSON — Same output, ClassicVRML — Same output.

Fresh process · XML — Check failed, JSON — Same output, ClassicVRML — Same output.

### `stereo_reels.cpp`

**WriterOptions.significantDigits, ProtoDeclare, fieldValue, MovieTexture.speed**

Seven significant digits preserve a 5.9967-frame correction between two 24 fps
reels over 2,000 s.

Four digits round the PROTO default and the instance override to the same speed
while the SFTime endpoints stay exact. Compare the expanded speeds after reloading
JSON and choose precision against the accumulated frame error.

### `leaf_scanner.cpp`

**SpotLight.beamWidth, authoredScalarFields, XmlWriter**

A pressed-leaf scanner retains 157.834 mm of lamp height margin across an X3D 3.3
to 4.0 migration.

Changing only the source header narrows the default beam, leaving the lamp 255.423
mm too low. Parse the original edition before changing the document version so
XmlWriter records the original beam angle.

### `bmx_rollers.cpp`

**fittingProfile, MPEG4Interactive, profileShortfalls, ElevationGrid**

A BMX track spans 10 m horizontally but covers 12 m over two rollers, adding 250
ms at 8 m/s.

The default profile search returns Interactive even though MPEG4Interactive admits
ElevationGrid by name. Pass the receiver profiles explicitly and check the JSON
copy against the selected profile.

### `race_bibs.cpp`

**UnknownNode.attributes, readerWarnings, JsonWriter**

A race timer distinguishes junior bib 007 from senior bib 7 and measures a 1,625
ms finishing gap.

A preserved vendor extension still loses the leading zeros when JSON interprets
the bare bib as a number. Quote the identifier inside the XML attribute as an
MFString and check for duplicate keys after conversion.

## Typesetting and human input

### `crossword_drafts.cpp`

**StringSensor, set_enabled, enteredText, finalText**

Completes two interleaved crossword entries that share V and fill 8 squares.

Enabling the down clue disables the across sensor but preserves its RA draft.
Re-enable the original sensor and supply only VEN to finish RAVEN without
duplicating letters.

### `dictation_drill.cpp`

**StringSensor, deletionAllowed, pushDeletion, WorldInfo**

Routes a French spelling attempt of 5 UTF-8 bytes and a corrected answer of 4
bytes to a grading slate.

With deletion enabled, one backspace removes the combining grave accent and leaves
the base e. Group deletions by grapheme in the host when a single key should erase
the whole accented letter.

### `rowing_splits.cpp`

**KeySensor, pushActionKey, pushModifierKey, observe**

Times two 500 m sectors in 102 s and 98 s for an average rowing speed of 5 m/s.

Releasing Shift clears isActive while the timing key is still down. Track F1
through actionKeyPress and actionKeyRelease to suppress automatic repeats until
the actual release.

### `hebrew_tiles.cpp`

**FontStyle, leftToRight, Text, solid, GlyphMetrics**

Locates four Hebrew tiles on a 160 mm board and maps taps at 20 mm and 140 mm to
atlas slots 3 and 0.

With right-to-left BEGIN alignment the first letter sits on the right while the
reported origin sits on the left. Offset taps by the text origin and test the
glyph quads in place to keep their texture coordinates upright.

### `scroll_mount.cpp`

**FontStyle, horizontal, topToBottom, Text.length, lineBounds**

Sizes a 180 by 140 mm scroll backing with space for a three-character dedication
between vertical columns.

An empty column with an authored length of 120 mm emits no quads, leaving the mesh
40 mm shorter than the planned layout. Cut the backing using textBounds so the
later dedication fits.

### `aquifer_log.cpp`

**ScreenFontStyle, spacing, language, setSurface**

Correlates gravel beds in bottom-up borehole logs and finds a 4 m rise at both 1
and 2 pixels per point.

Doubling display density increases the screen gap from 20 to 40 pixels while
textBounds stays at 30 points high. Convert points to pixels before applying the
borehole depth scale.

### `sorbet_display.cpp`

**FontMetrics, GlyphAtlasId, invalidateGlyphs, RenderDelta**

Retains four glyphs of a sorbet freezer readout for 1 s while changing from −4 to
−5 degrees Celsius.

Moving the degree symbol to a separate atlas removes the entire mesh despite a 35
mm text width. Retain the prior mesh and page until all glyphs share an atlas,
then invalidate the changed page and consume the new placement.

### `parking_tariffs.cpp`

**LayoutLayer, Viewport, setPointerLayerRays, pickPointer**

Quotes 225 cents for curb parking and 375 cents for a garage at adjacent pixels
along an inset map boundary.

Turning off pickable leaves the garage map visible while clicks reach the cheaper
street layer. Build a ray for each viewport containing the pixel and hide the
inset when it should no longer advertise a selectable rate.

### `weather_vane.cpp`

**FontLibrary, autoRefresh, autoRefreshTimeLimit, refreshGeneration**

Updates a marina wind symbol to 90 degrees at 2 s and 45 degrees at 4 s, then
holds that bearing through 6 s.

The refresh generation advances at an unchanged URL while the cached mesh still
points to the previous arrow. Watch the generation, refresh the local font data
and invalidate its atlas before collecting the geometry delta.

### `photo_booth.cpp`

**TouchSensor, setPointerPresent, setPointerButton, touchTime**

Recovers from a disconnected pointer and accepts two of three queued print
gestures for 300 cents.

Losing pointer presence clears isOver while the print button remains active. Send
a release before restoring presence and process each queued button change on its
own tick so an off-button release incurs no charge.

## Motion, dynamics and force reporting

### `croquet_exchange.cpp`

**RigidBodyCollection.set_contacts, Contact, getBodyDynamics, applyImpulse**

A head-on croquet impact sends two half-kilogram balls away at 0.25 and 1.75 m/s,
losing 0.21875 J.

Sending a second contact that names the red ball twice succeeds at the event
boundary, yet the solver ignores that pair. Reject identical body handles before
posting and check ignoredContactCount after stepping.

### `satin_feed.cpp`

**Contact, frictionDirection, slipCoefficients, surfaceSpeed, PhysicsOptions.fixedStep**

A textile feed dog imparts 0.22 m/s along the warp and 0.15 m/s across it under a
0.5 N s normal impulse.

With a 100 ms step, the first 50 ms tick produces no impulse even after
set_contacts succeeds. Wait for lastSubstepCount to become positive before
sampling traction. For an upward normal and warp along X, read the second tangent
along negative Z.

### `plate_exposure.cpp`

**RigidBody.autoDisable, RigidBodyCollection, setBodyActive, bodyState**

A rail camera qualifies for exposure after 0.75 s with drift at 1 mm/s and twist
at 2 mrad/s.

A 3 mrad/s twist resets the timer even though the bench allows 10 mrad/s. The
plate's own nonzero angular limit takes precedence. Check bodyState.awake and set
both autoDisable flags before relying on the settling signal.

### `samara_brake.cpp`

**RigidBody.autoDamp, forces, torques, getBodyDynamics, applyForce**

A model winged seed slows to 1 m/s and 10 rad/s in 125 ms, then doubles both
speeds in one step without damping.

Multiplying the authored damping factors by the initial velocities predicts a
reversal in this coarse step. The SDK limits drag to the momentum available when
the backend reports inverse mass and inertia. Implement getBodyDynamics and
inspect the net force and torque for each step.

### `orbital_wheels.cpp`

**MotorJoint, enabledAxes, motor3Angle, RigidBody.enabled, applyForce**

A satellite wheel pack draws 5 W mechanically, then 8 W with the regenerating axis
disconnected and 0 W with the pack disabled.

Reducing enabledAxes to two leaves the third angle readable at 0.6 rad while its
torque falls to zero. Mask inactive axes in telemetry and check both connected
bodies before counting available drive power.

### `orchard_caster.cpp`

**DoubleAxisHingeJoint, ConstraintDesc, updateConstraint, replaceConstraint**

Doubling an orchard cart's caster stiffness halves static sag to 25 mm, then a
wider mount puts the tread 30 mm outside the rut.

Changing suspensionForce calls updateConstraint once, while shifting anchorPoint
by 70 mm calls replaceConstraint instead. Handle both callbacks and recompute the
tread clearance after a mounting change.

### `torsion_balance.cpp`

**RigidBody.inertia, centerOfMass, Cone, MassProperties, rebuildBody**

A torsion balance changes period from 12.5664 s with a measured tensor to 8.50747
s with a cone model and 6.28319 s after centring.

Writing an identity tensor selects the density model and sends an axial inertia of
0.024 kg m² to the backend. Inspect the rebuilt MassProperties and apply the
parallel-axis correction separately for an offset wire.

### `keg_sleeve.cpp`

**CollidableOffset, CollidableShape, CollisionSpace.useGeometry, setBodyShape**

A keg washer's sleeve shows 21.4214 mm of interference with box bounds and 20 mm
of clearance with the cylindrical surface.

The bounds box puts a corner outside the sleeve, falsely rejecting a round keg.
Enable useGeometry for the fit check and inspect ShapeDesc.collides when disabling
the bay, since the body remains enrolled.

### `wave_piston.cpp`

**PositionInterpolator, ROUTE, setKinematicTarget, PhysicsOptions.maxSubsteps**

A wave tank piston displaces 400 L/s on its first stroke and 800 L/s on the
delayed stroke.

A 500 ms host delay gives the piston only 75 ms to reach its target because
stepping stops after three substeps. Use the duration passed to setKinematicTarget
for speed calculations and sample flow before the velocity reset.

### `archival_foam.cpp`

**CollisionCollection, ContactSoftness, SolverSettings, setContactSoftness**

A display pad's recorded settings predict 11 mm of compression at 10 N and a
support limit of 15 N per contact.

Clearing appliedParameters restores the collection's stiffness and raises the
predicted support limit to 60 N even with both pad softness fields still present.
Select CONSTANT_FORCE and ERROR_REDUCTION together and check maxCorrectionSpeed
against the expected load.

## Shader parameters and materials

### `contact_plating.cpp`

**PhysicalMaterial, TextureRef, occlusionStrength**

Four connector patches yield a modeled red return of 36% head-on and 37.2188% at
60 degrees, with two worn patches.

Reusing a packed image for occlusion and metallic roughness produces two texture
records pointing to one node. Share the pixel upload and read occlusion from red,
roughness from green and metal fraction from blue.

### `moth_wing_mask.cpp`

**Appearance.alphaCutoff, UnlitMaterial, alphaTexture, blended**

Raising the cutoff from 50% to 51% breaks a moth wing stripe and reduces its
longest run from 8 mm to 4 mm.

An alpha-bearing mask reports blended as false even when a texel falls exactly on
the cutoff. Multiply texel alpha by material opacity and keep equality when
measuring the connected stripe.

### `teleprompter_glare.cpp`

**TwoSidedMaterial, backMaterial, toRGBA**

A teleprompter model halves the camera light highlight at 32.7651 degrees of front
tilt and 16.7437 degrees of rear tilt.

Enabling separateBackColor puts the rear finish in a second descriptor, and toRGBA
alone leaves out emission and gloss. Select the viewed face first and subtract its
ambient and emissive floor before measuring highlight width.

### `algae_drum.cpp`

**EnvironmentLight, irradianceCoefficients, irradianceDirection, evalIrradiance**

A rotated blue lamp delivers 100.531 W to a simulated culture drum, with four of
twelve sectors above 24 W/m².

Removing the last float from a 27-value calibration leaves no coefficient result
when the diffuse cubemap is absent. Check the complete coefficient count and
transform each world normal into the light frame before evaluating exposure.

### `picket_aliasing.cpp`

**TextureProperties, extSampler, minificationFilter**

A mirrored picket pattern shows 12.5% and 62.5% gaps near opposite seams,
averaging 50% at the coarsest mip level.

Setting MIRRORED_REPEAT overrides repeatS set to false, and the resulting true
flag alone loses the reflection. Read the extended boundary mode and mirror
negative coordinates before interpolating between mip levels.

### `vortex_tank.cpp`

**FloatVertexAttribute, ComposedShader, ShaderFieldBinding.elements**

A calibrated mixing tank display yields 8 m²/s of circulation and 0 m²/s of net
outward flux.

The two calibration rows arrive as separate elements of an MFVec2f binding while
the sensor attribute arrives as interleaved floats. Read the uniform rows from
elements and use the emitted triangle indices with a two-float stride.

### `hob_thermogram.cpp`

**PhysicalMaterial, MultiTextureCoordinate, MultiTextureTransform, TextureRef.channel**

Aligning a quarter-turned thermal scan with four cooktop labels locates the
hottest ring at number 2 and 211 °C.

Reversing the order of named transforms relative to two coordinate sets produces
four baked UV channels. Index each texture by its reported channel and skip any
second application of the rotation.

### `balloon_haze.cpp`

**LocalFog, snapshotLocalFogs, fogOfItem, fogInterpolant**

Three festival balloons show red minus blue contrasts of 0, 80 and −80 percentage
points, with two recoverable colors.

A disabled inner fog inherits the outer blue haze while an enabled fog of zero
range clears it. Resolve the fog per placement and skip color inversion at zero
transmission.

### `snell_window.cpp`

**TextureCoordinateGenerator, SPHERE_REFLECT_LOCAL, applyTextureTransform**

A pond camera 60 cm below the surface sees a sky window of radius 68.0336 cm, with
one of three rays internally reflected.

The centimetre scene yields an eye depth of 0.6 m while the first generator
parameter stays at 1.33333. Use the first value as a dimensionless ratio and test
for total internal reflection before mapping the ray to a texel.

### `drought_overlay.cpp`

**MultiTexture, multiSource, multiFunction, set_alpha**

A moisture survey flags 3 ha of dry farmland, rising to 6 ha when the overlay
switches to the seasonal baseline.

Authoring only the first stage controls leaves the second stage at MODULATE with
empty source and function. Apply COMPLEMENT once after the weighted moisture
blend, then multiply by the road mask even when survey weight falls to zero.

## Terrain and environmental effects

### `bust_catalogue.cpp`

**EnvironmentLight, irradianceCoefficients, irradianceDirection, projectedLightRevisions**

A studio meter on opposite sides of a plaster portrait measures a difference of 2
stops in green exposure.

Dropping one trailing zero leaves 26 coefficients and the field write succeeds,
but the light loses its diffuse term. Require nine complete RGB triples and
invalidate cached exposure when the environment light binding changes.

### `caldera_uplift.cpp`

**GeoPositionInterpolator, GeoOrigin, GeoViewpoint, value_changed**

A benchmark camera resolves four hourly steps of 31.25 mm for a total rise of 125
mm.

At an Earth radius of 6,378,137 m the unshifted float positions report zero uplift
for the whole run. Share a nearby GeoOrigin between the interpolator and camera
before routing positions into a Transform.

### `cleanroom_wipe.cpp`

**Background, hasPanorama, TextureResolver, orientation**

A fluorescent survey of a cubic cleanroom finds 3 m² to wipe after excluding 4 m²
of floor.

The panorama reports content with the ceiling image still pending, yielding a
provisional 1 m². Require six ready faces and rotate their normals into world
space before excluding the floor.

### `compost_bays.cpp`

**GeoLOD, rootUrl, child4Url, inlineResolver, localBounds**

A compost yard contains 48 m³ at both map scales, with 12 m³ above a 4 m storage
limit in the detailed survey.

The overview replaces four depths with a 3 m mean and hides the entire excess.
Apply the height limit separately to each detailed bay after converting the
centimetre survey to world bounds.

### `equatorial_albedo.cpp`

**GeoElevationGrid, Normal, TextureCoordinate, DirectionalLight**

A globe display predicts red responses of 25, 12.5 and 5 percent at longitudes of
0, 60 and 120 degrees east.

Three identical vertical normals point in different directions after projection
and the last sample receives only ambient light. Use the extracted cell normals
for incidence and apply the cloud mask only to direct light.

### `photodiode_raster.cpp`

**PointLight, attenuation, lightFalloff**

A synthetic photodiode collects 85.6 nC along the long axis of a scaled lamp and
45.6 nC along the short axis.

At 4 m horizontal offset the X scan still receives 64 percent strength while the Z
scan has gone dark. Pass world positions to lightFalloff so it applies the lamp
transform before testing the radius.

### `pool_lane_reader.cpp`

**LocalFog, fogOfItem, fogInterpolant, UnlitMaterial**

A pool camera distinguishes both lane markers at 5 m through a clear port and only
one in coloured spray.

Disabling the inner LocalFog exposes the outer spray and leaves the blue marker
with equal red and blue readings. Keep the inner fog enabled with zero range to
preserve a clear port.

### `reef_narrator.cpp`

**GeoProximitySensor, geoCenter, geoCoord_changed**

A virtual dive moves its surface narration cue up 12 m from a reef shelf to the
survey datum.

Setting center to three zeroes leaves a nonzero legacy geoCenter in control and
the cue plays underwater. Clear geoCenter when relocating the cue to the
geographic origin and check the reported height.

### `slate_roof.cpp`

**ElevationGrid, colorPerVertex, normalPerVertex, latticeIndex**

A slate contractor orders six bundles to repair 20 m² on the west slope and 10 m²
on the east slope.

The ridge station at lattice index 1 carries both damage colours, one for each
adjacent cell. Keep separate triangle corners when matching colours to slopes and
use the face normal to convert plan area to surface area.

### `tram_billboard.cpp`

**VisibilitySensor, setSurface, pick**

A passing tram reduces five seconds of poster exposure to the equivalent of 3 s
with all four panels visible.

The flat sensor stays active even when the tram covers every panel. Test the first
hit along each sightline before crediting exposure time.

## Articulated movement and ergonomics

### `tactile_glove.cpp`

**HAnimSite, HAnimJoint, skinStream, skinFrame**

A reader measures glove pad gaps of 15, 9 and 3 mm during a 12 mm flex and skips
one spare channel.

The first face corner references source 2, and the middle pad moves only 6 mm
under its half weight. Use meshVertexIndex to address posedPositions in source
order, skip negative indices and apply the item world transform.

### `visor_glint.cpp`

**HAnimHumanoid, CoordinateDouble, Normal, deformedMesh**

A mirrored visor facet sends a glint 400 mm off centre on a screen 300 mm away
after a twofold horizontal stretch.

The flat placeholder normal points down the optical axis, but skinBindingNormals
supplies a diagonal that sends the resting ray parallel to the screen. Read the
posed corner normals from deformedMesh for reflection and check for near-parallel
rays before dividing.

### `lip_closure.cpp`

**HAnimDisplacer, HAnimJoint, HAnimHumanoid, skinFrame**

A talking head seals its lips at a corrective weight of 0.75 and overlaps by 2 mm
at full weight.

The same 4 mm offset contributes 6 mm on the humanoid and 8 mm on the joint
because only the first goes through the half-weight blend. Keep the two offset
arrays separate and refresh them on updatedSkinPose even when geometry stays
unchanged.

### `stereo_mannequin.cpp`

**HAnimHumanoid, HAnimSite, Viewpoint, worldTransformAny**

A rotated stereo rig with 64 mm between its cameras converges on a target 2 m
ahead.

Writing a Viewpoint directly to the humanoid viewpoints list in X3D 4.0 returns
Filtered and preserves the two existing references. Insert each camera under an
HAnimSite and register the mount in viewpoints.

### `rope_skipping.cpp`

**HAnimMotion, channelsEnabled, cycleTime, elapsedTime**

A trimmed skipping capture yields 120 hops per minute and a 90 mm mid-jump
clearance over the rope.

Jumping from 0.5 to 2.8125 s reports the latest cycle start at 2.5 s and elapsed
motion of 2.75 s. Use the frame duration and inclusive loop bounds to count
skipped hops and retain the masked drift column when packing each frame.

### `semaphore_blade.cpp`

**HAnimPose, set_fraction, HAnimHumanoid, HAnimJoint**

A model semaphore rises from 180 to 280 mm and returns to a tip height of 250.711
mm at half lever travel.

A full lever command returns Ok while the disabled pose leaves the blade
horizontal. Enable the pose and tick before sending the command again, then
measure fractional travel from the initial pose.

### `dial_stops.cpp`

**solveJointChainIK, HAnimJoint, limitOrientation**

A meter simulation clips test currents of -120 and 180 mA to indicated readings of
-60 and 90 mA.

The solver exceeds the 20 degree rating encoded in minAngle and maxAngle because
the mechanical limits come from llimit and ulimit. Map the bearing axis with
limitOrientation and test the returned angle separately against the dial rating.

### `shop_mannequin.cpp`

**humanoidMassProperties, HAnimSegment, HAnimHumanoid**

Adding a 2 kg counterweight to the display inventory shifts the calculated centre
of mass from 20 mm outside the base to 50 mm inside.

A counterweight present under the root joint contributes no mass until its
reference enters the segments list. Reconcile that list against the assembly and
exclude zero-mass trim when checking the reported segment count. The three display
fittings use custom segment names and the HAnim validator flags each as
non-standard.

### `seal_press.cpp`

**HAnimSite, HAnimDisplacer, updatedGeometry, pick**

A silicone seal pad compresses by 6 mm while the ray gauge continues to report its
original surface height.

Changing the site displacer rebuilds the rendered triangle, yet pick still
intersects the undisplaced pad. For accurate contact depths, transform the updated
mesh to world space and test the probe against those triangles.

### `wing_crate.cpp`

**HAnimHumanoid, jointBindingRotations, jointBindingScales, skinFrame**

A folding ornithopter fits a 500 mm cradle with 100 mm to spare, then opens to a
span of 1600 mm.

The wing occupies the first binding slot despite being a child of the body, and
the posed positions exclude the outer twofold horizontal scale. Match calibration
arrays to the joints list and transform the posed points into cradle coordinates
before measuring.

## Procedural surfaces and tolerances

### `cider_headspace.cpp`

**ArcClose2D, closureType, buildLocalMesh**

A 1.2 m cider vat has 85.6194 L of air above the liquid, 378.302 mL more than the
mesh predicts.

Even with radialSlices at 360, a CHORD sweep of 0.04 radians emits no triangles
and loses 1.60 mL. Compute tiny volumes from the circular segment formula using
the authored angles and radius.

### `louver_twist.cpp`

**Extrusion, orientation, spine, creaseAngle**

A twisted ventilation blade fouls its housing by 0.317425 mm at a station 76 mm
along the shaft.

Sampling only the start, midpoint and end leaves an apparent 0.40 mm gap. Add a
station where the angle equals the arctangent of half the thickness divided by
half the width.

### `foil_heater.cpp`

**IndexedQuadSet, Normal, Tangent, FloatVertexAttribute**

A folded heater draws 12 W at 12 V with the second wing across the grain and 18 W
with both wings aligned.

Omitting the second face tangent drops the entire tangent stream. Check
hasTangents before computing directional resistance and supply one grain vector
per quad when normalPerVertex is false.

### `mist_runway.cpp`

**IndexedTriangleStripSet, FogCoordinate, Color, TextureCoordinate**

A simulated runway retains 37.5 m of white markings and 25 m of red above a 25%
contrast threshold.

Sharing centerline vertices mixes the two colors even with colorPerVertex set to
false. Duplicate the centerline for the second strip and assign fog depth and
color by source vertex.

### `spectrum_slit.cpp`

**NurbsTrimmedSurface, NurbsTextureCoordinate, Contour2D, weight**

A spectrograph mask exposes 45.7143 mm of detector and admits wavelengths from 550
to 670 nm.

Trimming from 1 to 3 on a four-unit knot span yields texture coordinates from 0.5
to 0.9 because the calibration net has its own weights. Read the emitted texture
coordinates for wavelength and positions for detector width.

### `yoyo_rims.cpp`

**NurbsSwungSurface, NurbsCurve2D, tessellation**

Integrating the two turned rims of a yo-yo at 3000 rpm gives 4.59142 J of spin
energy.

Eight angular segments yield only 3.73316 J because the polygon misses material
near the outer radius. Use 128 trajectory segments to meet a 0.1% tolerance
against the annulus formula here.

### `miniature_tracks.cpp`

**NurbsSweptSurface, NurbsCurve, MeshData.texcoords**

A quarter turn of 16.5 mm gauge model railway requires 25.8267 mm more outer rail
than inner rail at 256 spans.

Four spans give a stagger of 19.568 mm because the end sections follow the first
and last chords. Identify the rails by constant transverse texture coordinate and
refine the path until the difference approaches gauge times bend angle.

### `otter_corridor.cpp`

**NurbsPositionInterpolator, NurbsOrientationInterpolator, worldOf**

A weighted otter track crosses survey lines at 3 and 9 m with 16 s between
crossings and headings of opposite sign.

The 3 m crossing comes 5 s into a 35 s fit even though it spans a quarter of the
eastward range. Bracket each crossing in the monotone coordinate and bisect the
parameter, rejecting lines beyond the endpoints.

### `taco_truck.cpp`

**IndexedFaceSet, normalIndex, colorIndex, set_texCoordIndex**

A truck wrap proof finds 1 m² of mirrored order lettering and removes it without
changing the 2 m² menu.

Clockwise geometry makes both panels report negative signed area against their
normals. Compare each triangle with its texture winding and update only the corner
indices on the reversed panel.

### `castle_turret.cpp`

**Cylinder, Cone, MeshBuildOptions.radialSlices, pick**

A castle projection survey reduces the wall offset from 76.1204 mm to 0.301178 mm
by increasing the preview from 8 to 128 slices.

At a facet midpoint the analytic pick still hits the full radius while the preview
falls inside it. Compare the mesh projection against that radius and set
radialSlices from the permitted error.

## Particles and volume inspection

### `cloud_ceilometer.cpp`

**ProjectionVolumeStyle.intensityThreshold, PixelTexture3D, traceVolume**

A ceilometer uses the range bin in alpha to locate the first strong returns at 100
m and 200 m and rejects one weak profile.

With a threshold of 0.5 the weak profile still produces a maximum of 112 out of
255 and a valid range bin. Check the returned intensity against the threshold
before accepting a cloud height.

### `estuary_isohalines.cpp`

**IsoSurfaceVolumeData.gradients, contourStepSize, surfaceTolerance, isoValues**

Two synthetic transects show four sharp salt fronts spanning 4 to 28 g/kg on one
side of the estuary and none on the diffuse side.

Adding a second surface value disables automatic contour spacing and cuts the
sharp transect opacity from 0.974365 to 0.765625. Supply one base value for a
regular series and check isoValues before tracing.

### `snow_mosaic.cpp`

**OpacityMapVolumeStyle.transferFunction, PixelTexture3D, prepareVolume**

A three-channel classification of satellite tiles measures 2700 m² of snow among
5400 m² of clear ground.

Sampling the boundary between cloud and snow mixes binary flags and returns an
opacity of 0.5. Trace through tile centres before counting categories for an area
report.

### `plywood_moisture.cpp`

**SegmentedVolumeData.renderStyle, ProjectionVolumeStyle, segmentIdentifiers**

Excluding the sealed skins gives mean core moisture of 8%, 12% and 15%, leaving 2
mm of panel width over the 13% target.

Pairing eight scan slices with four label slices assigns every reading to segment
zero. When that segment is hidden even the wettest strip goes transparent. Match
all three grid dimensions before accepting the projection.

### `anaglyph_fusion.cpp`

**BlendedVolumeStyle.weightTransferFunction1, weightTransferFunction2, ShadedVolumeStyle.material**

A red and cyan registration strip preserves full opacity for isolated marks while
mixing the overlap at 40% red and 60% cyan.

Constant half weights tint a left-only mark with cyan and halve its opacity even
with zero coverage in the right eye. Use two tables indexed by the pair of
coverage values to zero the missing eye's contribution.

### `tube_gate.cpp`

**ParticleSystem.geometry, particleMesh, X3DExecutionContext.pick**

A virtual optical reader detects four mail carriers occupying 400 mm of a
one-metre tube with 600 mm of open space.

The placement mesh contains one prototype and particleSize does not resize its
geometry. Use particleMesh for the live copies and cast rays against the running
context to measure gaps.

### `latency_icons.cpp`

**ParticleSystem.texCoordKey, TextureCoordinate, particleFrame**

Eight in-flight messages yield four one-second delay warnings in X3D 4.1 and six
warnings in 4.0, including two early alerts.

A texture key of 0.5 changes the icon after half the lifetime in 4.1 and after
half a second in 4.0. When porting a fixed two-second lifetime to 4.1 divide the
old key times by two.

### `arcade_glow.cpp`

**ParticleSystem.colorKey, ExplosionEmitter, ColorRGBA, Appearance, particleMesh**

A one-second arcade cue fades 64 sprites through yellow and integrates to 32
full-strength spark seconds.

A default Material leaves 64 colours in the particle frame while stripping them
from the sprite mesh. Clear the appearance's material before expanding the mesh to
preserve the colour and alpha ramps.

### `scrap_separator.cpp`

**PolylineEmitter, ConeEmitter, WindPhysicsModel.enabled, postEvent**

A quarter-second air pulse sends 16 foil samples past 20 cm while heavier discs
coast at 0.064615 m/s.

Disabling the shared fan stops acceleration but the foil still moves at 0.64615
m/s. Close both emitters before the pulse and include the unpowered travel when
sizing the collector.

### `shuttle_photometer.cpp`

**BoundedPhysicsModel, PointEmitter.on, volumeTexCoord, sampleVolume**

A photometer moving along a 4 m rail integrates 160 lux seconds on each leg of a
reflected round trip.

After switching the emitter off the live probe still reaches the end stop and
samples the same cells in reverse. Separate passes by velocity sign and wait for
the frame to empty before ending acquisition.

## Render updates and cache lifetime

### `irrigation_bladder.cpp`

**zeroScaleItems, Transform, sceneWorldBounds, ReplacementReason**

Previews a 1500 L cuboid water bladder and measures 375 L at quarter fill with the
reserve folded.

A zero height removes the bladder from the live bounds, and restoring height
produces a ZeroScale replacement. Pass only the supply transform to zeroScaleItems
for capacity planning and process the replacement when filling starts.

### `campsite_pitch.cpp`

**boundingBoxDisplays, Aabb, sceneWorldBounds, Group**

Checks a 5 m wide campsite reservation against the deployed van and awning, which
fit a 25 m² rectangle.

Hiding the awning reduces sceneWorldBounds to 2 m of width while the computed
group box still spans 5 m. Transform each displayed box into world space before
comparing the reserved footprint with the deployed geometry.

### `pressroom_baffles.cpp`

**AcousticProperties, materialDepsOf, updatedMaterial**

Balances 8 mW incident on two liners into 4 mW absorbed, 2 mW scattered, 1 mW
transmitted and 1 mW reflected specularly.

Disabling the shared liner updates two materials while all three panels retain
their geometry and acoustic records. Check the enabled flag on every affected
placement before summing acoustic power.

### `otter_collars.cpp`

**ReceiverPdu, disPduVisuals, readField**

Finds the strongest displayed receiver for one tag and traces the fallback from
−53 dBm to −72 dBm at a station 60 m upstream.

Setting whichGeometry to −1 hides the leading station without a mesh removal in
RenderDelta. Query disPduVisuals after the change and filter the entries by
receiver state and transmitter radio ID.

### `squash_replay.cpp`

**SceneExtractor, RenderDelta, ReplacementReason, updatedTransform**

Records a 10 m rebound path at 20 m/s while a slower display measures a 6 m chord.

Skipping the rebound tick triggers a MissedTick replacement that recovers the
final position but loses the turn. Give the recorder its own extractor and consume
each simulation tick before computing distance.

### `ravioli_press.cpp`

**QuadSet, geomDepsOf, MeshRef, GeomId**

Tapers a pasta die and measures both wrappers at 40 cm², saving 8 cm² of dough per
raviolo.

Editing one Coordinate updates both placements and gives them a shared new mesh
while the retained old mesh still measures 24 cm² per face. Key uploads by GeomId
and keep the previous MeshRef for comparisons.

### `onion_skin.cpp`

**Switch, placementOrder, MaterialDesc, UnlitMaterial**

Composites two overlapping animation poses over black and measures 25% red and 50%
blue at the centre pixel.

Turning on the earlier pose gives it a later ID, so sorting by ID reduces blue to
25%. Read placementOrder after additions to preserve the intended order of
coplanar translucent poses.

### `tapestry_exposure.cpp`

**LightFrame, PointLight, DirectionalLight, lightFalloff**

Integrates two four-hour lighting conditions at 50 lx and 25 lx for a modelled
exposure of 300 lx h per tapestry.

Switching off the room light changes the light list without a material edit, and
the two copies of the case have different local light sets. Refresh each
placement’s light indices on lightsChanged and retain the previous LightFrame for
earlier exposure intervals.

### `mudflat_watch.cpp`

**ImageTexture, TextureProperties, TexturePixelResult, refreshPending**

Measures the exposed mudflat shrinking from 1200 m² to 400 m² across two fresh
surveys and excludes a delayed refresh.

At 2 s a pending refresh still presents ready pixels from the prior survey. Check
refreshPending before logging a new sample and read the material again when the
updated surface arrives at 2.5 s.

### `neon_marquee.cpp`

**IndexedLineSet, LineProperties, updatedGeometry, updatedMaterial**

Swaps two neon tube colours and estimates a rise from 170 W to 190 W, adding 120
Wh over a six-hour show.

Changing colorIndex and enabling the wide preview in one tick places the same ID
in both update lists. Process geometry and material updates independently so the
estimated load and preview width both change.

## Earlier collections

The [original ten](index.md#domain-integrations), [domain explorations](explorations.md),
[extreme cases](extremes.md), [SDK integrations 111–160](frontiers.md) and
[node coverage cases](coverage.md) have their own notes. This report includes
all five earlier groups in the measurements.
