---
title: CLI suite
summary: The x3d CLI — convert, validate, extract, import, canonicalize, sim, run and view commands; the first SDK consumer.
tags: [subsystem, cli, convert, validate, extract, import, canonicalize, sim, run, view]
updated: 2026-12-21
related:
  - ../../explanation/architecture.md
  - ../gates.md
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
| `x3d view input` | Serve the scene to the [browser viewer](../examples/web.md) on 127.0.0.1 and reload it when a file under its folder changes; with `--edit`, edit it in the page and save it back |

Rules shared by every command:

| Rule | Behavior |
|---|---|
| Help | `--help` or `-h` anywhere among a command's options prints its usage and exits 0 |
| Version | `x3d --version` prints `x3d` and the release number |
| Output path | A second `-o` (or a second output path) is a usage error, exit 1 |
| Write failure | A failed write to stdout or to the output file exits 2 with an error |
| Terminal text | Human-readable `validate` and `sim` output print scene control bytes (C0, DEL) as `\xNN` |

`extract` takes its format from `-f`, else from a `.stl` or `.glb` output name.
Without `-o` it writes to stdout, and refuses with exit 1 when stdout is a terminal.
Any other output name without `-f` is a usage error, exit 1, and nothing is
written. An Inline that did not load is named in a `warning: inline:` line on
stderr.

Extraction uses the geometry supported by [MeshBuilder](extract.md). Line and
point items do not become STL triangles; `extract` counts them in its skipped
notes. A triangle with an out-of-range index is dropped whole. STL facet normals
average the authored normals after the inverse-transpose of the world transform,
or use the geometric normal when there are none.

`extract --glb` embeds a texture file only under the local-file rules of
[ADR-0038](../../explanation/decisions/0038-local-resolver-path-confinement.md): a relative url,
resolved against its document, inside the input file's directory, and at most
256 MiB. Any other texture stays an external url.
Canonical output is described in [canonical XML](canonical-xml.md).

## Convert

Supply the output path as the second positional argument or with `-o`.
Supplying two output paths is a usage error. An explicit `-f` overrides the extension. Supply `-f` with no output path
to write to stdout.

| Format | Output extension | Flag |
|---|---|---|
| X3D XML | `.x3d` | `-f xml` |
| X3D ClassicVRML | `.x3dv` | `-f vrml` |
| VRML97 | `.wrl` | `-f vrml97` |
| X3D JSON | `.json` | `-f json` |

