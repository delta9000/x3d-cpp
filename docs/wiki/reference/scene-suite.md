---
title: Scene suite
summary: The end-to-end behaviour scenes under tests/scenes, their expectation format, the runner output, the relations every scene must keep, and the checks that gate them.
tags: [reference, testing, conformance, scene-suite]
updated: 2027-01-01
related:
  - gates.md
  - spec-models/index.md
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

`scripts/scene_suite.py` drives `x3d_scene_run` (also available as `x3d run`).

| Command | Does | Needs a build |
|---|---|---|
| `scene_suite.py lint [paths]` | Checks every expectation file against the rules below | No |
| `scene_suite.py check --runner BIN [--jobs N] [paths]` | Runs each scene, evaluates the assertions, compares with the recorded file | Yes |
| `scene_suite.py check --runner BIN --record` | The same, and rewrites the recorded files | Yes |
| `scene_suite.py mutate --runner BIN` | Reruns each scene broken (below) and reports scenes whose assertions all still hold | Yes |
| `scene_suite.py coverage [-v]` | Lists, per component, the nodes named by a scene's `covers` | No |

`check` defaults to one worker. With `--jobs N`, it checks up to `N` scenes
concurrently and prints results in discovery order. CTest runs the check as
`x3d_scene_suite`.

`scripts/scene_relations.py` rewrites each scene and compares the two runs
([Relations](#relations)).

| Command | Does | Needs a build |
|---|---|---|
| `scene_relations.py list` | Prints each relation with the clause it follows from | No |
| `scene_relations.py check --runner BIN --x3d BIN [paths]` | Runs every scene and each of its rewrites; `--x3d` is the `x3d` command line tool, which writes the encodings | Yes |
| `scene_relations.py check ... --relations a,b --jobs N -v` | Only those relations; `N` scenes at a time; `-v` also prints why a relation does not apply to a scene | Yes |

`mise run scenes` runs it after `check`, and CTest runs it as
`x3d_scene_relations`.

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
| `run.audio`, `run.audioVoices` | Install the offline PCM backend and WAV decoder. The optional voice limit applies to Sound and SpatialSound. Zero means unlimited. |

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

With `run.audio: true`, each tick renders 64 stereo frames at 8 kHz for
each destination. The feed adds `audio.leftRms`, `audio.rightRms` and
`audio.rms` for the first destination. The last value combines the two
channel energies and is useful for checking attenuation independently of
the stereo balance. This runner never opens an audio device.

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

## Scenario

A scenario is the text file that `x3d_scene_run` and `x3d run` read beside the
scene. `scene_suite.py` writes one from `run` and `inputs`. Each line is one
directive or action, its words separated by spaces. Blank lines and lines that
start with `#` are skipped. `x3d run --help` prints this grammar too.

| Directive | Effect |
|---|---|
| `fps F` | Ticks per second, default 30 |
| `ticks N` | Number of ticks, default 61 |
| `t0 T` | Time of tick 0 in seconds, default 0 |
| `frozen` | Every tick runs at `t0` |
| `navigation` | Installs navigation, which `NavigationInfo.type` drives |
| `audio [voices]` | Renders PCM and samples the stereo level in feeds. `voices` limits Sound and SpatialSound |
| `dis` | Connects the DIS nodes to an in-process network. Each tick lists the PDUs the scene sent |
| `media` | Decodes DDS textures and opens movie files. Each tick lists the urls fetched |
| `watch Node.field` | Traces only the fields named this way; repeatable. Default: every field |
| `at T ACTION` | Carries out an action before the first tick at or after `T` seconds from tick 0 |

| Action | Effect |
|---|---|
| `viewer X Y Z AX AY AZ ANGLE` | Moves and turns the viewer's head relative to the bound Viewpoint. `0 0 0 0 0 1 0` is the Viewpoint itself, and `0 0 -5 0 0 1 0` is 5 m ahead of it |
| `pointer OX OY OZ DX DY DZ` | Puts the pointer on this world ray: origin and direction |
| `pointer-away` | Takes the pointer out of the view |
| `button 0` or `1` | Releases or presses the primary button |
| `click NODE`, `click X Y` | Presses in this tick and releases in the next, at a node or a picture position ([Clicks](subsystems/cli-suite.md#clicks)) |
| `key-char C down` or `up` | A character key. `SPACE` is the space bar |
| `key-action N down` or `up` | An action key, the ISO/IEC 19775-1 Table 21.2 value |
| `key-modifier N down` or `up` | 1 shift, 2 control, 3 alt |
| `key-enter`, `key-delete` | The StringSensor terminate and delete keys |
| `send Node.field VALUE` | Posts an event. `VALUE` is the rest of the line, as `value` under [Inputs](#inputs) |
| `nav-key N down` or `up` | Needs `navigation`: 1 forward, 2 back, 3 left, 4 right |
| `nav-move F R U` | Needs `navigation`: held travel forward, right and up, each from -1 to 1 |
| `pdu ADDRESS PORT TYPE field=n,n ...` | Needs `dis`: a PDU from the network, such as `EntityState entity=1,2,3 location=4,5,6` |
| `feed` | Adds a render-feed snapshot to `feeds` after the tick |
| `samples` | Needs `audio`: adds the 64 stereo frames of each sound destination and the data of each Analyser to `feeds` after the tick |
| `mesh` | Adds every item's mesh streams to `meshes` after the tick |

Nodes are named as in the [runner output](#runner-output).
[Scenario runs](subsystems/cli-suite.md#scenario-runs) lists what is an error.

## Runner output

`x3d_scene_run <scene> <scenario>`, the same command as `x3d run`, runs a
[scenario](#scenario) and prints one
JSON object. The session is a `RuntimeSession` with
the standard runtime, pointing sensors and Anchor activation, plus the
ECMAScript and Jolt backends when built. Inline and LoadSensor read local files
relative to the scene's directory. `X3D_SCENE_RUN_SCRIPT_HOST`, a command such as
`node adapters/x3drc/ecmascript/node_host.js`, runs Scripts on that
[external ECMAScript host](script-host-wire.md) instead of
QuickJS; the suite and the spec models then check that host.

| Key | Holds |
|---|---|
| `format` | The [runner format version](#runner-format-version), 1 |
| `scriptEngine`, `scripts`, `physics` | Which backends ran |
| `routes` | ROUTEs bound and rejected. A rejected ROUTE fails the check |
| `initial` | Watched field values before tick 0 |
| `ticks[].events` | `[Node.field, value]` for each admitted delivery, in cascade order. A Script's `loadURL` (with `loadURL.parameter`) and `replaceWorld` calls, which the runner does not carry out, are events of that Script. An Anchor click on another document is `Anchor.activated` with its urls, and `activated.parameter` |
| `ticks[].changes` | `[Node.field, value]` for each traced field whose stored value differs from the previous tick |
| `ticks[].delta` | Counts from `RenderDelta`: added, removed, updatedTransform, updatedGeometry, updatedMaterial, updatedSkinPose |
| `ticks[].fetched` | Only when the scenario has `media`: the urls read in that tick. `media` also decodes DDS textures and opens movie files, whose text is `movie SECONDS WIDTH HEIGHT CHANNELS SOUND`. `SOUND` is the constant level of the sound track, 0 for none |
| `ticks[].pdus` | Only when the scenario has `dis`: the PDUs the scene sent in that tick on the in-process DIS network, each with the `address`, `port`, `relayHost`, `relayPort` and `rtp` of its channel. `at T pdu ADDRESS PORT TYPE field=n,n` delivers one |
| `feeds[].feed` | A feed snapshot: `items`, `lights`, `camera`, `background`, `fog`, `layers` |
| `feeds[].feed` | A mapping by node name for each of `boundingBoxes`, `renderedTextures`, `generatedCubeMaps`, `environmentLights`, `viewpoints` (whether each member of a ViewpointGroup is `usable` and `listed`), `disPduVisuals` and, with `media`, `movies` (the `time` of the picture shown) that the scene has |
| `feeds[].feed.items.<destination>` | Only when the scenario has `audio` and `at T samples`: the 64 frames at 8 kHz of that tick in `left` and `right`, for each sound destination, StreamAudioDestination included, with its `device` (the `mediaDeviceID`) and `stream` (the `streamIdentifier`). A live input whose device is named by numbers, such as `"0.5 -0.25"`, plays those levels, one for each channel |
| `feeds[].feed.items.<Analyser>` | With the same action, each Analyser's [snapshot](subsystems/sound.md#analyser-data) after that block: `timeDomain`, `byteTimeDomain`, `frequency` (null for silence) and `byteFrequency` |
| `meshes[].items` | Only when the scenario has `at T mesh`: each item's streams after that tick, keyed like feed items |

A node is named by its DEF, else `<Type>#<index>` in document order. The parts
of PROTO instances and Inlines have a name that leads to them:

| Node | Name | Example |
|---|---|---|
| In the body of a PROTO instance, or given to one of its node fields | `<instance>/<name>`. The name is the DEF in the body, else `<Type>#<index>` counted in that body | `Left/Glow`, `Left/Material#0` |
| A PROTO instance without a DEF | `<PROTO name>#<index>` | `Lamp#1`, and `Lamp#1/Glow` for a part |
| In the content of an Inline | `<Inline>::<name>` | `Room::Door` |

An instance that is the first node of another PROTO's body has no name of its own:
its parts are named as parts of the outer instance. A name longer than 256 bytes
is not repeated in the names below it, and a PROTO name or a body DEF of that length
gives way to `<Type>#<index>`.

A feed
item is named by the DEF nearest the leaf of its path. An unnamed Shape takes
the DEF of its geometry before an ancestor's, and a DEF inside a loaded Inline
counts like one of the scene. A repeat gets `@2`, `@3`.

Each `items` entry carries `origin`, `world` (column-major), `layer`,
`topology`, `vertices`, `indices`, `hasNormals`, `hasColors`, `texcoords`
(a count of values), `texcoordSets`,
`solid`, `ccw`, `boundsMin`, `boundsMax`, `worldMin`, `worldMax`, `material`
(`model`, `emissive`, `transparency`, `diffuse`, `specular`,
`ambientIntensity`, `shininess`, `baseColor`, `metallic`, `roughness`,
`textures`), `lights`, `castShadow`, `shader`, `volume`,
`renderedTexture`, `localFog`, `program` (`language`, `stages`, `fields`) and, for a
ParticleSystem, `particles` (`type`, `count`, `maxAge`, `maxSpeed`,
`boundsMin`, `boundsMax`). Line, point, fill, acoustic, back-face and sampler
values under `material` appear when the scene sets them.

Each `meshes[].items` entry carries `world`, `topology`, `solid`, `ccw`,
`glyph`, `dropped`, and the expanded streams: `positions`, `indices`,
`normals`, `colors` and `tangents` (null when absent), `texcoords`,
`texcoordSets`, `texcoords3`, `fogDepths` and `attributes` (`name`,
`components`, `values`). `textures` lists each texture descriptor: `slot`,
`source`, `channel`, `mapping`, `repeatS`, `repeatT`, `repeatR`, `multi`
(MultiTexture `mode`, `source`, `function`, `color`, `alpha`), `generator`
(TextureCoordinateGenerator `mode`, `parameter`), `generatedTransform`,
`matrix3d` and `stages`. The item of a skin has these streams in
the bind pose, and in `skinned` the `positions`, `normals` and `tangents` in the
current pose. An item a host draws from packed buffers has
`packed: true` and no streams. Numbers have nine significant digits.

## Runner format version

Any program can take the place of `x3d_scene_run` under `spec_oracle.py` and
`scene_suite.py` when it speaks the runner format. The format has one version,
a whole number, for three parts:

- the [scenario lines](#scenario) a runner reads;
- the JSON object above, with the spelling of its values and node names;
- the [`--batch` exchange](subsystems/cli-suite.md#scenario-runs).

A runner declares the version it speaks as `format` in every result and in
every `--batch` error. The scripts check each reply:

| `format` in the reply | The scripts |
|---|---|
| Their own version | Go on |
| Absent | Take the runner to speak format 1 |
| Anything else | Stop at the first reply with one error that names both versions, and exit 1 |

A runner refuses a scenario line it does not know with an error, and the
scripts ignore a key they do not know. An addition therefore keeps the version.
A runner that lacks it fails only the cases that use it.

| Change | Version |
|---|---|
| A new scenario line or action, a new key in the result | Stays |
| A new or corrected spec model or scene | Stays |
| A key renamed, removed or given another type | Goes up by one |
| A value, a node name or a time written another way | Goes up by one |
| Another meaning or default for a scenario line that exists | Goes up by one |
| A scenario line that every run now needs | Goes up by one |
| Another shape of a `--batch` request or reply | Goes up by one |

The number stands in `scripts/runner_format.py` and `tools/scene_run_detail.hpp`.
A change that raises it edits both and adds a row here:

| Format | Changed |
|---|---|
| 1 | The first numbered format. Runners from before the number speak it |

The version covers neither the text that the scripts print nor the file that
`spec_oracle.py run --report` writes.

## What the checks catch

| Check | Fails when |
|---|---|
| Lint | A key is unknown, a DEF or time does not resolve, an assertion lacks a `§` citation, a cited clause number does not exist, or a covered node is never read |
| Assertions | The runtime's behaviour differs from the value derived from the specification |
| Recorded baseline | Any traced field, render delta or feed value moved since the file was recorded, beyond 1e-4 |
| Mutation | Every assertion of a scene still holds with its ROUTEs removed, its inputs dropped and its clock frozen. A scene with no ROUTE and no input is also run with every authored field value removed |
| Relations | A rewrite that cannot change a scene's behaviour changes a delivered event, a field change, a render delta or a feed value |

A failed assertion has two possible causes: the assertion misreads the
specification, or the runtime does. Settle it against the clause text. Correct
the assertion, or [record a finding](../how-to/audit-a-requirement.md#record-a-finding) and mark
the assertion with `finding: ID`.

## Relations

A relation rewrites a scene in a way the standard says cannot change its
behaviour. `scene_relations.py check` runs the scene and the rewrite under the
same inputs with every field traced, and compares all of `ticks[].events`,
`ticks[].changes`, `ticks[].delta` and `feeds`, numbers within 1e-4. It needs
no expected values, so it reaches behaviour no assertion states.

| Relation | Rewrite | Follows from | Does not apply to |
|---|---|---|---|
| `xml` | The scene as the XML writer writes it | ISO/IEC 19776-1 | |
| `classic` | The scene in the ClassicVRML encoding | ISO/IEC 19776-2 | |
| `json` | The scene in the JSON encoding | ISO/IEC 19776-5 | |
| `rename` | Every DEF name replaced, the new names sorting in the reverse order | §4.4.3 | A name the scene also spells in a string, a url or a script keeps its spelling |
| `wrap` | Each run of root nodes moved under a Transform, or a Group, with default fields | §10.4.1, §10.4.4 | A scene with no root node to move, with a Script that works on `rootNodes`, or with unnamed nodes of both types (their trace names would move) |
| `attributes` | Every element's attributes in the reverse order | XML 1.0, 3.1 | |
| `routes` | The ROUTE statements of each scope in the reverse order | §4.4.8.2 | A scene with no two ROUTEs in one scope |
| `metadata` | A MetadataString added as the first child of every node without metadata | §7.2.4 | A scene with an unnamed MetadataString |
| `shift` | The clock and every authored time of day 4096 s later; the times of day in the trace are moved back before comparing | §8.2.2 | A scene with a Script, with a declared SFTime field, or with a ROUTE from a time of day into a length of time |

The `shift` relation moves `startTime`, `stopTime`, `pauseTime` and
`resumeTime` of every time-dependent node (0 where unwritten), `run.t0`, and
the values sent to those fields. In the trace it treats `bindTime`,
`collideTime`, `cycleCompleteTime`, `cycleTime`, `detonateTime`, `enterTime`,
`exitTime`, `firedTime`, `loadTime`, `time`, `timestamp`, `touchTime`,
`triggerTime` and the four schedule fields as times of day; every other SFTime
field is a length of time and must not move. `tests/test_scene_relations.py`
fails when the object model gains an SFTime field that is in neither list.

The rewritten scene is written beside the original as
`.<name>.<relation>.x3d` (`.x3dv`, `.json`), so relative urls resolve, and
removed after the run. A scene whose `requires` names a backend the runner
lacks is skipped.

A difference has three possible causes: the runtime's behaviour depends on
something the standard gives no meaning to, a writer or reader loses part of
the scene, or the relation does not hold for that scene. Fix the first two.
For the third, state the rule in the relation's `make` function
(`NotApplicable`), not as a list of scene names.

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
  the streams, which [spec models](spec-models/geometry.md) read; scene
  assertions cannot address them. Neither holds texture pixels, volume data or
  shader source.
