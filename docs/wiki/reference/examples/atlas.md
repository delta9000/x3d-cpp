---
title: Full integration report
summary: Measurements from 610 standalone X3D programs, including 200 new experiments selected from gaps in observed scene inputs.
tags: [reference, examples, runtime]
updated: 2026-12-26
related:
  - index.md
  - workflows.md
  - coverage.md
---

# Full integration report

The earlier 410 applications had already produced all 267 generated
node names at the parser boundary. Yet 649 value fields and 339 child
fields in the SDK registry had never appeared there. The new programs
put those settings to work in 200 decisions, from estimating the
aperture of a projector to recovering the timing of a caption.

All 610 programs passed five runs each. The new applications filled **627 of 649
missing value fields** and **222 of 339 missing child fields**. That leaves 22 and
117 respectively. In 1,731 separate save-and-reload comparisons, 1,692 printed
identical results.

Of 39 comparisons with a different result, 27 matched on reload in a fresh
process. In the remaining comparisons 6 differences were confined to source line
numbers, 3 changed the printed result and 3 failed a program check. The new 200
supplied 600 comparisons, with 589 exact matches. The findings below distinguish
application behavior, format limitations and reproduced defects.

Of the 11 new comparisons that failed in the same process,
nine matched in a fresh process. The two remaining failures
are ClassicVRML shader reloads. See A20 and A25 for the controls.
Every new application added a previously unobserved field or link.
The 22 remaining value fields comprise 18 offline protocol fields,
three source-code fields and the prototype name. Of 117 remaining
child fields, 112 are metadata slots.

### Priorities for maintainers

| Priority | Action | Why it matters |
|---|---|---|
| 1 | Give each logical field one source of truth in generated bindings | Writes to 167 fields across 55 concrete types could disappear between interfaces. See A1 and A5. |
| 2 | Check the attributes recovered on GLB import | Missing tangent vectors and fog depths can change analysis while the visible mesh survives. See A7. |
| 3 | Define how selection, activation and media clocks interact with display state | Hidden targets can win clicks and a scheduled pause can disappear. See A2, A6 and A11. |
| 4 | Apply declared units consistently in validation | A valid angle in degrees was rejected and an excessive angle in turns passed. See A24. |
| 5 | Include the first live update in format tests | Scripts can select a different rate and shaders can disappear. See A8 and A20. |

For applications shipping now, verify the field after a write using
the consuming interface, confirm required mesh channels after import,
and test a live edit after reloading a saved document.

## Findings to act on first

### A1. A calibration label can be visible to its author and absent from every export

**Reproduced binding defect.** A calibration tool stores a record on a
font style. Reading the value back through the same base pointer succeeds.
A second reader using the field table sees nothing. That is also the
value that the writers use. Saving or reopening the scene cannot recover
the label. The mismatch already exists before any writer is called.

| Operation on one FontStyle | Base getter | Reflected field | Exported value |
|---|---|---|---|
| Write record A through an X3DNode pointer | A | Empty | Empty |
| Then write record B through the field table | A | B | B |

The `metadata_owners.cpp` control created one instance of each registered
type. It wrote two different pointers, checking both getters after each
write. On 260 types the getters agreed. On the following seven types the
base getter continued to return the first pointer even after the field
setter had stored the second one.

| Concrete type | Additional storage in the generated bindings |
|---|---|
| FontStyle and ScreenFontStyle | X3DFontStyleNode |
| Script | X3DScriptNode |
| ComposedShader | ComposedShader |
| PackagedShader | PackagedShader |
| MetadataSet | MetadataSet |
| ProtoInstance | X3DPrototypeInstance |

The base accessors read and write `X3DNode::_metadata`. Each listed
class or ancestor defines another member with the same name. Compare
`generated_cpp_bindings/x3d/nodes/X3DNode.hpp` with `X3DFontStyleNode.hpp`
and the accessors in `FontStyle.cpp`. The field table uses the latter
member. A generator regression test should write once through each API
and check identity through the other. A generic editor can use the
reflected SFNode setter and `sdk::readField` together, then verify the
label on the recovered owner. Mixing the two access paths is unsafe for
these types.

The second control, `labels.cpp`, used 558 complete scene literals that validated
without messages and had eligible nodes. It added a calibration record to 2,960
nodes across 260 owner types. Each setter started from a separate copy. The record
included a name, reference, batch ID, owner type, empty string and resolution. The
base pointer read back all 2,960 records, but 38 were already invisible through
reflection.

| Setter | Visible through base | Visible through reflection | Missing after XML | Missing after JSON | Missing after ClassicVRML |
|---|---:|---:|---:|---:|---:|
| Base pointer | 2,960 | 2,922 | 38 | 38 | 38 |
| Reflected field | 2,922 | 2,960 | 0 | 0 | 0 |

Each number in the last three columns counts missing labels in completed
conversions. The check compares recovered counts per owner type and file. It
cannot detect two identical labels exchanged between nodes of the same type. We
excluded pre-existing metadata and skipped pending prototypes. The auxiliary label
tests are separate from the application coverage totals.

The separate writer exception list contains `apiary_notes-2.x3d`. See the
standalone scene scan below.

### A2. Hiding an object leaves it in the ordinary pick results

**Selection policy.** The iris example sweeps a beam across a 40 mm
projector stop at 2 mm intervals. The stop is hidden in the drawing.
The extractor supplies no ordinary render item for it. Ten of nineteen
rays still intersect the ring, leaving nine clear samples and an
estimated aperture of 18 mm. This is useful for an optical gauge. It
is a problem if a click is meant to select only what the user can see.

The `visibility.cpp` control puts a second box behind the first.
The view includes both depths. Each scene validates without messages.
The table gives the count of displayed placements, the number of
intersections and the distance to the nearest surface.

| Foreground condition | Displayed | World ray | Centre pixel | Nearest |
|---|---:|---:|---:|---:|
| Both boxes visible | 2 | 2 | 2 | 1.5 m |
| Foreground Shape hidden | 1 | 2 | 2 | 1.5 m |
| CADFace, CADLayer or CADAssembly hidden | 1 | 2 | 2 | 1.5 m |
| Group, Transform or StaticGroup hidden | 1 | 2 | 2 | 1.5 m |
| Selected Switch hidden | 1 | 2 | 2 | 1.5 m |
| PickableGroup hidden | 1 | 2 | 2 | 1.5 m |
| PickableGroup with pickable false | 2 | 2 | 2 | 1.5 m |
| Switch with no child selected | 1 | 1 | 1 | 3.5 m |

The pixel query applies the view's depth range. It can still encounter
hidden geometry inside that range. Likewise the group flag used by
picking sensors did not remove the object from the ordinary query.
For a mutually exclusive model, select the active branch with a Switch.
For an editor that needs invisible probes, retain all intersections and
match their placement paths against the displayed items before choosing
a visible target. An ID shared by multiple placements is insufficient.

### A3. A received timestamp is not proof of a timing header

**Offline broadcast replay.** A beacon arrives 250 ms late near an hour
boundary. The reconstructed time differs from the expected delay by
less than two microseconds. A second frame without the expected RTP
header still advances the node's timestamp. A display that treats this
as a second verified timing observation can report a plausible result
from the wrong clock. Check `isRtpHeaderHeard` on the current frame
before using its timestamp as a remote time.

The radio exhibit has a related distinction between a declaration and
its contents. Two fields describe four parameter bytes and eight bytes
of antenna pattern data. Those lengths alone produce empty vectors in
the captured packet. The example checks the matching metadata record,
its length and byte ranges before splitting the two arrays. A truncated
record is rejected. All transmissions here use local data or in-memory
recording.

### A4. A position needs both an origin and a clock

**Precision limit.** At the equator the survey trolley travels 3 m
east, 4 m south and 125 mm up. The recorded position retains all three
components. Its displayed position keeps the horizontal motion and
reports zero rise. At 6,378,137 m, adjacent single-precision values
are 0.5 m apart. The 125 mm signal has disappeared before the
100 mm sensor correction can be applied. Subtracting the datum in
double precision on the recorded position recovers the 25 mm rise over
5 m. Use a local frame for the display and retain the original samples
for measurements.

**Clock choice.** The monorail starts at 11 m and moves at 8 m/s. Its
record carries a time of 0.125 s, arrives at 0.25 s and is first read
on the 0.5 s polling tick. At 0.75 s the preview reports 15 m. Advancing
from the embedded time gives 16 m, from arrival gives 15 m and from
the first poll would give 13 m. The one-metre discrepancy is exactly
the distance covered during the delivery delay. Preserve the sample
time alongside the preview position when aligning a recording to film.

### A5. The same object can have two independent visibility settings

**Reproduced binding defect.** A model editor can hide a group, inspect
its new value, save the scene and discover that the group still appears.
An assembly editor can attach a face to a part with the same result
in reverse. The face disappears on export. Both happen before any live
updates, on scenes that validate cleanly.

The `handles.cpp` control changes a fresh object through one typed
interface. Each row shows what its getter returned, what the field table
reported, what remained on XML reload and how many placements a new
session displayed from the original document.

| Intent | Interface used | Typed | Field table | XML reload | Displayed |
|---|---|---:|---:|---:|---:|
| Hide Group | X3DBoundedObject | 0 | 1 | 1 | 1 |
| Hide Group | X3DGroupingNode | 0 | 0 | 0 | 0 |
| Add one CADPart face | X3DGroupingNode | 1 | 0 | 0 | 0 |
| Add one CADPart face | CADPart | 1 | 1 | 1 | 1 |

For the Group the numbers are visibility flags. For the CADPart they
are child counts. A write through X3DGroupingNode works in the first
experiment and fails in the second. Picking hidden objects is a separate
behavior. The selection experiment in A2 begins with a hidden field that
the renderer actually sees.

**How widespread is this?** A scan of generated headers identified 176
pairs of concrete type and member name with repeated storage declarations.
We excluded two output-only `isActive` pairs and seven `IS` pairs for which
the factory could not supply an IS node. The remaining 167 pairs exposed
338 getter and setter combinations. Each check used two new objects.
We changed one through the field table and one through a typed setter,
then read both ways. For initialization fields the control uses generated
unchecked setters before building a session. Every default matched and
every same-interface read succeeded.

| Cross-check | Count |
|---|---:|
| Getter and setter agree with the field table in both directions | 167 |
| Changes invisible to the other interface in both directions | 171 |
| Concrete types with at least one disagreement | 55 |
| Disagreements involving visibility or a bounding box | 112 |
| Disagreements involving description or enabled | 39 |

Several types have three or four access paths. The totals count
interfaces, so the seven metadata cases in A1 are already included.
For an Analyser the reflected description follows X3DTimeDependentNode.
For an AudioClip it follows X3DUrlObject. X3DSoundNode can hold a
different description for both.

**Recommendation.** In a generic editor use the concrete field table
and check the result through the same path used by the consuming
subsystem. In the generator, route inherited access to one storage
location per logical field. Add a cross-read regression test before
changing layout, since removing a member can affect binary compatibility.
The archive includes the header scan, generated control and the
`accessors.csv` matrix with both directions for each accessor.

### A6. A preloaded resume time can erase a pause

**Scheduling rule.** On a polishing line, a belt moves at 125 mm/s.
The operator starts the belt at 2 s, pauses at 3 s and resumes at 5 s.
A fault appears in the right channel at 5 s and the run ends at 6 s.
The same timestamps give two different locations.

| When the resume is supplied | Fault position | Total travel |
|---|---:|---:|
| Before starting | 375 mm | 500 mm |
| During the pause, at 4 s | 125 mm | 250 mm |

A pause time earlier than an already specified resume time has no
effect in this sequence. For an application that intends both events,
schedule the resume after the pause has taken effect. Advance the
distance counter from active elapsed time. The popcorn counter tests
another boundary. Its recording backend can still supply a previous
32-sample window while the node is paused or stopped. Checking the
active and paused flags discards two windows and leaves three real
threshold crossings.

A change to the analyser configuration is also distinct from a new
measurement. The fan example reads a 1 kHz peak on an eight-blade
rotor, corresponding to 7,500 rpm. Doubling the FFT size from 32 to 64
through a setter leaves the stored bin count at 16. Wait for a new
backend reading or use the dimensions of the actual returned array
before allocating columns for a display. The host computes this
spectrum from synthetic samples.

### A7. An intact mesh can still change a visibility decision

**GLB transfer limit.** Four indicator lamps occupy four texture
quadrants. In the panel model a lamp is readable when its red component
multiplied by one minus its fog depth is at least 0.5. A lamp with red
1 and fog depth 0.75 falls below the limit. Model this as three
independent checks on texture coordinates, color and depth.

The imported mesh still has coordinates and colors. Its fog depth
array is empty. Treating the missing channel as clear air makes the
upper-right lamp readable. The bit mask changes from 5 to 13, or two
readable indicators to three. This is an application test of a
contrast rule, independent of how any physical screen renders.

When this channel carries measurement data, retain the X3D source
or transfer the depths with an explicit vertex correspondence. A
receiver that requires the channel should report an unknown result
when it is absent. Reordering vertices during triangulation can also
invalidate a side table indexed by the old array position.

In the dune survey, an unlit material carries a normal texture used
to classify 300 m² as steep terrain. Its GLB export reports one
unmapped texture slot. The normal texture is available in the original
X3D extraction. Check the writer report before using the GLB in the
same analysis.

The additional `mesh_handoff.cpp` control surveyed 44 independently
validated scene literals that produced a GLB mesh. They contained an
explicit texture coordinate, tangent, fog coordinate, custom vertex
attribute or normal texture. It records whether a channel exists anywhere
in the original scene and whether any instance is present after reimport.

| Channel | Present before | Still present after GLB | Absent on return |
|---|---:|---:|---:|
| Color | 12 | 12 | 0 |
| Normal | 40 | 37 | 3 |
| UV | 37 | 37 | 0 |
| Tangent | 7 | 0 | 7 |
| Fog depth | 13 | 0 | 13 |
| Vertex attributes | 17 | 0 | 17 |
| UVW | 4 | 0 | 4 |
| Texture weight | 2 | 0 | 2 |
| Normal texture | 3 | 2 | 1 |

Tangent vectors illustrate why a follow-up check matters. In 7
of these files the GLB JSON still references a TANGENT accessor.
Together these accessors describe 66 four-component float vectors.
Each accessor count matches its position count. The meshes recovered
by the SDK did not expose those authored tangents. The evidence
places this loss after writing the GLB. A receiver using its own
importer may get a different result. For orientation-sensitive data
check both the tangent and its fourth component, the sign that fixes
the direction of the perpendicular axis.

The survey checks channel presence across 44 files. A remaining channel could be synthesized or attached to a
different mesh. The survey checks the accessor declarations, without
verifying the numeric payload. All imported documents validated without messages. Scenes that exported no mesh are excluded. The archive
contains the actual JSON chunks in `mesh_handoff.log` and the per-file
measurements in `mesh_handoff.csv` and `tangents.csv`.

### A8. A format change can change which rate applies to the next transaction

**Reproduced script behavior.** A return machine takes seven bottles
at five cents. It then receives a new rate program through `set_url`
and four more bottles at ten cents. Reading the receipt immediately
after the rate change gives the same 35 cents in every test. The
difference appears after the next customer.

The `js_convert.cpp` control uses the same source bytes, engine, event
sequence and pending rate programs in all six runs. The original rate
is in CDATA. Only the encoding path before starting QuickJS changes.
All six documents validate without a message.

