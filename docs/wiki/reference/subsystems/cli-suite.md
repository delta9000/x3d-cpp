---
title: CLI suite
summary: The x3d CLI — convert, validate, extract, import, canonicalize, sim, run, render and view commands; the first SDK consumer.
tags: [subsystem, cli, convert, validate, extract, import, canonicalize, sim, run, render, view]
updated: 2027-01-01
related:
  - ../../explanation/architecture.md
  - ../gates.md
  - ../../how-to/draw-a-picture-of-a-scene.md
  - ../../explanation/decisions/0001-ext-firewall.md
---

# CLI suite

`tools/x3d_cli.cpp` dispatches the `x3d` subcommands to handlers under
`tools/x3d_cli/`. The handlers use the SDK parser, writers, execution context,
and extractor.

## Commands

The top-level CMake build produces `build/x3d`; `cmake --install` puts it in
`bin/`. The installed tool links the runtime statically and finds
its data files through `tools/install_layout.hpp`.

| Command | Behavior |
|---|---|
| `x3d convert input -o output` | Parse a document and serialize it in the selected encoding |
| `x3d validate input --json` | Report value, ROUTE, range, expansion, reader, HAnim, version-fit and profile-fit diagnostics |
| `x3d extract input -o output.stl` | Export extracted triangle geometry as binary STL (also the default with no `-o`) |
| `x3d extract input -o output.glb` (or `-f glb`) | Export the extracted scene as [binary glTF 2.0](gltf-export.md) |
| `x3d import model.glb -o output.x3d` | Import glTF, BVH or a model from an optional backend as X3D. Model textures go to `assets/`. See [Mesh import](asset-import.md#cli) |
| `x3d canonicalize input -o output.x3d` | Write canonical XML |
| `x3d sim input --ticks 120` | Tick the behavior runtime and trace changed fields |
| `x3d run input scenario` | Run the scene under timed pointer, key, viewer and event input and print the [scene-suite](../scene-suite.md) JSON trace |
| `x3d render input -o output.png` | Draw a picture of the scene at a time and from a viewpoint, and say why an empty one is empty. See [Pictures](#pictures) |
| `x3d view input` | Serve the scene to the [browser viewer](../examples/web.md) on 127.0.0.1 and reload it when a file under its folder changes; with `--edit`, edit it in the page and save it back |

Rules shared by every command:

| Rule | Behavior |
|---|---|
| Help | `x3d <command> --help` (or `-h`, anywhere among the options) and `x3d help <command>` print the usage and exit 0. A command with no arguments prints it on stderr and exits 1 |
| Version | `x3d --version` prints `x3d` and the release number |
| Option values | `--name value` or `--name=value`. A value that looks like an option (`-o --json`) is a missing value. `--` ends the options, for a file name that starts with `-` |
| Numbers | The whole value must be a number in range: `--fps 30x` is a usage error |
| Output path | `-o -` is stdout. A second output path is a usage error |
| Usage error | `error: <what is wrong>` and `Run 'x3d <command> --help' for usage.` on stderr, before anything is written |
| Scene warnings | Every command that reads a scene, except `validate`, prints `warning: <category>: <text>` on stderr for each reader, range, PROTO and Inline problem (`reader`, `range`, `proto`, `inline`). `extract`, `sim`, `run` and `render` add `route` for a ROUTE the runtime drops. They do not change the exit code |
| Terminal text | Warnings and human-readable reports print scene control bytes (C0, DEL) as `\xNN` |

| Exit code | Meaning |
|---|---|
| 0 | Done, warnings included |
| 1 | Usage error; also a scenario that has an error or cannot be read in `run` and `render`, a `--viewpoint` or `--frame` that the scene does not have in `render`, `--java` in a build without it in `sim`, and no viewer site, or Windows, in `view` |
| 2 | The input cannot be read or parsed, the run fails, the output (stdout too) cannot be written, or `extract` hits a walk or vertex limit |
| 3 | `validate` found something other than a [size limit](validation.md#size-limits), or `import --verify` did, or `render` drew an empty picture |
| 4 | Content was lost: `convert` stopped before writing, or `--fail-on-loss` was given and the output lacks something. See [Loss report](#loss-report) |

`import` with both `--verify` and `--fail-on-loss` exits 3 when both have something to say.
`x3drc-serve` uses 0, 1 and 2 [in the same sense](../x3drc-serve.md#exit-codes). `x3drc-mcp` exits 1 on a
command line that does not parse and [keeps running](../x3drc-python.md#mcp-adapter) after any other failure.

## Options

| Command | Option | Effect |
|---|---|---|
| `convert` | `-o <output>` or a second path | Output file |
| | `-f xml\|vrml\|vrml97\|json` | Output encoding; required for stdout |
| | `--precision N`, `--allow-lossy` | See [Convert](#convert) |
| | `--report <file>`, `--fail-on-loss` | See [Loss report](#loss-report); `extract` and `import` take them too |
| `validate` | `--json` | Print the report as [JSON](#json-formats) |
| | `--assets` | Also check local files. See [Validation](#validation) |
| | `--no-hints` | Leave out the hints |
| `extract` | `-o <output>` | Output file |
| | `-f stl\|glb` | Output format |
| | `--allow-partial` | Write a partial snapshot if extraction reaches a walk or vertex limit |
| `import` | See [Mesh import](asset-import.md#cli) | |
| `canonicalize` | `-o <output>` | Output file |
| `sim` | `--fps F` | Ticks per second, default 30 |
| | `--ticks N` | Number of ticks, default 60 |
| | `--duration D` | Seconds to simulate; overrides `--ticks` |
| | `--move 'x y z -> x y z over Ds'` | Sweep the viewer |
| | `--watch Node.field` | Trace only this field; repeatable |
| | `--json` | Print the trace as [JSON](#json-formats) |
| | `--java`, `--java-classpath CP` | Run Java Scripts |
| `run` | `--batch` | Read `scene scenario` pairs from stdin |
| `render` | See [Pictures](#pictures) | |
| `view` | `--edit`, `--port N`, `--site DIR`, `--open` | See [Live view](#live-view) |

## JSON formats

Three outputs are made for programs to read. Each is one JSON object whose first
key is `format`, the version of its keys and values:

| Output | `format` | Keys |
|---|---|---|
| `x3d validate --json`, and the `report` that `x3d view` sends its page | 1 | [Validation](#validation) |
| `--report` of `import`, `convert` and `extract` | 1 | [Loss report](#loss-report) |
| `x3d sim --json` | 1 | [Simulation](#simulation) |

Each has a number of its own. New keys, diagnostic categories and kinds of loss
can appear without a new number, and the text of a `message` can change;
[API stability](../api-stability.md#formats-and-protocols) says what raises it.
The JSON of `x3d run` is the [runner format](../scene-suite.md#runner-format-version),
which has its own number.

## Loss report

`import`, `convert` and `extract` print what they drop or approximate on stderr.
Two options make that usable from a program:

| Option | Effect |
|---|---|
| `--report <file>` | Write the losses as [JSON](#json-formats), also when the command fails or refuses. `-` is stdout, and a usage error when the output goes there too. A usage error writes no report. Missing directories are created |
| `--fail-on-loss` | Exit 4 when something was dropped. The output is still written. An approximation does not count, and neither does `metadata` (`<meta>` statements, WorldInfo, Metadata nodes): the report lists it, but most scenes have some |

```sh
x3d extract scene.x3d -o scene.glb --report loss.json --fail-on-loss
```

| Key | Value |
|---|---|
| `format` | The version of this report, 1 |
| `command`, `input`, `output` | What ran; `output` is `-` for stdout |
| `status` | `ok` (nothing dropped but `metadata`), `lossy` (something dropped, output written), `refused` (`convert` stopped before writing), `invalid` (`import --verify` found issues) or `failed` |
| `exitCode` | The exit code of the command |
| `error` | What went wrong, for `refused`, `invalid` and `failed` |
| `losses` | One object per kind of loss |
| `stats` | Counts of what was written, for `import` and `extract` |

| Key of a loss | Value |
|---|---|
| `effect` | `dropped` or `approximated`. A node that the reader moved to the field that takes it is `approximated` |
| `content` | What it concerns, from the table below |
| `count` | How many times it happened |
| `message` | The text printed on stderr |
| `line` | Line of the input, when known |
| `file` | The Inline's or EXTERNPROTO's file the loss is in; absent for the input itself. `line` is then a line of that file |
| `nodes` | Up to 20 of the nodes: `type`, and `def` and `line` when known. A node of an Inline has the line of its own file |

| Command | `content` |
|---|---|
| `import` | `file`, `extension`, `hierarchy`, `geometry`, `material`, `texture`, `light`, `camera`, `environment`, `animation`, `skin` |
| `convert` | `node`, `field`, `value`, `syntax`, `header`; for VRML97 also `metadata`, `route`, `statement` |
| `extract` | The reader's, as for `convert`, `file` (an Inline that did not load), and `import`'s for a model an Inline names. STL and GLB: `geometry`, `hierarchy` (shapes the scene does not show), `text`, `volume`, `particles`. GLB: `route`, `texture`, `material`, `light`, `environment`, `animation`, `skin`, `sound`, `script`, `interaction`, `physics`, `network`, `navigation`, `metadata` |

STL holds triangles only, so for STL `extract` lists lost geometry and not the
materials, lights and behaviour that no STL file has.

`extract` also lists what the reader discards in each file that an Inline or an EXTERNPROTO
loads, once per file. For an EXTERNPROTO that is anything in its file, also in a prototype that the scene does
not use; what that file's own scene loads in turn, outside its prototypes, is not looked into. `convert` writes both as references and does not look into them.

## Extract

`extract` takes its format from `-f`, else from a `.stl` or `.glb` output name.
Any other output name without `-f` is a usage error. Without `-o` it writes STL
(or `-f glb`) to stdout, and refuses with exit 1 when stdout is a terminal.

If a walk or vertex limit truncates the snapshot, `extract` reports the limit
and exits 2 before opening the output or writing to stdout. Pass
`--allow-partial` to write the available items and get a warning instead.
This applies to both STL and GLB.

Extraction uses the geometry supported by [MeshBuilder](extract.md). The CLI
reports lines and points skipped in STL. It drops a triangle with an out-of-range
index whole. STL faces wind counterclockwise when seen from the front, accounting
for both the authored `ccw` field and reflections in the world transform. Each
facet normal comes from the final world-space triangle.

`extract -f glb` embeds a texture file only under the local-file rules of
[ADR-0038](../../explanation/decisions/0038-local-resolver-path-confinement.md): a relative url,
resolved against its document, inside the input file's directory, and at most
256 MiB. Any other texture stays an external url.
Canonical output is described in [canonical XML](canonical-xml.md).

Text is exported as blank rectangles: the command has no font to draw letters with.

## Convert

Give the output path as the second argument or with `-o`. The extension picks
the encoding unless `-f` does; `-f` with no output path writes to stdout.
Gzipped input is read, but not written.

| Format | Output extension | Flag |
|---|---|---|
| X3D XML | `.x3d` | `-f xml` |
| X3D ClassicVRML | `.x3dv` | `-f vrml` |
| VRML97 | `.wrl` | `-f vrml97` |
| X3D JSON | `.x3dj`, `.json` | `-f json` |

`--precision N` rounds floating-point fields to N significant digits (1 to 17).

VRML97 down-conversion warnings go to stderr and permit output. The
[codec writer reference](codecs-writers.md#vrml97-down-conversion) lists
the mappings and omissions. See [Convert a scene](../../how-to/convert-a-scene.md)
for examples.

`convert` rejects data loss before opening its output file, with exit code 4: an unknown node
the output cannot carry, an unknown field, or input a ClassicVRML/VRML97 reader
skipped while recovering from bad syntax. XML, ClassicVRML and JSON output
preserve opaque unknown nodes from any reader. For VRML97 output, or content a
reader has discarded, pass `--allow-lossy` to permit conversion. Diagnostics
remain visible.

## Validation

`x3d validate` prints the report of [`sdk::validate`](validation.md) and exits
0 when the file is valid and 3 otherwise. `limit` warnings alone leave it valid. The categories and severities are on
[Validation](validation.md#diagnostics). The command adds these:

| Category | Severity | Source |
|---|---|---|
| `syntax` | error | A Script program (`sourceCode` or an inline `ecmascript:` url entry) that does not compile in the linked engine; fetched Script files are not checked |
| `asset` | warning | With `--assets`: a texture (`ImageTexture`, `ImageTexture3D`, `ImageCubeMapTexture`, `Background`), `MovieTexture`, `AudioClip`, `BufferAudioSource` or `Script` url list whose entries are all local (relative or `file:`) and none readable inside the input file's directory. A list with any other scheme, `load="FALSE"` and a Script with `sourceCode` are not checked |

The report also prints `profile fit` (JSON `profileFit`), the smallest profile
that covers the scene, and `version fit` (JSON `versionFit`), the lowest X3D
version whose nodes and fields cover it (`requiredVersion`).

| Key of `--json` | Value |
|---|---|
| `format` | The version of this report, 1 |
| `file` | The input path |
| `valid` | Whether `diagnostics` is empty or has only `limit` warnings |
| `profileFit`, `versionFit` | As above |
| `diagnostics` | Objects with `category`, `severity`, `message` and, when the line is known, `line` |
| `hints` | The same, for [hints](validation.md#hints) |
| `counts` | `total`, the number of diagnostics, and `hints` |

A file that cannot be read or parsed has no report: the error goes to stderr, stdout stays empty
and the exit code is 2.

After the diagnostics it lists [hints](validation.md#hints): valid content that has no effect in the
scene as it starts, such as an empty first view or an animation nothing starts. For them the scene
runs for one tick, without its Scripts. Hints change neither `valid` nor the exit code:

```text
No diagnostics found.

Hints (valid, but probably not what you meant):
  Transform.rotation has the angle 90, which is radians and more than a full turn; 90 degrees is 1.571 (DEF 'Lid', line 6)
```

Use `x3d validate --assets input.x3d` to report missing local files (the
`asset` category above) and to check local AudioClip WAV format
and duration for X3D 4.0 Immersive and Full. Relative URLs use the authoring
document's directory, with resolution confined to the input file's directory
and its descendants.

A `node` warning for an unknown element means the reader kept it as opaque
content: `canonicalize`, and `convert` to XML, ClassicVRML or JSON, write it again with its
attributes and children. VRML97 output cannot hold it. An unknown field is discarded:
`convert` stops there, and `canonicalize` goes on with the warning.

The differential gate leaves `value` and `route` out of its verdict until its
X3DJSAIL baseline is refreshed against them.

## Simulation

| Option | Meaning |
|---|---|
| `--fps` | Step rate, finite and above 0 |
| `--ticks`, `--duration` | Run length, at most 1,000,000 ticks |
| `--move 'a -> b over Ds'` | Head position over time, relative to the bound Viewpoint or, with none bound, to the default viewer at (0 0 10). Coordinates and duration must be finite |
| `--watch DEF.field` | Traces only this field. A spec that names no traced field is a usage error |
| `--json` | Structured output |
| `--java`, `--java-classpath CP` | The external Java Script engine, in builds with X3DRC and a JDK ([Run Java Scripts](../../how-to/run-java-scripts.md)) |

| Key of `--json` | Value |
|---|---|
| `format` | The version of this trace, 1 |
| `ticks` | One object per tick, those without a change included |
| `ticks[].tick` | The number of the tick, from 0 |
| `ticks[].t` | Its time in seconds, with six decimals |
| `ticks[].changes` | The traced fields whose value changed: `node`, `field` and `value`, all strings. `value` is in XML attribute syntax, and `node` is named as in the [runner output](../scene-suite.md#runner-output) |

Every tick time must be finite, so an `--fps` small enough to overflow them is a usage error.

Each Script's log, its load errors and `Browser.print` output, goes to stderr
as it grows, one line per message: `script <name> (load|tick N): <text>`.
When no traced field changes in the whole run, text mode prints nothing on
stdout and `note: no traced field changed in N tick(s)` on stderr. A build
without a Script engine or without physics says so when the scene needs one.

`tools/x3d-cli/sim_runtime.hpp` attaches the standard runtime and optional
Script and physics implementations when linked; physics goes through
`runtime::attachPhysics` with a Jolt backend, as a session does. Script and LoadSensor urls
resolve against the input file's directory (`RuntimeOptions::resourceDir`). `sim_tracer.hpp` compares
readable reflected field values between ticks, and a Script's author fields
when given the author-field store. This reports value changes,
not every occurrence of an event with an unchanged value.

## Scenario runs

`x3d run scene scenario` calls the scenario runner, also built as `x3d_scene_run` for the
[scene suite](../scene-suite.md); the handler is `tools/x3d_cli/run.cpp`. The runner reuses the
tracer under a `RuntimeSession` with pointing sensors and Anchors on, and adds an event log, timed
input and render-feed snapshots. [Scenario](../scene-suite.md#scenario) has the scenario grammar.

A scenario error names its line and exits 1. These are errors:

- an unknown directive or action, or a missing, extra or malformed argument;
- an action after the last tick;
- an `fps`, `t0`, action time, action number or last tick time that is not finite;
- a `send` value that does not parse as the field's type: `send Clock.enabled maybe` posts nothing.

A `watch` that names a node but none of its fields prints a warning.

Scene warnings and each Script's log go to stderr as in `sim`.
`x3d run --batch` reads `scene scenario` pairs from stdin and writes one JSON
line each: `{"result": ...}`, or `{"format": 1, "status": N, "error": "..."}` with the exit
code a single run would have. `format` is the
[runner format version](../scene-suite.md#runner-format-version), which a result holds too.
The command prints no warnings or logs, and exits 0 whatever the scenes gave.

### Clicks

`at T click NODE` presses and releases where the current view shows the node, and `at T click X Y`
at a picture position, `0 0` the top left corner and `1 1` the bottom right. The press comes with
the tick of the action and the release, which sends `touchTime`, with the next. The view is the
viewer's own: the bound Viewpoint's, or from 0 0 10 without one. Its picture is 4 wide to 3 high in
`x3d run`, and has the `--size` of `x3d render`.

| Node | Pressed at |
|---|---|
| A TouchSensor or drag sensor | Geometry it senses, where no lower sensor takes the press |
| An Anchor | Its content, likewise |
| Anything else | Geometry at or below the node |

The place and the sensors met are printed on stderr: `click Button at 0.410 0.500: Button`. A node
that cannot be pressed is a scenario error that gives the reason: disabled, without visible geometry,
in a Layer that is not pickable, outside the view, covered by another node, not met by any position
tried, or a sensor nearer the geometry takes the press. The rules are `aimAtNode` in `runtime/extract/SessionView.hpp`, which a C++
host can call too.

A press meets the back faces that `solid` hides, which a picture leaves out, as any pointer in the
runtime does. What a ClipPlane cuts away it goes through, and the content of a Viewport node it meets
where the picture shows it ([Pointing](system-pointing.md#what-a-pick-leaves-out)).

## Pictures

`x3d render scene -o picture.png` draws one PNG with the
[CPU reference renderer](../examples/cpu-raster.md), built into the tool. It runs the scene as `x3d run`
does, with Scripts, physics and local files, up to the time asked for.
[Draw a picture of a scene](../../how-to/draw-a-picture-of-a-scene.md) shows it at work.

| Option | Meaning |
|---|---|
| `-o`, `--output FILE` | Required. `-` writes the PNG to stdout and the report to stderr |
| `--viewpoint NAME` | A Viewpoint by DEF, description or number, counted from 1 in document order. It is not bound, so the scene sees no event |
| `--from "X Y Z"`, `--to "X Y Z"` | A point to look from and one to look at, in world coordinates (default target `0 0 0`) |
| `--frame NODE` | Back away until the node with this DEF fills the view |
| `--fit` | Back away until the whole scene fills the view, seen from the front, a little to the right and above |
| `--time S` | Seconds from the first tick. Default 0, or the end of the scenario |
| `--scenario FILE` | Input to play until then, with the grammar of `x3d run`. Actions after `--time` are left out; without `--time` one past the end of the scenario is an error |
| `--fps N` | Ticks per second on the way: default 30, or the scenario's |
| `--size WxH` | Pixels, default `640x480`, at most 8192 a side |
| `--samples 1` or `4` | Samples per pixel, default 4 |

Without a view option the picture shows the viewer's own view: the bound Viewpoint's, or from
0 0 10 without one. Levels of detail and Billboards follow the camera of the picture.

The report names the view, the shapes whose bounding box reaches into it, and the share of the pixels
that differ from the background:

```text
picture.png: 640x480 at 2 s, from Viewpoint Front 'The front'; 5 of 6 shapes in view, covering 23.4% of the picture
```

A picture that shows only the background is still written, the exit code is 3, and stderr says why:

| Reason | Meaning |
|---|---|
| the scene draws no shapes | No Shape with geometry is switched on, visible and scaled above zero, in a Layer that is visible and in `LayerSet.order` |
| behind the camera, outside the view | The next line gives the camera and the box that holds the shapes |
| farther away than the view reaches | Past `visibilityLimit` or `farDistance` |
| the one shape has no size | A ParticleSystem without live particles, or geometry without points |
| the viewport of the layer has no area | The `clipBoundary` of its Viewport is empty |
| every shape in view has transparency 1 | |
| the camera is inside a shape | Its back faces are not drawn while `solid` is TRUE |
| the shapes in view draw no pixel | Their faces point away (`ccw`, `solid`), they are smaller than a pixel, or `alphaMode` MASK, a ClipPlane or a Viewport cuts them away |
| no light reaches the shapes | The headlight is off and there is no light node |
| the shapes in view have the colour of the background | |

A texture that does not load is a warning on stderr, and its surface is drawn without it. So is a
scene too large to extract whole.

## Live view

The `x3d view scene` handler in `tools/x3d_cli/view.cpp` calls the single-threaded
HTTP server in `tools/x3d-cli/view.cpp` on POSIX systems.
[View a scene while you edit it](../../how-to/view-a-scene-live.md)
walks through it.

| Part | Behavior |
|---|---|
| Listener | `127.0.0.1` only, `--port` (default 8040; 0 picks a free port). A request whose `Host` is not `127.0.0.1:port` or `localhost:port` gets 403; methods other than GET and HEAD get 405, except the save |
| Site | The staged viewer from `mise run web`: `--site`, then `$X3D_VIEW_SITE`, then `share/x3d_cpp/web` beside the installed tool, then the checkout's `build-web/site`. A site must hold `x3d-view.html` and `x3d_viewer_pagejs.wasm` |
| Routes | `/` is `x3d-view.html`; `/scene/<path>` reads under the scene's folder; `/x3d-view/events` is a server-sent event stream; any other path reads under the site. Paths with `..`, `\` or NUL, or that resolve outside their folder, get 404 |
| Headers | Every response: COOP `same-origin`, COEP `require-corp`, CORP `same-origin`, `nosniff`, `no-store`. `x3d-script-worker.js` also gets the Script Worker CSP ([browser viewer](../examples/web.md#scripts-on-the-page-engine)) |
| Watch | Polls the scene's folder every 300 ms (dotfiles skipped, 8 levels, 5,000 files; the scene file is always among them, and a note at start says when there are more). A change reloads once the folder has stayed the same for one poll, and prints `changed: <file> (reload N)` |
| Event | `world` with `version`, `scene` (its url), `name`, `editable` and `report`, the `validate --json` report of the scene, with Script compile errors |
| Save | `--edit` only, for `.x3d`, `.x3dv` and `.json` scenes (other extensions exit 1). `PUT /x3d-view/scene` replaces the scene file with the body: written to a dot-file beside it with the scene's permissions, then renamed over it, and printed as `saved: <file> (N bytes)`. A save needs `Origin: http://127.0.0.1:port` (or `localhost:port`) and `X3D-View-Save: 1`; otherwise, or without `--edit`, 403. No other path is written |
| Limits | 64 clients, 16 KiB request head, 32 MiB request body (413 above it), a ping every 15 s |
| `--open` | Starts `xdg-open` (macOS: `open`) on the page url |

The page, `x3d-view.html` with `x3d-view.js`, loads the world with
`browser.loadString`, runs Scripts in page Workers, draws with WebGPU or WebGL2
(or shows why it cannot), and lists the report at the bottom: what validate found, hints included, files
the world asked for that did not load, and Script output. An Anchor or
`Browser.loadURL` to another X3D world opens it in the page with a button back
to the scene; other links open a new page. A save that does not parse leaves
the last version that did running. A reload of the same scene keeps the bound viewpoint and the user's
view (`x3d_session_view_offset`).

| Editor part | Behavior |
|---|---|
| Document | An `X3DEditDocument` (`x3d-edit.js`) parsed from the saved text. Each edit changes it through the C ABI [edit calls](../c-api/documents.md#editing-a-document), writes it in the scene's encoding and saves it; the save comes back as the next `world` event |
| Scene tree | Root nodes and every node field that holds nodes, with DEF names; a node used twice shows as `USE` under its second slot |
| Inspector | The DEF name, then every field with a value as text. Text that does not parse for the field's type is refused and marked; the file is not written |
| Add, delete | A child by type into a node field (its `containerField` by default) or a root node; deleting removes one slot, and removing a node's last use deletes its ROUTEs |
| Routes | Listed by DEF name; add as `DEF.field` pairs (the output and input must match in type), delete by row |
| Undo | Up to 50 earlier texts; Undo or Ctrl+Z saves the previous one |
| Saved form | The file is rewritten as `x3d convert` writes it: comments are dropped and default values omitted |

## Differential checks

`tools/x3d-cli/cli_gate.cpp` compares validation verdicts with committed
X3DJSAIL fixtures and checks conversion round trips.
`tools/x3d-cli/canon_gate.cpp` checks canonical idempotence and, when reference
fixtures exist, compares canonical output with X3DJSAIL.

The regression mode rejects a previously passing baseline row that now fails.
Canonical idempotence is required independently of differential baselines; a
subset file that is present but cannot be canonicalized fails it. Both gates
read a baseline's `#` comment lines and `check_key<TAB>result` header as metadata,
so a header-only baseline counts as empty.
Run `mise tasks` for the gate and fixture-generation tasks in
[the task definitions](https://github.com/delta9000/x3d-cpp/blob/main/mise.toml).

## Provenance and conformance

Readers retain authored scalar-field presence and child order for writers and
UNIT conversion. See [Parse readers](parse-readers.md) and
[Codec writers](codecs-writers.md). Remaining fidelity and conformance gaps
are recorded in the [findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml).

## Related

- [Architecture](../../explanation/architecture.md)
- [Gate system](../gates.md)
- [ADR-0001: External-Code Firewall](../../explanation/decisions/0001-ext-firewall.md)
