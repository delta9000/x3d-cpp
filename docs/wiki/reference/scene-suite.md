---
title: Scene suite
summary: The end-to-end behaviour scenes under tests/scenes, their expectation format, the runner output, and the checks that gate them.
tags: [reference, testing, conformance, scene-suite]
updated: 2026-12-08
related:
  - gates.md
  - spec-models.md
  - subsystems/event-cascade.md
  - subsystems/extract.md
  - ../how-to/add-a-scene-to-the-suite.md
---

# Scene suite

`tests/scenes/<Component>/` holds small X3D scenes that each exercise one piece
of node behaviour end to end: parse, `RuntimeSession`, timed input, event
cascade, render feed. Every scene has two companions.

| File | Holds | Written by |
|---|---|---|
| `<name>.x3d` | The scene, XML encoding | The author |
| `<name>.yaml` | The run, the inputs and the assertions, each citing the clause it follows from | The author, from the specification text, without running the scene |
| `<name>.recorded.json` | Every field change, render delta and feed snapshot of the run | `scene_suite.py check --record` |

`tests/scenes/spec-clauses.json` lists the clause numbers and titles of
ISO/IEC 19775-1 version 4.0, and `spec-clauses-4.1.json` those of the 4.1
draft. Lint checks every cited number against the 4.0 list, or against the
4.1 list when the citation is written `4.1 draft §n`.

The assertions state what ISO/IEC 19775-1 requires. The recorded file states
what the runtime did when it was last recorded; it detects change and makes no
claim of correctness.

## Commands

`scripts/scene_suite.py` drives `x3d_scene_run` (`tools/scene_run.cpp`).

| Command | Does | Needs a build |
|---|---|---|
| `scene_suite.py lint [paths]` | Checks every expectation file against the rules below | No |
| `scene_suite.py check --runner BIN [paths]` | Runs each scene, evaluates the assertions, compares with the recorded file | Yes |
| `scene_suite.py check --runner BIN --record` | The same, and rewrites the recorded files | Yes |
| `scene_suite.py mutate --runner BIN` | Reruns each scene broken (below) and reports scenes whose assertions all still hold | Yes |
| `scene_suite.py coverage [-v]` | Lists, per component, the nodes named by a scene's `covers` | No |

`mise run scenes` builds the runner and runs `check`. CTest runs the same check
as `x3d_scene_suite`.

## Expectation file

```yaml
title: PositionInterpolator interpolates linearly between keys
component: Interpolation          # the directory name
spec:                             # the clauses the scene tests
  - "§19.4.7 PositionInterpolator"
covers: [PositionInterpolator]    # nodes whose behaviour the assertions check
requires: [script]                # optional: script, physics
run: {fps: 10, duration: 1}       # optional t0
inputs:
  - {at: 0.1, send: Path.set_fraction, value: 0.25}
expect:
  - field: Path.value_changed
    at: 0.1
    equals: "5 0 0"
    why: "§19.2.2: 0.25 is halfway between key 0 and key 0.5"
```

| Key | Rule |
|---|---|
| `component` | An X3D component name, equal to the scene's directory |
| `spec` | At least one entry, each naming a `§` clause of ISO/IEC 19775-1 that exists |
| `covers` | Concrete nodes present in the scene. Some assertion reads a DEF of each, or the render feed |
| `requires` | Backends the scene needs. The scene is skipped when the runner was built without one |
| `run.fps`, `run.duration` | Tick `k` runs at `t0 + k / fps`, for `k` from 0 to `duration * fps`. At most 1200 ticks |
| `run.t0` | The time of tick 0, default 0. All `at` times count from tick 0 |

Every `at` and `during` time lies on a tick.

### Inputs

An input runs before the tick at its `at` time.