| Path before starting | Script body bytes | URL entries | After first customer | New credit shown |
|---|---:|---:|---:|---:|
| Original XML | 165 | 0 | 35 cents | None |
| XML save and reopen | 165 | 0 | 35 cents | None |
| JSON save and reopen | 165 | 0 | 35 cents | None |
| ClassicVRML save and reopen | 0 | 1 | 35 cents | 40 cents |
| ClassicVRML then XML | 0 | 1 | 35 cents | 40 cents |
| XML then ClassicVRML | 0 | 1 | 35 cents | 40 cents |

ClassicVRML carries the program in the URL list. Replacing that list
now replaces the running logic. The separate CDATA body takes priority
when it is present. Reopening in XML after the ClassicVRML step keeps
the URL representation. A test that compares only initial behavior
will miss the difference. For a live update contract, keep code in
one replaceable location and verify a transaction after the update.
This extends earlier finding 6 with a format control. It is separate
from the application comparison totals.

### A9. Two clocks can start together and still drift apart

**Recorded playback parameters.** A cue strike should be visible and
audible half a second into a billiards clip. Setting the playback speed
to 0.5 and pitch to 2 puts the picture at source time 0.25 s after half
a second of wall time. The recording backend receives a sound rate of
1. The click at sample 4,000 of an 8 kHz trace has already arrived.
The picture needs another 500 ms to reach the strike. A live pitch write
during playback returns `Filtered`. Set the pitch before starting,
then compare the picture time and track rate against the intended
alignment. The timing is a prediction from the recorded commands.

**Refresh behavior.** In a signing lesson, frame 4 can be requested
again during a pause even though the data behind it has changed. Add
`refreshGeneration` to the cache key. In the spelling contest the
secondary prompt becomes the first choice on refresh after the master
fails. In the inkjet calibration test even a valid URL receives no
request while an inline buffer is available. A cache keyed only by
the first authored URL and sample number cannot distinguish these
three events.

### A10. A missing mapping name triples the cut area

**Accepted write with a fallback.** The marquetry application lays a
400 cm² triangular inlay across a boundary between dark and light wood.
Two coordinate sets describe opposite layouts. With the named flipped
set, only one corner lies on the dark side. The dark portion is a
similar triangle with half the side lengths, or 100 cm².

A write of the nonexistent mapping name `missing` returns success
and produces one material update. The selected channel reverts to
the first set. Now two corners are on the dark side, so the dark
portion is the complement, 300 cm². Verify the mapping name against
the available coordinate sets and inspect the resolved channel
before releasing a cutting job.

Other examples distinguish the geometry from the sampling rule.
A freezer curtain at transformed depth 1 returns 5.5 °C because half
the interpolation weight is on the border. The silver assay reads
projected texture depths. Dividing by the homogeneous weight a second
time would shift the sampling point. Inspect the extracted coordinates,
wrap mode and sampling weights together.

### A11. A hidden link can still deliver a click

**Activation policy.** A barbershop sign is hidden while the shop is
closed. Its Anchor has loading disabled. A simulated click still reaches
the activation handler. A reader may reasonably use a hidden region as
a hotspot, but a kiosk that uses the visible sign as an on-off switch
will accept a click that the operator did not expect.

The `anchor.cpp` control varied four Boolean conditions independently
on 16 fresh documents. Each tap was a press and release on a box.
With the branch selected and Anchor interaction enabled the result was
as follows.

| Visible | Load | Displayed items | Activations | Additional callbacks over 10 s |
|---|---|---:|---:|---:|
| No | No | 0 | 1 | 0 |
| No | Yes | 0 | 1 | 0 |
| Yes | No | 1 | 1 | 0 |
| Yes | Yes | 1 | 1 | 0 |

All twelve remaining combinations produced zero activations.
The displayed box required selection and visibility. None of the
documents had validation messages. The refresh interval was 2 s
with a 6 s limit. The test counts callbacks, with no actual URL fetch.
Check the intended interaction policy in the handler, deselect the
branch or disable Anchor interaction for the session.

**Changes during a tick.** The vinyl plotter measures a 12 mm waste
strip. After the layer is reclassified as liner, the line sensor
remains active on the tick that delivers the event and clears on the
following tick. When changing a selection filter, wait for an updated
sensor reading before accepting the next action.

### A12. A dry station and an unmeasured station both read zero

**Missing data policy.** A snow survey has six stations but only five
readings. One reading is zero. The mesh contains another zero in the
missing position. Treating both as observed bare ground would give an
unwarranted degree of certainty. The application maps mesh corners
back to stations using `latticeIndex`, checks them against the original
count and reports one dry station, one unmeasured station and at least
23 m³ of water.

The `short_channels.cpp` experiment used one triangle throughout.
For each channel we tried three values, two values and one value.
None of the 18 documents produced a validation message. The table shows
what happened with two supplied values. The first four rows inspect a
single component, with 0.25 and 0.5 supplied at the first two corners.

| Channel | Result for the missing third corner |
|---|---|
| One-component FloatVertexAttribute | 0 |
| Color red component | 1 |
| FogCoordinate depth | 0.5 |
| TextureCoordinate first component | 0 |
| Tangent | The entire array was empty |

Use a separate presence indicator when a measured zero matters.
Check completeness in source order. Triangulation can duplicate a
station when a corner belongs to two faces. In the polymer web case,
six inspection sites produce twelve corners. Counting mesh corners
directly would report the same pinhole more than once.

### A13. Automatic framing depends on session options

**Camera setup.** A stone inscription needs sampling at 5 mm per
pixel or better. The camera has a 60-degree vertical field and the
plate is 1,000 pixels wide. Both sessions load the same GeoViewpoint
with `viewAll` enabled, set the same surface and advance to time zero.
With navigation off, a 96 m distance to the top face gives 110.851 mm
per pixel. With navigation on, the fitted camera is 4 m from the face,
giving 4.619 mm per pixel. The pass or fail result changes by switching
a session option.

Use the extracted camera, transformed target point and actual surface
dimensions in resolution checks. For an orthographic sunshade survey,
fitting a 3 by 4 m object expands the field to its 5 m diagonal, so
two samples per 8 mm pitch require 1,250 pixels. A multi-pane display
also needs the viewport origin and size. The wheel gauge resolves
a 0.8 mm rim excursion as a 40-pixel offset in its own pane.

### A14. A physics collection can conceal the state of its members

**Incomplete display bounds.** A trophy mould and its metal insert
both ask for their bounding boxes to be displayed. The extractor
returns only the collection box. Turning that display off leaves no
boxes even though the insert still requests its own. Reading the
insert directly gives a 24 mL displacement in a 100 mL mould. The
offset also leaves only 3 mm of resin on one side, short of the
required 4 mm. A display overlay alone would miss both facts.

**Independent state.** In the stage illusion, enabling the collection
still leaves the paper moon without an active body state. Enabling
the moon suspends it with zero gravity factor. After the gravity
cue, the small test backend gives a fall of 0.5625 m in 375 ms.
In the rain chain, disabling the middle cup leaves the lower cup
enabled but disconnected. Starting at the hook and following connected
enabled bodies gives a supported load of 3.4335 N, compared with
11.772 N for the intact filled chain.

For inventory, read member fields. For reaction forces, also follow
the physical connections. The rain chain and simulator stop examples
make calculations in the application. The paper moon uses a small
purpose-built backend. These measurements do not evaluate a full
rigid body solver.

### A15. A contact record is not a new event or a resolved constraint

**Retained record.** Disabling the library coin sensor clears
`isActive` while a contact remains in its list. Counting list entries
every tick would credit the same deposit more than once. Counting
transitions to active gives two closures and ten cents. When several
independent objects can arrive together, also retain their identities.

**Resolved parameters.** A magnetic eraser requests slip on one axis.
The contact record contains both coefficients, including 0.0005 on the
second axis. Resolving the constraint gives zero there. At 1.25 N, the
host predicts 15 mm/min on the first axis. It rejects a 1.51 N load
above its 1.5 N friction limit. The key-stop case shows that even with
identical stored values, changing the step from 10 to 5 ms doubles
the equivalent stiffness and changes the predicted overshoot from
critical damping to 4.32139%.

**Geometry choice.** A box proxy for a model moon leaves room for
5.4 L in a snow globe. Enabling geometry and rebuilding the shape
returns a sphere, giving 5.8764 L. The proxy understates the fill by
476.401 mL. The shape selected for collision detection can be a poor
input to a volume calculation.

### A16. A repeating sampler can charge the wrong day

**Texture state.** The charging example stores two half-day tariffs
in a 3D texture. All three repeat flags on the texture are false.
The attached TextureProperties clamp the first two axes and specify
`REPEAT` on the time axis. The extracted reference follows those
properties. Sampling at 24 hours returns the first tariff of 15 cents.
Sampling at minus one hour returns 35 cents.

The bill covers 2 kWh just before noon, 1 kWh at noon and 3 kWh at
midnight. The effective rule gives 110 cents. Clamping the last sample
to the afternoon rate would give 170 cents. Read the effective flags
after extraction and use nearest filtering for tariffs with abrupt
changes. The bead puzzle has a different boundary policy. There the
border itself is solid, even though the first cell is open.

**Direction lost in a display.** The magnetic stripe has two rising
edges and one falling edge. All three show as opaque with boundary
enhancement. The equation uses the gradient magnitude. Sampling the
normal texture separately recovers the polarity of each edge and a
5 µs high interval followed by 7.5 µs low, giving a 40% duty cycle.
The final high interval is incomplete. Repeating the image to close
that interval would invent a measurement.

### A17. Use the render target to size an offscreen buffer

**Two descriptions of one texture.** The postcard kiosk sets the
individual width and height to 320 and 180. It also supplies a
`dimensions` triple. The material reference continues to report
320 by 180 for both passes. Matching the node to the descriptor from
`renderedTextures()` gives the effective target instead.

| Dimensions | Effective target | Bytes per aligned row | Total bytes |
|---|---|---:|---:|
| 257, 128, 1 | 257 × 128 grayscale | 320 | 40,960 |
| 128, 128, 4 | 320 × 180 RGB | 960 | 172,800 |

The second triple is the exact default. Under the rule implemented in
`runtime/extract/SceneExtractorQueries.cpp` it restores the three
individual settings. The host rounds each row to 64 bytes. Reusing
the first allocation after the reset would leave a shortfall of
131,840 bytes. Recalculate from the current descriptor when a node
changes, even if the material's dimensions look unchanged.

The finish camera adds a timing requirement. A one-frame request
survives two disabled ticks, fires when enabled at 10 ms and returns
to NONE on the next tick. Use the descriptor's render flag to decide
when to capture. These are command and buffer calculations. A physical
printer or GPU was unnecessary.

### A18. The right value may live outside the generated fields

**Precision at the shader boundary.** A pair of beams 6 m apart
records the timestamps 1,700,000,000 and 1,700,000,000.25 seconds.
The dynamic MFTime field retains the quarter-second interval. Both
values map to the same single-precision number in the extracted shader
array, which would make the speed calculation divide by zero.
Subtract the first sample while both values are still doubles. Posting
the relative pair and then advancing the session restores a 0.25 s
interval and a speed of 24 m/s. The test reads the actual extracted
binding, without executing GPU code.

**Where to read the input.** In the diving example seven scores
declared on a Script survive JSON conversion but the generated field
table cannot find them. Reading the scene's `authorFields` gives
the 80-point result. In the washer example the planner recognizes
the base name or the first array element. Starting at `stroke[1]`
does not identify the declared binding.

**Where to read intent.** Three dowels expand to Cylinders. Two
measure exactly a metre. Only one of those two was explicitly ordered
as a cut. Reading `expandedSources` recovers both requested cuts, one
metre and 0.75 m, plus an uncut stock item. The cut items each carry
a 3 mm kerf allowance. The expanded dimensions alone would omit one
saw operation. A missing reflected ProtoInstance entry in the
inventory does not imply that the application skipped prototypes.

### A19. Two identical rotation keys can still move a dome slit

**Interpolation behavior.** The dome rotates from 0° to 90° over
two seconds. The next key at four seconds also specifies 90°. Both
endpoints of that second interval are correct. Halfway between them,
the interpolated orientation is 95.625°. On a two-metre radius this
is 196.35 mm of arc beyond the intended stop. Turning velocity
normalization on or off gives the same result in this test.

| Application | What the endpoints suggest | What an intermediate sample shows |
|---|---|---|
| Dome | Held at 90° | 5.625° beyond the stop |
| Virtual spring | Force between 0 and 8 N | 8.53125 N before limiting |
| Cookie stencil | A 4 cm square | 0.5 cm beyond each edge |
| Wire loop | 8.94427 mm with two straight spans | 9.75277 mm with sixteen spans |

For a stationary interval hold the last orientation explicitly.
For area, work and length estimates, increase the sample count and
check the change against the required tolerance. The stencil's
20 cm² is the area of an eight-sided approximation.

A closed curve also needs an explicit repeat rule. Passing a fraction
above one to a 12-hour tide model returns the last level. At hour
13.5 this reports 0.5 m of clearance. Reducing elapsed time modulo
12 before interpolation gives −0.75 m instead.

### A20. A shader can disappear after a valid ClassicVRML conversion

**Reproduced compatibility issue.** The coaster speed display and
sponsor banner both have a vertex stage with a local CDATA body and
`load="false"`. With direct XML, XML reload or JSON reload, the
extractor provides the program. With a ClassicVRML reload it provides
none. Both hosts check the optional program before use and report
failure when the required stage is unavailable.

The control in `stage_load.cpp` uses one vertex stage and one
fragment stage. It repeats each path with ComposedShader and ShaderPart,
then ProgramShader and ShaderProgram. Only the vertex stage's load flag
changes. The results for the two node families are identical. All
20 documents validate with zero messages.

| Path | Vertex body | Vertex URL | Stages with load off | Stages with load on |
|---|---:|---:|---:|---:|
| Direct | 38 bytes | None | 2 | 2 |
| XML | 38 bytes | None | 2 | 2 |
| JSON | 38 bytes | None | 2 | 2 |
| ClassicVRML | Empty | One data URL | 0 | 2 |
| ClassicVRML then XML | Empty | One data URL | 0 | 2 |

The stage resolver in `runtime/events/ShaderExtract.cpp` accepts a
nonempty inline body before inspecting the load flag. When that body
is absent it checks the flag before decoding even a data URL. The
writer changed how the same text is stored. Writing back to XML
did not reverse that change.

**Application decision.** Where loading must stay disabled, preserve
the source in XML or JSON and check for a usable program after import.
For controlled assets whose policy permits an inline data URL, test
that representation before deployment. A converter should flag this
combination for review. Automatically enabling URL loading would alter
a policy the author explicitly set.

In the diving panel, looking only for a Script body also missed a
program that moved to a URL. The host now uses
`ScriptSystem::scriptSource` to inspect the text without running it.
Reading source for inspection and making a shader stage available to
a renderer have different requirements.

### A21. Clipping a chart does not shorten its stored lines

**Display and measurement.** The bookshop ledger covers 60 hours in
five line segments. Enabling the plane at zero balance replaces the
chart placement. The mesh still contains all five segments. Summing
their durations would count a full 60 hours of coverage.

The client follows the replacement in the delta. For a segment
crossing zero it multiplies its duration by the positive endpoint
balance divided by the absolute change in balance. Including segments
fully above zero and ignoring those below gives 36 hours covered and
24 hours below zero. Use the current clip plane when measuring the
visible part of a graph.

