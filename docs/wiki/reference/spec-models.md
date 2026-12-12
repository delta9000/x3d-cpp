---
title: Spec models
summary: Executable readings of node and rendering clauses under tests/spec_models, the generated cases they check the runtime and a renderer against, and what a run does and does not establish.
tags: [reference, testing, conformance, spec-models]
updated: 2026-12-12
related:
  - scene-suite.md
  - gates.md
  - ../how-to/add-a-spec-model.md
  - ../explanation/decisions/0110-spec-models.md
  - ../explanation/decisions/0027-reference-lighting-evaluator.md
  - examples/cpu-raster.md
---

# Spec models

A spec model is a Python class that states what one node does, written from
its clause of ISO/IEC 19775-1. It draws a random configuration and a random
input script, and predicts every event the node sends and every value it
stores, tick by tick. `scripts/spec_oracle.py` runs the generated scene in
`x3d_scene_run` and compares the runtime with the prediction.

A [suite scene](scene-suite.md) checks the inputs its author chose. A model
checks every input its generator can draw, so it reaches combinations nobody
wrote down.

A [pixel model](#pixel-models) does the same for rendering: it predicts pixel
colours from a clause's equations and compares them with the image a renderer
writes. A [geometry model](#geometry-models) predicts the triangles and
per-corner values a host receives for one geometry node.

| File | Holds |
|---|---|
| `tests/spec_models/framework.py` | Field values, predictions, the comparison, shrinking, the self-check |
| `tests/spec_models/x3dmath.py` | Vector, rotation and colour arithmetic the models share |
| `tests/spec_models/interpolation.py` | Clause 19 models |
| `tests/spec_models/event_utilities.py` | Clause 30 models |
| `tests/spec_models/time.py` | The TimeSensor model, clause 8 |
| `tests/spec_models/pointing_touch.py`, `tests/spec_models/pointing_drag.py` | Touch and drag sensor models, clause 20 |
| `tests/spec_models/pixels.py` | Pixel models: images, the pixel comparison, shrinking |
| `tests/spec_models/hanim.py` | Humanoid and joint transforms, segment displacements, and motion playback, clause 26 |
| `tests/spec_models/lighting.py` | The LitFace pixel model, clause 17 |
| `tests/spec_models/texture_formats.py` | PNG channel and opacity semantics, clauses 18 and 34 |
| `tests/spec_models/shader_programs.py` | ProgramShader sources and fallback, clause 31 |
| `tests/spec_models/transparency.py` | The LayeredTransparency pixel model, clauses 12 and 17 |

| `tests/spec_models/pbr.py` | The PhysicallyLitFace pixel model, §12.3.4, §12.4.2, §12.4.6 and §17.2.2 |
| `tests/spec_models/nurbs.py` | Clause 27 interpolator models, with the knot and basis arithmetic they share |
| `tests/spec_models/geometry.py` | Mesh predictions, the mesh comparison and its self-check |
| `tests/spec_models/rendering.py` | Clause 11 triangle, line and point set models |
| `tests/spec_models/geometry3d_indexed_faces.py` | IndexedFaceSet meshes, with indexed faces and per-corner attributes, §13.3.6 |
| `tests/spec_models/geometry3d_elevation_grid.py` | ElevationGrid meshes, with regular grids and generated normals, §13.3.4 |
| `tests/spec_models/geometry3d_extrusion.py` | Extrusion meshes, with spines and cross-section plane arithmetic, §13.3.5 |
| `tests/spec_models/geometry3d_primitives.py` | Box, Cone, Cylinder and Sphere meshes, §13.3.1 to §13.3.3 and §13.3.7 |
| `tests/spec_models/geometry2d.py` | The clause 14 models |
| `tests/spec_models/nurbs_surfaces.py` | Curve, patch, trim, sweep and swing meshes in clause 27 |
| `tests/spec_models/cad.py` | The clause 32 quad set models |
| `tests/spec_models/keys.py` | Clause 21 models |
| `tests/spec_models/envsensors.py` | Clause 22 models |
| `tests/spec_models/binding.py` | Binding stack models, §7.2.2 |
| `tests/spec_models/cascade.py` | The event model, §4.4.8: routes, fan-in, fan-out, loops |
| `tests/spec_models/scripting.py` | The Script model, clause 29 |
| `tests/spec_models/navigation.py` | Navigation nodes that respond to the viewer, clause 23 |
| `tests/spec_models/core.py` | Core metadata nodes, clause 7 |
| `tests/spec_models/geospatial.py` | The GeoPositionInterpolator model and the coordinate conversions of clause 25 |
| `tests/spec_models/particles.py` | Particle emission, lifecycle, physics and color ramp models, clause 40 |
| `tests/spec_models/curved_shading.py` | SpherePixels, CylinderPixels, ConePixels, and CreasePixels |
| `tests/spec_models/physics_motion.py`, `tests/spec_models/physics_sleep.py` | RigidBody motion and automatic sleeping, clause 37 |
| `tests/spec_models/physics_joints.py`, `tests/spec_models/physics_collisions.py` | Joint constraints, hinge stops, and collision reporting, clause 37 |
| `tests/spec_models/layout.py` | The LayoutRectangles pixel model, clause 36 |
| `tests/spec_models/clip_fog.py` | The ClipPlanes, ScopedFog and AuthoredFogDepth pixel models, clauses 11, 17 and 24 |
| `tests/spec_models/statements.py` | EXTERNPROTO, UNIT and Anchor fragment models |
| `tests/spec_models/text.py` | Text bounds and redraws, clause 15 |
| `tests/spec_models/dis.py` | DIS network role states and local EspduTransform geometry, clause 28 |
| `tests/spec_models/volume.py` | Volume, isosurface and segment placement bounds and visibility |
| `tests/spec_models/volume_pixels.py` | Opacity, segment, contour and normal texture pixel models, clause 41 |
| `scripts/spec_oracle.py` | The commands below |
| `tests/spec_models/sound.py` | AudioClip playback and sound graph activation, clauses 8 and 16 |
| `tests/test_spec_models.py`, `tests/_spec_model_*.py` | Behaviour model checks that need no build |
| `tests/test_spec_geometry.py` | Geometry model checks that need no build |
| `tests/spec_models/texture_descriptors.py` | MultiTexture stages, generated coordinates, projectors and composed cube faces, clauses 18, 34 and 42 |
| `tests/test_spec_pixel_models.py`, `tests/_spec_pixel_*.py` | Pixel model checks that need no build |

## Commands

| Command | Does | Needs a build |
|---|---|---|
| `spec_oracle.py run --runner BIN` | Checks 20 seeds of 25 cases for every behaviour and geometry model in `x3d_scene_run` | Yes |
| `spec_oracle.py run --renderer BIN` | Checks 20 seeds of 25 cases for every pixel model against a renderer | Yes |
| `spec_oracle.py run ... --models A,B --seeds N --first S --batch K` | The chosen models, `N` seeds from seed `S`, `K` cases per seed | Yes |
| `spec_oracle.py run ... --requires physics` | Only the models that need that runner backend; fails if the runner lacks it | Yes |
| `spec_oracle.py run ... --jobs J` | Runs `J` seeds of every model family at a time, and `selfcheck` checks `J` models at a time (default: the processor count, at most 8); the result does not depend on `J` | Yes |
| `spec_oracle.py run --renderer BIN --tolerance STEPS` | Compares pixels at `STEPS` 8-bit steps in place of 1.02, for a renderer with fixed-point stages (see [Pixel models](#pixel-models)); also on `selfcheck` | Yes |
| `spec_oracle.py run ... --report FILE` | Also writes the per-rule counts as JSON | Yes |
| `spec_oracle.py run ... --repro DIR` | Also writes the shrunk scene (and scenario) of each difference | Yes |
| `spec_oracle.py selfcheck --runner BIN` / `--renderer BIN` | Falsifies each rule's predictions and fails if the comparison still passes | Yes |
| `spec_oracle.py rules` | Lists every model's rules with their clauses | No |

`--runner` and `--renderer` can be given together; each family of models runs
when its program is given. `run` exits 1 when any case differs.

`mise run models` builds the runner and runs `run` and `selfcheck`. CTest
assigns each behaviour and geometry model to one `x3d_spec_models_run_N`
shard and one `x3d_spec_models_selfcheck_N` shard. Each shard runs all
seeds for its models in one worker.

`mise run cpuraster` builds the CPU rasterizer and runs the pixel models as
`x3d_cpuraster_spec_pixels` and `x3d_cpuraster_spec_pixels_selfcheck`.
`scripts/validate-examples.sh` runs both, and the pixel models against the GL
renderer as `x3d_poc_spec_pixels_gl` and `x3d_poc_spec_texture_pixels_gl`.

A model whose `requires` names a backend the runner was built without
(`physics`, `scriptEngine`) is skipped: the run prints `skip <Model>: <reason>`
and the totals count it. With `--requires` such a model fails the run.

## Cases

- A seed gives one scene: `--batch` instances of the node, one clock, one
  scenario. An instance can hold other nodes the model watches, such as the
  bodies and joints of a RigidBodyCollection. Case `i` of seed `s` is drawn from `Random("<Model>:<s>:<i>")`, so
  a seed names the same case on every machine.
- Inputs are events sent to the node's fields, or runner actions (pointer,
  button, key, viewer and navigation lines of `tools/scene_run_single.cpp`) made with
  `act(tick, text)`. `{name}` in an action stands for the instance's DEF name.
  A model with `navigation = True` has the runner install SDK navigation, so
  that `nav-move F R U` and `nav-key N down|up` travel under the bound
  NavigationInfo.
- A model whose scene loads other files (Inline, LoadSensor) returns them from
  `files(name)`, each named after the instance (`<name>-...`). A scene with
  such files runs in a folder of its own, and `--repro` writes a difference's
  scene, scenario and files into `<Model>-<rule>-<seed>-<i>/`.
- A model with `solo = True` acts on the whole scene, so each of its cases runs
  in a scene of its own, named `<Model>-<seed>-<i>`. Up to eight of those
  runner processes run at once.
- The clock is one of nine pairs of frame rate and start time. Start times
  include 0, 86400, 1e9 and 1.5e9, so a model sees both a scene-relative and a
  wall-clock time base. A run has 40 ticks. A model can set its own clocks
  and run length.
- Frame rates are powers of two and generated times lie on a 1/64 s grid, so
  every boundary comparison is exact in double arithmetic.
- Generated single-precision values are exactly representable, and are written
  with nine significant digits.

## Rules

Every prediction names the rule that decided it. A rule cites its clause and
has one of three kinds.

| Kind | Meaning | A difference means |
|---|---|---|
| `determined` | The clause text decides the outcome | The runtime or the model misreads the clause |
| `reading` | The text is ambiguous or incomplete and the rule states the reading taken | The runtime takes another reading |
| `open` | The clause leaves the outcome undefined | Nothing: the outcome is not compared |

A prediction for an output field in a tick takes one of four forms.

| Presence | Compared as |
|---|---|
| `must` | An event with one of the allowed values |
| `never` | No event |
| `may` | An event with an allowed value, or none. A sent event is checked under the rule; one with another value differs as "expected X or no event" |
| `open` | Not compared |

An output field with no prediction in a tick must stay silent (§4.4.8.3, the
harness's own `silent` rule). Stored and initial values are compared when the
model predicts them.

Values compare within a relative tolerance of 2e-5 unless the model states
another, or within an absolute bound (`Want.atol`: one number, or one per
component of a vector) that replaces it. Times compare within 8 ulp, or the
larger bound (ProximitySensor's interpolated enter and exit times). Strings
compare exactly. Rotations compare as rotation matrices, since axis-angle is
not unique.

Behaviour models can request render-feed and mesh snapshots at selected
ticks. Each frame predicate names the placement and the rule that decides an
observed property. A predicate can leave the observation open, for example
when a steady particle emitter has no samples and its clause gives no
minimum birth rate.

## What a run reports

```text
ok   TimeSensor: 31961 predictions checked (5232 under a stated reading), 45994 silent ticks confirmed, 36649 left open by the clause, 0 of 500 cases differ
```

| Count | Is |
|---|---|
| Predictions checked | Events and values a `determined` or `reading` rule decided, each counted once, including `may` events that were sent |
| Under a stated reading | Those that depend on a `reading` rule |
| Silent ticks confirmed | Output fields that had to stay silent for a tick and did |
| Left open | Predictions of presence `open`, and `may` events that were not sent |
| Cases differ | Instances with at least one difference |

A geometry model's line has no silent ticks.

The fields a model decides (`covers`) are listed per node in the
[node reference](nodes/index.md): each node page names the models beside the
field, and the index counts the fields under a model, the fields a scene reads
or sends, and the fields with neither.

For each differing rule the run isolates the first failing instance, deletes
input events while the same rule still differs, and prints what remains. A rule
of kind `determined` or `reading` that no generated case reached is listed as
`never reached`.

The self-check changes each rule's predicted values, `may` events included, and
demands an event where a rule forbids one. A rule whose falsified predictions
still pass cannot fail, and the self-check reports it. A rule that only allows
events (`may`) is reported as unable to fail when no generated case sent one.

### HAnim

`HAnimRig` follows a humanoid with two nested joints, a skeletal segment,
and a landmark outside the joint hierarchy. It compares the local
deformed bounds of a triangle, the world bounds after the pose, and the
positions of the segment and the landmark. A coordinate edit and two
overlapping displacers with signed weights exercise base-coordinate
changes during animation.

`HAnimMotion` checks frame count and indexed translation channels in two
named joints. It varies the node and humanoid enable flags, channel
masking, frame direction, looping, and stepping a paused motion with
`next` or `previous`. It checks the published elapsed time when a new
automatic frame is displayed. The standard defines the elapsed value
and leaves event frequency unspecified.

## Geometry models

A geometry model predicts the mesh a host receives for one geometry node
instead of events. A seed's scene holds `--batch` Shapes, each with a
Material and an ImageTexture, so texture coordinates matter. The scenario is
one tick with `at 0 mesh`, and the runner dumps every item's streams
([runner output](scene-suite.md#runner-output)).

| Compared | How |
|---|---|
| Triangles | Matched by their sorted corner positions and their facing: the parity of the corner order, flipped when the mesh reports `ccw` FALSE. Triangle order and vertex sharing are the host interface's choice, so neither is compared |
| A missing or extra triangle | A difference under the node's `triangles` rule. A triangle with coincident or collinear corners is a `may`: it can be dropped |
| Polygons | The observed triangles whose corners are all corners of one predicted polygon must face its front, and their directed edges, after interior edges cancel in pairs, must be the polygon's boundary once each: then every point of the polygon is covered once, whatever triangulation the runtime chose. A sliver on collinear corners covers nothing and its values are not compared |
| Computed positions | A model whose vertices the runtime computes (Extrusion) sets `position_tol`: an observed position within it of a predicted one is taken as that one. Predicted vertices closer than 0.01 apart leave the case open |
| Surfaces | For curved primitives and parametric surfaces whose tessellation the clause leaves to the browser, the model names the parts of the surface instead of triangles. Every observed triangle must have its corners on one part and face its outside; each part's triangles must cover it once, so their edges pair up in opposite directions except along the part's rim; a part that exists must be drawn. Each corner's values are predicted from its position |
| Curves | For Arc2D, Circle2D, NurbsCurve and a Disk2D drawn as a circle, the model names the curve instead of segments. Every observed segment must join two points of it, none twice; ordered by their place along the curve, the vertices must be joined each to the next (and round, for a closed curve), and an open curve's vertices must include both ends |
| Per-corner values | Normal, colour and texture coordinate at each corner of a matched triangle, under the rule that decided each |
| Mesh values | `solid`, and the absence of a colour stream when the node has no color node |

Each matched triangle counts once, and each compared corner value once. A
geometry difference is reported with the one-Shape scene of its case
(`--repro`); the configuration is not shrunk.

### NURBS curves and surfaces

`NurbsCurve` and `NurbsPatchSurface` compare rational splines with authored
knots and premultiplied weights (the `NRB-4` reading). They choose control
points so that the X
coordinate recovers the normalized curve parameter. Patches also recover
the V parameter from Y, which lets the model compare generated positions,
normals and UVs at whatever parameters the tessellator chose. The cases
vary the signs of the tessellation hints and check coverage of the curve or
surface domain.

`NurbsTrimmedSurface` adds a counterclockwise rectangular boundary and a
nested clockwise hole. It checks that the emitted triangles stay within
the outer boundary and that none cross the hole's interior. It also checks
the untrimmed case with the same rules as a patch.

`NurbsSweptSurface` traces a linear section along a straight trajectory.
The clause calls the node the NURBS equivalent of Extrusion, so the model
places the section in the Extrusion SCP: along a +X trajectory the section's
x runs along -Y and its y along +Z. `NurbsSwungSurface` scales an XZ trajectory by the profile's
radius at each Y height. The model reads the profile components as radius
and height. Both models predict front-facing normals and check `solid`.
The clauses and findings record the readings for normals and local frames.


## Sound models

`AudioClipTimeline` generates a single-channel uncompressed PCM wave at
8 kHz. It checks the unpitched duration event, pitch acceptance while
inactive and rejection during playback, finite and looping cycles, explicit
stop, and pause and resume transitions. `AudioGraphActivation` checks timed
oscillator activation and routing to a processor and terminal destination.
Both enable the offline audio backend in the runner.

Four Sound scenes sample the audio graph with the same backend.
They check the focus-based Sound ellipsoid, the three SpatialSound distance
equations, the recommended one-voice priority algorithm, and a ChannelSelector
feeding an enabled or disabled AudioDestination. The scenes use mono PCM
inputs and a ChannelMerger to construct separate channels. They exercise
basic gain and routing with stationary 8 kHz blocks. See [Scene suite](scene-suite.md).

## Pixel models

A pixel model draws a random scene whose geometry is known in closed form, and
predicts the colour of sampled pixels from the clause's equations: the fragment
on the ray through a pixel's centre has one colour by §17.2.2. The renderer is
any program that takes `scene.x3d -o out.ppm -w 64 -H 64` and writes a binary
PPM. The [CPU rasterizer](examples/cpu-raster.md) is the reference renderer
([ADR-0027](../explanation/decisions/0027-reference-lighting-evaluator.md)) and
the gate runs against it. The [GL renderer](examples/poc-renderer.md) is
checked with the same cases under software GL and gives the same counts:
LitFace and LayoutRectangles use the CPU tolerance. TexturedFace and
PhysicallyLitFace use `--tolerance 1.52`. LayeredTransparency uses
`--tolerance 2.02` to allow rounding across two successive blends in an
8-bit framebuffer.

A pixel differs when it is more than 1.02 8-bit steps from the predicted
colour: the rounding to 8 bits plus single-precision arithmetic. `--tolerance
STEPS` widens that for a renderer with a fixed-point stage, such as a GL
driver that filters 8-bit textures or blends in an 8-bit framebuffer, which
rounds once more; it accepts 1.02 up to, not including, the 2.5 steps a
falsified rule must move a pixel to be credited. A run at another tolerance
says so in its summary line.

```text
ok   LitFace: 11250 pixels checked (1369 under a stated reading), 707 left open by the clause, 0 of 500 cases differ
ok   TexturedFace: 9041 pixels checked (1986 under a stated reading), 4920 left open by the clause, 0 of 500 cases differ
ok   LayoutRectangles: 39684 pixels checked (2104 under a stated reading), 791 left open by the clause, 0 of 500 cases differ
```

| Step | Rule |
|---|---|
| Case | One scene per case, drawn from `Random("<Model>:<seed>:<i>")`; a model-selected set of pixels in a 64 x 64 image |
| Prediction | A colour per sampled pixel, or none where the clause gives no single colour |
| Comparison | In 8-bit steps per channel after saturating at 1. A pixel differs when a channel is more than 1.02 steps from the prediction (quantisation and single-precision rounding) |
| Rule credit | A pixel checks a rule when the model with that rule falsified predicts a colour more than 2.5 steps away |
| Pixels checked | Predicted pixels, each counted once whatever number of rules it checks |
| Under a stated reading | Pixels that check at least one `reading` rule |
| Left open | Sampled pixels with no prediction |
| Difference | The case is shrunk by dropping lights, fog, colours, transforms and samples while a pixel still differs. The run prints the pixels, the rules they check, and any rule whose falsified colour the image shows |
| Self-check | Every rule must be checked by a pixel at which the image rejects the falsified colour |

Pixel rules are `determined` or `reading`. Where a clause leaves a colour
open the model predicts none.

### LitFace

One flat IndexedFaceSet face under up to three lights, seen through a
Viewpoint, with a Background sky colour, an optional Fog and the
NavigationInfo headlight. Lights sit at the scene root, in a group of their
own, in a group that holds the shape's Transform, beside the Shape, or in a
group inside the shape's Transform, with and without a scaled, rotated
Transform of their own.

| Rules | Clauses | Decide |
|---|---|---|
| `projection`, `background` | §23.4.6, §24.2.1 | Which fragment a pixel shows; the sky colour elsewhere |
| `cull`, `two-sided`, `ccw` | §11.2.3, §12.2.3 | `solid`, `ccw`, vertex order and the inverted normal of a back face |
| `unlit`, `vertex-colour` | §17.2.2.4, §17.2.2.3 | No material, UnlitMaterial, and a Color node replacing the diffuse or emissive colour |
| `emissive`, `diffuse`, `specular`, `shininess-zero`, `ambient`, `light-colour` | §17.2.2.5 | The Phong terms of each light |
| `attenuation`, `attenuation-floor`, `radius`, `radius-scale`, `distance-scale`, `light-transform` | §17.2.2.3, §17.4.2 | Distance attenuation and radius in the light's coordinate system, under its ancestors' transforms |
| `spot-cone`, `spot-falloff`, `spot-wide-beam` | §17.4.3 | The spot factor of Table 17.4 |
| `off`, `scope`, `scope-descendants`, `global`, `light-defaults` | §17.2.1, §17.4 | Which lights reach the shape, and the defaults of fields the scene leaves out |
| `headlight` | §23.4.4 | The headlight as a white directional light along the view |
| `fog-linear`, `fog-exponential`, `fog-off`, `fog-scale` | §17.2.2.3, §24.4.2 | The fog interpolant of Table 17.5 in the Fog node's coordinate space |

| Reading | Taken |
|---|---|
| `scope-root` | A light with `global` FALSE that is a child of the scene has no parent group and lights every shape |
| `saturate` | A colour component above 1 is displayed as 1; the equations state no clamp |
| `spot-ambient` | The spot factor multiplies the ambient term too, as the light contribution equation states; §17.4.3 words it as scaling intensity |
| `specular-ungated` | The specular term has no N·L factor, so a light behind the surface still adds it where N·H is above 0 (finding `LIGHT-SPECULAR-AS-WRITTEN`) |

| Left open or not modelled | |
|---|---|
| No predicted colour | A pixel within a pixel and a half of the face's edge; a fragment at a light's radius, at `cutOffAngle` or at the fog range; the sky and a culled face while fog is on (§24.2.2.2 fogs objects); a specular term of 0 to the power 0 |
| Not generated | Textures, PhysicalMaterial, transparency, shadows, curved or many-faced geometry, colours and normals that vary across a face, non-uniform scale, OrthoViewpoint and non-square views, LocalFog, FogCoordinate, TextureProjector, EnvironmentLight |

### TexturedFace

One textured rectangle in a Transform, lit by at most one DirectionalLight.
The image is a PixelTexture of one to four components, up to 8 pixels a side,
in `Appearance.texture`, in `Material.diffuseTexture` or
`UnlitMaterial.emissiveTexture`, or in both. A Material may also carry
emissive, specular, ambient, shininess and occlusion textures. The scene
varies TextureProperties (boundary modes, filters, border colour), `repeatS`
and `repeatT`, a TextureCoordinate node with and without `texCoordIndex` or
the default coordinates, a TextureTransform, Color and ColorRGBA nodes,
`transparency`, `alphaMode` and `alphaCutoff`.

| Rules | Clauses | Decide |
|---|---|---|
| `image-rows`, `image-bytes`, `image-intensity`, `opaque-without-alpha` | §5.3.6, §17.2.2.2 | How an SFImage's numbers become colours and alpha |
| `texel-grid`, `nearest`, `filter-regime` | §18.2.3, §18.4.9 | Which texture pixel a coordinate reads, and which filter applies |
| `repeat`, `clamp`, `mirror`, `properties-override`, `defaults` | §18.2.3, §18.4.6, §18.4.9 | Coordinates outside 0 to 1 |
| `texcoord`, `texcoord-index`, `perspective`, `default-longest`, `default-ratio`, `default-tie` | §13.3.6, §18.2.3, §18.4.7 | The coordinate at a point of the face |
| `transform`, `transform-order`, `transform-sense`, `transform-all` | §12.2.4.2, §18.4.10 | TextureTransform |
| `modulate`, `texture-alpha`, `vertex-colour`, `vertex-alpha`, `transparency` | §17.2.2.3, §17.2.2.5 | The colour and alpha the texture multiplies |
| `appearance-texture`, `material-texture`, `material-texture-first` | §12.2.5, §17.2.2.5 | Which texture is mixed into the colour |
| `emissive-texture`, `specular-texture`, `ambient-texture`, `shininess-texture`, `occlusion` | §17.2.2.3, §17.2.2.5 | The other textures of a Material |
| `opaque`, `mask`, `mask-cutoff`, `blend` | §12.4.2 | What `alphaMode` does with the alpha |

| Reading | Taken |
|---|---|
| `transform-centre` | The matrix `Tc' = −C × S × R × C × T × Tc` is taken as written, so `−center` is the point rotation and scale leave in place; the prose says "about the centre point" (finding `TEX-TRANSFORM-CENTRE`) |
| `transform-scale-last` | The matrix and the numbered list scale after rotating; one sentence of the prose rotates after the scale |
| `ambient-textured` | The ambient parameter uses the diffuse parameter, which carries the diffuse texture; §12.4.5 words it with `diffuseColor` |
| `average-bilinear` | AVG_PIXEL weights the four closest texture pixels bilinearly; the table says only a weighted average |
| `clamp-edge` | With `repeatS` or `repeatT` FALSE and no TextureProperties, an average past the edge shows the edge pixel |
| `clamp-border` | Under CLAMP an average reaches half a pixel past the edge and reads `borderColor` there; only CLAMP_TO_EDGE is said never to sample a border texel |
| `boundary` | CLAMP_TO_BOUNDARY reads `borderColor` beyond the image |
| `auto-blend` | `alphaMode` AUTO with `transparency` above 0 and no alpha from a texture or a ColorRGBA node is BLEND, the X3D 3 rendering the clause names |

| Left open or not modelled | |
|---|---|
| No predicted colour | A filter the scene does not name, or DEFAULT, FASTEST or NICEST, unless the nearest pixel and the average of its neighbours agree and the texture is clearly enlarged; a texture neither clearly enlarged nor clearly reduced under two different filters; a nearest sample within 0.05 screen pixels of a texture pixel's edge; `alphaMode` AUTO with alpha from a texture, a border colour or a ColorRGBA node; a MASK alpha at the cutoff; a blended colour above 1; a pixel near the face's edge |
| Not generated | ImageTexture and MovieTexture, mipmap filters and `generateMipMaps`, anisotropy, `borderWidth`, MultiTexture and MultiTextureCoordinate, `xxxTextureMapping` names, TextureCoordinateGenerator, normal textures, PhysicalMaterial, texture colour spaces, 3D and cube map textures, more than one face |

### LayeredTransparency

Five partially overlapping planar quads sit at distinct view depths. The
scene shuffles their declaration order and varies opacity, diffuse texture
alpha, constant vertex RGBA and MASK cutoff. The quads have constant lit
colour under a facing DirectionalLight.

| Rules | Clauses | Decide |
|---|---|---|
| `material-opacity`, `vertex-alpha`, `texture-alpha` | §12.4.5, §17.2.2.3 | The alpha supplied by Material or ColorRGBA, multiplied by diffuse texture alpha |
| `opaque-alpha`, `mask-cutoff`, `mask-equality`, `mask-opaque`, `blend-alpha` | §12.4.2 | OPAQUE coverage, MASK coverage below and at cutoff, and BLEND source weights |
| `blend-depth`, `blend-occlusion` | §12.4.2 | The reading recorded in finding `ALPHA-BLEND-LAYER-ORDER`. Visible BLEND quads compose from farthest to nearest and an opaque fragment occludes BLEND fragments behind it. |

The generated cases use explicit alpha modes and distinct depths.

### ClipPlanes, ScopedFog and AuthoredFogDepth

`ClipPlanes` predicts unlit rectangles clipped by two translated and nested
planes using §11.2.4.2–§11.2.4.4 and §11.4.1. It samples the intersection,
a disabled plane and a sibling rectangle outside the clip scope. It reads
the normal as pointing into the retained half-space. Samples stay clear of
plane boundaries. Clipping the background lies outside the model's coverage.

`ScopedFog` uses §24.2.2.3–§24.2.2.5, §24.4.4 and §17.2.2.3 Table 17.5 for
the choice of local or global fog and a distance-based colour blend. It
checks a nested `LocalFog` in a uniformly scaled hierarchy, linear and
exponential fog, and the untinted background with global fog inactive.
Background pixels under active global fog are left open because the
distance formula gives no depth for the background. Under the stated reading,
an enabled local node with zero range produces a clear volume and a local
node with `enabled FALSE` permits outer fog to contribute.

`AuthoredFogDepth` samples the barycentric interpolation of authored depths
on an orthographic triangle. It checks the padding and truncation of
`FogCoordinate.depth` under §24.4.3 and uses the stated reading that the
normalized depth gives the amount of fog colour directly.

The OpenGL smoke test is `x3d_poc_spec_clip_fog_pixels_gl`.

### PhysicallyLitFace

One IndexedFaceSet quad with PhysicalMaterial and explicit texture tangents,
viewed through a perspective camera. The quad is illuminated by one white
DirectionalLight or by its emission alone. Each texture is a one-texel
PixelTexture, which gives the same sample throughout the quad. The model
uses the reference consumers' sRGB workflow for base and emissive texture
RGB and for the output colour.

| Rules | Clauses | Decide |
|---|---|---|
| `base-colour`, `base-texture`, `base-fallback` | §12.4.6, §17.2.2.6 | Material colour, base texture priority, and Appearance texture fallback |
| `metallic`, `metallic-blue`, `roughness`, `roughness-green` | §12.4.6, §17.2.2.6 | Factors and texture channels for metallic and roughness |
| `normal`, `normal-scale`, `normal-alpha` | §12.3.4 | Tangent-space normal, its strength, and independence from alpha |
| `occlusion-red`, `occlusion-strength` | §12.4.6, §17.2.2.3 | Occlusion channel and mix |
| `emissive`, `emissive-alpha` | §12.3.4 | Emissive texture RGB and independence from alpha |
| `base-alpha`, `transparency`, `opaque`, `mask-cutoff`, `mask-opacity`, `blend` | §12.4.2, §12.4.6 | Base texture opacity, MASK cutoff and surviving coverage, and compositing |

| Reading | Taken |
|---|---|
| `brdf` | X3D's physical lighting uses a height-correlated Smith visibility with GGX distribution and Schlick Fresnel. X3D's diffuse BRDF input already carries 0.96 dielectric attenuation at normal incidence. |
| `occlusion-scope` | Occlusion scales the sum of all light contributions, following §17.2.2.6. The emission term is added afterward. |

Pixels with fractional alpha under AUTO are left open. The test varies
effective roughness from about 0.56 to 1 to keep the brightest highlights
below saturation while checking BLEND. CTest `x3d_poc_spec_pbr_pixels_gl`
checks the model under software GL. [glTF 2.0 Appendix B](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#appendix-b-brdf-implementation) describes the BRDF.

### Texture descriptors

Four models use a quad and texture samples with known byte colours.

| Model | Clauses | Predictions |
|---|---|---|
| MultiTextureStages | §18.4.3, §18.4.5 | ADD followed by default MODULATE; both stages share one TextureCoordinate and apply different transforms |
| GeneratedTextureCoordinates | §18.4.8 | SPHERE, SPHERE-LOCAL, CAMERASPACENORMAL, CAMERASPACEPOSITION, COORD and COORD-EYE on a translated quad with a rolled camera |
| ProjectedTexture | §42.3.1, §42.4.1, §42.4.2 | Perspective and parallel bounds, near and far distance, scoping, enabled state and perspective up vector |
| CubeMapOrientation | §34.2.4, §34.2.5 | An authored three-dimensional direction selects one of six solid cube faces |

The parallel projector reads `fieldOfView` as minimum X, minimum Y,
maximum X and maximum Y in its frame. The cube model verifies horizontal
faces under the Background panorama convention. The horizontal axis
lines in Figure 34.1 suggest a different assignment. See
`TEX-PARALLEL-PROJECTOR-BOUNDS` and `TEX-CUBE-HORIZONTAL-FACE-READING`.

Nearest samples very close to a texel boundary are left open. The
projector samples use square images and a direction along negative Z.
Cube images are solid to isolate face selection. The generated-coordinate
cases cover flat normals and the six modes listed above.

### LayoutRectangles

One to three `LayoutLayer` nodes in a `LayerSet`, each with up to two nested
`LayoutGroup` nodes and an emissive `Rectangle2D`, optionally inside a
`Transform` or `ScreenGroup`. The first layer is a grey backdrop covering the
image so every pixel has a predicted colour.

| Rules | Clauses | Decide |
|---|---|---|
| `size-fraction`, `size-pixel`, `world-outermost` | §36.4.1 | `FRACTION`, `PIXEL` and outermost `WORLD` units |
| `align-edges`, `align-centre`, `offset`, `offset-units` | §36.4.1 | Alignment and offset within the parent rectangle |
| `scale-fraction`, `scale-pixel`, `scale-none-outermost`, `scale-none-inherit`, `stretch-one`, `stretch-both` | §36.4.1 | `scaleMode` content units (`NONE`, `FRACTION`, `PIXEL`, `STRETCH`) |
| `one-value`, `defaults` | §36.4.1 | Single-value fields and missing field defaults |
| `origin-centre`, `layer-clip`, `screen-group`, `layer-order` | §35.4.2, §36.4.2, §36.4.3, §36.4.5 | Content origin, `LayoutLayer` clipping, `ScreenGroup` pixel scale, and `LayerSet.order` |

| Reading | Taken |
|---|---|
| `world-nested` | `WORLD` units on a `LayoutGroup`'s `Layout` take the units the nearest enclosing `Layout` gives that field, `FRACTION` when every one says `WORLD` |
| `group-unclipped` | A `LayoutGroup`'s content is not clipped to its rectangle: the clause clips it by its viewport only |

| Left open or not modelled | |
|---|---|
| No predicted colour | A pixel centre within 0.3 pixels of a rectangle's edge |
| Not generated | `ScreenFontStyle`, `LayoutGroup.viewport` and `LayoutLayer.viewport`, `ORTHO` viewports other than the default `OrthoViewpoint`, `ImageTexture`, `Text`, rotated `Transform`s |

### Curved geometry and crease shading

`SpherePixels`, `CylinderPixels`, and `ConePixels` intersect orthographic rays
with the mathematical surfaces in §13.3.2, §13.3.3, and §13.3.7. Each scene
turns the primitive to expose different surfaces. The model compares cap and
side visibility, the negative-Z texture seam, the wrap direction, and upright
cap textures. A steady ambient contribution makes texture changes visible.
A weaker directional contribution checks the diffuse dot product (§17.2.2.5)
and keeps the error from tessellating the curved surface small.

| Reading | Taken |
|---|---|
| `smooth-normal` | Shade the curved side with the analytic surface normal. |
| `height-texture`, `latitude` | Increase T linearly with height on cylinder and cone sides and with latitude on the sphere. |
| `smooth` | On two equal quads sharing a smooth edge, average their normals at the edge and interpolate to the outer corners. |

The model leaves pixels near a silhouette, part boundary, texture transition,
pole, or apex open where a tessellation can change the sampled surface or
texel. It compares the visible sides of the seam away from those transition
pixels. `CreasePixels` exercises `IndexedFaceSet.creaseAngle` on either side of
the angle between its two faces (§11.2.3).

### PngTextureFormats

One generated PNG is sampled as an ImageTexture and as a face of a
ComposedCubeMapTexture. The model checks grayscale and RGB, with and without
alpha channels or transparency keys, and grayscale and chromatic palettes
with and without transparency tables. It compares the resulting colour
over a known background. The generated images have one texel, so the
comparisons isolate channel and opacity semantics in §18.2.2 and §34.2.3.
JPEG, video and other image formats need separate fixtures.

### ShaderProgramSources

Two ProgramShader shapes combine separate vertex and fragment stages. Each
uses a relative text file for one stage and an inline URL for the other.
The third shape has invalid fragment source and displays its fallback
material. The model checks pixels for stage assembly, source forms,
custom field uniform binding, texture sampling by the shader and fallback
(§31.4.6, §31.4.8, §31.2.2.5, §18.2.5, §31.2.3.2, §31.2.2.6).
The GL run also submits the supplied vertex program to a shader compiler.

A model that needs files provides their names and bytes through `files()`.
Each case writes those files beside the generated scene. Reproductions
include the resources for the scene that remains after shrinking.

## Models

### Statements and name scope

`ExternalPrototype` checks the observable field value of a loaded
`ExternProtoDeclare` by routing through its interface. A URL without a
fragment selects the library's first definition. A named fragment selects
that PROTO, and a missing first file falls through to the next URL
(§4.4.5.2–§4.4.5.3). The observation begins after three runner ticks under
the local loading reading. A value authored on the instance overrides the
implementation default.

`InlineLengthUnit` detects where a viewer-space pointer ray meets a box
inside an Inline. It checks translation in metres when no unit is
overridden and scales the translation by the Inline's own length conversion
factor when a UNIT is present (§4.3.6, §7.2.5.5).

`AnchorFragment` clicks a box inside an Anchor and checks the binding state
after the press and release. It checks an empty URL, a same-scene Viewpoint
fragment and a Viewpoint with the same DEF hidden inside a prototype
(§9.4.1, §4.4.7). The activation uses the runner's pointer and button input.
The validation suite checks the PROFILE and COMPONENT declarations at the
document boundary (§7.2.5.2–§7.2.5.4).

### Physics stops, sleeping and contact

`DoubleAxisHingeStops` sends a torque-free turn toward symmetric stops on
the joint's first axis. The hard constraint case measures the angle limit
and checks resting at bounce 0 and the stated full-reflection reading at
bounce 1 (§37.4.8). A soft collection also exercises unconstrained rotation
with positive `constantForceMix` (§37.4.11). The model leaves the motion at
and after a soft stop open because the clause gives no numerical response.

`CollisionActivity` moves a sphere into a fixed sphere in a
`CollisionSpace`, then observes the sensor's active state and its one
anonymous `Contact` node. The model checks both states after a presentation
frame and uses a separated pair as its control (§37.4.5–§37.4.7).

`AutoDisableMotion` checks speed before and after the quiet interval and
checks cases above the linear speed threshold. It uses the stated reading
that both autoDisable switches must be enabled and the speeds must remain
under their limits through the interval (§37.4.10–§37.4.11).
### DIS modes and local transforms

The four PDU mode models drive each of the three network modes with both
intervals set to zero. They observe the stored flags and the events sent
on transitions (§28.2.3). Initialization is checked at the end of the
first tick. An unchanged flag may be published again. The models use no
network messages, so the sensor stays inactive.

`EspduPose` uses a pointer ray to verify the position of a box before and
after a local write to a standalone `EspduTransform.translation`
(§28.3.3). Incoming PDU state, timestamps and dead-reckoning trajectories
are exercised by the DIS C++ suite using a simulated transport.

### Volume placement and rendering

`VolumePlacement`, `IsoSurfacePlacement` and `SegmentedPlacement`
compare the local box centred on the origin with the world bounds under a
scaled and translated parent. They repeat the observation after resizing,
hiding and restoring the node (§10.3.1, §41.2.2.1, §41.3.2).

`VolumeOpacity` compares the endpoints of a two-texel transfer function,
a transparent transfer function, and disabled top-level styles
(§41.3.3, §41.4.7). `VolumeSegments` exercises the render style selected
by the voxel's segment and checks default and explicit segment masks
(§41.4.9). `IsoContour` checks a single isovalue crossing a ramp and the
absence of a surface outside the data range or below the configured
gradient tolerance (§41.4.6). `VolumeNormals` uses a directional light
with the tone mapping equation to check the RGB to XYZ mapping, ignored
alpha and fallback on insufficient components. The signed encoding is
a stated reading (§41.2.2.2.2, §41.4.12). The software OpenGL smoke test
is `x3d_poc_spec_volume_pixels_gl`.

| Module | Nodes | Clauses |
|---|---|---|
| `interpolation.py` | ScalarInterpolator, PositionInterpolator, PositionInterpolator2D, CoordinateInterpolator, CoordinateInterpolator2D, NormalInterpolator, OrientationInterpolator, ColorInterpolator | §19.2.2, §19.3.1, §19.4 |
| `interpolation.py` | SplineScalarInterpolator, SplinePositionInterpolator, SplinePositionInterpolator2D | §19.2.4 |
| `interpolation.py` | EaseInEaseOut | §19.4.4 |
| `event_utilities.py` | BooleanFilter, BooleanToggle, BooleanTrigger, IntegerTrigger, TimeTrigger, BooleanSequencer, IntegerSequencer | §30.2.4, §30.3.1, §30.4 |
| `time.py` | TimeSensor | §8.2.4, §8.4.1 |
| `text.py` | Text and FontStyle. A second Text supplies natural line dimensions. The model checks lengths, spacing, axis directions, justified bounds, and initial and redraw events after a string write and FontStyle replacement. | §15.2.2.3, §15.4.1, §15.4.2 |
| `particles.py` | Particles. Checks enable and restart, lifetimes, creation pauses, origin and direction of sampled births, force, wind, bounds and HSV ramps through captured frames. | §40.2.3 to §40.2.5, §40.3.1, §40.4.1 to §40.4.10 |
| `timepause.py` | TimeSensorPause: a TimeSensor, looping or not, paused and resumed by `set_pauseTime` and `set_resumeTime` to times now, ahead or past | §8.2.4.2, §8.2.4.4, §8.4.1 |
| `picking.py` | LinePickSensor (GEOMETRY): one segment in a moved, turned and scaled Transform, three Box targets, sortOrder CLOSEST, ALL and ALL_SORTED, targets and segment moved at run time | §38.2.2, §38.2.3, §38.3.2, §38.4.1 |
| `picking.py` | PointPickSensor, PrimitivePickSensor (Box, Sphere, Cylinder, Cone) and VolumePickSensor (convex Box or octahedron), in a moved, turned and scaled Transform, with PickableGroup (`pickable`, `objectType`, `matchCriterion`), `enabled` and moved targets | §38.2.2, §38.2.3, §38.3.1, §38.3.2, §38.4.2 to §38.4.5 |
| `pointing.py` | TouchSensor, beside a Box in nested Transforms, with an unsensed Box that can block the bearing | §20.2, §20.4.4, §13.3.1 |
| `pointing.py` | PlaneSensor, CylinderSensor, SphereSensor, in the same scenes | §20.2.2, §20.4.1, §20.4.2, §20.4.3 |
| `keys.py` | KeySensor, StringSensor, each beside a disabled sensor of each type, so enabling hands the keyboard over | §21.2, §21.4.1, §21.4.2 |
| `envsensors.py` | ProximitySensor in a translated, rotated and scaled Transform, beside a Viewpoint at the origin, so the runner's viewer pose is the viewer's world pose | §22.4.1 |
| `envsensors.py` | TransformSensor in a Transform of its own, watching a Transform that holds a small Box or nothing; inputs move the target and the sensor's frame | §22.4.2 |
| `envsensors.py` | VisibilitySensor in a Transform of its own, seen from a few metres by a viewer looking at it or away | §22.4.3 |
| `nurbs.py` | NurbsPositionInterpolator, NurbsOrientationInterpolator, NurbsSurfaceInterpolator | §27.2.3, §27.3.2, §27.4.5, §27.4.7, §27.4.9 |
| `rendering.py` | TriangleSet, IndexedTriangleSet, TriangleFanSet, TriangleStripSet, IndexedTriangleFanSet, IndexedTriangleStripSet | §11.2.3, §11.3.2, §11.4.7 to §11.4.9, §11.4.13 to §11.4.15, §13.3.6 |
| `rendering.py` | IndexedLineSet, LineSet, PointSet | §11.2.2.5, §11.4.6, §11.4.10, §11.4.12 |
| `geometry3d_indexed_faces.py` | IndexedFaceSet, on prisms, pyramids, folded strips and height grids under random affine maps, with convex and concave faces | §11.2.3, §11.3.2, §13.3.6 |
| `geometry3d_elevation_grid.py` | ElevationGrid, flat and uneven, from 0 to 5 vertices a side | §11.2.3, §13.3.4 |
| `binding.py` | Viewpoint, OrthoViewpoint, GeoViewpoint and a viewpoint's `navigationInfo`; NavigationInfo; Background and TextureBackground; Fog: `set_bind`, `isBound`, `bindTime`. LayerBinding: two Layers of a LayerSet, each with two viewpoints and a Fog | §7.2.2, §23.3.1, §24.2.1, §35.2.3 |
| `cascade.py` | EventCascade: random ROUTE networks, loops and repeated routes among BooleanFilter, BooleanToggle, BooleanTrigger, IntegerTrigger and TimeTrigger nodes; every order a cascade allows | §4.4.8.2 to §4.4.8.5 |
| `scripting.py` | ScriptEvents: an ECMAScript Script's initialize(), prepareEvents(), input functions, eventsProcessed() and directOutput set and read on an IntegerTrigger | §29.2.3 to §29.2.6, §29.2.9 |
| `scripting.py` | ScriptNodeElements: merged translation component assignments and indexed child replacement through a direct-output Script | §29.2.6 |
| `navigation.py` | LodLevels: LOD `level_changed` for viewer poses in a moved, turned and scaled Transform, with fewer or more levels than ranges. FlyNavigation: travel by `nav-move` and `nav-key` under a NavigationInfo's type list and speed, from a Viewpoint in a moved, turned and scaled Transform, read from a ProximitySensor around the world. CollisionEvents: Collision `isActive` and `collideTime` as FLY carries the avatar into a box ahead, with the avatar colliding at load, nested, disabled and proxy Collision nodes, a box outside any Collision in the way, and a box it passes beside. ViewpointTransition: the path a ProximitySensor sees when a second Viewpoint is bound, under each `transitionType` (with unknown and empty lists) and `transitionTime`, `jump` TRUE and FALSE, `transitionComplete`, and the `enterTime` of a jump into a small sensor | §22.4.1, §23.3.1, §23.4.2, §23.4.3, §23.4.4 |
| `core.py` | MetadataBoolean, MetadataDouble, MetadataFloat, MetadataInteger: `value` in a MetadataSet on a WorldInfo, set directly and by a ROUTE | §4.4.2.2, §7.2.4.3 |
| `geospatial.py` | GeoPositionInterpolator in GD (either axis order, longitudes in -180..180 or 0..360), UTM (either order, both hemispheres), GC and WM frames, on all 23 ellipsoids, with and without a GeoOrigin in another frame: `geovalue_changed` and `value_changed` | §19.2.2, §19.3.1, §25.2.2 to §25.2.5, §25.3.6, §25.3.7 |
| `followers.py` | ScalarDamper, PositionDamper, PositionDamper2D, ColorDamper, OrientationDamper, CoordinateDamper, TexCoordDamper2D with `order` 0 to 5, inputs to `set_destination`, `set_value`, `tau` and `tolerance` | §39.2, §39.3.2, §39.3.3, §39.4.3 to §39.4.9 |
| `followers.py` | ScalarChaser, PositionChaser, PositionChaser2D, ColorChaser, OrientationChaser, CoordinateChaser, TexCoordChaser2D with `duration` 0.25 to 1, overlapping `set_destination` events and `set_value` | §39.3.1, §39.3.3, §39.4.1, §39.4.2, §39.4.5, §39.4.10 to §39.4.14 |
| `grouping.py` | SwitchChoice: which of three children a Switch traverses, seen through a TouchSensor on each child's box as the pointer visits one box at a time, as `whichChoice` changes between choices, -1 and values past the last child; a BooleanToggle under one child shows events still flow. BillboardFacing: where a Billboard about the Y axis, the X axis, a tilted axis or 0 0 0 turns a box beside its origin, found by pointing from the viewer at it and at its unturned place, before and after binding a second viewpoint elsewhere | §4.4.2.2, §10.4.3, §20.4.4, §23.4.1 |
| `physics.py` | RigidBody (one body in its own collection: gravity, forces, torques, damping, fixed and enabled at run time, velocity and pose writes) | §37.2.2.1, §37.4.10, §37.4.11 |
| `physics.py` | BallJoint, SingleAxisHingeJoint, SliderJoint, DoubleAxisHingeJoint, UniversalJoint, MotorJoint, between a fixed body 1 and a free body 2 with no gravity; hinge and slider stops, motors, `forceOutput` | §37.2.4, §37.2.5.1, §37.3.3, §37.4.1, §37.4.6 to §37.4.9, §37.4.12 to §37.4.14 |
| `geometry3d_primitives.py` | Box, of random size | §13.3.1 |
| `geometry3d_primitives.py` | Cone, Cylinder and Sphere, of random sizes, with each part on or off | §13.3.2, §13.3.3, §13.3.7 |
| `geometry3d_extrusion.py` | Extrusion: open, closed and concave crossSections in both directions; straight, bent, closed and doubled spines; one, per-point or surplus scale and orientation values; caps, ccw, convex, creaseAngle | §11.2.3, §13.3.5 |
| `geometry2d.py` | Arc2D, Circle2D, Disk2D, ArcClose2D (PIE and CHORD), on radii from 0.5 to 3 and angles on a pi/8 grid in [-2pi, 2pi], equal or 2pi or more apart included | §14.2.1, §14.3.1 to §14.3.4 |
| `geometry2d.py` | Polyline2D, Polypoint2D, Rectangle2D, TriangleSet2D, with clockwise and degenerate triangles and surplus vertices | §14.2.1, §14.3.5 to §14.3.8 |
| `cad.py` | QuadSet, IndexedQuadSet, on boxes, prism bands, folded strips and concave darts turned by axis permutations, with quads drawn twice or collapsed and short remainders | §11.2.3, §32.4.5, §32.4.6 |
| `networking.py` | InlineLoad: an Inline loading one of two files beside the scene, each exporting an IntegerTrigger that the main scene imports from inside a Group and routes through; `load` and `url` changes (the same url again included) and an integerKey set on the imported node show which file is loaded and whether a reload read it afresh. LoadSensorWatch: two Inlines, one LoadSensor on each and one on both, under `load` changes and `url` changes to files that exist and one that does not | §4.4.2.2, §9.2.5, §9.2.6, §9.4.2, §9.4.3, §30.4.6 |

### Readings

| Model | Rule | Reading |
|---|---|---|
| Spline interpolators | `closed` | A closed spline wraps the lengths of the key intervals round its ends, not the key values |
| Spline interpolators | `clamp-low`, `clamp-high` | A fraction outside the keys gives the nearest end value, as §19.2.2 states for linear interpolators |
| Text | `max-extent` | After per-line length, a single factor fits the longest string along the major axis and compresses all strings proportionally (finding `TEXT-MAX-EXTENT-SCALE`) |
| Particles | `burst-clock`, `wind-pressure` | The first frame after enabling shows the initial burst. Constant wind acceleration uses base-ten pressure times surface area divided by mass and caps at wind speed (finding `PARTICLE-MODEL-READINGS`). |
| EaseInEaseOut | `domain` | The eased fraction of a key interval is mapped back onto that interval (finding `INTERP-EASE-DOMAIN`) |
| Sequencers | `past-last-repeated` | A fraction past a repeated last key selects the last key value (finding `SEQ-PAST-REPEATED-LAST-KEY`) |
| Sequencers | `last-repeated` | A fraction equal to a repeated last key selects the first or the last value given for it |
| TimeSensor | `enable` | Enabling at run time decides activity as a read from a file does |
| TimeSensor | `elapsed` | `elapsedTime` counts from `startTime` or from the tick that first reached it |
| Pointing sensors | `hover-held` | While the button is held after a press that activated no sensor, an enabled sensor still sends `isOver` and hit events (finding `PDS-HOVER-WHILE-HELD`) |
| Pointing sensors | `pointer-first` | A move and a button change in one tick act in that order (finding `PDS-MOVE-BEFORE-BUTTON`) |
| Drag sensors | `over` | `isOver` follows the bearing as the TouchSensor clause defines it |
| Drag sensors | `unmoved-release` | A release after no movement leaves `offset` as it was or sets it to the value a movement back to the press point would send |
| PlaneSensor, CylinderSensor | `axis-frame` | With an `axisRotation`, the outputs and `offset` are in the sensor's own coordinate system (finding `CS-AXIS-FRAME`) |
| CylinderSensor | `disk-plane` | The disk lies through the press point (finding `CS-DISK-PLANE`) |
| CylinderSensor | `cylinder-axis` | The cylinder's axis is the local sensor Y axis, not the parent's |
| CylinderSensor | `offset-angle` | `offset` holds the last angle, or the same angle a full turn away when it is past a half turn |
| Key device sensors | `enable-active` | Enabling a disabled sensor sends `isActive` TRUE (finding `KEYSENSOR-ENABLE-ACTIVATES`) |
| Key device sensors | `disable-active` | Disabling a sensor whose `isActive` is TRUE sends `isActive` FALSE |
| Key device sensors | `load-inactive` | A sensor enabled in the file starts inactive and silent |
| KeySensor | `each-key` | With another key held, each press still sends `isActive` TRUE and each release FALSE |
| KeySensor | `modifier-active` | Shift, control and alt count as keys for `isActive` |
| ProximitySensor | `per-field` | Between entry and exit each pose output is sent only when its own value changes; a head turn alone sends no `position_changed` (finding `ENV-04`) |
| ProximitySensor | `exit-pose` | Leaving sends the pose outputs that changed, the position being the current one or the point where the line left the box (finding `AUD-ENV-4`) |
| ProximitySensor | `disable-exit` | Disabling an active sensor sends `isActive` FALSE and `exitTime` at the current time (finding `AUD-ENV-2`) |
| ProximitySensor | `region` | A change of `center` or `size` that puts the viewer inside or outside the box sends `isActive` and, on entry, the pose |
| ProximitySensor | `region-time` | That change enters or leaves at the time of the change, with no motion to interpolate (finding `PROX-ENTRY-WITHOUT-MOTION`) |
| TransformSensor | `target-pose` | The target's position and orientation are its origin and axes in the sensor's coordinate system, not measured from `center` (finding `TS-REGION-FRAME`) |
| TransformSensor | `event-time` | The target moves by events, so `enterTime` and `exitTime` are the time of the tick that moved it in or out |
| TransformSensor | `point-target` | A target with no geometry is the point at its origin |
| TransformSensor | `per-field`, `exit-pose`, `region`, `disable-exit` | As for ProximitySensor |
| TransformSensor | `enable-enter` | Enabling with the target inside enters at the current time with the pose, as a sensor read from the file does |
| VisibilitySensor | `behind` | A box wholly behind the viewer is unseen (the clause lets a browser err towards TRUE) |
| VisibilitySensor | `zero-volume` | A box with a zero size component has no effect on the view |
| VisibilitySensor | `enable-enter`, `disable-exit` | As for ProximitySensor, without the pose |
| NURBS interpolators | `weights` | `controlPoint` holds homogeneous coordinates, the weight times the point (finding `NRB-4`) |
| NURBS interpolators | `default-knots` | A missing or wrong-length knot vector is the clamped uniform vector on [0,1] or the unclamped one i/(n+order-1) (finding `NURBS-DEFAULT-KNOTS`) |
| NURBS interpolators | `clamp` | A fraction outside the knot domain evaluates at the nearer end (finding `NURBS-FRACTION-OUTSIDE-DOMAIN`) |
| NurbsOrientationInterpolator | `tangent` | The rotation turns +Z onto the unit tangent; the roll about it is not compared (finding `NURBS-ORIENT-AXIS`) |
| Triangle sets | `smooth-normal` | The average of the normals of the triangles sharing a vertex is the normalized mean of their unit normals, or the area- or angle-weighted mean |
| Triangle sets | `default-texcoord` | Texture coordinates default as §13.3.6 gives for IndexedFaceSet, over the bounding box of the coordinates the triangles use or of all of them |
| Line and point sets | `normal-node` | A Normal node's vectors are chosen as the coordinates are: by coordIndex for IndexedLineSet, in order for LineSet and PointSet |
| IndexedFaceSet | `face-normal` | With `normalPerVertex` FALSE and no normal node, each face keeps its own normal: §11.3.2's per-face rule holds for generated normals and `creaseAngle` smooths per-vertex normals only (finding `GENERATED-NORMALS-PER-FACE`) |
| IndexedFaceSet | `crease-normal` | A smoothed normal averages the faces sharing the coordinate whose normals lie within `creaseAngle` of the corner's face, each face once: the mean of unit normals, or the area- or angle-weighted mean |
| ElevationGrid | `flat-normal`, `face-normal` | A generated normal without smoothing, or with `normalPerVertex` FALSE, is its triangle's or its quadrilateral's: they differ where the quadrilateral is not planar (finding `GENERATED-NORMALS-PER-FACE`) |
| ElevationGrid | `crease-normal` | The faces averaged at a vertex are its triangles or its quadrilaterals, by unit, area or angle weight |
| IndexedFaceSet | `default-texcoord` | "The bounding box of the shape" is that of the coordinates the faces use or of all of them |
| Binding stacks | `bind-time-pushed`, `no-bind-time`, `bind-time-other` | A node pushed down from the top is unbound and sends `bindTime`; one removed from below the top sends none; Background, Fog and NavigationInfo send `bindTime` as viewpoints do (finding `BIND-TIME-EVERY-TRANSITION`) |
| BackgroundBinding | `shared-stack` | Background and TextureBackground share one stack (finding `BIND-BACKGROUND-SHARED-STACK`) |
| ViewpointBinding | `vp-nav-pushed` | A viewpoint pushed down passes `set_bind` FALSE to its `navigationInfo` (finding `BIND-NAVINFO-PUSHED-DOWN`) |
| EventCascade | `fan-in` | Every event that reaches an input field in a timestamp is processed, a later one as well as the first |
| EventCascade | `redundant-alias` | Routes naming an inputOutput field once by its plain name and once by its `set_` or `_changed` name repeat one path |
| ScriptEvents | `init-direct` | What initialize() sends to another node is processed before the first frame |
| ScriptEvents | `ep-each` | eventsProcessed() runs once after the events each cascade brings the script, and not otherwise |
| ScriptEvents | `prepare` | prepareEvents() runs once in every timestamp, from the first frame on |
| LodLevels | `first`, `steady` | The level first shown is sent in the first frame; no `level_changed` while the level stays |
| LodLevels | `too-few` | With fewer levels than ranges plus one, the last level is shown for the lower levels and `level_changed` gives its index |
| LodLevels | `forced` | After initial selection, forced LOD activates one intervening level per SDK tick until reaching the level for the current position. |
| FlyNavigation | `fly-axes` | Forward travel is along the view direction, right along the view's +X, up along the viewpoint coordinate system's +Y; keys 1 to 4 travel forward, back, left and right |
| FlyNavigation | `held` | Every tick at which a move is held travels one tick's worth; the tick that releases it does not |
| FlyNavigation | `entry` | The ProximitySensor around the world reports the viewer's pose in the first tick |
| BillboardFacing | `align` | With `axisOfRotation` 0 0 0 the local Z axis points at the viewer and the local Y axis is the viewer's Y axis made perpendicular to Z |
| ViewpointTransition | `linear-turn` | Under LINEAR the orientation turns along the shortest arc, in proportion to the time |
| ViewpointTransition | `linear-zero` | A LINEAR transition of zero seconds is a teleport |
| ViewpointTransition | `complete-true`, `sampled` | `transitionComplete` carries TRUE; a LINEAR transition ends at the first tick at or after `transitionTime` from the bind |
| CollisionEvents | `sampled` | `collideTime` is the timestamp of the tick whose move makes contact |
| CollisionEvents | `load-active` | A Collision colliding when read also sends `isActive` TRUE in that timestamp |
| CollisionEvents | `pressing` | While the avatar keeps moving into the geometry it touches, no second `isActive` TRUE is sent |
| InlineLoad | `load-at-start`, `load-request`, `url-reload` | Content asked for (at load, by `load` TRUE or a new `url`) is in place from the next tick; the tick of the request is open |
| InlineLoad | `url-stored` | A `url` set while nothing is loaded loads nothing; a later `load` TRUE loads the url set last |
| InlineLoad | `load-again` | `load` TRUE sent to a loaded Inline keeps its content and that content's state |
| LoadSensorWatch | `reopen` | A watched Inline that loads again (`load` TRUE, a new `url`) starts every LoadSensor watching it afresh, and each reports the new outcome |
| LoadSensorWatch | `load-time` | `loadTime` is the time of the cascade that reports the load |
| LoadSensorWatch | `start-failure` | A child that failed to load before the first tick is reported as a failure |
| LoadSensorWatch | `unload-quiet` | Unloading (`load` FALSE) is not loading, so the sensors send nothing |
| GeoPositionInterpolator | `initial` | Read before any input, `geovalue_changed` is `keyValue[0]` and `value_changed` its local coordinate |
| GeoPositionInterpolator | `local-wm` | Web Mercator is the spherical pseudo-Mercator of EPSG:3857 on the WGS84 semi-major axis |
| GeoPositionInterpolator | `ellipsoid` | A coordinate on another ellipsoid converts to geocentric with that ellipsoid's shape, with no datum shift |
| Dampers | `step` | A destination received in a timestamp applies from the next step (§39.2: the output follows events received at earlier times); `tau` and `tolerance` received in it apply to its own step (finding `FOL-DAMPER-ONE-STEP`) |
| Dampers | `load-step` | The initial transition takes its first step one frame after initialization |
| Dampers | `end-vector` | A vector or colour filter's difference is the length of the difference vector; an orientation filter's difference is the geodesic rotation angle; a Coordinate or TexCoord filter's difference is the maximum element distance |
| Dampers | `init-within` | Initial values already within tolerance send the destination at the first frame, after the `isActive` TRUE of initialization |
| Dampers | `set-value-restart` | A `set_value` away from the destination starts a transition back to it: `isActive` TRUE at once when idle, at the next frame when it stopped a transition (finding `FOL-10`) |
| Chasers | `step` | Each event keeps the time of the timestamp it was received in: no time slots, so `D` is `duration` (finding `FOL-CHASER-AFTER-INPUTS`) |
| Chasers | `start-value` | The tick of an event that starts a transition may send the unchanged output |
| Chasers | `set-value-restart` | As for dampers |
| TimeSensorPause | `pause-tick` | The tick that pauses may send the outputs for its own time, the values the clock freezes at |
| TimeSensorPause | `resume` | Resuming sends `isPaused` FALSE; a paused sensor stays paused until the resume condition holds, even when the pause condition no longer does |
| TimeSensorPause | `end` | A non-looping sensor ends when its clock, without paused spans, reaches the end of the cycle; the final `time` is the wall time of that moment |
| TimeSensorPause | `elapsed` | As for TimeSensor, less the time spent paused |
| LinePickSensor | `next-frame` | The tick after the scene changes reports it; the scene as read is reported at the first tick |
| LinePickSensor | `point` | Every face crossing of a picked box is a picked point, so a box the segment passes through gives two |
| LinePickSensor | `normal` | Each crossing's normal is the outward normal of its face |
| LinePickSensor | `closest` | CLOSEST is the box whose first crossing is nearest the segment's first vertex, with all its crossings |
| LinePickSensor | `all`, `sorted` | Each box's crossings are listed together, nearest first, so `pickedPoint` follows `pickedGeometry`; ALL_SORTED orders the boxes by their first crossing, so the points of overlapping boxes are not in one distance order |
| LinePickSensor | `clear` | With nothing picked, `pickedPoint` and `pickedNormal` are sent empty |
| PointPickSensor, PrimitivePickSensor, VolumePickSensor | `next-frame` | As for LinePickSensor |
| PointPickSensor, PrimitivePickSensor, VolumePickSensor | `object-type` | `ALL` in `objectType` (when neither side has `NONE`) matches regardless of `matchCriterion` (finding `PICK-MODEL-READINGS`) |
| PointPickSensor | `point`, `clear` | A point inside multiple overlapping targets is reported once in `pickedPoint`; when nothing is picked, `pickedPoint` is sent empty |
| RigidBody | `derived-inertia` | An inertia left at the identity default turns the body as its massDensityModel would (finding `CONF-RBP-IDENTITY-INERTIA`) |
| RigidBody | `velocity` | A `linearVelocity` given with no forces is where the motion starts; gravity still changes it |
| RigidBody | `damp` | With `autoDamp` TRUE a force of -linearDampingFactor v and a torque of -angularDampingFactor w act on the body |
| Joints | `on-change` | A selected output is sent after each step that changes it; a repeat of an unchanged value is allowed (finding `CONF-RBP-JOINT-ON-CHANGE`) |
| Joints | `local` | Body anchor points and axes are given in each body's frame, now or at the start (§37.2.5.1) |
| Hinge joints | `sign` | Angles count from the initial pose; either turning sense is accepted for an angle and its rate together |
| SliderJoint | `separation` | `separation` counts from the initial pose, positive apart |
| Cone, Cylinder, Sphere | `side-normal`, `sphere-normal` | A generated normal is the surface's exact normal at the vertex: the node stands for an exact surface, drawn smooth |
| Cone, Cylinder, Sphere | `side-texcoord`, `sphere-texcoord` | T runs from 0 at the bottom to 1 at the top in proportion to height (for the sphere, or to latitude angle) |
| Extrusion | `side-texcoord` | u and v run in proportion to length along the crossSection and the spine, or to the point's index; where corners of a face coincide, the vertex may carry either corner's value |
| Extrusion | `cap-texcoord` | The cap texture, scaled and moved onto the crossSection, puts its minimum X and Z at 0 |
| Extrusion | `crease-normal` | Side faces sharing a vertex position are adjacent, the seam of a closed crossSection or spine included; a cap within `creaseAngle` may join the average or not |
| Extrusion | `sides-nonplanar` | A non-planar side quad, which §13.2.2 leaves undefined, is two triangles on its corners split along either diagonal; its normals are open |
| Geometry2D faces | `front-normal` | A face's normal is +Z, its front side (14.2.1 says which side is the front, not what the normal is) |
| Geometry2D faces | `face-texcoord` | An image upright seen from +Z fills the shape: Rectangle2D's rectangle; Disk2D's square round its outer circle; ArcClose2D's square round the whole circle or its bounding box; TriangleSet2D's vertices' bounding box, stretched or scaled by its longer side (finding `G2D-ARC-TEXTURE-BOX`) |
| Arc2D | `arc-full` | Angles 2pi or more apart give the whole circle, as 14.3.2 says for ArcClose2D (finding `G2D-ARC-FULL-TURN`) |
| QuadSet, IndexedQuadSet | `default-texcoord` | Without texCoord, texture coordinates are generated as 13.3.6 does for IndexedFaceSet, over the box of the coordinates the quads use or of all of them |
| IndexedQuadSet | `smooth-normal` | The average over the quads sharing a vertex counts each quad once and is the mean of unit normals, or the area- or angle-weighted mean (finding `CAD-QUAD-NORMALS`) |

### Not modelled

| Model | Left open |
|---|---|
| Linear and spline interpolators | Key and key value counts that do not correspond; a fraction in the same tick as a new key list |
| OrientationInterpolator | Key orientations within 0.2 rad of a half turn apart, which have no shortest path |
| Text | Natural glyph metrics, the vertical origin offset for horizontal minor FIRST, script- or language-specific shaping, and whether non-default lengths or maxExtent produce bounds events |
| Particles | The specific random samples, steady emission counts and timing, the exact expiry frame, and activity transition timing when a steady emitter is switched off. Sample predicates open when no particle is observable. |
| ColorInterpolator | Key colours with hues more than 0.4 of the circle apart |
| NormalInterpolator | Key normals more than about 143 degrees apart |
| EaseInEaseOut | Fractions outside the key range; fewer than two keys |
| Sequencers | The first fraction in the first interval; a fraction after `next` or `previous` that selects the same value |
| TimeSensor | `pauseTime` and `resumeTime` (in TimeSensorPause); `cycleInterval` changed while active; a `startTime` whose run is over when it is set; two inputs in one tick; the X3D 4.1 cycle outputs |
| Pointing sensors | Whether disabling a sensor under the pointer sends `isOver` FALSE; the over state of a sensor enabled under a still pointer until it moves; an event to the sensor in the tick of a pointer change; rays within 0.2% of a box edge; two presses or releases in one tick; geometry other than Box; DEF/USE and tied sensors (in the scene suite) |
| TouchSensor | What disabling an active TouchSensor sends |
| Drag sensors | `trackPoint_changed` and the value at the press; a bearing that leaves the virtual geometry, grazes a sphere or cylinder within 5% of its radius, or lies within about 11 degrees of the tracking plane; whether `set_enabled` FALSE applies `autoOffset` |
| CylinderSensor | A press bearing within 0.02 rad of `diskAngle`; a press point or disk intersection within 0.05 of the axis; a press on the far side of its cylinder; a drag carried within 0.3 rad of a half turn |
| SphereSensor | A press point within 0.05 of the centre or on the far side of its sphere; a turn of more than about 162 degrees from the press point |
| Key device sensors | Enabling an enabled sensor; two inputs in one tick; several sensors enabled in the file; key auto-repeat |
| KeySensor | The release of a key pressed while the sensor was disabled; what the string terminator and deletion keys send |
| ProximitySensor | Whether disabling sends the pose; a line between two outside positions that crosses the box (it would enter and leave in one timestamp); a viewer within 0.02 of a face; viewer motion and an event to the sensor in one tick; DEF/USE instances, insertion and removal, LOOKAT and Viewpoint binds (in the scene suite) |
| TransformSensor | A Box target partly in the box, or nearer to it than its rotated bounds reach (which bounds count is not stated); whether disabling sends the pose; targets other than a Transform holding a Box; DEF/USE sensors, insertion and removal |
| VisibilitySensor | A box neither well inside the view volume (its centre within 80% of half the field of view) nor wholly behind the viewer, since the view volume's width depends on the host's aspect ratio; near and far planes; DEF/USE sensors, insertion and removal |
| StringSensor | `isActive` for a terminator with no string begun, or for a character while `isActive` is already TRUE or after deletion emptied the string; deleting from an empty string; a string after its sensor was disabled, until a terminator |
| NURBS interpolators | Whether an order above 4 is refused; an order below 2, fewer control points than the order, a full-length knot vector that decreases or repeats a knot too often, more weights than control points; a `controlPoint` change at run time; a fraction in the same tick as a field change |
| NurbsOrientationInterpolator | A fraction on a knot where the curve is only C0, or where the derivative vanishes; the roll about the tangent |
| NurbsSurfaceInterpolator | `normal_changed` on a C0 knot line or where dS/du x dS/dv vanishes; `uDimension` x `vDimension` other than the number of control points |
| IndexedFaceSet | Faces with fewer than three distinct vertices, indices out of range, concave faces under `convex` TRUE, faces sharing three vertices; index lists without the -1 markers of `coordIndex` and short attribute lists; authored normals facing against the face; a vertex whose faces `creaseAngle` does not split into groups within it of each other and beyond it of the rest, or where two faces meet within 0.001 rad of it; non-planar and self-intersecting faces (never generated); `set_*Index` events |
| ElevationGrid | Fewer heights than the grid needs, short colour, normal or texture coordinate lists, authored normals facing against ccw, vertices where `creaseAngle` does not split the faces cleanly in both readings; spacings of zero or less; `set_height`; GeoElevationGrid |
| Box, Cone, Cylinder, Sphere | Sizes of zero or less; how finely curved parts are tessellated; normals and S at a cone's apex and a sphere's poles |
| Extrusion | Between one and n scale or orientation values; spines whose SCP the clause leaves unsettled (a spine doubling back, a Z axis perpendicular to the previous one, a closed spine whose ends disagree or whose closing point is collinear); self-intersecting, concave under `convex` TRUE, or overlapping faces; normals of non-planar quads and of vertices on a straight edge of a face; `set_*` events |
| Geometry2D | Radii and sizes of zero or less, innerRadius above outerRadius; how finely arcs and discs are tessellated; LineProperties, FillProperties and point size; set_ events on `point` and `vertices` |
| QuadSet, IndexedQuadSet | Non-planar and self-intersecting quads; indices out of range; short colour, normal or texture coordinate lists; Normal nodes with normalPerVertex FALSE; attributes of a quad drawn twice or with a collapsed corner, and of a quad holding a collapsed quad's corners; `set_index`; attrib and fogCoord |
| Line and point sets | Indices out of range, counts below two or past the coordinates, a polyline of one vertex where colours go per polyline, index lists without the -1 markers, short colour or normal lists; zero-length segments and the values of a segment drawn twice; texture coordinates, which these nodes have no field for; LineProperties and point size |
| RigidBody | Time: each frame's interval or whole fixed steps that trail it (finding `CONF-RBP-STEP-CLOCK`); the velocity a fixed body reports; collisions, collidables and more than one body |
| Joints | Outputs in the first frame and in the frames around a stop's impact; which outputs come when `forceOutput` changes; how a body leaves a stop under `constantForceMix` above 0 (40% of cases set it to 0); motor outputs of a joint at rest; gravity, contacts, joint `stop*Bounce` |
| Triangle sets | Counts below 3, more vertices than the coordinates hold, indices out of range; fewer colours, normals or texture coordinates than coordinates; an authored normal facing against the triangle's front side; normals from a Normal node with `normalPerVertex` FALSE; attributes of a degenerate triangle and generated normals at a vertex one shares; which of two triangles with the same corners carries which attributes |
| Binding stacks | Two inputs in one tick whose orders give different events; whether a node removed from the scene graph, which the host still references, stays in its stack; `bindTime` at load; content outside the LayerSet (layer 0) beside layers; Inline and PROTO candidates for the first bind |
| EventCascade | The value of an event whose orders differ (open, `order`); whether an input that comes after its node's outputs have sent their events changes the node's state (open, `drop-state`: the runtime's BooleanToggle flips and shows the new value, its ROUTEs keep the first); type-mismatched routes; routes added or deleted at run time; PROTO interface fields |
| ScriptEvents | `mustEvaluate` FALSE; Script outputs routed back into the script; shutdown(); `url` changes; Java scripts; two inputs whose orders give different values (open) |
| LodLevels | An empty `range`; distances within 10% of a range; nested LODs; viewer poses from a Viewpoint other than one at the origin |
| FlyNavigation | What a move does under EXAMINE, LOOKAT, EXPLORE, WALK or ANY (open); two axes at once; drags (yaw and pitch); terrain following; transitions between viewpoints |
| CollisionEvents | Whether an avatar resting against geometry still collides, and so when `isActive` FALSE comes (open); where the blocked avatar stops; contact within 0.15 of a step of the threshold; glancing contact at a box's edge; WALK; line and point geometry |
| ViewpointTransition | ANIMATE (open: browser-specific); `transitionComplete` at load (open); when a small sensor is entered during a LINEAR transition (open); unbinding back (the un-jump); `retainUserOffsets`; transitions in a scaled frame; a bind during a transition |
| Metadata | MetadataString and MetadataSet values; `name` and `reference` |
| GeoPositionInterpolator | `value_changed` under `rotateYUp` (open: the heading about +Y is not given); elevations above the WGS84 geoid; key values across the antimeridian or a UTM zone edge; points more than 2.5 degrees from the zone's central meridian; a UNIT statement for angles; `geoSystem` strings the clause does not list |
| Dampers | `tolerance` -1 (the browser chooses the end) and 0; a difference within 0.01% of the tolerance; `set_value` with `order` or `tau` 0; `set_destination` to the value already reached; `isActive` at a frame that ends one transition and starts another; whether the first frame of an initial transition sends `initialValue`; length changes in CoordinateDamper and TexCoordDamper2D |
| Chasers | A destination equal to the one set (open: whether a zero transition starts or prolongs one); `duration` 0; more than 1024 overlapping events; length changes in CoordinateChaser and TexCoordChaser2D |
| TimeSensorPause | Activation while the pause condition holds; a pause and a resume, an end of cycle and a pause, or a report and an input to the same field in one tick; `cycleTime` after a pause; `stopTime`, `enabled` and `cycleInterval` inputs |
| LinePickSensor | Whether an unchanged result is sent again (open); a segment end inside a box or within 0.1% of a face, a crossing within 0.1% of an edge; coplanar segments (in the scene suite); `pickedGeometry` and `pickedTextureCoordinate`; sortOrder ANY; BOUNDS; `objectType`, `matchCriterion`, `enabled`; several segments; other targets and other pick sensors |
| PointPickSensor | Whether an unchanged result is sent again (open); a point within 0.1% of a target face; `pickedGeometry`; BOUNDS; non-Box targets; non-uniform scale |
| PrimitivePickSensor, VolumePickSensor | A target sphere within 8% of its radius of touching a primitive, or a target vertex near a hull plane / edge overlap without a vertex inside (open); `pickedGeometry` and `sortOrder`; BOUNDS; non-uniform scale; non-convex or non-manifold VolumePickSensor geometry |
| SwitchChoice | A choice changed while the pointer rests on a box (whether isOver follows before the pointer moves is not stated); nested Switch nodes; a child USEd twice; `addChildren` and `removeChildren` |
| InlineLoad | An event in the tick of a `load` or `url` change (open, `change-tick`); urls with several entries; nested Inlines; `autoRefresh`; IMPORT of a node the file does not EXPORT (unit tests) |
| LoadSensorWatch | When each event of a load comes within four ticks of its request (open, `in-flight`); whether a child that failed in an earlier load still counts as failed when another child loads (open, `stale-failure`); `timeOut`; `enabled`; children other than Inline; network loads that take time |
| BillboardFacing | An axis that is not perpendicular to local Z; a viewer within 6 of the axis; rays passing within 1 of the box where a miss is predicted (left open); nested Billboards; the turn seen through LOD or ProximitySensor |

## Limits

- A model shares the runner with the scene suite, so the
  [runner's limits](scene-suite.md#limits) apply.
- A model drives its node with input events and runner actions. ROUTE
  fan-in, PROTO interfaces and Script writes reach the node through other
  paths, which the scene suite covers.
- Agreement shows the runtime matches the model on the generated cases. A
  model that misreads its clause in the same way as the runtime agrees with
  it. The spec-model pytest suites check values computed by hand, and the
  scene suite has its own assertions.
- A pixel model checks the renderer it is given, together with the extraction
  that renderer draws from. Agreement of the CPU rasterizer says nothing about
  another renderer until the pixel models run against it.