| Form | Effect |
|---|---|
| `send: Node.field`, `value: V` | Posts an event. `V` uses XML attribute syntax. An SFNode or MFNode value is written as DEF names, `NULL` for no node. `set_x` and `x_changed` name an inputOutput field `x`. A send to an initializeOnly field is an error |
| `viewer: {position: [x, y, z], orientation: [x, y, z, angle]}` | Sets the viewer pose relative to the bound Viewpoint, or to the default viewer at (0 0 10) when none is bound |
| `pointer: {origin: [x, y, z], direction: [x, y, z]}` | Puts the pointer on a world-space ray |
| `pointer: away` | Takes the pointer out of the view |
| `button: down` or `up` | Primary pointer button |
| `key: {char: a, state: down}` | Character key. `state` is `down` or `up` |
| `key: {action: N, state: down}` | Action key, the §21 Table 21.2 value |
| `key: {modifier: N, state: down}` | 1 shift, 2 control, 3 alt |
| `key: enter`, `key: delete` | The StringSensor terminate and delete keys |

### Assertions

Each assertion has one subject, an optional time, one or more comparators and a
`why` that cites the clause the expected value follows from.

| Subject | Reads |
|---|---|
| `field: Node.field` | The field's stored value after the tick at `at`, or after every tick in `during: [from, to]` |
| `event: Node.field` | The events delivered to the field at `at`, in `during`, or over the whole run |
| `order: [A.x, B.y, ...]` | With `at`: these events occur in this order within the tick |
| `feed: path` | With `at`: a value in the render-feed snapshot taken after that tick, by dotted path |

| Comparator | Holds when |
|---|---|
| `equals: V` | The value equals `V`, numbers within `tol` (default 1e-5, relative above 1) |
| `as: rotation` | With `equals`: both are compared as rotations, so `0 1 0 4` equals `0 -1 0 2.2832` |
| `min: V`, `max: V` | Every component is at least, or at most, the matching component of `V` |
| `length: N` | The value has `N` scalar components |
| `keys: [..]` | A feed object has exactly these keys |
| `count: N` | With `event`: exactly `N` events arrived. Any `equals` then applies to each |
| `changes: N` | With `field`: the stored value changed on exactly `N` ticks, counted from the value the scene has after loading |
| `finding: ID` | The assertion fails today because of that open finding in `findings.yaml`. The check fails when it starts to hold |

A `field` or `event` subject may name an inputOutput field `x` as `set_x` or
`x_changed`. An SFNode or MFNode field reads as the names of its nodes: `NULL`,
one name, or the names separated by spaces; a YAML `null` equals `NULL`, and
`NULL` also matches an empty MFNode. Hexadecimal numbers such as SFImage
pixels compare by value. A
quoted string compares by its content, and an MFString equals a YAML list of
its strings.

An `event` assertion sees an event whose value repeats the previous one; a
`field` assertion does not. A node re-posting an output during the tick's
quiescence loop counts once. A second arrival at an `inputOnly` field counts
again.

A Script's `initialize()` runs during loading, before tick 0. A value it writes
is the starting value: it shows in a `field` assertion at tick 0 and does not
count as a change.

A `why` cites ISO/IEC 19775-1 as `§N.N`. A clause of another standard is
written with the standard's number first, as in `ISO/IEC 19777-1 §4.3.5.2.1`,
and is not checked.

## Runner output

`x3d_scene_run <scene> <scenario>` prints one JSON object. Its scenario grammar
is at the top of `tools/scene_run.cpp`. The session is a `RuntimeSession` with
the standard runtime, pointing sensors and Anchor activation, plus the
ECMAScript and Jolt backends when built. Inline and LoadSensor read local files
relative to the scene's directory.