An equally simple endpoint assumption fails for the terrazzo joints.
Width and depth each vary linearly along a joint. Their product can
be quadratic. Averaging the two endpoint areas misses 10 mL in the
example. Two 75 mL tubes fit the exact amount with no reserve. Adding
even one millilitre of allowance requires a third tube.

### A22. A head-on color check can select the wrong material

**View-dependent color.** In the theatre repair test, two pieces
of velvet tie when the viewer is directly in front of the curtain.
The mixed XZ term vanishes in that direction. The
centre view is (0, 0, −1). Across the aisle views at (−0.6, 0, −0.8)
and (0.6, 0, −0.8),
the maximum red mismatch is 2.62 percentage points for one patch and
41.95 for the other. Only the first passes the three-point limit.

In the bead test the relevant signal is the component that repeats
three times per turn. The host compares the red samples from 24
directions against the sine and cosine of three times the angle.
With degree-three spherical harmonics, modulation is 15.1051% of full
scale. Limiting evaluation to degree two removes that component even
though the bead continues to change color. Compare the directional
feature the application depends on when reducing harmonic order.

**Picking the same representation.** In the wool inspection case
a Gaussian splat remains selectable when hidden with pointer events
enabled. Making it visible yields five hits in 21 positions across
an 8 mm guide and a measured height of 0.5 mm. As with the iris in
A2, check visibility independently when a user must only be able
to select visible objects.

### A23. A closed cross section can still be two truckloads short

**Geometric approximation.** For a 30 m tunnel with four equal
quadrants, the exact cross-sectional area is four times 5/6 m².
After allowing for expansion, this gives 115 m³ of loose material.
The example integrates the end section of the tessellated NURBS
surface and rounds up to whole 8 m³ loads.

| Chords around the rim | Loose volume | Truckloads |
|---|---:|---:|
| 8 | 103.5 m³ | 13 |
| 256 | 114.989 m³ | 15 |
| Analytic section | 115 m³ | 15 |

A closed rim alone does not guarantee an accurate area. Test
convergence on the quantity that determines the order before rounding.
The water clock has the reverse problem. Equal distances along the
profile do not represent equal volumes as the radius increases.
Integrating sections gives minute marks at 49, 78 and 99 mm and
overflow at 183.26 s.

**Accounting for transit.** For the pastry line, 10 g of icing has
reached the belt when the emitter stops. Another 5 g arrives in
the next 125 ms, and the final count is 20 g. Count crossings at
the receiving plane until the material already in flight has arrived.

### A24. The sky angle validator can reject a valid angle and accept an invalid one

**Reproduced unit mismatch.** The cloud recorder specifies degrees.
Before runtime conversion, the validator compares the numbers 45,
75, 20 and 40 directly with the radian limit of π. It reports four
range messages. The runtime background converts the values correctly.
The resulting field of view gives 3.14159 sr with the dome open and
0.841787 sr with the hood in place.

The `range_units.cpp` control used equivalent angles expressed three
ways, with a unit declaration for each. Background and TextureBackground
behaved identically across 12 documents. The counts below are per
document. Validation gave the same messages on the session document
as before session creation.

| Physical angle | Written value | Unit | Extracted radians | Range messages |
|---|---:|---|---:|---:|
| 45° | 45 | degrees | 0.785398 | 1 |
| 45° | 0.785398 | radians | 0.785398 | 0 |
| 45° | 0.125 | turns | 0.785398 | 0 |
| 270° | 270 | degrees | 4.71239 | 1 |
| 270° | 4.71239 | radians | 4.71239 | 1 |
| 270° | 0.75 | turns | 4.71239 | 0 |

The 45-degree value should be inside the range and 270 degrees outside.
Changing only the unit representation can reverse that decision.
Validate physical angles after applying their declared factor once.
For exchanges under your control, writing radians with the matching
unit avoids both mismatches here. A validator test should check that
equivalent encodings have identical range results.

### A25. Separate a repeated load from a changed asset

**Resolver side effects.** The banquet room expects one request for
an extension leaf. The tart order expects two requests for its tin.
The wallpaper sample verifies both the number of URLs per request
and the number of calls. Converting a document before returning it to
the host can run the resolver more than once in the same application.
All three applications failed their request checks in all three
formats. All nine comparisons matched the original output when save
and reload ran in separate processes.

The wallpaper example deliberately offers a Full-profile document to
an Immersive parent. The older document sends the pair of candidates
together. The modern one reports a capability mismatch for the relief
pattern and tries the flat fallback. The two patterns give four
and six repeats respectively for a 2.6 m wall. The profile diagnostic
is part of this test. Other new validation messages are listed in
the individual cases.

When the cost of repeated loads matters, track request counts per
operation. When testing file equivalence, start a fresh host for each
reload and preserve the original resource base. For nested resources
also wait for readiness. The nesting doll preview can already show
the outer shell while the insert required for the fit calculation
is pending.

## Earlier findings

The following findings were first recorded for the 410-program collection.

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

The baseline is the 410 programs at `ccd35f69`, built on
`delta9000/x3d-cpp` revision `643551eb`. The additional work changes
application sources, build registration, tests and documentation. The SDK
implementation and earlier application sources are unchanged.

### Ordinary runs and optional features

All 610 programs ran five times with Clang 19.1.7 on Debian 13 x86-64.
The CMake selection tests compare source names, available options,
selected CTest cases and target dependencies. The full run enabled the
C adapter, the optional extension layer and QuickJS. Configuration counts
for the smaller builds describe registrations. The execution counts below
come from the full build.

| Configuration | New programs | All programs |
|---|---:|---:|
| All three features enabled | 200 | 610 |
| Development preset with extensions off | 200 | 600 |
| Extensions and C adapter enabled, QuickJS off | 200 | 598 |
| All three disabled | 200 | 578 |

We also checked one program from each of the 20 new groups with GCC 14 in
syntax-only mode. For a different sample of one program per group, we built with
GCC 14 at -O2 with NDEBUG defined. Those 20 optimized clients linked to the
original Clang-built SDK libraries. All 20 printed exactly the same output as the
original builds. Both GCC checks are separate from the Clang totals.

### Coverage from the parser

We linked an additional copy of each eligible program with GNU ld's
`--wrap` option. The wrapper calls the real `parseDocument` using the
original input bytes, parser limits, base URI and resolvers. It examines
the returned scene before control returns to the application. Its direct
run must match the normal executable. This comparison uses fresh runs
of the earlier 410 programs with the same instrumentation.

| Measurement | Earlier 410 | New 200 | Combined |
|---|---:|---:|---:|
| Programs | 410 | 200 | 610 |
| Successful ordinary executions | 2,050 | 1,000 | 3,050 |
| Programs with direct parser calls | 377 | 200 | 577 |
| Direct parses per set of runs | 475 | 226 | 701 |
| Distinct observed node types | 274 | 181 | 274 |
| Distinct explicitly supplied fields | 1,071 | 978 | 1,698 |
| Distinct child links | 418 | 486 | 733 |
| Host and format comparisons | 1,131 | 600 | 1,731 |
| Individual scene conversions | 1,425 | 690 | 2,115 |

The type inventory uses the provenance map and the named DEF table.
It can miss anonymous nodes reached through other mechanisms. A field
is a distinct combination of node type and reflected field name marked
by `authoredScalarFields`. We exclude DEF and USE. A link is a readable
node-valued field and its observed child type, such as
`Shape.geometry>Box`. The scanner excludes fields flagged by
`reportsOnly`. We count sets per parser call, then take unions across
programs. Repeating an identical link does not increase the count.

The 200 new applications supplied 627 previously unobserved value fields and 315
previously unseen parent, field and child type combinations. Of those
applications, 200 supplied at least one new field or link. The inventory includes
names outside the set of 267 generated concrete classes. The additional names are
`ExternalGeometry`, `FilmGate`, `Foliage`, `RoomFrameSensor`,
`RoomGroupFrameSensor`, `TrackedDeviceSensor`, `VendorSplit`. The 267 generated
names were already observed in the prior set. The pending prototype in the glider
case is a temporary `ProtoInstanceTemplate` that reports the name `ProtoInstance`.
The generated class itself is tested in `instrument_rack` and the separate factory
control. The name count alone does not establish coverage of every concrete
runtime path.

### Which inputs still need examples

For a separate inventory, the `factory_fields` control instantiated
all 267 registry entries and read their field tables. The counts below
match those names to observations at the parser boundary. The inventory
covers `initializeOnly` and `inputOutput` fields, excluding DEF, USE, IS,
class, id, style and containerField. A child field counts once even
when the examples put multiple types of children into it. This is why
the child field count is smaller than the link count above.

| Factory inputs | Available | Earlier 410 | Added | Observed | Unobserved |
|---|---:|---:|---:|---:|---:|
| Node names | 267 | 267 | 0 | 267 | 0 |
| Value fields | 1,710 | 1,061 | 627 | 1,688 | 22 |
| Child fields | 584 | 245 | 222 | 467 | 117 |

Of the remaining child fields, 112 are inherited metadata slots.
For 111 of these owner types the separate calibration experiment
found at least one scene with all label counts preserved through
all three formats using the reflected setter. Those records were
inserted after parsing. They remain in the gap count because the
applications did not supply them in the original documents. The
archive lists a sample file for each in `remaining.csv`.

The following table lists **all remaining inputs other than metadata**.
Treat the distinctions between scalar attributes, child placements,
and content such as an inline script body as part of the test plan.
The parser can populate a separately represented body without marking
an attribute as authored.

| Type | Value fields still unobserved | Child fields still unobserved |
|---|---|---|
| ComposedShader | — | `field` |
| EspduTransform | `detonationLocation`, `detonationRelativeLocation`, `detonationResult`, `fired1`, `fired2`, `fireMissionIndex`, `firingRange`, `firingRate`, `fuse`, `munitionApplicationID`, `munitionEndPoint`, `munitionEntityID`, `munitionQuantity`, `munitionSiteID`, `munitionStartPoint`, `warhead` | — |
| PackagedShader | — | `field` |
| ProtoInstance | `name` | `fieldValue` |
| Script | `sourceCode` | `field` |
| ShaderPart | `sourceCode` | — |
| ShaderProgram | `sourceCode` | `field` |
| TransmitterPdu | `cryptoKeyID`, `cryptoSystem` | — |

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

Of the 200 additions, 200 used the intercepted parser directly. These programs
contributed 600 comparisons, of which 589 printed the same result as the direct
run.

Only line numbers in printed diagnostics changed in `rain_barrel`,
`restoration_cutaway`.

Other printed output changed in `weir_crest`, `ext_canopy_light`, `canyon_delay`.

A converted host exited unsuccessfully in `coaster_speed`, `fan_banner`,
`banquet_leaf`, `wallpaper_repeat`, `tart_counter`, `ext_sand_table`,
`organ_pipe_bank`, `hangar_bay`, `hostel_bunks`, `poetry_zine`.

We repeated every comparison that failed or printed a difference with a fresh
process for reloading. The table groups all 39 follow-ups by their original and
subsequent results. The original observations remain in the main totals.

| First comparison | Fresh process | Comparisons | Cases |
|---|---|---:|---|
| Changed output | Changed output | 3 | `canyon_delay` |
| Changed output | Same output | 6 | `ext_canopy_light`, `weir_crest` |
| Check failed | Check failed | 3 | `coaster_speed`, `fan_banner`, `poetry_zine` |
| Check failed | Same output | 21 | `banquet_leaf`, `ext_sand_table`, `hangar_bay`, `hostel_bunks`, `organ_pipe_bank`, `tart_counter`, `wallpaper_repeat` |
| Line number only | Line number only | 6 | `rain_barrel`, `restoration_cutaway` |

The earlier canyon delay remains a useful control. The reloaded convolver can
report normalization enabled while its effective state is disabled. Check the
effective setting after installing the buffer. The restoration and rain barrel
controls print source line numbers that change with formatting. The underlying
dimensions and volumes agree.

The wrapper also sees parser calls inside a host's asset resolver.
In 15 comparisons the number of calls differed between the direct and
converted runs. In each format, `gem_girdle` and `banquet_leaf` made
three calls instead of two. The `bowling_blacklight` and `tart_counter`
runs made six instead of four. The `wallpaper_repeat` check stopped
early after three calls instead of five. These comparisons count toward
the execution and conversion totals. They are excluded from the four
per-scene difference rows because the calls no longer pair by position.

The field and link checks compare sets within corresponding calls. They
can detect a change in the presence of an attribute, but they cannot
distinguish which of several nodes of the same type supplied it or count
how many children were attached. For diagnostics we ignore source line
numbers and compare the remaining messages. Printed output comparisons
are exact, with a separate classification for a change only in reported
line numbers. Results on the same program can appear in several rows.

| Observation per program and format | Earlier 410 | New 200 | Combined |
|---|---:|---:|---:|
| Same output | 1,103 | 589 | 1,692 |
| Line number only | 6 | 0 | 6 |
| Changed output | 9 | 0 | 9 |
| Check failed | 13 | 11 | 24 |
| Field presence differs | 383 | 189 | 572 |
| Child link sets differ | 0 | 0 | 0 |
| Node type sets differ | 0 | 0 | 0 |
| Validation messages differ | 3 | 0 | 3 |

The separate scene scan extracted 594 complete raw literals, including 208 from
the new group. It attempted XML, JSON and ClassicVRML independently, compared
root, DEF and ROUTE counts, and collected diagnostics. Only one conversion raised
an exception. ClassicVRML rejected the identifier in the referenced drawing from
`apiary_notes`. No completed conversion changed the three counts. The scan works
without application callbacks. Unresolved in-memory URLs, unregistered extensions
and intentionally invalid scenes can produce diagnostics here. A complete literal
may also be a template that its application edits before parsing. See the
individual messages in the archive.

### Do the values also match?

A third comparison in `field_values.cpp` covered 558 standalone scenes
that validated without diagnostics and had eligible fields. Each pass
checked 20,733 reflected input values, including defaults and excluding
child fields. We compared the same set after saving each scene in
each format and loading it again.

| Format | Equivalent groups throughout | Scenes with a difference | Exceptions |
|---|---:|---:|---:|
| XML | 557 | 1 | 0 |
| JSON | 558 | 0 | 0 |
| ClassicVRML | 534 | 23 | 1 |

We grouped values by registered node type, DEF name and field.
For unnamed nodes with the same type we compared sorted values
with duplicates retained. Enum values use their reflected tokens.
Other values use the SDK's field formatter. A match does not prove
byte equality or preserve the assignment of values to anonymous
siblings. This scan skips USE proxies, pending prototypes, special
attributes and nodes outside the registry. The control reads files
outside the applications, without their in-memory resolvers.

