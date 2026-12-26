---
title: Extreme cases
summary: Fifty standalone SDK applications that expose measurement, timing and data exchange limits.
tags: [reference, examples, runtime]
updated: 2026-12-26
related:
  - index.md
  - explorations.md
---

# Extreme cases

Each program in this collection runs an offline experiment and checks a
domain result using a synthetic fixture. Some deliberately try an approach
that gives a misleading answer before checking a correction. The observations
are specific to these inputs. They include normal consequences of finite
precision, X3D semantics and assumptions made by the host.

## Running the experiments

From the repository root, run just these 50 programs with verbose output.

```sh
cmake --preset dev
cmake --build build --target x3d_extremes --parallel 4
ctest --test-dir build -L extreme -V
```

Each filename below refers to `examples/integrations/`. Build a single case
by prefixing its stem with `x3d_integration_`. For example, verify an entire
65,537-point optical trace before and after glTF exchange.

```sh
cmake --build build --target x3d_integration_fiber_trace
./build/x3d_integration_fiber_trace
```

The [full suite](index.md#domain-integrations) also includes the original
ten hosts, [50 domain explorations](explorations.md) and the
two groups covering [SDK integrations 111–160](frontiers.md)
and [node coverage](coverage.md).

## Where to start

- **Missing objects.** Compare `muon_chamber` and `fiber_trace`. A graph walk
  can return a plausible subset of a detector. A mesh over its vertex limit
  can disappear completely. Check `truncated` before using either quantity.
- **Unexpected precision loss.** Compare `ice_core` and `pulsar_clock`.
  Subtract a local depth or time origin while the original precision is
  available. Converting an already rounded difference cannot recover the
  missing layer or separate two events.
- **Plausible but incorrect projections.** In `lunar_crater` a level rim
  acquires more than four metres of apparent relief. Check which body
  defines up before using a geospatial transform.
- **A display curve changes a decision.** In `yield_curve` the same quoted
  rates give two different prices between maturities. Make the interpolation
  rule explicit before using a chart for a financial calculation.

- **Missing changes.** In `seismograph`, the source has the 10 ms sample
  while a routed chart still shows 0 ms. Batch the recorder window before
  posting it. In `escapement`, use intermediate keys to make each rotation
  unambiguous before reconstructing a multi-turn signal.
- **Wrong distances.** In `cave_section`, one placement can contain both
  roof and floor, yet `pickAll` returns only the nearest surface for that
  placement. In `high_wire`, the default curve samples miss a sharp change
  of slope. Decide which intersections or knots the measurement requires.

## Detector arrays and optical diagnostics

### Cosmic-ray detector (`muon_chamber.cpp`)

Count the readout channels of a 16 × 16 × 16 cosmic-ray detector and check that
every cell occupies a unique lattice point.

With 512 walk visits the extractor emits 162 cells and sets `truncated`. Each
occurrence of the shared row and layer consumes traversal work. Reject partial
inventories and count each physical address once. A complete walk gives 4,096
inputs on 64 boards.

### Optical fibre trace (`fiber_trace.cpp`)

Locate a 0.75 dB splice loss at 49,200 m on a fibre trace before and after GLB
exchange.

A 65,536 m line sampled every metre requires 65,537 points with both endpoints.
A vertex cap of 65,536 drops the entire item and sets `truncated`. Allow the
endpoint and preserve the full index width through the export.

## Polar research

### Ice core chronology (`ice_core.cpp`)

Date ice samples at 25 m and 2500.000125 m to 125 and 100002.5 years before
present, and decline to date samples beyond the measured core.

At 2.5 km depth, two markers 50 micrometres apart had zero separation in
Coordinate.point. RuntimeSession converted the markers to metres but left
MetadataDouble values in the recorded units. Apply the header conversion factor
to the double-precision depths alone and interpolate age between them.

### Midnight sun (`polar_day.cpp`)

Project a 2 m pole's shadow at 80 degrees north, expecting about 5.42 m north at
noon and 458.36 m south at midnight.

The transformed DirectionalLight had a vertical component of 5.96e-8 at the
geometric horizon, so an exact zero test missed it. Reject rays with
worldDirection.y at or above -1e-6 before projecting the pole tip onto level
ground.

### Glacier rift (`glacier_rift.cpp`)

Measure a widening glacier crack as its centreline grows from 11 to 15 m and its
opening grows from 21 to 66 square metres, passing through 40.5 square metres
halfway.

The first snapshot showed the static 10.5 square metre footprint even though the
first CoordinateInterpolator key describes 21 square metres. Send set_fraction
at zero, tick the session and apply delta before measuring the first survey.

## Markets and trade

### Yield curve (`yield_curve.cpp`)

Price a $10,000 repayment due in two years at a linearly interpolated rate of 10
basis points and verify a present value of $9,980.02.

With rising quotes of −10, 30 and 390 basis points, SplineScalarInterpolator
gives −15 basis points at two years, overstating the value by $50.03. Use
ScalarInterpolator for the desk’s linear pricing rule and check between quoted
maturities.

### Freight auction (`auction_floor.cpp`)

Raise a freight offer until two carriers accept $875 at three seconds and award
the contract to Mast for faster delivery.

Sending a button release directly to TimeTrigger fires triggerTime at one second
and freezes the offer at $825 without a bidder. Route only
BooleanFilter.inputTrue to the trigger so the clock stops on acceptance.

### Trade flows (`trade_flows.cpp`)

Check three trade ribbons against a ledger and recover $175 million in annual
trade from twelve consistently oriented triangles.

IndexedTriangleStripSet extraction expands 18 interleaved source points to 36
mesh vertices, so mesh vertex numbers lose the original port order. Follow each
triangle corner through sourceCoordIndex to recover its ledger row and check
signed area even for the westbound route.

## Astronomical timing and cartography

### Solar occultation (`eclipse_strip.cpp`)

Measure the fraction of the Sun hidden in seven synthetic exposures, from zero
at first contact to 39.10% one solar radius apart and 100% at alignment.

Summing the 64 triangles extracted for a Disk2D of radius 16 arcminutes loses
0.160559% of the circular area. Build circular masks from outerRadius and the
two world positions, then check them against the exact overlap of two equal
circles.

### Pulsar timing (`pulsar_clock.cpp`)

Fold eight photon arrivals into a pulsar’s 2 ms rotation and accept the four
inside a 1.5 microsecond window, including one exactly on a cycle boundary.

At the start of 2300, adding one or two microseconds to the Unix epoch value
gives the same TimeSensor reading of 1.90735 microseconds past the start.
Subtract the observation epoch in integer microseconds before converting to
seconds. Open the BooleanSequencer gate at fractions zero and one to include the
exact boundary.

### Lunar crater survey (`lunar_crater.cpp`)

Check 32 points around a crater enclosing the lunar north pole and recover a
level rim 86.8693 m below the central tangent plane.

With lunar Cartesian coordinates, GeoOrigin with rotateYUp enabled uses an Earth
normal and produces 4.1809 m of apparent relief across the rim. Leave that
rotation off and project the rebased mesh onto the radius of the spherical Moon.

## Language and conservation

### Braille press (`braille_press.cpp`)

Proof three Unicode Braille cells against a mirrored embossing die and verify
seven raised dots per face, each 0.5 mm high, with a blank middle cell.

All 14 picks returned the same reused Shape, and worldTransform on that node
matched only one pin position. Scan all eight positions in each cell and use the
individual hit points to check height and reconstruct the mirrored pattern.

### Manuscript imaging (`palimpsest.cpp`)

Recover a six-pixel letter L beneath a later pen stroke by comparing visible and
near-infrared scans of a manuscript fragment.

Omitting the second MultiTexture mode gave MODULATE, which selected 16 pixels at
the host’s threshold of 50. Set REPLACE for visible light and SUBTRACT for
infrared, then subtract visible from infrared to isolate the old ink and reject
a bright speck.

### Acoustic phonetics (`vowel_chart.cpp`)

Measure a 400,000 Hz² vowel triangle and recover a sample’s first two formants
of 400 and 1,300 Hz from a chart click.

The SDK returned the hit in world coordinates, where the reversed chart axes
give F1 three times the scale of F2. The closest plotted vowel was /u/. Apply
the inverse world transform before measuring distance in hertz to identify /a/.

## Paper, clocks and ceramics

### Paper fold (`paper_fold.cpp`)

Fold a paper corner over a pencil mark and check that a 24.495 mm gap at 120
degrees closes with the printed face down at 180 degrees.

At full closure, pickAll returned both layers and placed the flap 0.00000124 mm
below the sheet. Identify each layer by its Shape, allow 0.001 mm for contact
and check the sign of the face normal.

### Clock escapement (`escapement.cpp`)

Follow 135 beats of a longcase clock and verify that 2.25 escape wheel turns
move the minute hand 13.5 degrees.

With only 0 and 360 degree keys, OrientationInterpolator took the shorter arc
and moved the painted tooth just 0.0000025 degrees after 15 beats. Add
quarter-turn keys and accumulate signed changes in bearing across the 180 degree
wrap before applying the gear ratio.

### Kiln shrinkage (`kiln_shrinkage.cpp`)

Predict how uneven shrinkage in a kiln reduces a vessel's brimful capacity from
1013.33 to 693.12 mL, a loss of 31.6%.

With endCap disabled on the Extrusion, summing tetrahedra from the foot of the
unfired vessel gave only 533.33 mL. Use the transformed triangles and place the
common apex in the rim plane so the missing water surface contributes zero
volume.

## Subsurface surveying

### Cave section (`cave_section.cpp`)

Measure a cave passage with a 32 square metre cross-section and 7 m of headroom
at the centre, and flag a station outside the survey.

With roof and floor in one IndexedFaceSet, pickAll reported one hit even where
the ray crossed both surfaces. It returns the nearest surface of each placement.
For a single air gap, cast a second ray from beneath the floor and subtract the
two elevations.

### Seismic strip chart (`seismograph.cpp`)

Plot a 100 Hz earthquake record, find peak ground velocity of 7 mm/s at 50 ms
and check that the next eight quiet samples clear the chart.

Posting two Coordinate updates before one tick left the recorder at 10 ms and
its routed chart at 0 ms. The ROUTE fired only once that tick. Buffer each burst
and post the complete window once per frame.

### Karst drainage (`karst_drain.cpp`)

Follow two streams through limestone fractures and check that 12 L/s divides
between two springs at 4.8 and 7.2 L/s while a clay-sealed branch stays dry.

The three IndexedLineSet polylines produced eight mesh vertices for six surveyed
stations, with three copies of the junction. Use sourceCoordIndex to reconnect
the segments, then orient them downhill in world space before splitting the flow
by slope and permeability.

## Archival formats and transport

### Ship log (`ship_log.cpp`)

Recover 1,750 metres of logged travel across two watches, including a stationary
interval and excluding a 9 km gap.

The in-memory gzip loader rejected a 404-byte input limit even though the
delivery was only 176 bytes. Allow space for the delivered bytes plus 229 bytes
of expanded text. At 405 bytes the log loaded, and a separate checksum error
produced ParseError.

### Coin hoard register (`coin_hoard.cpp`)

Match two excavated coins to their findspots after a JSON exchange and a change
in tray order, verify 6,845 mg in total and flag a duplicate accession.

CanonicalXmlWriter produced identical XML after the JSON exchange, but reversing
the two records changed the canonical XML because MetadataSet retains their
order. Index the records by accession number and compare each findspot and mass
independently of tray position.

### Microfilm reader (`microfilm.cpp`)

Read the four corner marks on each test frame and recover serials 5 through 8 in
reading order.

With TextureTransform scale set to 0.5, a horizontal translation of 0.5 moved
the gate just one pixel, mixing frames 7 and 8 into serial 14. Use whole-frame
offsets because translation precedes scaling, then read the updated mesh
coordinates after each tick.

## Sports engineering

### Curling score (`curling_house.cpp`)

Score three curling finishes with a red stone just 0.50 mm inside the house. Red
scores two, a tie leaves the end blank and yellow scores one.

With the stone facing the middle of a Circle2D chord, the rendered boundary
shows a 1.70 mm gap. Transform the authored radius and Disk2D outerRadius into
metres and compare distances from the centre, allowing one micrometre for ties.

### High wire (`high_wire.cpp`)

Measure a high wire carrying a walker 8 m along a 24 m span. The wire sags 1.80
m and measures 24.308245 m along its curve.

The ten default NurbsCurve segments skip the repeated knot beneath the walker,
losing 108 mm of sag and 19.47 mm of length. Choose 384 segments so one sample
lands exactly a third of the way across, then check the length by integrating
both parabolic arcs.

### Velodrome (`velodrome.cpp`)

Estimate speeds of 39.431, 45.250 and 51.312 km/h from three bicycle leans on a
23 m bend banked at 35 degrees.

The centre cameraRay points west in all three trials, even as the rider rolls
from 28 to 42 degrees from vertical. Transform world up and the track normal
through the camera view matrix to separate absolute lean from the angle to the
boards. Use absolute lean in the steady turn calculation.

## Geometric puzzles

### Möbius band (`mobius_band.cpp`)

Trace the single boundary of a Möbius band and verify that its 128 edges circle
the axis twice with one reversal of triangle winding.

At a seam 45 degrees around the band, the generated normals at coordinate 0 on
the two seam triangles had a dot product of 1. Recover each corner’s original ID
with `sourceCoordIndex` and compare edge directions. Both triangles traverse the
seam from 0 to 1.

### Klein bottle (`klein_map.cpp`)

Sweep a figure eight around a 3 m circle to form a Klein bottle and check that
its lobes stay 2 m apart at halfway and close in reverse order.

With only the first and last sections, `CoordinateInterpolator` shrank the
halfway span to 0.000000195 m. Use 33 evenly spaced section keys to restore the
2 m span and limit the crossing’s radial error between keys to 14.45 mm.

## Performance and illusion

### Pepper’s Ghost (`pepper_ghost.cpp`)

Reflect a floor display in a 45-degree pane and check that spectators 0, 2 and 6
m from the centreline see three, one and zero corners of the upright flame.

The SDK shares one triangle mesh between the floor display and its reflection.
After reflection the normal points toward the audience while the projected
signed area is −0.75 m². Set the clockwise side as the front face for the
reflected draw alone.

### Shadow theatre (`shadow_theatre.cpp`)

Move a pair of lamps 0.4 m to the right and check that the kite shadow shifts
0.4 m left while retaining 0.50 m² of full shade and 0.44 m² of half shade.

With castShadow disabled on the screen, pick still returned the cloth for all
26,400 unobstructed rays at each lamp position. Check the hit node and count
only rays intercepted by the puppet.

## Civic participation

### Ballot transfer (`ballot_transfer.cpp`)

Check a ranked-choice chart as C's 18 ballots split three to A, eleven to B and
four with no remaining preference. B wins 50 of 96 continuing ballots.

Posting round number 2 to a two-child Switch returned Ok but the next snapshot
contained zero bars. Subtract one before sending a round number to
set_whichChoice and check the visible bar heights against the tally on replay.

### District access (`district_access.cpp`)

Check who can reach a clinic by bus in ten minutes. A transfer cuts one trip
from twelve to ten minutes, bringing coverage to 1,200 of 2,000 residents.

The extracted line segments referenced only four of five districts, leaving 200
island residents out of a count based on route endpoints. Share the coordinates
with a PointSet and use its sourceCoordIndex to count everyone, including
districts with no route.

## Culinary production

### Chocolate mould (`chocolate_mold.cpp`)

Check whether a chocolate bar can lift out of a rigid mould and reject a wall
that narrows by 1 mm near the lip.

With creaseAngle set to 0.4 radians, interpolating the extracted vertex normals
11 mm above the base suggests 1.951 degrees of positive draft. Cast a horizontal
ray from inside and use the picked face normal to detect the 5.711 degree
undercut.

### Cheese wheel (`cheese_wheel.cpp`)

Cut a trimmed cheese wheel into four 313.374 g portions at 0, 103.5, 189 and
274.5 degrees, allowing for holes in the first quarter.

ArcClose2D maps the scan over the full circle, so the four sectors have
different mean texture coordinates ranging from 0.288 to 0.712 on each axis.
Average the extracted UVs for each sector before sampling the 2 by 2
PixelTexture to distinguish the 80% solid quarter from the other three.

## Optical analysis

### Prism spectrum (`prism_spectrum.cpp`)

Trace three colours through a 45-degree prism to screen heights of 102.68, 83.93
and 55.36 mm and check that a beam entering straight on reflects internally.

A ray crossing both faces of one closed prism returned only one hit from
`pickAll`, which reports the nearest surface per placement. Apply Snell’s law in
the host and start a second pick 10 micrometres inside the glass along the
refracted direction.

### Film polarizer (`film_polarizer.cpp`)

Rotate one polarizing film over another and predict the displayed colour of a
patch as light transmission falls from 50% to 25% to zero and returns to 50%.

With the films scaled by 2 and 0.75 along their local X axes,
`transformDirection` gave parallel axes with a dot product of 1.5. Divide by
both lengths before squaring the cosine and apply the transmission to linear
light before encoding the result as sRGB.

## Ancient engineering

### Sundial (`sundial.cpp`)

Use five surviving lines on a horizontal sundial at 30 degrees north to place
the missing 2 pm mark 57.735 mm east of noon along the north edge.

With a projection twice as wide as it is tall, measuring angles directly in the
texture coordinates from ProjectorDesc::project gave 13.771 solar hours for the
3 pm line. Multiply each coordinate difference by the corresponding span of
parallelFieldOfView before measuring the angle from noon.

### Aqueduct (`aqueduct.cpp`)

Survey a covered aqueduct with a 40 mm net fall and find a level stretch from 10
to 20 m followed by a 6 mm rise from 20 to 30 m.

At 25 m, pick hit the cover at 1.200 m even with its Collision group disabled.
Use collide on the same downward ray to reach the channel floor at 0.033 m, then
compare the slope from its surface normal with the change in height between
stations.

## Space operations

### Solar sail (`solar_sail.cpp`)

Check that a 24 square metre sail produces 217.91 micronewtons of ideal axial
thrust when flat, 27.24 at a 60 degree fold and zero from its coating when
reversed.

After a half turn, lightsOf still listed the Sun for each of the two wings.
Compute the signed incidence cosine from the world triangle normal and the
incoming light direction, then clamp it to zero on the uncoated side.

### Orbital handoff (`orbital_handoff.cpp`)

Track a satellite 500 km above the equator through two radio blackouts and a
handoff, with both dishes in contact at 560, 640 and 720 seconds.

With longitude keys at 140 degrees east and 140 degrees west,
GeoPositionInterpolator put the midpoint at Greenwich. Duplicate the halfway key
with longitudes +180 and -180 degrees to keep the relay over the date line.

## Publishing and signs

### Book spine (`book_spine.cpp`)

Center the foil title on a 22 mm curved book spine and check for a 1 mm margin
at each joint and a 19.177 mm width from the front.

With the AV pair tightened and a flourish on the final E, MIDDLE centered the 19
mm advance while the 20 mm ink span ran from −9.5 to 10.5 mm. Measure the glyph
vertices and shift the title 0.5 mm left before projecting it onto the curved
spine.

### Split flap (`split_flap.cpp`)

Run two split-flap drums at 50 and 75 ms per step, check both blank flaps and
verify the postal chute display changes from C2 to B1 in 225 ms.

With Switch initially showing C, the first next pulse on IntegerSequencer showed
A and skipped the blank. Set each sequencer’s starting position with
set_fraction before sending motor pulses so the drums wrap through their blank
flaps.

## Computing history

### Punch tape (`punch_tape.cpp`)

Read the BASIC line 10 END from punched paper tape and flag a missing feed hole
on row 2 and a parity error on row 4.

Removing the last pixel from a 9 by 6 PixelTexture still let loadDocument return
a scan with 53 bytes. Check the decoded byte count before indexing, or use
parseFieldValue on the original image text to catch missing pixel 54.

### Sorting network (`sorting_network.cpp`)

Run a four-wire sorting diagram in three parallel stages, preserve the order of
tied records on all 16 binary inputs and reject a wiring error.

Removing the first -1 separator in IndexedLineSet joined two independent lines
into a polyline. The extracted first stage then had three segments instead of
two, with both middle wires used twice. Restore the separator and check that
each wire appears at most once per stage.

## Atmospheric measurements

### Weather balloon (`weather_balloon.cpp`)

Locate a 3 °C inversion from 750 to 1,000 m above launch and measure 1,000 m of
horizontal drift at its top.

The thermometer stopped at 1,500 m, yet ScalarInterpolator repeated its final 11
°C at 1,750 and 2,000 m. Check each instrument’s key range before calculating
lapse rates so the last two GPS fixes do not imply a layer of constant
temperature.

### Hail radar (`hail_radar.cpp`)

Flag two radar gates where both elevation scans reach at least 55 dBZ, covering
0.191986 km² of possible hail.

At 10.875 km, the default sampleVolume filter mixed a 60 dBZ return with a
missing gate and reported 45 dBZ with alpha 0.75. Use nearest sampling and check
the alpha channel to distinguish a missing gate from a valid 0 dBZ reading.

## Animal movement

### Moth flight (`moth_flight.cpp`)

Count forward moth flights through a moving slit, rejecting a miss at 100 ms and
a missing frame at 400 ms to find one passage at 625 ms.

With the 400 ms observation missing, CoordinateInterpolator2D still placed the
moth exactly at the slit centre halfway between two keys. Check the replay
fraction against the recorded keys and break the track across missing frames to
avoid a false passage.

### Penguin huddle (`penguin_huddle.cpp`)

Check three surveys of five penguins as the number exposed rises from four to
five and returns to four, with B replacing A in the centre.

All five placements shared the same Bird shape, so the last node in each path
could not identify an individual. Read the tag from the parent transform and
cache each world position. At 60 seconds updatedTransform contained only one
placement, yet the stationary centre bird also became exposed, so recompute the
whole boundary.

## Unusual environments

### Cavern echo (`cavern_echo.cpp`)

Predict the first echo in a cavern. It arrives 11.76 ms after the direct sound,
or 28.24 ms later than the direct sound when the nearer wall is disabled.

After disabling the shale wall's AcousticProperties and calling tick and delta,
the extracted material still reports a specular coefficient of 0.5. Check the
enabled flag before tracing a reflection to avoid counting the shale echo.

### Ballast trim (`ballast_trim.cpp`)

Calibrate a tilted submersible's ballast tank. A 0.447 m water head at the stern
means 125 L remain, so pump in 375 L to reach half capacity.

After pitching the tank to a 1 in 2 slope, the axis-aligned box from
sceneWorldBounds encloses 2000 L for a 1000 L tank. Transform the corners from
localBounds and integrate only the section below the waterline.