| Key | Holds |
|---|---|
| `scriptEngine`, `scripts`, `physics` | Which backends ran |
| `routes` | ROUTEs bound and rejected. A rejected ROUTE fails the check |
| `initial` | Watched field values before tick 0 |
| `ticks[].events` | `[Node.field, value]` for each admitted delivery, in cascade order |
| `ticks[].changes` | `[Node.field, value]` for each traced field whose stored value differs from the previous tick |
| `ticks[].delta` | Counts from `RenderDelta`: added, removed, updatedTransform, updatedGeometry, updatedMaterial, updatedSkinPose |
| `feeds[].feed` | A feed snapshot: `items`, `lights`, `camera`, `background`, `fog`, `layers` |
| `meshes[].items` | Only when the scenario has `at T mesh`: each item's streams after that tick, keyed like feed items |

A node is named by its DEF, else `<Type>#<index>` in document order. A feed
item is named by the DEF nearest the leaf of its path. An unnamed Shape takes
the DEF of its geometry before an ancestor's, and a DEF inside a loaded Inline
counts like one of the scene. A repeat gets `@2`, `@3`.

Each `items` entry carries `origin`, `world` (column-major), `layer`,
`topology`, `vertices`, `indices`, `hasNormals`, `hasColors`, `texcoords`
(a count of values), `texcoordSets`,
`solid`, `ccw`, `boundsMin`, `boundsMax`, `worldMin`, `worldMax`, `material`
(`model`, `emissive`, `transparency`, `diffuse`, `specular`,
`ambientIntensity`, `shininess`, `baseColor`, `metallic`, `roughness`,
`textures`), `lights`, `castShadow`, `shader`, `volume` and, for a
ParticleSystem, `particles` (`type`, `count`, `maxAge`, `maxSpeed`,
`boundsMin`, `boundsMax`).

Each `meshes[].items` entry carries `world`, `topology`, `solid`, `ccw`,
`glyph`, `dropped`, and the expanded streams: `positions`, `indices`,
`normals`, `colors` and `tangents` (null when absent), `texcoords`,
`texcoordSets`, `texcoords3`, `fogDepths` and `attributes` (`name`,
`components`, `values`). `textures` lists each texture descriptor: `slot`,
`source`, `channel`, `mapping`, `repeatS`, `repeatT`, `repeatR`, `multi`
(MultiTexture `mode`, `source`, `function`, `color`, `alpha`), `generator`
(TextureCoordinateGenerator `mode`, `parameter`), `generatedTransform`,
`matrix3d` and `stages`. An item a host draws from packed buffers has
`packed: true` and no streams. Numbers have nine significant digits.

## What the checks catch

| Check | Fails when |
|---|---|
| Lint | A key is unknown, a DEF or time does not resolve, an assertion lacks a `§` citation, a cited clause number does not exist, or a covered node is never read |
| Assertions | The runtime's behaviour differs from the value derived from the specification |
| Recorded baseline | Any traced field, render delta or feed value moved since the file was recorded, beyond 1e-4 |
| Mutation | Every assertion of a scene still holds with its ROUTEs removed, its inputs dropped and its clock frozen. A scene with no ROUTE and no input is also run with every authored field value removed |

A failed assertion has two possible causes: the assertion misreads the
specification, or the runtime does. Settle it against the clause text. Correct
the assertion, or record a finding in `docs/conformance/findings.yaml` and mark
the assertion with `finding: ID`.

## Limits

- The event log comes from `EventCascade::addDeliveryTap`. A system that writes
  a field directly with `writeField` produces a `changes` entry and no event.
- The field trace covers nodes present at load, including a Script's author
  fields and the nodes they hold. Nodes added by an Inline load or a Script are
  not traced.
- A LayerSet's repeated ordinal is a second `layers` entry. Its items appear
  once in `items`.
- A ProtoInstance is expanded at load and its DEF names the first body node.
  Its interface fields are not addressable by `send` or `field`. Drive one
  through a ROUTE and read the body node or the feed.
- The feed snapshot summarises a mesh by counts and bounds. `at T mesh` dumps
  the streams, which [spec models](spec-models.md#geometry-models) read; scene
  assertions cannot address them. Neither holds texture pixels, volume data or
  shader source.