Moving a program from an inline source field to a URL counts as a
difference. Finding A8 shows why this matters after a live edit.
See `field_values.csv` for individual results and `field_values.log`
for excerpts of changed data. These standalone comparisons and the
calibration controls do not count toward application comparisons.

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
cmake --build build --target x3d_atlas --parallel 4
ctest --test-dir build -L '^atlas$' -V
cmake --build build --target x3d_integrations --parallel 4
ctest --test-dir build -L '^integration$' --repeat until-fail:5 --output-on-failure
```

To run just one, prefix its source filename without `.cpp` with
`x3d_integration_`. For example, the projector aperture is a separate build
target and executable.

```sh
cmake --build build --target x3d_integration_iris_scan
./build/x3d_integration_iris_scan
```

## The 200 new integrations

New fields and links in each group are relative to the earlier 410 programs.
Two groups may exercise the same new input. Use the combined totals above
for the count of distinct additions.

| Area | Programs | New fields | New links |
|---|---|---:|---:|
| Broadcasts and receiver logs | `caption_splice`, `festival_dial`, `ferry_arrow`, `rainfall_section`, `lending_radios`, `parade_van`, `relay_archive`, `drive_in_rows`, `exhibit_preset`, `beacon_rollover` | 67 | 7 |
| Signal processing and acoustic measurements | `turnstile_clicks`, `pneumatic_post`, `impeller_blades`, `flume_beads`, `wax_rumble`, `thunder_sheet`, `stylus_lift`, `popcorn_counter`, `domino_hall`, `teleprinter_clatter` | 80 | 17 |
| Assemblies and manufacturing | `wall_bed`, `rack_heat`, `foil_capacitor`, `iris_scan`, `futsal_goal`, `silo_tag`, `trundle_wheel`, `maquette_export`, `cork_underlay`, `varnish_tins` | 38 | 14 |
| Offline motion and telemetry | `snow_tube`, `bellows_stroke`, `swan_boat_loop`, `salt_flat_profile`, `bumper_cars`, `bakery_placards`, `scroll_wings`, `monorail_cut`, `orchard_relay`, `tram_figures` | 52 | 6 |
| Capture, routing and sound output | `story_pods`, `whisper_dome`, `loom_knocks`, `polishing_pass`, `foley_slate`, `skittle_lane`, `pebble_sorter`, `press_balance`, `lockside_postcard`, `luge_markers` | 59 | 16 |
| Triangle meshes and surface attributes | `laminate_strain`, `wreck_mosaic`, `strata_dip`, `pennant_sheen`, `web_pinholes`, `radial_registration`, `vent_backflow`, `canoe_shuttle`, `steam_room_panel`, `rust_bounds` | 21 | 43 |
| Playback, scheduling and loading | `winch_encoder`, `cream_separator`, `photometer_chopper`, `clue_trail`, `inkjet_dose`, `lighthouse_battery`, `spelling_bee`, `mars_thermogram`, `sign_dictionary`, `billiard_sync` | 53 | 11 |
| Materials and texture mappings | `domino_bank`, `courtyard_bounce`, `bowling_lane`, `tower_curtain`, `marquetry_cut`, `carton_flute`, `ribbed_skylight`, `dune_aspect`, `freezer_curtain`, `silver_assay` | 26 | 23 |
| Layers, viewports and navigation | `wheel_truing`, `shuffleboard_call`, `grille_sampling`, `comic_pan`, `vinyl_weeding`, `sudoku_candidates`, `chandelier_handles`, `firewood_stack`, `barbershop_queue`, `cyclorama_blend` | 32 | 22 |
| Geographic reference frames | `snow_water`, `rally_pacenotes`, `picnic_vacancy`, `trench_permit`, `chalk_labyrinth`, `marina_frontage`, `long_jump`, `capstone_imaging`, `atlas_credits`, `string_art` | 28 | 16 |
| Mechanical limits and constraints | `caravan_hitch`, `zoetrope_phase`, `abacus_carry`, `ferry_tray`, `motion_pod`, `letter_flap`, `levitation_cue`, `resin_trophy`, `sand_yacht`, `rain_chain` | 31 | 12 |
| Collision material and contact response | `pasture_fences`, `key_rebound`, `penny_jar`, `eraser_creep`, `snow_globe_fill`, `cuckoo_cam`, `rug_sweeps`, `icehouse_sawdust`, `grate_rainfall`, `glass_bubbles` | 32 | 12 |
| Volume styles and sampling | `flux_stripe`, `origami_keyline`, `direction_beads`, `dust_lane`, `duotone_marble`, `arcade_lux`, `cork_pallet`, `charging_tariff`, `cube_maze`, `balcony_sales` | 25 | 17 |
| Lighting, shadows and projections | `ring_toss`, `train_harvest`, `paver_whitening`, `postcard_mosaic`, `photo_finish_strip`, `foam_inserts`, `maze_beacons`, `pan_dent`, `dart_quadrants`, `toast_pattern` | 32 | 13 |
| Shaders and script interfaces | `diving_judges`, `scratch_foil`, `coaster_speed`, `turn_rations`, `chalkboard_cache`, `fan_banner`, `piano_roll_gauge`, `dowel_orders`, `washer_spin`, `rope_verdict` | 20 | 9 |
| Engineering drawing and point clouds | `glyph_kerning`, `boardwalk_studs`, `pedway_interchange`, `comet_plates`, `tangram_flip`, `cash_buffer`, `tumbling_review`, `parking_guides`, `fondant_dots`, `grout_budget` | 7 | 24 |
| Gestures, motion curves and controls | `causeway_clock`, `grip_spring`, `cookie_stamp`, `bond_wire`, `dome_slit`, `thumb_shifter`, `mug_handle`, `roof_shadow`, `hideout_bonus`, `hex_socket` | 20 | 10 |
| Splats and image-based lighting | `pinwheel_bead`, `wool_pilling`, `bifacial_yield`, `submarine_set`, `bridge_inlay`, `beacon_sweep`, `vellum_balance`, `observatory_aperture`, `velvet_seam`, `beanbag_tiles` | 36 | 12 |
| Asset refresh and resource policies | `gem_girdle`, `lathe_runout`, `bowling_blacklight`, `banquet_leaf`, `springboard_camera`, `wallpaper_repeat`, `nesting_dolls`, `tart_counter`, `cadastral_levy`, `times_table` | 27 | 19 |
| Curved surfaces, forces and emitters | `glaze_curtain`, `chaff_duct`, `air_table_puck`, `relief_glazing`, `tidal_gate`, `stipple_cam`, `tunnel_spoil`, `sand_sculpture`, `clepsydra_marks`, `mobile_balance` | 14 | 14 |

## Broadcasts and receiver logs

### `caption_splice.cpp`

**SignalPdu, MetadataInteger, JsonWriter**

Time a caption after two runs of silent radio frames at different sample rates.
The cue lands at 1250 ms.

A frame with no sampleRate survives the JSON edit with a rate of zero. Reject
untimed frames before dividing and multiply each frame duration by its own repeat
count.

### `festival_dial.cpp`

**TransmitterPdu**

Find one 30 kHz overlap between festival programmes with a 10 dB power difference.

The standby transmitter retains the highest power rating and shares a centre
frequency with an active programme. Filter by transmitState before comparing band
edges and count only intersections with positive width.

### `ferry_arrow.cpp`

**SignalPdu, MetadataInteger, PointSet, writeField**

Restore a ferry sign from 25 bits and verify the arrow has 9 lit lamps.

Four stored bytes include seven set padding bits beyond the final lamp. Filter by
encodingScheme and tdlType, then stop at dataLength even when the last byte still
has set bits.

### `rainfall_section.cpp`

**TransmitterPdu, ReceiverPdu, SignalPdu, MetadataDouble, disPduVisuals**

Estimate 16.8 mm of rain at a kiosk 200 m along a 500 m survey.

An all-zero geoCoords triple leaves the receiver at the local origin while
geocentric fixes move to the globe. Exclude missing fixes before using the world
positions to interpolate rain depth.

### `lending_radios.cpp`

**TransmitterPdu, LoopbackNetwork, EntityType**

Identify two loan kits at revisions 3 and 4 from four reports in 0.5 s.

The recorded radio type stores nomenclature in specific and its revision in
subcategory. Map those fields explicitly and deduplicate repeated reports by radio
ID within this lending desk.

### `parade_van.cpp`

**TransmitterPdu, MetadataFloat, fromDis, boundingBoxDisplays**

Measure 0.25 m of clearance under one arch and reject a second arch level with the
mast tip.

A van translated in X3D has a local display box while both antenna fields use DIS
axes. Convert the survey and offset with fromDis and compare each with the tip in
the corresponding coordinate frame.

### `relay_archive.cpp`

**TransmitterPdu, SignalPdu, ReceiverPdu, Network, Channel**

Collect 10 frames across three in-memory broadcast tracks over 1 s.

Four writers share an address and port but the runtime opens three tracks because
relay and RTP settings differ. Index recordings by the full Endpoint and allow an
empty track when writeInterval is zero.

### `drive_in_rows.cpp`

**ReceiverPdu, MetadataInteger, disPduVisuals, boundingBoxDisplays**

Count 18 and 14 parking spaces by screen and retain a 150 m^2 closed row on the
plan.

Two screens share a radio ID and differ only in transmitterApplicationID. Group by
all four source identifiers and use boundingBoxDisplays to keep the hidden row on
the operator plan.

### `exhibit_preset.cpp`

**TransmitterPdu, MetadataInteger, LoopbackNetwork**

Restore 4 parameter bytes and 8 pattern bytes for a radio exhibit and reject a
truncated appendix.

Setting both variable record lengths leaves the recorded byte vectors empty. Match
a metadata appendix to the preset, validate its length and byte range, then split
at the declared parameter length.

### `beacon_rollover.cpp`

**SignalPdu, DisSystem, LoopbackNetwork**

Recover a 250 ms beacon delay across the hour boundary within 2 microseconds.

A replay frame without an RTP header still updates timestamp when
rtpHeaderExpected is true. Check isRtpHeaderHeard for each frame and compare scene
time against the reconstructed timestamp.

## Signal processing and acoustic measurements

### `turnstile_clicks.cpp`

**Gain, MetadataFloat, RuntimeSession**

Replay separate entry and exit click levels during a turnstile reset and count 3
entries and 3 exits in 5 active seconds.

Writing a 0.2 s tail to Gain returns Filtered and leaves the tail at zero. Keep
the counter open with stopTime if late clicks should count.

### `pneumatic_post.cpp`

**Convolver, BufferAudioSource, MetadataDouble**

Detect two complete pressure pulses in a pneumatic mail tube by taking first
differences at 8 kHz.

The processing clock stops at 2 ms with one falling edge still missing from the
host calculation. Feed one frame of silence through the filter after the last
input to capture it.

### `impeller_blades.cpp`

**Analyser, BufferAudioSource, MetadataInteger**

Find the blade-pass peak in a synthetic fan trace and recover 7500 rpm with a
first-frame brightness of 229 out of 255.

Changing fftSize from 32 to 64 with the typed setter leaves frequencyBinCount at
16. Derive the display width from the new FFT size or wait for backend
measurements.

### `flume_beads.cpp`

**Delay, MetadataDouble, writeField**

Match three tracer bead impacts across pickups spaced 0.375 m apart and infer a
speed of 3 m/s.

A delayTime write of 0.375 s succeeds even when maxDelayTime is 0.25 s. Check both
fields before estimating speed and reserve another 0.125 s of delay for the slower
flow.

### `wax_rumble.cpp`

**BiquadFilter, BufferAudioSource, MetadataFloat**

Estimate the settled low-shelf response of a wax cylinder transfer and reduce the
DC bias from 0.5 to 0.125 full scale.

With pauseTime at 2 s and resumeTime already at 3 s the filter never pauses and
records 3 s of elapsed time. Send the resume event after observing the pause when
the calibration requires a gap.

### `thunder_sheet.cpp`

**DynamicsCompressor, BufferAudioSource, MetadataDouble**

Model the attack and release of a thunder sheet effect and predict 2.5 dB of
residual attenuation after a 25 ms gap.

A 10 ms processor pause leaves 30 ms on the elapsed clock during a 40 ms scene
interval. Use that clock for envelope recovery so the pause does not count as
quiet time.

### `stylus_lift.cpp`

**WaveShaper, SoundSystem, RecordingBackend**

Use the recorded 4X transfer curve setting to locate a virtual engraving stylus
lift 93.75 microseconds after a ramp begins.

The 4X setting arrives as an integer factor while the input still contains two
samples at 8 kHz. Interpolate the input before applying the curve to find
crossings between samples.

### `popcorn_counter.cpp`

**Analyser, SoundSystem.analyserData, RecordingBackend**

Count 3 popcorn transients while discarding two stale 32-sample windows during a
pause and after a stop.

Polling analyserData still returns a cached host frame when the processor is
paused or inactive. Gate the counter on both lifecycle flags and use the observed
pause time, which moves from 1.5 s to the 2 s tick.

### `domino_hall.cpp`

**Convolver, SoundSystem.update, RecordingBackend**

Model destructive interference between domino strikes 0.5 ms apart and predict a
second peak of 0.1875 full scale.

Two buffer replacements before one graph update produce a single impulse response
installation. Update between edits when comparing presets so the intermediate
response reaches the backend.

### `teleprinter_clatter.cpp`

**Gain, BufferAudioSource, RuntimeSession**

Subtract a synthetic carriage reference from a teleprinter track and isolate 2 key
strikes in 6 sample frames.

The disabled reference stage passes the noise through in the host bypass model and
produces 5 threshold crossings. Enable Gain at negative unity for cancellation or
set its gain to zero to mute the reference.

## Assemblies and manufacturing

### `wall_bed.cpp`

**CADPart, scaleOrientation, boundingBoxDisplays**

Stow a folding bed stretched along its length and measure 25 mm of lintel
clearance at the slab.

Rotating the scale frame redirects the Z stretch along X. The authored assembly
box projects 25 mm past the lintel even though the slab clears it. Transform the
box tip with its world matrix and compare it with the mesh bounds.

### `rack_heat.cpp`

**CADAssembly, MetadataInteger, boundingBoxDisplays**

Assign server cabinets to cooling zones and measure 5600 W online in the west zone
plus 3100 W reserved in the east.

Two transforms share a single rack definition, and a hidden reservation also
contributes a display box. Count placements by transformed centre and check each
assembly's visible field before estimating current load.

### `foil_capacitor.cpp`

**CADLayer, MetadataDouble, boundingBoxDisplays**

Compute 21.5157 pF across a 200 micrometre dielectric and verify zero overlap
after a 20 mm lateral shift.

The top foil disappears from the render list when hidden, yet both layer boxes
remain available in metres. Use the boxes for the stack and subtract half the
thickness of each foil from the distance between centres.

### `iris_scan.cpp`

**CADFace, Disk2D, pick**

Resolve an 18 mm projector aperture from nine open ray samples at 2 mm spacing.

Hiding the iris face leaves an empty render snapshot while ten rays still hit the
ring. Restrict the sweep to its transformed rim and check hit identity before
classifying an opening.

### `futsal_goal.cpp`

**StaticGroup, postEvent, localBounds**

Measure a 3 m goal mouth and a 1.4 m lateral ball centre offset at first contact
with a post.

Posting a translation to one upright returns Filtered because it belongs to a
StaticGroup. Change visibility on the frame and use an external transform to
reposition the complete goal.

### `silo_tag.cpp`

**Billboard, Viewpoint, updatedTransform**

Move around a grain silo and verify that an inventory tag keeps 50 mm of radial
clearance.

Moving the viewer rotates the offset label without changing its mesh. Watch
updatedTransform and apply the new display matrix to the nearest local edge before
measuring its radius.

### `trundle_wheel.cpp`

**Switch, placementOrder, sceneWorldBounds**

Convert 80 encoder pulses to 3.927 m on a 250 mm wheel and 6.283 m on a 400 mm
wheel.

Switching wheels leaves two allocated item slots for one active placement. Count
live wheels through placementOrder and measure their diameter separately from the
fixed axle envelope.

### `maquette_export.cpp`

**Group, writeScene, JSON**

Export a water tower from a town model and recover the 120 mm scale height from
the 24 m standalone design.

Writing just the tower group drops the parent's scale and base elevation. Carry
the model denominator in group metadata and reapply the platform offset when
restoring the roof height.

### `cork_underlay.cpp`

**Shape, writeGlb, GltfWriteReport**

Compare flooring sample exports and account for 180 g of cork in a 1.44 kg
shipment.

Exporting the showroom snapshot writes only the visible oak layer. Reveal the
underlay before collecting export IDs and verify the node count against the
packing list.

### `varnish_tins.cpp`

**Switch, removeNode, childNodes**

Restore a 1178.10 mL varnish tin after deleting a smaller catalogue entry shifts
the selection to 1570.80 mL.

Removing a child before the active choice leaves whichChoice pointing at the next
product. Resolve the ordered name in the revised child list and write its new
index before calculating capacity.

## Offline motion and telemetry

### `snow_tube.cpp`

**EspduTransform, MetadataInteger, deadReckon**

Find the crest of a snow tube ride at 5 m above the floor and freeze the animation
at frame 48.

Extrapolating the same uphill acceleration to 3 s puts the tube back at 4.25 m.
Clamp playback to the instant the velocity reaches zero for a clip that ends at
the crest.

### `bellows_stroke.cpp`

**EspduTransform, ArticulationParameter, writeField**

Measure 23.4375 L of air expelled by one moving fold of a two-stage glassworks
bellows.

Writing the second articulation value rolls its change indicator from 255 to 0.
Compare adjacent counters for inequality and use the attached part index to
associate each stroke with its own area.

### `swan_boat_loop.cpp`

**EspduTransform, angularVelocity, deadReckon**

Fit an 8 s pedal boat animation loop with a diameter of 3.81972 m.

The first state has zero turn rate and the intermediate tick at 1 s produces no
new state. Wait for a second recorded heading and use the derived angular velocity
to handle the change from +135 to -135 degrees.

### `salt_flat_profile.cpp`

**EspduTransform, MetadataDouble, EntityStatePdu, worldTransform**

Measure 25 mm of rise over a 5 m survey line after subtracting the sensor offset.

At an equatorial origin of 6378137 m the rendered coordinate rounds away a 125 mm
height. Subtract the datum from the double precision position in the recorded
state before converting to millimetres.

### `bumper_cars.cpp`

**EspduTransform, CollisionPdu, collideTime**

Index two bumper car contacts at frames 15 and 30 of a 30 fps film.

An authored collisionType produces no contact at startup. Later field writes
record contacts even with writeInterval set to zero, so index discrete events by
event number and use collideTime to place each frame.

### `bakery_placards.cpp`

**DISEntityManager, DISEntityTypeMapping, EspduTransform, Inline**

Budget 160 KiB for five proposed artwork copies on a bakery van with a 45 s
refresh interval.

A seven-field match overrides the generic van model and copies the refresh
settings into an unloaded Inline. Its description stays empty, so retain the
original mapping for artwork labels.

### `scroll_wings.cpp`

**EspduTransform, boundingBoxDisplays, Aabb**

Fit a 240 by 40 px projection mask to an expanding paper wing with its hinge at x
= 4 m.

A hidden wing has an empty render list but its display box still reports the
unscaled dimensions. Transform that box by its world matrix to include the rotated
scale axes before sizing the mask.

### `monorail_cut.cpp`

**EspduTransform, DisSystem, deadReckon**

Compare a monorail preview at 15 m with the film position at 16 m after 0.75 s.

A sample stamped at 0.125 s arrives at 0.25 s and the reader polls at 0.5 s. The
preview advances from arrival time, so use the decoded timestamp to reconstruct
the position at film time.

### `orchard_relay.cpp`

**EspduTransform, MetadataInteger, LoopbackNetwork**

Count 3 Gala crates remaining on the first team’s cart after a relay exchange.

Disabling a cart creates a final state marked deactivated, while the other team
carries the same fruit label. Filter by team and remove deactivated entity IDs
before tallying cargo.

### `tram_figures.cpp`

**DISEntityManager, MetadataInteger, DisOptions, ROUTE**

Stage three miniature passengers at one figure per frame with the last rider at
4.5 m.

With maxNewEntities set to one, riders emerge in ID order and a queued rider can
change position before appearing. Read the routed children on each frame and use
their current translations instead of the arrival list.

## Capture, routing and sound output

### `story_pods.cpp`

**AudioDestination, MetadataInteger, renderChannels**

Estimate capacity for 12 visitors across four independent narration lanes,
dropping to 0 seats during an outage.

The recording backend returns the same 32 samples per request even when
maxChannelCount falls to zero. Check isActive on the tick following a pull and cap
admissions by the configured lane count.

### `whisper_dome.cpp`

**ListenerPointSource, SpatialSound, RecordingBackend**

Estimate left minus right arrival times of 500, 0 and -500 microseconds at three
seats using straight paths.

Moving the listener across the source reverses which ear leads while the HRTF flag
stays set. Read the current panner positions and ear spacing each tick and retain
the signed path difference.

### `loom_knocks.cpp`

**MicrophoneSource, MetadataFloat, X3DExecutionContext**

Find one weak shuttle knock in four picks over 4 s of synthetic loom inspection.

The source stays active through both paused seconds of a bobbin change. Require
isActive and a clear isPaused before testing each absolute peak against the
threshold after gain.

### `polishing_pass.cpp`

**StreamAudioSource, MetadataDouble, elapsedTime**

Locate a polishing flaw 125 mm along a moving belt after excluding a 2 s pause.

Loading resumeTime of 5 s alongside pauseTime of 3 s suppresses the pause and puts
the flaw at 375 mm. Set the later resume while paused and convert elapsedTime to
travel using the feed rate.

### `foley_slate.cpp`

**StreamAudioDestination, renderStreams, detach**

Dry-run a Foley slate and accumulate 30 ms on the master track and 10 ms on the
scratch track.

Detaching scratch during the second master callback skips the scratch callback in
that same batch. Count frames from deliveries by stream identifier and defer
removal until the batch ends if both tracks need the final block.

### `skittle_lane.cpp`

**ChannelMerger, BufferAudioSource, MetadataDouble**

Infer a table skittle ball speed of 3 m/s from two taps four samples apart.

Assigning the same child to both merger slots gives simultaneous threshold
crossings and a zero transit time. Verify mono input in each slot and require
increasing arrival times before dividing the strip spacing by their difference.

### `pebble_sorter.cpp`

**ChannelSelector, IntegerSequencer, RuntimeSession**

Count 3 pebbles in one sieve bin and 0 in the other from eight frames per channel.

A routed channelSelection of 2 succeeds on a source with only two channels.
Compare the index with the source width before reading a sample plane to
distinguish a missing bin from an empty one.

### `press_balance.cpp`

**ChannelSplitter, Gain, RecordingBackend**

Trace two opposing embossing pulses to one summing point and detect an imbalance
of 0.0625 full scale.

Repeating one Gain node in outputs creates two independent selector paths into the
same receiver. Preserve both connections by tap index when computing cancellation
or a balanced press appears faulty.

### `lockside_postcard.cpp`

**ListenerPointSource, SpatialSound, SoundSystem**

Time a 2 s canal postcard during a 4 s visit and check a relative level of -22.04
dB at the towpath.

The paused listener remains the default through both paused seconds while its
elapsed time freezes. Check isPaused separately from listener identity when
counting usable intervals.

### `luge_markers.cpp`

**SpatialSound, ListenerPointSource, RecordingBackend**

Predict a change from 49 ms to 48 ms between markers for a sled approaching at 7
m/s.

Clearing dopplerEnabled on the sled alone leaves the panner shift active even with
spatialize set to false. Clear the listener switch too when preserving the
original timing.

## Triangle meshes and surface attributes

### `laminate_strain.cpp`

**QuadSet, Tangent, FloatVertexAttribute, sourceNormalIndex**

Compare thermal expansion of 100 mm coupons at a mean rise of 30 K and measure 6
µm along the fibres versus 59.76 µm on the bias.

Splitting a quad duplicates its fibre frame across six corners while the four
temperature readings follow the source coordinates. Use sourceNormalIndex for the
coupon ID and the expanded vertex attribute for local temperature.

### `wreck_mosaic.cpp`

**IndexedQuadSet, FogCoordinate, TextureCoordinate, pick**

Locate survey pins in columns 8, 16 and 52 of a 64-column underwater mosaic and
flag one pin at 87.5% haze.

Picking the shared seam gives a UV position but no fog depth. Interpolate
fogDepths using triangleIndex and barycentric weights, including the repeated
final depth on the sixth vertex.

### `strata_dip.cpp`

**TriangleSet, Normal, Tangent, MetadataDouble**

Recover a 36.8699° dip toward 102° true and identify a second level bed with
undefined bearing.

Clockwise faces retain their authored upward normals. Derive down dip from the
signed cross product of normal and tangent, skipping the bearing calculation when
the vertical component vanishes.

### `pennant_sheen.cpp`

**IndexedTriangleSet, Color, Tangent, MaterialDesc**

Model directional sheen on a velvet pennant and measure 32.29% red signal on the
face and 8.07% on the lining.

Setting solid to false enables the back side on the mesh while the default
material still reports doubleSided as false. Check mesh.solid alongside
material.doubleSided before culling the lining.

### `web_pinholes.cpp`

**TriangleStripSet, FloatVertexAttribute, TextureCoordinate, sourceCoordIndex**

Find two pinholes above 60 µm in a polymer web and route them to front column 4
and reverse column 6.

The strip expands six inspection sites into twelve corners, repeating a defect at
the middle station. Deduplicate by sourceCoordIndex before assigning obscured
defects to the mirrored camera.

### `radial_registration.cpp`

**TriangleFanSet, Tangent, FogCoordinate, FloatVertexAttribute**

Measure weighted cross-track errors of +1.4 px and −2 px on two sectors of a
fisheye calibration target.

The hub has one sensor reading but two different scan directions when
normalPerVertex is false. Accumulate offsets by sourceNormalIndex and apply the
outlier mask per corner so that a red rim marker has zero weight.

### `vent_backflow.cpp`

**IndexedTriangleFanSet, FloatVertexAttribute, Tangent, Color**

Integrate a two-pass air survey to measure 1 m³/s net flow and 0.333333 m/s mean
speed along the vanes.

The fan restart reuses the east rim sensor in two sectors, yielding two hidden
reverse-flow corners at the same UV. Keep both in area integration and use the UV
to locate the single obscured arrow.

### `canoe_shuttle.cpp`

**IndexedTriangleStripSet, Tangent, writeField, updatedGeometry**

Time a 120 m canoe shuttle at 45 s, then detect an impassable upstream leg at 3
m/s current.

Changing only the current attribute replaces the geometry while a retained mesh
still predicts 45 seconds. Read the updated item after tick and delta, then reject
a nonpositive ground speed before dividing.

### `steam_room_panel.cpp`

**QuadSet, Color, FogCoordinate, writeGlb, importGltf**

Compare a four-lamp display at 50% minimum contrast and find two readable lamps
before GLB export versus three on reimport.

The GLB round trip preserves the lamp colours and UVs but drops every vertex fog
depth, changing the mask from 5 to 13. Bake the contrast loss into the colours for
a fixed preview or carry the depths separately.

### `rust_bounds.cpp`

**TriangleSet, Color, FogCoordinate, MetadataFloat**

Bound visible corrosion on a wharf plate between 0.25 and 0.5 m² with one corner
hidden by spray.

The triangle colours remain per vertex with colorPerVertex set to false, and full
fog leaves the hidden sample in the colour buffer. Apply the visibility cutoff
first and evaluate both possible classifications for each missing corner.

## Playback, scheduling and loading

### `winch_encoder.cpp`

**BufferAudioSource, MetadataFloat, RecordingBackend**

Decode a balloon winch reversal from two encoder channels and measure 0.5 mm of
net payout in 1 ms.

Attaching the eight-frame trace changes its authored bufferDuration from 0.5 ms to
1 ms once events run. Read the published length after processing and use that
frame count to locate the second channel plane.

### `cream_separator.cpp`

**OscillatorSource, MetadataInteger, RuntimeSession**

Count 225 turns of a simulated cream separator at 6000 rpm during a test with a
pause.

A tick that jumps over the 2 s pause records it at 2.25 s, adding 25 turns before
the break. Tick at the pause boundary when the exact run length matters and use
elapsedTime for the final count.

### `photometer_chopper.cpp`

**PeriodicWave, OscillatorSource, RecordingBackend**

Find 5% harmonic distortion in a photometer chopper profile against a 4%
tolerance.

Disabling the custom PeriodicWave leaves a sine in the oscillator creation record.
Inspect subsequent setWaveform calls after enabling the profile or the distortion
estimate will miss both stray harmonics.

### `clue_trail.cpp`

**Sound.source, AudioClip, SoundSystem**

Predict that a treasure trail clue reaches its unlock threshold at 4 m with a
relative level of 0.0791.

The voice becomes active with load disabled on the clip, and its reported level
excludes clip gain. Multiply by gain to predict range and check media readiness
separately before treating the cue as audible.

### `inkjet_dose.cpp`

**BufferAudioSource, SoundSystem, AssetResolver**

Integrate synthetic nozzle flow and measure a 2 pL ink dose after the second
calibration load.

An inline buffer suppresses URL resolution even with load enabled. Clear the
inline samples before switching to a calibration URL and track refresh time from
the first tick with a URL and load enabled.

### `lighthouse_battery.cpp`

**BufferAudioSource, MetadataFloat, RuntimeSession**

Estimate 70 J of lamp energy across 5 s of operation including a dark lead-in.

The clock reports 5 s of active time without distinguishing the initial samples
from the repeated middle section. Convert loopStart and loopEnd from source
seconds to sample indices and wrap only after the first pass reaches the end
marker.

### `spelling_bee.cpp`

**AudioClip, Sound.source, SoundSystem**

Measure 1.5 s cut from a 3 s spelling prompt when a judge pauses the round.

After the master fails once, refresh asks the selected booth copy first even when
the master recovers. Check duration_changed after refresh and reserve enough wall
time for both the revised prompt and any pause.

### `mars_thermogram.cpp`

**MovieTexture, TextureProperties, decodeMovieCandidates**

Sample a planetary thermal map just beyond its edges and recover 170 K in the
north and 160 K in the south.

The node reports repeatS false while TextureProperties makes the extracted movie
repeat horizontally. Use the material sampler to wrap longitude and clamp latitude
when querying the decoded pixels.

### `sign_dictionary.cpp`

**MovieTexture, SceneExtractor.movies, MetadataInteger**

Cache five distinct frames of an 8 fps signing lesson and avoid two stale lookups
through a pause and a loop.

A refresh changes the lesson while the paused decoder still requests frame 4.
Include refreshGeneration in the frame key so the correction appears immediately
and survives the next loop.

### `billiard_sync.cpp`

**MovieTexture, MediaTimeSystem, SoundSystem.setMovieTrack**

Predict a cue strike click 500 ms before visible contact at 0.1875 full scale
during slow motion.

At half speed and pitch 2 the sound advances at normal speed while the picture
advances at half speed. Active pitch writes are filtered, so set pitch to 1 before
starting a synchronized replay.

## Materials and texture mappings

### `domino_bank.cpp`

**Appearance.backMaterial, backMaterialConstraintMet, transformDirection**

Flip a tabletop counter to score 15 points for red, zero on edge and 15 for blue.

The two faces share one pip mask yet credit different teams. Reuse the texture
with USE, select the visible material by the transformed normal and allow a small
tolerance for an edge-on counter.

### `courtyard_bounce.cpp`

**Material.ambientTexture, occlusionTexture, occlusionStrength**

Estimate courtyard luminance at 31.831 cd/m² in a recess and 76.394 cd/m² in the
open.

The cyan sky mask has zero red yet the recess still receives a quarter of the
unoccluded light at strength 0.75. Read red alone and interpolate from full
visibility before multiplying by ambient reflectance.

### `bowling_lane.cpp`

**Material.specularTexture, shininessTexture, blended**

Measure a lane finish's red reflection half angle at 16.7437 degrees against 90
degrees on the flat lobe.

Zero alpha on the shininess map leaves the lane opaque and drives the exponent to
zero. Read the second byte of each intensity and alpha pair and handle constant
lobes before taking a reciprocal.

### `tower_curtain.cpp`

**Material.emissiveTexture, SFImage, updatedMaterial**

Meter an illuminated office facade at 60.793 W and reduce it to 10.793 W by
switching off a single bay.

A red texel with zero alpha still contributes 50 W to the Phong emission model
while blended stays false. Decode red as sRGB and refresh the power total after
material updates.

### `marquetry_cut.cpp`

**Material.diffuseTextureMapping, MultiTextureCoordinate, texcoordSets**

Compare a triangular inlay requiring 100 cm² of dark veneer with a fallback cut
requiring 300 cm².

An unknown mapping name silently selects the first layout and triples the dark
area. Validate mapping names and use the extracted texture channel when costing a
cut.

### `carton_flute.cpp`

**Material.normalTexture, normalScale, MetadataDouble**

Recover 10 mm of paper per 8 mm corrugated span and reject a damaged repeat.

Reversing the first red component changes the signed rise while preserving total
length. Integrate the signed profile alongside its length and reject a nonzero
seam before repeating it.

### `ribbed_skylight.cpp`

**PhysicalMaterial.normalTexture, normalScale, transparency, toRGBA**

Trace opposite offsets of 11.8119 mm at 50 mm depth in a ribbed skylight.

Changing preview transparency from 0.875 to zero turns off blending while the ray
offset stays fixed. Keep the measured refractive index in metadata and reserve
material alpha for compositing.

### `dune_aspect.cpp`

**UnlitMaterial.normalTexture, normalScale, writeGlb**

Classify 300 m² of steep dunes including 100 m² facing north and test a field
guide export.

The unlit guide retains its survey normals in the snapshot but GLB export reports
one unmapped texture slot. Compute slope before export and keep the source map for
future surveys.

### `freezer_curtain.cpp`

**TextureCoordinate3D, TextureTransform3D, TextureProperties, volumeLookup**

Sample a freezer air curtain at −20 °C inside, 5.5 °C on the lip and 21 °C in the
shop.

At transformed depth one the trilinear lookup assigns half its weight to the
border. Blend the sampled red channel with borderColor using the returned weight
before converting to temperature.

### `silver_assay.cpp`

**TextureCoordinate4D, TextureTransformMatrix3D, sampleVolume**

Sort three half-tonne lots at 40 g/t and find 60 g of silver above or at cutoff
and 5 g below.

The mesh returns each depth already divided by its weight, and equal weights can
leave the weight array empty. Apply the projective matrix directly to texcoords3
so that a sample on a grade boundary reaches the correct bin.

## Layers, viewports and navigation

### `wheel_truing.cpp`

**Layer.viewport, Viewport.children, viewportRegion, cameraRay**

Measure 0.8 mm of lateral rim offset, 40 px on the monitor and 0.3 mm over
tolerance.

The inner half of a 400 px side monitor starts at surface column 500. Use the item
viewport for the ruler after revealing the rim, since the layer alone doubles the
inferred pixel displacement.

### `shuffleboard_call.cpp`

**OrthoViewpoint.orientation, navigationInfo, viewpoints, cameraRay**

Adjudicate two discs against a replay stripe, with one clearing by 100 mm and the
other falling 50 mm short.

The overhead camera looks down negative Y and its nested navigation settings
extend the far limit from 2 m to 6 m. Read the bound camera after ticking and
compare the trailing edge in world Z against the stripe ray.

### `grille_sampling.cpp`

**OrthoViewpoint.viewAll, NavigationInfo, orthoBounds**

Find a minimum image width of 1250 px for two samples per 8 mm hole pitch on a
sunshade.

Automatic framing expands the square field to the 5 m diagonal of a 4 by 3 m
panel. Enable navigation and measure the fitted span after binding before choosing
the sample count.

### `comic_pan.cpp`

**OrthoViewpoint.jump, retainUserOffsets, setViewpointOffset, pick**

Zoom a comic panel to a field width of 1 m and restore the 2 m page width while
keeping the centre at 2.5 m.

Binding the close-up with jump disabled leaves the effective eye 9.5 m away from
its authored bookmark. Use the current camera for picks and retain the page offset
so the reader returns to the same panel.

### `vinyl_weeding.cpp`

**LayoutLayer.objectType, LinePickSensor.pickedPoint, postEvent**

Measure a 12 mm strip of waste vinyl and exclude the liner from the next cut.

Posting a layer change from WASTE to LINER leaves the line sensor active on the
delivery tick. Read the sensor again on the following tick before scheduling the
next cut.

### `sudoku_candidates.cpp`

**LayoutGroup.visible, Layout.scaleMode, boundingBoxDisplays**

Detect 10.5 px of spill into the next Sudoku row and fit three 18 px pencil slots.

STRETCH on both axes uses the larger side of a 90 by 60 px cell. Measure the
hidden stamp in its layout frame and constrain both sides to 60 px before
revealing it.

### `chandelier_handles.cpp`

**ScreenGroup.bboxDisplay, ScreenGroup.visible, boundingBoxDisplays**

Check drag handles on two pendant lights and measure 5 px of overlap at 600 px
versus 10 px of clearance at 1200 px.

The reused handle has two placements at different depths. Project each placement
separately and compare the resulting gap to the 6 px minimum before showing both
handles.

### `firewood_stack.cpp`

**LOD.bboxSize, LOD.center, level_changed, localBounds**

Compare an apparent load of 1800 kg at 8 m with 1350 kg in three bundles at 7 m.

At the range threshold a single solid proxy fills the two fork gaps. Check the
active level before estimating stock and sum the separate bundle volumes at close
range.

### `barbershop_queue.cpp`

**Anchor.load, visible, autoRefresh, autoRefreshTimeLimit, anchorActivationHandler**

Simulate a walk-in display that updates every 600 s and reports a final wait of 20
minutes within a 1500 s window.

A click on the hidden sign still reaches the handler with load disabled. Gate
requests on both fields and schedule refreshes in the host because later ticks
alone do not repeat the activation.

### `cyclorama_blend.cpp`

**Layer.viewport, LayerSet, cameraRay, MetadataDouble**

Measure 2.414 m of usable projector overlap on a curved backdrop and a 1.447 m gap
after doubling the feed height.

Changing each pane from wide to square reduces horizontal coverage from 126.87 to
90 degrees. Cast rays at the shared pixel boundary using each pane's aspect and
subtract both soft edges before approving a blend.

## Geographic reference frames

### `snow_water.cpp`

**ElevationGrid, Normal, FloatVertexAttribute, latticeIndex**

Estimate a lower bound of 23 m³ of water in a snow survey with one dry station and
one missing reading.

A short depth attribute fills the final station with zero, making it look dry.
Compare latticeIndex with the authored sample count before classifying zeros.

### `rally_pacenotes.cpp`

**ElevationGrid, TextureCoordinate, FogCoordinate, pick**

Locate the first dusty rally checkpoint at 13 m along the stage and reject a pick
beyond the shoulder.

At the crest the pick lies 12 m east of the start but its texture coordinate gives
13 m along the road. Use the surveyed texture distance and interpolate fogDepths
with the hit triangle weights.

### `picnic_vacancy.cpp`

**GeoMetadata, resolveGeoMetadata, AssetResolver**

Sample picnic reservations every 3 s and count 18 table-seconds of availability
before the feed expires.

Ticks alone leave the metadata callback idle even with autoRefresh set. Schedule
resolveGeoMetadata in the host and stop counting samples at autoRefreshTimeLimit.

### `trench_permit.cpp`

**GeoLocation, boundingBoxDisplays, sceneWorldBounds**

Compare a reserved excavation extending 3.319 m past a concession with the open
trench extending 1.319 m.

Hiding the location empties the render snapshot while its permit box remains
queryable. Transform the box edge into world space and measure the visible trench
separately.

### `chalk_labyrinth.cpp`

**GeoTransform, scaleOrientation, boundingBoxDisplays, tryInverse**

Lay out 16 chalk row intervals from a gate 1 m east and 3 m north of the survey
mark.

Rotating the scale axes doubles the plan depth even though the scale vector names
X. Transform both endpoints with the placement matrix and invert it to reject
marks beyond the plan.

### `marina_frontage.cpp`

**GeoLOD, inlineResolver, boundingBoxDisplays**

Compare six leased berths with four complete berths on an 18 m marina dock.

At exactly 20 m the rootless tile still shows no dock even though the lease box is
available. Wait for a snapshot inside the range and count berths from the loaded
frontage.

### `long_jump.cpp`

**GeoTouchSensor, hitGeoCoord_changed, setPointer**

Score a 775 cm long jump on a miniature pit while excluding a 1 m lateral offset.

A ray over the disabled pit produces no hover event. Enable pointing sensors and
the lane, then use the geographic axis perpendicular to the board on release.

### `capstone_imaging.cpp`

**GeoViewpoint, viewAll, camera, centerOfRotation**

Measure an overhead stone inscription at 4.619 mm per pixel after automatic
framing.

With navigation disabled, viewAll leaves the fixed camera sampling 110.851 mm per
pixel. Enable navigation and tick before reading the camera and geographic pivot.

### `atlas_credits.cpp`

**GeoMetadata, MetadataSet, MetadataDouble, JsonWriter**

Proof a historical map at a scale of 1 in 2000 with three distinct credits for
four bylines.

The JSON round trip preserves several originator entries under the same summary
key. Collect each value before removing duplicate names across sheets.

### `string_art.cpp`

**ElevationGrid, FloatVertexAttribute, latticeIndex**

Route 2 mm cord around a bent loom pin in 34.142 cm compared with 28.284 cm for
thin thread.

Adjacent triangles expand shared pins into separate mesh corners. Join edges by
latticeIndex before testing clearance and report no route when even the outer pins
reject the cord.

## Mechanical limits and constraints

### `caravan_hitch.cpp`

**BallJoint.body2, RigidBody.angularVelocity, postEvent**

Detect 25 mm/s of slip at a caravan coupling against a 10 mm/s tolerance.

During a valid turn the body origins differ in lateral velocity by 875 mm/s.
Compute both velocities at the shared anchor by adding angular velocity crossed
with the arm from each origin.

### `zoetrope_phase.cpp`

**RigidBody.finiteRotationAxis, useFiniteRotation, Mat4.rotation**

Track slit 9 through slit 0 and back to 9 in one second on a 12-slit zoetrope.

Rounding a half-pitch offset at 1/24 s would report a slit through an opaque
strip. Check the opening width after rotation and reject transverse spin before
extrapolating around a single axis.

### `abacus_carry.cpp`

**SliderJoint.stopBounce, stopErrorCorrection, MetadataDouble**

Model a virtual abacus bead that reaches 51 mm and retreats to 43.5 mm after 30
ms.

Polling 30 ms late misses the 45 mm carry threshold with bounce set to 0.25. Latch
the first crossing or use a padded stop with zero bounce for a persistent reading.

### `ferry_tray.cpp`

**UniversalJoint.body1, stop1Bounce, stop2Bounce, stop1ErrorCorrection, stop2ErrorCorrection**

Estimate ferry tray corner clearance rising from −2.50886 mm to 0.495618 mm over
100 ms.

Equal initial tilts leave unequal errors because the two stops correct different
fractions. Read each axis and its stop settings directly from the joint and
account for the tray's unequal half spans.

### `motion_pod.cpp`

**MotorJoint, enabledAxes, stop1Bounce, stop2Bounce, stop3Bounce, stop1ErrorCorrection, stop2ErrorCorrection, stop3ErrorCorrection**

Estimate 30.7031 J removed by three simulator stops and 13.9688 J with two
enabled.

Reducing enabledAxes to two leaves the third axis settings readable. Limit the
energy sum to the enabled axes and square each bounce factor when converting speed
loss to energy loss.

### `letter_flap.cpp`

**SingleAxisHingeJoint.body1, stopBounce, stopErrorCorrection, PhysicsBackend**

Predict a mail slot narrowing from 16.4667 mm to 7.12232 mm on rebound.

The first sample exceeds the nominal opening because a correction of 0.6 leaves
part of the overshoot. Use the reported angle and signed angular rate when timing
insertion of a 10 mm envelope.

### `levitation_cue.cpp`

**RigidBodyCollection.enabled, RigidBody.enabled, useGlobalGravity, bodyState**

Drop a stage moon 0.5625 m in 375 ms and reach 3 m/s under artificial gravity.

Enabling the collection leaves the disabled prop without a body state. Enable the
prop separately and restore its gravity flag at the drop cue to end the
suspension.

### `resin_trophy.cpp`

**RigidBodyCollection.bboxDisplay, RigidBody.bboxSize, boundingBoxDisplays**

Estimate 76 mL of resin around a plaque and detect a 3 mm wall against a 4 mm
minimum.

Both hidden nodes request bounds but the extractor returns just the collection
box. Read the insert centre and size directly from the nested physics body before
subtracting its volume.

### `sand_yacht.cpp`

**RigidBody.orientation, JsonWriter, Mat4.transformDirection**

Predict signed leeway of 19.6923 m and −28 m over a 96 m land yacht course after a
JSON round trip.

A velocity of 10 m/s can run entirely across the course and leave almost zero
forward speed. Project onto the rotated bow and beam and reject a near-zero
advance before computing drift.

### `rain_chain.cpp`

**BallJoint.body2, RigidBody.enabled, RigidBodyCollection.gravity**

Estimate a three-cup rain chain pulling 7.3575 N dry and 11.772 N full.

Disabling the middle cup leaves the last cup enabled but disconnected from the
hook. Start at the world joint and traverse enabled links before counting weight,
giving 3.4335 N in this state.

## Collision material and contact response

### `pasture_fences.cpp`

**Contact, geometry1, geometry2, CollisionCollection**

Price the perimeter of an L-shaped pasture at 24 fence rails for three square game
tiles.

Two samples on one join list the same tiles in opposite order. Match the geometry
references to tile indices and sort each pair before deducting shared edges.

### `key_rebound.cpp`

**Contact, contactConstraint, MetadataDouble**

Predict 4.32139 percent overshoot at 200 Hz in a spring model of a mechanical key
stop.

Doubling the simulation rate from 100 Hz doubles the equivalent stiffness while
damping stays fixed. Recompute the spring response at the chosen timestep before
accepting a setting that gave critical damping at 100 Hz.

### `penny_jar.cpp`

**CollisionSensor, ContactReporter, ResolvedContact**

Credit 10 cents to a library fund from two distinct closures of a coin flap.

Disabling the sensor drops isActive but leaves one contact in the list. Count
rising edges of isActive to avoid crediting a held or retained coin twice.

### `eraser_creep.cpp`

**CollisionCollection, ContactReporter, contactConstraint**

Predict 15 mm/min of downward creep for a magnetic whiteboard eraser with 1.5 N of
available grip.

Selecting only SLIP-1 still copies both slipFactors into the reported contact. Use
contactConstraint to resolve the inactive axis to zero and reject loads beyond the
friction limit.

### `snow_globe_fill.cpp`

**CollisionSpace, colliderFilter, buildBodyShape**

Measure 5.8764 L of liquid around a submerged model moon in a square snow globe.

With useGeometry disabled, the moon displaces a whole cube and the fill estimate
falls short by 476.401 mL. Rebuild the filter and body shape with exact geometry
before calculating the liquid order.

### `cuckoo_cam.cpp`

**CollidableOffset, buildBodyShape, boundingBoxDisplays**

Check a toy cuckoo mechanism for 30 mm of follower lift and a 5 mm release margin.

The hidden cam produces no render items but its offset still places the ball in a
compound collision shape. Transform the guide into world coordinates at each half
turn before comparing it with the ball top.

### `rug_sweeps.cpp`

**CollidableShape, buildBodyShape, Aabb**

Calculate 10.5 square metres of skipped floor when a cleaner must avoid a raised
rug edge.

A disabled runner still draws and retains its displayed buffer. Check whether
buildBodyShape produces an obstacle before excluding passes that overlap the
buffer.

### `icehouse_sawdust.cpp`

**CollisionCollection, emitCollisionProxies, localBounds**

Size the sawdust packing around two ice blocks at 62.5 L or 10 kg.

The combined scene bounds span the gap between blocks and hide 5 kg of packing.
Enable proxy extraction, reveal the collection and subtract each placed block
separately from the cell volume.

### `grate_rainfall.cpp`

**Collision, collide, boundingBoxDisplays**

Sample eight strips of a grate and estimate 15 L/h of direct rain through the
openings.

Hiding the bars leaves three ray paths blocked despite an empty render list.
Disable collision for the uncovered comparison to recover the full 24 L/h.

### `glass_bubbles.cpp`

**PickableGroup, PrimitivePickSensor, Sphere**

Find two bubbles in a glass aperture and flag a 4 mm diameter against a 3 mm
limit.

A hidden group remains pickable, and one bubble overlaps the aperture even though
its centre lies outside. Use geometry intersection for the edge test and turn off
pickable when excluding the blank.

## Volume styles and sampling

### `flux_stripe.cpp`

**BoundaryEnhancementVolumeStyle, surfaceNormals, vectorTexture**

Recover a 5 µs high pulse and a 7.5 µs low pulse from a synthetic magnetic stripe
for a duty cycle of 40%.

A rising edge and a falling edge both yield full opacity because the boundary
equation uses gradient magnitude. Read the normal texture separately for polarity
and leave the last incomplete pulse open.

### `origami_keyline.cpp`

**EdgeEnhancementVolumeStyle, ComposedVolumeStyle, volumeDescOf**

Estimate 7.73386 mm² of black ink across four folded paper regions.

The 45 degree fold receives only partial ink and a reversed flat patch stays
white. Integrate the deficit in brightness instead of counting every shaded patch
at full strength.

### `direction_beads.cpp`

**CartoonVolumeStyle, prepareVolume, traceVolume**

Size a two-sided queue curtain at 120 green beads and 120 red beads.

Stopping a front ray after one layer produces zero alpha because the first bead
faces away. Trace both layers from each side and check alpha before assigning a
colour.

### `dust_lane.cpp`

**SilhouetteEnhancementVolumeStyle, ComposedVolumeStyle**

Keep two stars visible in a nebula display where the dust lane adds 0.871974
magnitudes.

Disabling the nested silhouette leaves both dust layers active and adds 0.880456
magnitudes even on the clear sightline. Include that residual attenuation when
testing faint stars against the display cutoff.

### `duotone_marble.cpp`

**ToneMappedVolumeStyle, lightsOf, VolumeTraceOptions**

Set palette gain to 70% to keep a game marble’s red channel at 98% with two
opposed lights.

The two light contributions sum to 1.4 in red but the trace caps the channel at 1.
Compute headroom from the two palette endpoints before scaling both colours.

### `arcade_lux.cpp`

**IsoSurfaceVolumeData, bboxCenter, bboxSize, traceVolume**

Locate the first 100 lux contour 2.25 m inside a shopping arcade by bisecting the
ray length.

The displayed box begins one metre before the measured field so a ray ending at
the field entrance still returns zero alpha. Derive the gate from the authored box
and use the volume dimensions for sample positions.

### `cork_pallet.cpp`

**SegmentedVolumeData, segmentOn, volumeTexCoord**

Weigh 72 kg of cork in five visible columns and measure a 0.5 m handling gap.

A front view conceals one of the six bales and sampling beyond the stack can copy
its last column into the empty bay. Reject coordinates outside the volume and
count enabled labels at every depth.

### `charging_tariff.cpp`

**ComposedTexture3D, TextureProperties, sampleVolume**

Bill 6 kWh across noon and midnight for 110 cents.

The sampler repeats at midnight even though the texture declares repeatR false.
Read the effective flags from the extracted reference and sample the tariff steps
with nearest filtering.

### `cube_maze.cpp`

**PixelTexture3D, TextureProperties, volumeLookup**

Find a 21 mm route through a sliding bead puzzle by searching four open cells.

A step outside the starting cell reaches the solid border even though the nearest
interior texel is open. Test the border weight and colour from volumeLookup before
admitting a neighbour to the queue.

### `balcony_sales.cpp`

**ImageTexture3D, autoRefresh, autoRefreshTimeLimit, textureResolver**

Track a two-deck matinee to 150 tickets sold out of 200 seats after three
in-memory reads.

With load initially false the first snapshot makes no request and the count stays
fixed after the refresh window expires. Enable loading through the execution
context and consume the material delta after each tick.

## Lighting, shadows and projections

### `ring_toss.cpp`

**SpotLight.radius, ambientIntensity, shadowIntensity, lightFalloff, pick**

Identify six playable pegs at 450 lx and a shaded centre peg at 150 lx on a
fairground counter.

A hanging prize leaves the lightFalloff value at the centre unchanged. Test the
sightline with pick and apply the shadow fraction to direct light alone while
preserving the fill.

### `train_harvest.cpp`

**PointLight.shadowIntensity, writeField, lightsChanged**

Estimate 42 mJ harvested by a toy train in one pass and 72 mJ on an open track.

Switching off shadows leaves shadowIntensity at 0.75 in the refreshed descriptor.
Check the shadows flag before reducing the five covered stops.

### `paver_whitening.cpp`

**EnvironmentLight.shadowIntensity, irradianceCoefficients, evalIrradiance**

Identify two pale paving slabs above 40% reflectance from four green channel
readings.

The shaded pale slab reads 13 against 31 for darker paving in the open. Apply the
shade factor after evaluating the environment and reject fully dark readings
before dividing by incident light.

### `postcard_mosaic.cpp`

**RenderedTexture.dimensions, colorDepth, renderedTextures**

Size a postcard printer buffer at 40,960 bytes for grayscale and 172,800 bytes for
RGB with aligned rows.

A dimensions override produces a 257 × 128 target while the material reference
still reports 320 × 180. Allocate from the descriptor matched by node and repeat
the lookup when the default triple restores the separate fields.

### `photo_finish_strip.cpp`

**RenderedTexture.enabled, update, singleFrame**

Catch one simulated agility finish at 10 ms in a 200 Hz replay.

Disabling capture keeps NEXT_FRAME_ONLY pending through the first two ticks. Read
render on the enabling tick and retain that frame when update returns to NONE on
the following tick.

### `foam_inserts.cpp`

**RenderedTexture.depthMap, repeatS, repeatT, TextureProperties, cameraRay**

Integrate eight orthographic depth samples to measure a stepped foam insert of 3.2
L.

The snapshot includes a flat display alongside the two blocks in the offscreen
scene. Filter by renderedTexture before finding the top of each column and check
for nearest sampling at the step.

### `maze_beacons.cpp`

**TextureProjector.on, color, ambientIntensity, shadowIntensity, PixelTexture**

Decode a four-bit maze instruction changing from 11 to 3 under a flag.

An occluded sensor still projects to a white texel. Check for a blocker on the ray
before applying the blue threshold or the toy keeps the high bit.

### `pan_dent.cpp`

**TextureProjector.color, fieldOfView, ProjectorDesc.project**

Measure a 5 mm cookware dent against a 3 mm tolerance using red and blue projected
coordinates.

A sample at 310 mm falls outside the 300 mm projection limit. Require two
successful projections and a positive disparity before solving for range.

### `dart_quadrants.cpp`

**TextureProjectorParallel.global, on, projectorApplies**

Award 70 bonus points on one dartboard despite four geometric hits across two
boards.

Both placements of the same Shape map to the bonus grid although only one belongs
to its group. Check projectorApplies for each placement before accumulating
scores.

### `toast_pattern.cpp`

**TextureProjectorParallel.color, intensity, ambientIntensity, shadows, shadowIntensity**

Estimate 91.2 J reaching patterned toast under a rack versus 129.6 J in the clear.

The projected coordinates stay the same behind the rack and four squares already
have zero transmission. Intersect the rack footprint with the projected mask and
reduce only the direct term on the covered cells.

## Shaders and script interfaces

### `diving_judges.cpp`

**Script, JsonWriter, DynamicFieldStore**

Recover a platform diving score of 80 points from seven judges after a JSON round
trip.

The script body survives with loading disabled, but readField cannot find the
declared marks. Read them from the scene's authorFields and trim tied ranks by
position. Inspect the effective text via scriptSource when the writer has moved
the body to a URL.

### `scratch_foil.cpp`

**ComposedShader, SFImage, ShaderFieldBinding**

Calculate 36 square millimetres of scratch foil for three coated ticket cells.

The image binding starts with three header values and stores each RGBA pixel as
one integer. Skip the width, height and component count before masking the low
byte, where 127 and 128 fall on opposite sides of the coating threshold.

### `coaster_speed.cpp`

**ShaderProgram, MFTime, writeField**

Recover a coaster speed of 24 metres per second across two beams spaced 6 metres
apart.

At 1700000000 seconds the shader descriptor rounds two times a quarter second
apart to the same float. Subtract the first pulse in double precision and upload
the relative times. Keep the local vertex body in XML or JSON when loading is
disabled. A ClassicVRML round trip leaves this display without an active program.

Same process · XML — Same output, JSON — Same output, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Check failed.

### `turn_rations.cpp`

**ScriptEngine, SaiContext, Script.autoRefresh**

Credit 12 crates over three turns of a tabletop supply game with a one-command C++
rules engine.

A live reduction to one crate disappears when the five-second refresh
reinitializes the script with four crates. Keep cumulative stores outside the
script and include the turn exactly at the ten-second deadline.

### `chalkboard_cache.cpp`

**PackagedShader, UrlRefreshSystem, MetadataInteger**

Budget 126 KiB for three editions of a six-line pub menu during a simulated
display session.

After the board sleeps for six seconds, two elapsed refresh intervals produce only
one new generation. Count generations for the cache and check shader selection
separately because this package remains unselected.

### `fan_banner.cpp`

**ShaderPart, ComposedShader, activate**

Hold the home sponsor's banner for 1.5 seconds after its replacement arrives.

The fragment resolver supplies a new colour at two seconds but the linked shader
still shows the home colour. Post activate to the composed shader on approval and
inspect the resulting stage. Check that both stages survived import before
activating. The disabled vertex stage cannot use its converted data URL in
ClassicVRML.

Same process · XML — Same output, JSON — Same output, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Check failed.

### `piano_roll_gauge.cpp`

**ShaderProgram, RefreshScope, ProgramShader**

Change the tracker guide on a player piano roll from 32 to 48 tracks across 192
pixels.

Repeated snapshots can ask the resolver for the same ruler URL even after the
four-second refresh window closes. Cache the source and advance the pitch only
when RefreshScope reports a newer generation.

### `dowel_orders.cpp`

**ProtoInstance, fieldValue, expandedSources, VrmlWriter**

Send two cuts totalling 1.75 metres to a saw bench, allow 6 mm for the kerf and
pick another metre from stock.

The stock rod and a custom one both expand to cylinders one metre high after a
ClassicVRML round trip. Check the original fieldValues through expandedSources to
retain an explicit request equal to the default.

### `washer_spin.cpp`

**ComposedShader, buildBindingPlan, MFFloat**

Measure 0.883883 millimetres of RMS vibration in a washer drum preview.

The binding planner treats stroke[1] as unknown even when the author declared the
array. Supply the base name or stroke[0] at the first uniform location and use the
binding's element list.

### `rope_verdict.cpp`

**Script, ScriptSystem.scriptSource, VrmlWriter**

Recover the left team's tug-of-war win on pull seven despite a final offset of
only 40 centimetres.

After conversion from JSON to ClassicVRML the script's sourceCode is empty and the
replay lives in an inline URL. Use scriptSource to recover the commands and retain
the first crossing despite the last counterpull.

## Engineering drawing and point clouds

### `glyph_kerning.cpp`

**LineSet, Color, Normal, FloatVertexAttribute**

Pair two inked outlines by height and find a kerning adjustment of −7 font units
at row 300.

The two LineSet strokes traverse opposite directions and each middle sample
appears twice in the index stream. Match colors to glyphs and compare their
spread-adjusted edges at equal heights.

### `boardwalk_studs.cpp`

**PointSet, FogCoordinate, Normal, FloatVertexAttribute**

Find three directional lights at or above 30 mcd and a 14 m gap through salt
spray.

Giving five studs four fog depths repeats the last depth of 0.75 on the fifth
light. Use the expanded fogDepths stream and clamp the facing cosine to zero so a
backward lamp contributes no signal.

### `pedway_interchange.cpp`

**IndexedLineSet, sourceCoordIndex, Normal, FloatVertexAttribute**

Place one transfer label 8 px above a shared atrium while keeping two overlapping
passages separate.

A shared station appears in two polyline runs, while distinct floors share
identical XY coordinates. Group route colors by sourceCoordIndex before applying
the label offset along the normal.

### `comet_plates.cpp`

**IndexedFaceSet, Tangent, FogCoordinate, pick**

Register a comet on two plates with east offsets of +4.5 and −3 arcsec and check a
third sample at 87.5% haze.

Reversing normalIndex also reverses the tangent lookup while pixel offsets follow
coordinate indices. Read the expanded tangent and offset at each picked corner and
interpolate the corrected vectors with the hit weights.

### `tangram_flip.cpp`

**TriangleSet2D, FillProperties, MeshData**

Check a puzzle with two plain quarter pieces and a 32 cm² reversible half on an 8
cm board.

A clockwise cut comes back facing positive Z along with the counterclockwise cuts.
Determine sidedness from mesh.solid and reserve the hatch flag for the printed
pattern.

### `cash_buffer.cpp`

**ClipPlane, writeField, RenderDelta**

Apply a zero-balance mask to a bookshop ledger and find 36 of 60 hours covered.

Enabling the plane replaces the chart placement while all five line segments
remain in its mesh. Refresh the item from the delta and intersect each time span
with the plane before counting hours.

### `tumbling_review.cpp`

**Shape.visible, Rectangle2D, worldTransform**

Reveal two contact patches and separate an exact boundary touch from a 12.5 mm
overrun.

Hidden footprints are absent from the initial snapshot and both reuse the same
local rectangle. Reveal the shapes, tick and test each corner with its placement
transform so the rotated heel gets its true width.

### `parking_guides.cpp`

**LineSet, Color, FogCoordinate**

Compute minimum display gains of 2× and 5× for two parking guides and flag a third
as blocked.

Three strokes produce four index pairs, and full fog reduces the last endpoint to
zero. Follow shared indices to retain the weakest sample per stroke and flag zero
signal before dividing.

### `fondant_dots.cpp`

**PointSet, Matrix3VertexAttribute**

Measure 56.55 mm² of rolled sugar dots and a single 0.5 mm overhang.

The sheared dot retains its original area but crosses the strip edge. Read each
nine-component attribute with its full stride and use the first row length for
horizontal reach.

### `grout_budget.cpp`

**IndexedLineSet, FloatVertexAttribute**

Integrate two tapered terrazzo joints and fill exactly two 75 mL tubes.

Even with linear width and depth, averaging endpoint areas misses 10 mL. Read
paired dimensions through the emitted indices and include the midpoint area in
Simpson’s rule.

## Gestures, motion curves and controls

### `causeway_clock.cpp`

**SplineScalarInterpolator, MetadataDouble, Transform**

Replay a 12 h tide and measure the causeway clearance falling from 1.75 m to −0.75
m across midnight.

At 13.5 h the closed curve returns its final level and suggests 0.5 m of dry
clearance. Reduce elapsed time modulo the period before posting set_fraction.

### `grip_spring.cpp`

**SplineScalarInterpolator, keyVelocity, normalizeVelocity**

Sample a virtual controller spring over 8 mm of travel and estimate 41.7188 mJ of
work after limiting force.

Normalizing the opposing endpoint slopes produces an 8.53125 N sample between keys
of 0 and 8 N. Check intermediate samples and cap force before integrating the
stroke.

### `cookie_stamp.cpp`

**SplinePositionInterpolator2D, closed, MetadataFloat**

Estimate 5 g of icing from an eight-sided tracing of a cookie with an area of 20
cm².

A closed spline through a 4 cm square bows 0.5 cm outside each edge at the
midpoint. Include intermediate points when estimating the stencil margin and
coating area.

### `bond_wire.cpp`

**SplinePositionInterpolator2D, keyVelocity, normalizeVelocity**

Estimate the stock needed for a wire arch at 9.75277 mm using sixteen straight
spans.

Normalizing the unequal tangents gives a symmetric 2 mm rise but two spans measure
just 8.94427 mm and accept a short piece of wire. Refine the path before comparing
length against the 9.4 mm stock allowance.

### `dome_slit.cpp`

**SquadOrientationInterpolator, normalizeVelocity, SFRotation**

Measure 196.35 mm of drift halfway through a nominal pause in an observatory dome
rotation.

Two consecutive 90 degree keys still permit a 5.625 degree overshoot with either
setting of normalizeVelocity. Hold the last orientation explicitly for a
stationary slit.

### `thumb_shifter.cpp`

**PlaneSensor, axisRotation, autoOffset, setPointer**

Shift a virtual bicycle from first to fourth gear using strokes of 20 mm and 12
mm.

Turning the tracking axes by 90 degrees makes the sensor’s X limit constrain
vertical travel. Subtract the retained 10 mm offset from the reported Y value
before counting clicks on each stroke.

### `mug_handle.cpp`

**SphereSensor, offset, enabled, Mat4**

Check a mug handle against a cubby lip and find a 5 mm collision in the preview
with 40 mm of clearance in the stored pose.

Disabling the trackball mid-drag clears isActive without saving the preview into
offset even with autoOffset enabled. Restore the stored rotation explicitly on
cancellation.

### `roof_shadow.cpp`

**TransformSensor, targetObject, position_changed**

Estimate a solar row’s output at 0 W in full shade, 100 W in partial shade and 200
W at edge contact.

At 2 m separation the model panel touches the shadow boundary and isActive stays
true despite zero overlap area. Intersect the two spans to calculate the shaded
fraction.

### `hideout_bonus.cpp`

**ProximitySensor, enabled, setViewerWorldPose**

Score one hide-and-seek bonus from separate stays of 2 s and 3 s.

Disabling the tent while occupied emits an exit and reactivation starts a new
stay. Use the sensor’s crossing timestamps because the final movement ends at 16 s
but crosses the boundary at 13 s.

### `hex_socket.cpp`

**TransformSensor, orientation_changed, Mat4**

Fit two of three puzzle peg poses into a rotated hex socket with 1.5 degrees of
angular tolerance.

The sensor stays active even when the peg is 30 degrees out of alignment. Measure
the reported local rotation modulo the socket’s 60 degree symmetry before
accepting a fit.

## Splats and image-based lighting

### `pinwheel_bead.cpp`

**GaussianSplats, splatColor, MetadataInteger**

Recover three flashes per turn from 24 views of a faceted bead at 15.1051% red
modulation.

Capping the evaluator at degree two reduces the triple frequency to less than
0.00001% despite lower frequency colour changes. Keep degree three for the bead
and sample more than six times per turn to resolve that component.

### `wool_pilling.cpp`

**GaussianSplats, boundingBoxDisplays, pick**

Locate a wool pill 0.5 mm high with five hits across 21 loupe samples.

Turning visibility off removes the draw item but the centre ray still hits the
hidden pill with pointer events enabled. Gate picking separately and use the
authored 8 mm box for scan extent alone.

### `bifacial_yield.cpp`

**Background, skyAngle, groundAngle, postEvent**

Integrate front and rear light on a synthetic bifacial panel for 562.5 effective
W/m² against black.

Raising transparency to one leaves the two ramps capable of contributing 600 and
150 W/m² before compositing. Weight both hemisphere integrals by the remaining
opacity to make the fully transparent reading zero.

### `submarine_set.cpp`

**TextureBackground, PixelTexture, MetadataFloat**

Meter red in a miniature submarine set at 63.33% above and 22.5% below against a
60% ceiling.

The lower face carries a full red byte despite having zero alpha. Read the fourth
component separately and composite each face over the attenuated water gradient.

### `bridge_inlay.cpp`

**GeneratedCubeMapTexture, environmentDirection, generatedCubeMaps**

Resolve a 20 mm bridge inlay at 2.56 texels on a full face and 1.28 texels on the
first mip level.

Two quarter turns invert the light frame while the generated capture retains world
axes. Pass the texture to environmentDirection to aim the bottom ray at the deck
and use full resolution for the two texel cutoff.

### `beacon_sweep.cpp`

**ImageCubeMapTexture, cubeFacesOf, autoRefreshTimeLimit**

Track a model snowplough beacon through three captures at 7.5 rpm.

The source moves left after the 4.5 second refresh window but the decoded cube
still shows the back face. Stop the timing interval at the last observed
transition so the frozen sample cannot lower the estimated speed.

### `vellum_balance.cpp`

**ComposedCubeMapTexture, irradianceCoefficients, projectIrradiance**

Neutralise an orange cradle in a vellum light tent using 62.29% red gain and 120%
blue gain.

Projecting the wall bytes directly raises the red gain to 85.81% with the same six
faces. Decode the sRGB values before comparing the constant harmonic across
channels.

### `observatory_aperture.cpp`

**Background, TextureBackground, set_bind, unit**

Measure a cloud recorder aperture shrinking from 3.14159 sr to 0.841787 sr under a
rain hood and returning on retraction.

The runtime converts degree stops to radians and the threshold sits between the
final two colours. Interpolate those stops in the active background and feed the
result directly to cosine.

### `velvet_seam.cpp`

**GaussianSplats, sphericalHarmonicsDegree2Coef3, splatColor**

Pick a velvet curtain patch with a 2.62 percentage point peak red mismatch against
41.95 for the other cut.

The head-on colour gives a perfect tie because the mixed XZ term vanishes. Include
both aisle views and compare the largest error against the three percentage point
limit.

### `beanbag_tiles.cpp`

**ComposedCubeMapTexture, bottomTexture, TextureProperties**

Score a four-throw beanbag round at 9 points with 5 on the boundary and zero 1 cm
beyond.

At the right edge the raw column equals the width of the two-texel mat. Reject
off-mat landings before clamping in-range indices so a miss cannot inherit the
last tile score.

## Asset refresh and resource policies

### `gem_girdle.cpp`

**InlineGeometry, IndexedFaceSet, MetadataBoolean**

Measure an inclination of 36.8699 degrees on the exposed crown facet while
excluding the masked facet.

The faceted import resets the source crease angle of 3.14 radians to zero. Read
normals from the expanded mesh and fetch the exposure mask separately from the
InlineGeometry DEF.

### `lathe_runout.cpp`

**InlineGeometry, MetadataDouble, RuntimeSession**

Detect 0.4 mm of radial runout in four lathe profiles against a 0.3 mm limit.

Leaving load off for two seconds does not consume the 0.75 s refresh window. Start
timing when loading begins and include the sample exactly at the limit before
freezing the reading.

### `bowling_blacklight.cpp`

**Inline.global, MetadataFloat, lightFalloff**

Estimate spill from a novelty lamp onto a neighboring bowling lane at 2 m,
measuring 100 simulated detector counts.

The lamp is global in its own file yet the adjacent lane reports zero until the
containing Inline is global too. Query lightsOf for each pin before applying
distance attenuation.

### `banquet_leaf.cpp`

**Inline.visible, bboxDisplay, MetadataInteger**

Reserve a 1.25 m banquet aisle while previewing a hidden table leaf and seat three
extra guests along it.

A hidden Inline still fetches its model and reports a 2.5 m display box while the
snapshot contains no table. Use the display box for reservations and the deployed
2.25 m edge for seating.

Same process · XML — Check failed, JSON — Check failed, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `springboard_camera.cpp`

**LoadSensor, Anchor, Viewpoint**

Measure a one-frame delay at 50 fps between selecting a springboard side view and
receiving its replay signal.

An Anchor with load disabled still reaches the ready state when the named
viewpoint binds. Keep ticking after bindTime and use the sensor's loadTime for the
first confirmed frame.

### `wallpaper_repeat.cpp`

**InlineResolver, InlineWarning, MetadataFloat**

Size a wallpaper drop for a 2.6 m wall, comparing four 0.75 m repeats with six 0.5
m repeats.

X3D 3.3 passes both pattern URLs together while 4.1 checks individual candidates
and rejects the Full declaration under Immersive. Handle both resolver call shapes
and inspect capability warnings before pricing the selected repeat.

Same process · XML — Check failed, JSON — Check failed, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `nesting_dolls.cpp`

**Inline, LoadSensor, MetadataDouble**

Find 1 mm of interference between an offset nesting doll and the inner surface of
a 3 mm shell.

The outer doll appears in the snapshot while its nested insert is pending. Wait
for the sensor watching the outer Inline and resolve the insert relative to the
shell directory before checking fit.

### `tart_counter.cpp`

**InlineGeometry, JsonWriter, MetadataSet**

Recover five reservations from a JSON order and measure 47.1239 cm of piping on a
pear tart.

The loaded cylinder carries no order metadata and the JSON reader requests the tin
again. Retain the resolver and retrieve the order by the original InlineGeometry
DEF, keeping the batch tag separate from the slice list.

Same process · XML — Check failed, JSON — Check failed, ClassicVRML — Check failed.

Fresh process · XML — Same output, JSON — Same output, ClassicVRML — Same output.

### `cadastral_levy.cpp`

**LoadSensor, GeoMetadata, assetResolverWithBase**

Combine a parcel mask and survey scale to assess 250 EUR on 100 square metres.

The shared parcel URL resolves as a texture while its scale is pending, leaving
progress at 50 percent. Key resource delivery by base, kind and URL and wait for
both responses before computing area.

### `times_table.cpp`

**Anchor, MetadataString, MetadataInteger**

Score one point from three multiplication answers in a 6 s drill with one late
release.

A press just inside the final round still activates the link at the 6 s deadline.
Check release time against the host's cutoff before using the refresh interval to
index the answer list.

## Curved surfaces, forces and emitters

### `glaze_curtain.cpp`

**SurfaceEmitter, ParticleFrame, IndexedFaceSet**

Measure pastry icing delivery across a 25 cm gap and count 10 g at cutoff and 20 g
after transit.

Switching the emitter off leaves all 40 parcels in flight and another 5 g arrives
in the next 125 ms. Count crossings at the belt and keep ticking after the cutoff.

### `chaff_duct.cpp`

**VolumeEmitter, WindPhysicsModel, ParticleFrame**

Measure 176 of 773 paper scraps reaching the duct air speed of 1 m/s after at
least 0.774 s of acceleration.

Extending the pressure calculation across a full second predicts 1.2923 m/s. Cap
the prediction at the wind speed and exclude the end regions where reflections can
change direction.

### `air_table_puck.cpp`

**ForcePhysicsModel, ExplosionEmitter, ParticleFrame**

Drive a miniature puck with opposite 250 ms pulses and stop it 0.625 m from its
starting point.

Disabling the first force leaves the puck coasting at 0.5 m/s for a full second.
Apply a matching reverse impulse and sample velocity again before recording the
resting position.

### `relief_glazing.cpp`

**NurbsSet, NurbsPatchSurface, MetadataDouble**

Fit glass over a relief using 65 mm of depth with an air gap against 125 mm from
the declared box.

A hidden set with its box display off still leaves the separately placed relief in
the snapshot. Inspect the Shape mesh for actual peaks before rejecting a 70 mm
spacer.

### `tidal_gate.cpp`

**NurbsSurfaceInterpolator, observe, postEvent**

Calculate a submerged gate pad load of 142.203 N at 45 degrees and 201.105 N at
the sill.

The middle control column carries a weight of 0.707107 even along the straight
axle. Premultiply all three coordinates and check the axial station stays at 3 m
through the arc.

### `stipple_cam.cpp`

**NurbsPatchSurface, MetadataInteger, RuntimeSession**

Sample the periodic profile of a leather stippling cam with 1.716 mm stroke and 60
taps/s.

The two ends of the texture interval represent the same follower dip. Merge the
duplicate endpoint and compare neighbours cyclically to recover all four dips.

### `tunnel_spoil.cpp`

**NurbsPatchSurface, MetadataDouble, RuntimeSession**

Integrate the end section of a 30 m bore and estimate 114.989 cubic metres of
loose spoil requiring 15 loads.

An eight-chord preview undercounts the haul by two trucks despite a closed rim.
Increase the periodic tessellation and check the volume against the quadratic
section before rounding to loads.

### `sand_sculpture.cpp`

**NurbsSweptSurface, NurbsCurve, NurbsCurve2D**

Estimate 10 L of unstable sand on a curved mould for one mix and 0 L for a higher
friction mix.

A 20 mm vertical layer covers a smaller horizontal footprint than the inclined
surface area. Project each triangle onto the horizontal plane before scaling by
layer depth.

### `clepsydra_marks.cpp`

**NurbsSwungSurface, NurbsCurve2D, MetadataInteger**

Graduate a water clock at 49, 78 and 99 mm with overflow at 183.26 s.

Equal steps along the profile hold increasing volumes as the radius grows.
Integrate successive frusta and stop at the rim before placing a fourth minute
mark.

### `mobile_balance.cpp`

**NurbsTrimmedSurface, NurbsTextureCoordinate, Contour2D, ContourPolyline2D**

Locate the suspension line of a 23 g mobile at 104.348 mm after printing a
gradient on the film.

The closing vertex repeats the first bead and a uniform coating leaves the
predicted balance at 100 mm. Count one bead per outgoing edge and integrate the
texture gradient into the first moment.

## Earlier collections

The [original ten](index.md#domain-integrations), [domain explorations](explorations.md),
[extreme cases](extremes.md), [SDK integrations 111–160](frontiers.md) and
[node coverage cases](coverage.md) have their own notes. The [application workflows](workflows.md)
cover programs 211–410. All six groups are included in these measurements.