VRML97 down-conversion warnings go to stderr and permit output. The
[codec writer reference](codecs-writers.md#vrml97-down-conversion) lists
the mappings and omissions. See [Convert a scene](../../how-to/convert-a-scene.md)
for examples.

`convert` rejects data loss before opening its output file: an unknown node
the output cannot carry, an unknown field, or input a ClassicVRML/VRML97 reader
skipped while recovering from bad syntax. XML, ClassicVRML and JSON output
preserve opaque unknown nodes from any reader. For VRML97 output, or content a
reader has discarded, pass `--allow-lossy` to permit conversion. Diagnostics
remain visible.

## Validation

`x3d validate` prints the report of [`sdk::validate`](validation.md) and exits
0 when it finds nothing and 3 otherwise. Its diagnostic categories:

| Category | Severity | Source |
|---|---|---|
| `value` | warning | A malformed authored value the lenient reader coerced: an unparsable number, the wrong SF tuple arity, or a trailing partial MF tuple (`checkValueSyntax`). |
| `route` | error | A ROUTE whose endpoint DEF does not exist (IMPORTed names exempt), or that the runtime bridge rejects for an unknown field, access type or field-type mismatch (`checkRoutes`). |
| `range` | warning | An out-of-range value (`collectRangeWarnings`). |
| `hanim` | warning or error | Nonstandard names are warnings. Duplicate joint names, invalid LOAs, missing required joints, and unexpected parents are errors. In X3D 3.x, these checks apply to humanoids that explicitly select HAnim 2.x. See [H-Anim](hanim.md#standard-names-and-levels-of-articulation). |
| `proto`, `inline`, `node` | warning | Expansion and reader-recovery diagnostics. |
| `field` | warning | A field name the node type does not have; every reader discards its value. |
| `syntax` | warning or error | A warning for a ClassicVRML/VRML97 recovery: a stray token or `}`, a missing `}`, a skipped value, or an assumed VRML97 header. An error for a Script program (`sourceCode` or an inline `ecmascript:` url entry) that does not compile in the linked engine (`ScriptEngine::syntaxError`); fetched Script files are not checked. |
| `profile` | warning or error | A warning for an unknown `profile=` token the reader coerced to Interchange; an error for a component that exceeds the declared profile and its `<component>` statements. |
| `use` | warning | A USE inside the body of the node it names, which the reader dropped because the node would contain itself. |
| `version` | error | An authored node type, field or ROUTE/IS endpoint newer than the declared X3D version, e.g. `EnvironmentLight` in a 4.0 file, or a ROUTE from `ImageTexture.width` (`collectVersionWarnings`, ADR-0077). |
| `dup-meta`, `unused-proto` | warning | Checks shared with the X3DJSAIL differential gate. |
| `ifs-coord-index`, `ils-coord-index` | error | An IndexedFaceSet or IndexedLineSet with a Coordinate node but an empty `coordIndex`; shared with the X3DJSAIL differential gate. |
| `def` | warning | A DEF name that is not an XML Name (`isValidDefName`). |
| `asset` | warning | With `--assets`: a texture (`ImageTexture`, `ImageTexture3D`, `ImageCubeMapTexture`, `Background`), `MovieTexture` or `Script` url list whose entries are all local (relative or `file:`) and none readable inside the input file's directory. A list with any other scheme, `load="FALSE"` and a Script with `sourceCode` are not checked. |

The report also prints `profile fit` (JSON `profileFit`), the smallest profile that covers the scene, and `version fit` (JSON `versionFit`): the lowest X3D version whose
nodes and fields cover the scene (`requiredVersion`).

Use `x3d validate --assets input.x3d` to report missing local files (the
`asset` category above) and to check local AudioClip WAV format
and duration for X3D 4.0 Immersive and Full. Relative URLs use the authoring
document's directory, with resolution confined to the input file's directory
and its descendants.

A `node` warning for an unknown element means the XML reader kept it as opaque
content: `convert` and `canonicalize` to XML re-emit it unchanged, while
ClassicVRML and JSON output keep only its type name and DEF.

The differential gate leaves `value` and `route` out of its verdict until its
X3DJSAIL baseline is refreshed against them.

## Simulation

`--fps` selects the step rate (finite, above 0). `--ticks` or `--duration`
selects the run length, at most 1,000,000 ticks. Every tick time must be
finite, so an `--fps` small enough to overflow them is a usage error.
`--move 'a -> b over Ds'` drives head position, relative to the bound
Viewpoint or, with none bound, to the default viewer at (0 0 10); its
coordinates and duration must be finite. `--watch DEF.field` restricts field tracing; a spec that names
no traced field is a usage error. `--json` selects structured output. `--java` and
`--java-classpath CP` add the external Java Script engine in builds with X3DRC
and a JDK ([Run Java Scripts](../../how-to/run-java-scripts.md)).

Each Script's log, its load errors and `Browser.print` output, goes to stderr
as it grows, one line per message: `script <name> (load|tick N): <text>`.
When no traced field changes in the whole run, text mode prints nothing on
stdout and `note: no traced field changed in N tick(s)` on stderr.

`tools/x3d-cli/sim_runtime.hpp` attaches the standard runtime and optional
Script and physics implementations when linked; physics goes through
`runtime::attachPhysics` with a Jolt backend, as a session does. Script and LoadSensor urls
resolve against the input file's directory (`RuntimeOptions::resourceDir`). `sim_tracer.hpp` compares
readable reflected field values between ticks, and a Script's author fields
when given the author-field store. This reports value changes,
not every occurrence of an event with an unchanged value.

## Scenario runs

The `x3d run scene scenario` handler in `tools/x3d_cli/run.cpp` calls the
scenario runner, also built as `x3d_scene_run` for the
[scene suite](../scene-suite.md). The runner reuses the tracer
under a `RuntimeSession` with pointing sensors and Anchors on, and adds an event
log, timed input and render-feed snapshots. `x3d run --help` lists the scenario
grammar; `x3d run --batch` reads `scene scenario` pairs from stdin and writes
one JSON line each. It rejects a scenario whose `fps`, `t0`, action times,
action numbers or last tick time are not finite.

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
`browser.loadString`, runs Scripts in page Workers, draws with WebGPU (or shows
why it cannot), and lists the report under the
header. A reload of the same scene keeps the bound viewpoint and the user's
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
