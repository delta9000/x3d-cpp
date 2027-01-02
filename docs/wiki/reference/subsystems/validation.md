---
title: Validation
summary: Look up sdk::validate, its diagnostic categories, the profile and version fit, and non-throwing document loads.
tags: [subsystem, validate, diagnostics, profile, version, load]
updated: 2026-12-30
related:
  - cli-suite.md
  - parse-readers.md
  - routes.md
  - ../c-api/index.md
---

# Validation

`runtime/validate/` reports every problem in a parsed document. The `x3d validate`
command, the import verifier, the cli-gate, the C API (`x3d_doc_validate`) and the
X3DRC control protocol all call it.

## Entry points

| Call | Contract |
|---|---|
| `sdk::validate(doc, options)` | A `ValidationReport`: the diagnostics, `profileFit` and `versionFit`. The document is not modified; the ROUTE check binds a copy of the scene. |
| `sdk::sceneHints(session)` | [Hints](#hints): valid content of a session's document that has no effect |
| `sdk::categoryName(c)`, `sdk::severityName(s)` | The stable tokens below, e.g. `"route"`, `"error"` |
| `sdk::fittingProfile(scene, candidates)` | The first candidate profile whose components cover the scene; with no candidates, the smallest of all profiles. Also in `x3d/authoring.hpp`. |
| `sdk::profileShortfalls(scene, profile, components)` | Each component the scene uses above `profile` plus the `<component>` statements, with up to three node types. Also in `x3d/authoring.hpp`. |
| `sdk::requiredVersion(scene)` | The lowest X3D version covering the scene (`X3DVersionFit.hpp`, `X3DVersionFit.cpp`) |
| `sdk::isValidDefName(name)` | Whether a name is an XML Name |
| `sdk::loadFile(path)`, `sdk::loadDocument(text, encoding)` | `parseFile` and `parseDocument` returning a `LoadResult` instead of throwing |

The parser calls `collectRangeWarnings` before PROTO and Inline expansion.
It checks each node's generated ranges first, then the rules for its
interfaces. `validate` reports the stored warnings before checking the
expanded scene.

An authored angle is converted from the document's angle unit before its range
is checked; a default is already in radians. This covers every angle field, such
as `CylinderSensor.diskAngle`, `Arc2D.endAngle` and `Background.skyAngle`. The
limits are the UOM's rounded ones, 3.1416 for π and 1.5708 for π/2, so an angle
written to four decimals passes, except for the open or exact limits of
Viewpoint, TextureProjector and SpotLight. A warning about a converted angle
ends in "(radians)". Creating a runtime session preserves the warnings.

In X3D 4.0 and later, `LineSet.vertexCount`, `TriangleFanSet.fanCount` and
`TriangleStripSet.stripCount` give an error when they add up to more vertices
than `coord` has points. An empty `coord`, or a ROUTE into either field, turns
the check off, since the points can arrive at run time.

The range, scene structure and profile walks reuse C++ interface checks for
nodes of the same dynamic type. Each walk reads each node's own field values
and discards the type information when it ends.

The range, profile and `coordIndex` checks visit each node once, however many USEs
reach it, so a node shared through USE is reported once. The `coordIndex` check
also covers nodes of expanded PROTO bodies kept beside the scene
(`protoPeerNodes`).

`fittingProfile`, `profileShortfalls` and `profileComponents` (the components and levels a
profile holds, sorted by name) are in `ProfileFit.cpp`, part of the
authoring runtime library. `validate` is in `Validate.cpp`, part of the runtime
library because the ROUTE check uses the scene bridge.

The private implementation is split by responsibility. `ValidateProfile.cpp`
checks profile capacities and authored field limits. `ValidateGeometry.cpp`
checks indexed topology and attribute indices. `ValidateScene.cpp` checks
scene hierarchy, PROTO scope and active lighting. `Validate.cpp` assembles
diagnostics through the public `Validate.hpp` interface.

## Diagnostics

Each `Diagnostic` has a category, a severity, a message, the `line` the message
names (0 without one) and, for `proto` and `inline`, the typed
`ResourceDiagnostic` when the reader recorded one. The order
is stable: reader diagnostics, then the document checks, routes, HAnim, profile
and DEF names.

### Message format

A message names the node type and the field or name at fault, says what is wrong
with the value that was read, and ends with where it is:

```text
Sphere.radius: radius is 0, must be greater than 0 (DEF 'Ball', line 8)
PositionInterpolator.keyValue requires exactly one value per key, got 2 keys and 1 value (DEF 'Move', line 12)
IndexedFaceSet coordIndex refers to a missing coordinate: index 9, but coord has 3 point(s) (in DEF 'Vase', line 20)
```

| Part | Rule |
|---|---|
| `DEF 'Ball'` | Present when the node has a DEF name the message does not already give |
| `in DEF 'Vase'`, `in PROTO 'Lamp'` | In place of the DEF for a node without one: the nearest DEF above the node, or the PROTO whose body holds it (the outer one, where the body of one PROTO starts with an instance of another). A node given to a node field of an instance is in the DEF of that instance, or in a DEF of the body between the two. Range warnings and document statements do not have it |
| `line 8` | The 1-based line of the element (XML), of the node type or field name (ClassicVRML, VRML97) or of the opening brace of the node or statement object (JSON), counted in the decompressed file. A ROUTE, IMPORT, EXPORT or PROTO message gives the line of that statement |
| No line | The item has no place in this file: a node made by host code or a Script, or content of an Inline or EXTERNPROTO document, whose warnings name their own source |
| Counts and indices | Counted values are given as authored. An index is given as it stands in the field; `face N of coordIndex` counts faces from 0 |

`ReaderWarning`, `ProtoWarning`, `InlineWarning` and `RangeDiagnostic` also hold
the line as a number in `line`, and a node returns it from `sourceLine()`; 0 means
unknown. A copy made by PROTO expansion keeps the line of the node in the
declaration. A read that stops at a syntax error throws `sdk::ParseError`, a
`std::runtime_error` whose `line()` is where it stopped; `LoadResult::line` has
the same number.

### Categories

| Category (token) | Severity | Option | Source |
|---|---|---|---|
| `Range` (`range`) | warning or error | always | A warning for an out-of-range value (`collectRangeWarnings`); an error for a value a node's rules exclude |
| `Proto` (`proto`) | warning or error | always | A warning for an unresolved EXTERNPROTO or a reused built-in name; an error for an interface mismatch (a field the interface does not declare, a type or access type that differs, an IS or ROUTE in a PROTO body that names something missing), a cyclic or malformed declaration, a repeated field name and, from X3D 4.0 on, an instance without a declaration |
| `Inline` (`inline`) | warning | always | An Inline that did not load, in the file itself or inside one it loads |
| `UnknownNode` (`node`), `UnknownField` (`field`), `CyclicUse` (`use`) | warning | always | Reader recovery ([parse readers](parse-readers.md)). Every reader keeps an unknown node as opaque content; a USE inside the node it names is dropped |
| `Value` (`value`) | warning or error | always | A warning for an authored value the reader could not take as written (an unparsable number, the wrong tuple size, a token an enumerated field does not allow); [parse readers](parse-readers.md) says what the field holds then, PROTO and Script default values included; an error for field values that contradict each other, such as an index past the coordinates |
| `Syntax` (`syntax`) | warning or error | always | A warning for text the reader recovered from (a stray token, a missing `}`, a USE of an unknown name; [full list](parse-readers.md)); an error for a malformed statement |
| `Version` (`version`) | error | always | Content newer than the declared version (ADR-0077) |
| `ProfileToken` (`profile`) | warning or error | always | An unknown profile token or a missing profile in a versioned X3D 4.x document |
| `Syntax`, `Version`, `ProfileToken` | error | `fileHeader` | A missing or malformed file header, unsupported version, or missing profile in an X3D file |
| `DuplicateMeta` (`dup-meta`) | warning | always | The same `<meta>` name and content twice |
| `UnusedProto` (`unused-proto`) | warning | always | A ProtoDeclare or ExternProtoDeclare with no instance |
| `IfsCoordIndex`, `IlsCoordIndex` (`ifs-coord-index`, `ils-coord-index`) | error | always | X3D 4.0+: indexed geometry with points but an empty `coordIndex` |
| `Route` (`route`) | error | `routes` | A ROUTE to a missing DEF (IMPORTed names exempt) or one the bridge rejects |
| `HAnim` (`hanim`) | warning or error | `hanim` | [H-Anim](hanim.md#standard-names-and-levels-of-articulation) checks |
| `ProfileExceeded` (`profile`) | error | `profile` | A component above the declared profile and its `<component>` statements |
| `ProfileLimit` (`limit`) | warning | `profile` | More than every browser of the declared profile must support, such as 15,000 indices. The file [stays valid](#size-limits) |
| `DefName` (`def`) | warning | `defNames` | A DEF or IMPORT AS name that is not an XML Name |
| `DefName` (`def`) | error | always | A DEF, IMPORT AS or EXPORT AS name used twice |
| `Asset` (`asset`) | warning | `assetFiles` | A texture, movie, sound or Script url list naming only local files that cannot be read |

The C API has no category of its own for `ProfileLimit`: it is
`X3D_DIAGNOSTIC_CATEGORY_PROFILE` with the severity `WARNING`.

`ValidationReport::valid()` is true when the report has nothing but `ProfileLimit`
diagnostics. The `x3d validate` exit code, its `valid` key and the `valid` member of X3DRC
`scene.export` use it.

`ValidateOptions` enables the routes, HAnim, profile-level and DEF-name
checks by default. The cli-gate verdict omits them, and the import verifier
enables only `routes` among these four checks. The `x3d validate` command
also enables `fileHeader`. Set this option when validating a complete file
through the SDK. Without `fits` the report has no `profileFit` and
`versionFit`, which take a walk of the scene each. Regular scene validation accepts supported headerless
fragments recovered by the parser.

For X3D 4.0 Immersive and Full, supplying
`ValidateOptions.resourceResolver` checks the resolved `AudioClip.url`
against the profile's 30-second uncompressed PCM WAV limit. A longer clip or
another format is a `limit` warning, and a clip that does not resolve is a
`profile` error. The check uses
the stored frame count and sample rate before playback speed is applied.
It follows URL order, falls back past unavailable or unsupported formats,
and reports a pending result for an earlier unresolved request. Inline
documents and PROTO values keep their authoring base. The CLI enables
local asset checks with `x3d validate --assets input.x3d`.

With `ValidateOptions.assetFiles` set as well (C++ only; off by default, and on
for `--assets`), the resolver is also asked for texture, movie,
sound and Script url lists, in any profile. A list of local candidates that resolves none of them is
an `asset` warning (`DiagnosticCategory::Asset`), except an AudioClip that the profile check
above has already reported.

For documents of X3D 4.0 or later, `Value` errors also cover NURBS trimming contours and CAD
faces:

| Node | Error |
|---|---|
| `Contour2D` | A segment that does not begin where the one before it ends, or a last point that does not repeat the first (§27.4.1). Rendering ignores such a contour. A contour with a segment that has no curve yet is not checked. |
| `CADFace.shape` | An LOD level other than a Shape or Transform, or a Transform child other than a Shape, Transform or LOD, at any depth (§32.4.2) |

A DEF name is an XML Name: a letter, `_`, `:` or a non-ASCII byte, followed by
those, digits, `.` or `-`. `Cube.001` is valid; `my cube`, `1abc`, `a#b` and `a,b`
are not.

### Size limits

The profile annexes of X3D 4.0 have a column of file limits, which they call the requirements
for a file conforming to the profile. A browser of the profile may not be able to parse a file
above one (§F.4). The conditions for a syntactically correct file (§6.2.1) do not name them, and a
generator may write nodes of any complexity (§6.3.1). So a value above one is a `limit`
warning: the file is valid X3D, but outside the size requirements of its profile.
The runtime of this SDK has its own [budgets](parse-readers.md), which are larger.
The checks apply to documents that declare version 4.0.

The string and grouping file limits apply to
nodes listed in Annexes B–F, H and M. General string limits count UTF-8
octets and MFString entries. The `Text` limits count characters. Listed
grouping nodes use a 500-child ceiling except in CADInterchange, which
allows 16,777,216 children. Numeric, node, color, rotation, and vector
arrays use their annex field-type counts. Node-specific rules take
precedence for geometry buffers, interpolator rows, and texture payloads.
In Immersive and Full, an `Extrusion` whose crossSection point count times
spine point count exceeds 2,500 is reported on `crossSection`.

The X3D 4.0 eight-light file check uses the authored state. For viewer-
dependent LODs it can diagnose an excess that occurs across all choices.
After advancing a `RuntimeSession`, call `sdk::validateActiveLighting(session)`
to check the currently selected presentation. It follows the viewer in each
layer and checks loaded Inline documents and URL-loaded GeoLOD tiles at their
own source profiles. An incomplete traversal produces a warning. The live
check observes the state at the time of the call.

The exact CADInterchange group boundary is an opt-in native test because
the fixture builds sixteen million distinct nodes. It raises the SDK
`ParseLimits.maxNodes` for that document. The default parse budget is a
separate resource policy.

```sh
x3d_extract_tests --no-skip --test-case='CADInterchange validates the exact group child capacity'
```

## Hints

`sdk::sceneHints(session)` (`SceneHints.cpp`) names content that is valid and has no effect,
or not the one it looks like. `validate` never reports it, and a hint does not make a document
invalid. Call it after the session's first `tick()`. Each entry has the category and severity
`Hint` (`hint`) and the message format above. It takes a snapshot of its own, so the session's
next `delta()` is unchanged. Hints go by the nodes and ROUTEs that the scene has at the time of the
call, edits included.

| Hint | When |
|---|---|
| The scene draws nothing | No Shape is drawn and there is no Background, unless an LOD, or a ROUTE to a Switch, `visible` or `scale`, may bring one |
| The scene opens on an empty view, or with its shapes too small to see | Every shape is outside a view twice as wide as the bound Viewpoint's, or none is larger than 0.4% of its height. Points and lines in the view are never too small |
| A Viewpoint's `centerOfRotation` is far from every shape | The distance to the box round all shapes is more than the diagonal of that box. Not with `viewAll`, in a scene with layers, or where NavigationInfo leaves out EXAMINE or LOOKAT |
| Every shape is black | No light, `headlight` FALSE, and no unlit or emissive material |
| A shape is invisible | `transparency` 1, unless a pointing sensor, an Anchor or a Collision uses it; or `solid` TRUE with every face turned away from each Viewpoint, which includes a Viewpoint inside a closed shape |
| A Shape without geometry | |
| `Transform.scale` with a 0 | The Transform has children |
| A rotation angle beyond a full turn | Any SFRotation field, or an MFRotation field with a step of more than a turn between two values; the message gives the angle in radians, as if it was meant in degrees. Not in a file with a UNIT for angles |
| An OrientationInterpolator that runs backwards or not at all between two keys | The keys are half a turn or a whole turn apart; interpolation takes the short way round. Not said of keys with opposite axes |
| A TimeSensor, interpolator, sequencer or sensor that drives nothing | No ROUTE that works starts at it. A pointing sensor with a `description` is left out |
| An interpolator or sequencer that never runs | No ROUTE to `set_fraction` (or `next`, `previous`) |
| A TimeSensor that never or no longer runs | `enabled` FALSE, or `loop` FALSE with no `startTime`, and nothing sets them |
| An environment sensor that is never active | `size` 0 0 0, the default |
| A pointing sensor that never reacts | No shape in the node that holds it, at the root, in a grouping node or in a Layer |
| A Script without a program, or an input without a function of its name | No hint for an input when the program defines `eventsProcessed` |
| A force or wind on particles without a mass | The emitter's `mass` is 0, its default |

A check gives way to what may supply the missing part: a ROUTE into the field, a Script that
holds the node or can reach any node (`Browser` other than `Browser.print`, `currentScene`), a program in another file, an
unresolved EXTERNPROTO or an exported node.

| Scene | Left out |
|---|---|
| With an Inline | The empty and black views, far centres of rotation, and surfaces that face away. The content of the Inline is not checked |
| With a ROUTE into `children`, `addChildren` or a geometry | The same, and pointing sensors that never react |
| With a Viewpoint that a ROUTE to it, or to a node above it, can move | The empty view, its centre of rotation, and surfaces that face away |
| With a shape that a ROUTE can move, resize or swing into view. Swinging counts from the centre of the Transform that turns, by the shape's farthest point | The empty view and far centres of rotation |
| With PROTO instances | In the instances, all but rotation angles, interpolator turns and Script inputs |

A kind of hint is listed five times and then counted. Hints about surfaces that face away stop
after 5,000,000 triangles and shapes looked at.

## Profile tables

`runtime/validate/profile_defs.gen.inc`, `node_component_table.gen.inc`, and
`profile_nodes_4_0.gen.inc` are generated by `scripts/gen_profile_tables.py` (`mise run gen`);
`tests/test_profile_tables_generated.py` fails when they are stale.

| Table | Source |
|---|---|
| Profile -> component levels, all eight document profiles | The annex "Components and levels" tables of ISO/IEC 19775-1 (A.2, B.2, C.2, D.2, E.2, F.2, H.2, and Annex M Table L.2), recorded in `docs/conformance/profiles.yaml`. Full validation for 4.0 uses the exact Table F.2 levels. The current 4.1 reference adds Text 2 and GaussianSplats 1 |
| Profile node exceptions | Nodes an annex node table requires above the profile's component level (`node_inclusions` in `profiles.yaml`): MultiTexture in Interchange, CADInterchange, Interactive and MedicalInterchange; FillProperties and PointProperties in CADInterchange; StringSensor and VisibilitySensor in Interactive; MovieTexture in Immersive |
| Node -> component level | UOM `<componentInfo>`, with the `COMPONENT_LEVELS` overlay of `src/x3d_cpp_gen/conformance/errata.py` where the UOM disagrees with the component's support-level table ([errata](../errata.md#component-levels)); the same levels as the bindings' `componentLevel()` |

The validator recognizes an explicit `MPEG4Interactive` profile and its
`ElevationGrid` exception from Annex D. The default profile fit still uses
the original profile order. Annex D host acceptance is tracked independently.

The generator fails when a profile names an unknown component, an exception names
an unknown node, or a node's level is above Full. The fit compares node component
levels only. A component missing from a profile table is not allowed; a node type
outside the node table is skipped.

## Load results

`LoadResult::status` is `Ok`, `IoError` (the named file could not be opened or
read: `FileReadError`), `ParseError`, `LimitExceeded` (a `ParseLimits` limit),
`Cancelled` (the limits' `Budget` cancel flag or deadline) or `Pending` (an
EXTERNPROTO's bytes are still on their way; `Scene::pendingExternProtos` lists
them, see [ADR-0101](../../explanation/decisions/0101-pending-inline-content.md)).
`message` is the reason. `document` is set when `ok()`, and holds the partial
document when `Pending`. `loadStatusName` gives `ok`, `io-error`,
`parse-error`, `limit-exceeded`, `cancelled` and `pending`. The C API maps them
to `X3D_OK`, `X3D_ERR_IO`, `X3D_ERR_PARSE`, `X3D_ERR_LIMIT`,
`X3D_ERR_CANCELLED` and `X3D_PENDING`.

## Tests

`x3d_extract_tests` includes the validation suites in `runtime/validate/tests/`.
CTest registers each suite separately.

| Coverage | Test files |
|---|---|
| Document structure and ROUTEs | `validate_document_test.cpp` |
| Profiles and field limits | `validate_profiles_test.cpp`, `validate_field_limits_test.cpp` |
| Geometry and appearance | `validate_geometry_test.cpp`, `validate_appearance_test.cpp` |
| Environment and sound | `validate_environment_test.cpp`, `validate_sound_test.cpp` |
| Hints | `validate_hints_test.cpp` |
| Motion and H-Anim | `validate_motion_test.cpp`, `validate_hanim_test.cpp` |

CLI goldens are in `tools/x3d-cli/goldens/`. C API tests are in `adapters/c_api/tests/`.
