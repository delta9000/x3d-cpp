# Changelog

Notable changes to x3d-cpp for the people who use it. Entries since the last fold are in
`changelog.d/`. Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/);
versioning is [SemVer](https://semver.org) with the 0.x caveats in
[API stability](docs/wiki/reference/api-stability.md).

## [Unreleased]

No version has been tagged yet. **Added** lists what the SDK offers, **Changed** and
**Removed** what breaks for a host that follows `main`, and **Fixed** the behaviour that was
corrected on the way. The clause numbers are those of ISO/IEC 19775-1. The long form of these
entries, with the reasoning and measurements, is in the
[changelog at `e2d9bcc`](https://github.com/delta9000/x3d-cpp/blob/e2d9bcc/CHANGELOG.md).

### Added

#### Embedding

- C++: `x3d::sdk::RuntimeSession` owns the document, the execution context and the extractor, and
  does the wiring a host could forget. See
  [Runtime session](docs/wiki/reference/runtime-session.md).
- C: `libx3d_c` and `x3d/x3d_c.h` cover documents, sessions, input, the render feed, audio, 3D
  Tiles and services such as glTF export and H-Anim inverse kinematics. The
  [C API reference](docs/wiki/reference/c-api/index.md) lists every call and what stays C++ only.
- C hosts can edit a running scene (`x3d_session_create_nodes`, `x3d_session_insert`,
  `x3d_session_remove`, `x3d_session_add_route`), feed tracked-room input
  (`x3d_session_submit_room_frame`, `x3d_session_set_viewer_pose`) and ask why a session failed
  (`x3d_session_failure`).
- C hosts can fetch, decode and build on the scene's behalf: callbacks for resources, texture
  decoding, shader checks, external geometry, glyphs and Anchors.
- Python: a ctypes binding with a declaration for every C struct and function, and high-level
  classes for documents, sessions, input, views and extraction.
- [X3DRC 0.1](docs/wiki/reference/x3drc.md) lets other processes query, watch and change a running
  scene over WebSocket or stdio, under roles and a policy. It comes with `x3drc-serve`, a Python
  client, an MCP adapter and a browser console. A C session can serve itself with
  `x3d_session_x3drc_listen`.
- Loads and sessions take limits, a deadline and a cancel flag: `ParseLimits`, `Budget`,
  `x3d_load_options`, `x3d_session_options` and `x3d_cancel`.
- Loads that do not throw: `sdk::loadFile` and `sdk::loadDocument` tell an unreadable file, a parse
  failure and an exceeded limit apart.
- Resources may arrive late. Inlines, EXTERNPROTOs, textures, fonts and Scripts whose resolver
  answers `Pending` load on the tick their bytes arrive.
- `cmake --install` provides the C library, the `x3d` and `x3drc-serve` tools, the Java Script host
  and, when staged, the browser viewer. See
  [Build, embed and install](docs/wiki/how-to/build-and-install.md).

#### Reading, writing and authoring

- Typed X3D 4.1 bindings. Every node type and field knows the version that introduced it, and
  readers report content newer than the file's declared version.
- XML, ClassicVRML, VRML97 and JSON readers and writers, and canonical XML. Unknown nodes survive
  conversion between XML, ClassicVRML and JSON.
- `x3d validate` and `sdk::validate` report syntax, field, value, ROUTE, PROTO, H-Anim, profile and
  DEF-name problems; `--assets` also checks for missing local files. Script programs that do not
  compile are reported too.
- `SceneBuilder` builds and edits documents in code and rejects unknown fields, malformed values
  and bad ROUTEs where they are written.
- `x3d import` and `sdk::importFile` read glTF, BVH and Gaussian splat captures (`.spz`, 3D
  Gaussian Splatting `.ply`, SuperSplat compressed `.ply`), and OBJ, FBX, Collada, USD and others
  with the optional backends.
- `x3d extract -o scene.glb`, `sdk::writeGlb` and `x3d_session_write_glb` export glTF 2.0 with
  materials, lights, cameras, skins, morph targets and animation.
- `x3d convert --precision N` caps the significant digits written.
- `x3d view` serves a scene to the browser and reloads it on every save. `x3d run` plays a scenario
  of timed input and prints the events, render changes, audio and DIS traffic.

#### Scene behaviour

- Scripts in ECMAScript on QuickJS (default) or Duktape, on the browser's own engine in the web
  build, and in Java out of process. They can read and write node fields, create nodes, ROUTEs and
  PROTO instances, and use the
  [Browser and scene services](docs/wiki/reference/script-api.md).
- Rigid body physics with Jolt: all six joints with their outputs, collision shapes from any
  surface geometry, contacts a scene supplies through `set_contacts`, and soft constraints.
- Particle systems with every emitter and physics model.
- Sound: the audio graph, spatial sound with an HRTF, live input and output streams, movie sound,
  and voice priority under a limit.
- Pick sensors, layers with their own bindings and cameras, Layout, ViewpointGroup, HAnimPose,
  distributed interactive simulation (DIS) and url `autoRefresh`.
- X3D 4.1 nodes: EnvironmentLight, FontLibrary, GaussianSplats, InlineGeometry, RenderedTexture and
  Tangent.

#### Rendering

- The render feed carries geometry, materials, all texture kinds, author shaders, lights with their
  scope, projectors, fog, clip planes, layers, particles, volumes, Gaussian splats and skins. Deltas
  say what changed, and why when everything was replaced.
- Up to 16 views share one session, with LOD, Billboard, picks and visibility per view.
- GPU skinning input (`x3d_session_item_skin`, `x3d_session_item_skin_pose`) and level of detail for
  Gaussian splats (`x3d_splats_cut`, `SplatHierarchy`).
- Example renderers: a [CPU rasterizer](docs/wiki/reference/examples/cpu-raster.md) that serves as
  the reference, a [WebGPU browser viewer](docs/wiki/reference/examples/web.md) and a
  [native wgpu host](docs/wiki/reference/examples/wgpu-host.md) that draws many eyes, as in a CAVE.

#### Documentation and conformance

- One [documentation tree](docs/wiki/index.md), published as a website, with
  [browser lessons](docs/wiki/tutorials/learn-x3d/index.md) that teach X3D beside a running world.
- A generated page per X3D node with its fields, tests and known gaps, a conformance status page and
  an errata page.
- [Scenes](docs/wiki/reference/scene-suite.md) and
  [spec models](docs/wiki/reference/spec-models/index.md) check behaviour, geometry and pixels
  against the text of the standard.

### Changed

#### C ABI

- **C ABI 7** (breaking, ADR-0131). Every C host rebuilds and changes its calls. The ADR has a
  [table of each old call and its replacement](docs/wiki/explanation/decisions/0131-c-abi-7.md#from-abi-6-to-abi-7).
  - A call that fills a struct takes the host's `sizeof` last, so
    [those structs can grow](docs/wiki/reference/c-api/index.md#struct-growth) without a new major.
  - Load, create, snapshot, delta, pick and visibility have one form each, with an options pointer
    and a view index.
  - Matrices are column-major everywhere but inside an `x3d_value`, and indexed calls end in `_at`.
- Any thread may call a C session or tileset, one at a time. A call that meets another thread's call
  returns `X3D_ERR_BUSY` (ADR-0125).
- The library exports only the functions in `x3d_c.h`, and its `SOVERSION` follows the ABI major.

#### Building

- QuickJS is the default ECMAScript engine and is vendored (`X3D_CPP_BUILD_QUICKJS`). Duktape is
  opt-in: `X3D_CPP_BUILD_SCRIPT` is now `X3D_CPP_BUILD_DUKTAPE`, and `x3d_cpp::ecmascript` is
  `x3d_cpp::duktape` (ADR-0124).
- CMake 3.21 is the minimum. Adding x3d-cpp with `add_subdirectory()` no longer changes the parent
  project's ccache or job-pool settings.
- Optimized builds have bounds-checked containers and stack protection (`X3D_CPP_HARDEN`, on by
  default).

#### C++ API

- Generated getters return `const T &` to the member. The reference is valid until that field is
  written; copy the value to keep it (ADR-0049).
- Listeners receive a `FieldEvent` and return a `ListenerId` for `removeListener`.
- `writeField` and `postEvent` report a `FieldWriteResult`, with `TypeMismatch` and `UnknownField`,
  in place of failing silently or later.
- Key input goes through `X3DExecutionContext::keys()`.
- `resolvePointingSensors` and `PointingSensorSystem::resolve` take the execution context first.
- `x3d::json::parse` returns a `Document`, and its values are views into it.
- `Geometry::packed` is a shared pointer, and `Scene::nodeBaseUrls` maps to `SharedUrl`.
- Setters enforce the exclusive bounds of the object model, such as `Sphere.radius > 0`. Enum fields
  such as FontStyle `justify` and Layout `align` hold one token per element.

#### Scene behaviour

- Layer 0 is the content outside the LayerSet and layer 1 the first entry of `LayerSet.layers`.
  Layer 0 draws only when `order` lists it. This departs from the standard; see `LAY-ORDINAL-BASE`
  on the errata page.
- With no Viewpoint, the viewer starts at (0 0 10) looking down −Z (ADR-0106).
- TextureTransform follows the matrix of §18.4.10 as written, so a scene that rotates or scales about
  a point of the image needs the negated `center`.
- PlaneSensor and CylinderSensor with an `axisRotation` report in the sensor's own coordinate
  system. A disk drag tracks the plane through the press point.
- A CollidableShape under a CollisionSpace collides by its bounding box unless `useGeometry` is TRUE,
  the default of §37.4.6.
- EnvironmentLight `diffuseCoefficients` are coefficients of irradiance, as in glTF. A host divides
  them by π; `irradianceCoefficients()` does.
- A RenderedTexture with `update` ALWAYS captures once per `updateInterval` (0.1 s by default).
- Profile and component levels follow the annex tables of the standard, in `x3d validate`,
  `Browser.getProfile` and `componentLevel()`.
- `Browser.createX3DFromString` throws `InvalidX3DException` for text that is not valid.

#### Command line

- `x3d extract` refuses to write binary to a terminal, and exits 1 for an output name other than
  `.stl` or `.glb` unless `-f` is given. With `.glb` it embeds only textures inside the scene's
  directory.
- `x3d convert` refuses to discard content without `--allow-lossy`.
- `x3d validate`, `extract` and `sim` exit 2 when writing to stdout fails, and options given twice or
  misspelt are usage errors.

#### Speed and memory

- PROTO instances, repeated Inlines and copies of one geometry share their field data and meshes.
  400 instances of a 29,000-point mesh take 29 MB, down from 380 MB.
- Pointer picks and avatar collision search indexes in place of the whole scene. A pick among 10,000
  objects takes about 9 µs, down from 95 µs.
- Adding or removing nodes, loading an Inline and moving a light cost in proportion to the change.
  Five shapes added to a scene of 10,000 take about 2 ms, down from 100 ms.
- The browser and native wgpu renderers draw equal items as instances, upload only what changed and
  list Gaussian splats per screen tile. A million splats take the native host 4.5 s in place of 62 s
  on a software adapter.
- The native host keeps its surfaces between frames when projectors, EnvironmentLights, particles or
  extra layers are present.
- Files with many children under one node read in linear time, and JSON takes a fifth of the memory.

### Removed

- The C++ part of the install. C++ hosts add the source tree with `add_subdirectory` or FetchContent
  (ADR-0127).
- The three.js viewer. The browser viewer needs WebGPU.
- The `sai/` SDK and its native provider (ADR-0098). Hosts embed through C++ or C, and other
  processes use X3DRC. Scripts keep their API.
- `examples/asset_import`, replaced by `x3d import`.
- C++: `SessionOptions::interactive`, `pointingSensors` and `anchorHandler` (use `interaction` and
  `anchorActivationHandler`), `attachPointingSensors` and `attachInteractive` (use
  `attachInteraction`), the older external-geometry callbacks (use `externalGeometryResolver`),
  `visibleSoundPlacements` (use `visibleSoundInstances`), and descriptor fields that were never set.

### Fixed

#### Reading and writing

- JSON: Script and shader source is read from `#sourceCode` as well as `#sourceText`, and files are
  written in the shape of the Web3D schema.
- ClassicVRML: inline Script and shader source is written in `url`, quotes and backslashes are
  escaped everywhere, and inline SFImage values are read whole.
- XML: line ends in Script and shader text read as LF, and text that contains `]]>` is kept.
- UNIT statements apply to every dimensional field and survive every writer.
- Every order of PROTO body statements can be written, USE of an instance inside its own PROTO body
  shares it, and IS works on nested instances.
- IMPORT and EXPORT are read wherever a ROUTE may stand.
- A misplaced or unknown field or child is reported in place of failing the load or being dropped
  silently.
- A node that contains itself through USE is dropped with a warning.
- Malformed UTF-8 is replaced with U+FFFD, and numbers out of range read as 0 with a warning.

#### Import and export

- glTF, Assimp and USD imports open only files in the model's directory tree, and USD paths are not
  expanded by a shell.
- Large models with many meshes, ROUTEs or animation keys import in seconds in place of minutes.
- glTF export keeps texture wrap modes, 2D interpolators and morph targets with a TextureTransform.

#### Robustness

- Malformed glTF, USD, DDS, volume, font, movie, image and splat files no longer read or write out of
  bounds or take unbounded memory.
- Limits hold for PROTO expansion, Inlines, 3D Tiles metadata, tessellation, audio graphs, Scripts
  and X3DRC messages.
- Deeply nested scenes no longer overflow the stack when they are destroyed.
- Nodes that a Script, a host system or a setter removes stay alive until nothing uses them. Several
  such edits used freed memory.

#### Events, time and Scripts

- A TimeSensor whose run ended before the scene was read stays silent. It sent a whole cycle, which
  snapped routed animation to its end.
- TimeSensor final values, pausing at the start and very long runs follow §8.
- Interpolators send exactly `keyValue[i]` at `key[i]`, and send no zeros when keyValues are missing.
- Dampers and chasers step once per tick, reach their destination and end; `set_value` keeps the
  destination.
- Sequencers send one value per key interval, and BooleanToggle flips once per TRUE.
- A Script field without a value holds its type's default. An output is sent once per assignment.
- An event to a Script inputOutput field calls `set_<field>`.
- Events from `initialize()` and `shutdown()` reach the scene, and a new `url` replaces the running
  program.
- Two references to one node are equal in a Script.
- Java Scripts read the default of an output not yet sent, and may use `System.in`.
- Text sends `origin`, `lineBounds` and `textBounds` as events.
- LoadSensor reports each load once, and counts a texture as loaded when its image decodes.
- An Inline used in several places loads once, and reloads when its `url` is sent again.

#### Input, picking and navigation

- A click shorter than a frame is delivered.
- Pointer and drag sensors send hits only for movement, in the frame of the placement that was hit,
  and nothing while disabled.
- A sensor at the root of a scene or of an Inline senses its siblings.
- Picks meet the drawn surface of every geometry in place of its bounding box, with a normal and
  texture coordinate. Lines and points are hit within 3 pixels or their drawn width.
- Picks follow every edit: moved GeoOrigins, small geometry changes, LOD, Switch and hidden layers.
- WALK and FLY no longer pass through a wall they press against, collide with the displayed LOD
  level, and stand on slopes.
- EXAMINE leaves a view from straight above without a quarter turn. LOOKAT keeps the viewpoint's up
  direction.
- Changing `LayerSet.activeLayer`, binding a viewpoint or changing the mode leaves the other views
  where they were.
- Proximity, visibility and transform sensors see a move or a bind in its own tick and always send
  the exit time.
- `Viewpoint.nearDistance` and `farDistance` set the clipping planes.

#### Geometry

- Extrusion places its cross-sections as §13.3.5 says, without random twists, and `ccw` FALSE
  reverses its normals.
- Generated normals count each face once and follow `creaseAngle` and `normalPerVertex` in every
  indexed, strip and fan set.
- Concave faces, faces with bridged holes, and concave quads are drawn in full.
- NURBS surfaces have proper normals at poles, and trimmed, swept and swung surfaces follow §27.
- Arc2D and ArcClose2D with equal angles draw a full circle.
- Cylinder and Cone cap textures are upright.
- An event to a `set_` geometry field rebuilds the mesh.
- A Transform with a zero scale hides its children.

#### Materials, textures and light

- `alphaMode` OPAQUE and MASK hold with `transparency`, and AUTO also blends for a texture or colours
  with alpha.
- `Appearance.texture` applies when the material has other textures but no base texture.
- ColorRGBA replaces the material's alpha and Color keeps it.
- Light attenuation is measured in the light's coordinate system, and a light with `global` FALSE
  lights only its own group.
- Each MultiTexture stage applies its own transform.
- `TextureProperties` filters and compression default to `DEFAULT`.
- CartoonVolumeStyle, and ProjectionVolumeStyle MAX with a threshold, follow §41.
- RenderedTexture and GeneratedCubeMapTexture reset `update` NEXT_FRAME_ONLY.
- An EnvironmentLight with a very small `diffuseTexture` no longer gives too much light, and a
  Material keeps irradiance above 1.

#### Render feed

- Lights, fog, bounding boxes and content under a Switch, LOD, Inline or GeoLOD tile reach the deltas
  when the selection changes.
- `delta()` returns an empty delta when nothing has ticked, and a replacement after a tick it missed.
- A node listed twice under one parent is one item.
- Geometry that is refused or fails to load is counted and not asked for again on every delta.
- The browser and native wgpu renderers apply edits to lights, projectors, fog and backgrounds,
  including those in inactive layers, at the next delta.
- The browser viewer draws the front faces of mirrored shapes.

#### Physics, H-Anim and sound

- Run-time changes to bodies, collections and colliders reach the engine, and `enabled` takes effect.
- Fast bodies keep their speed, sleeping bodies stay asleep, and joint axes stay perpendicular.
- An H-Anim skin follows edits to its coordinates and joints, takes its normals from the binding pose
  and keeps a Normal node of its own.
- Sound pans every channel of quad and 5.1 input. Doppler shifts apply to `Sound` as well as
  `SpatialSound`.
- A looping BufferAudioSource stops at `loopEnd`, and Delay takes memory only for the audio it holds.
- AudioClip waits while `load` is FALSE.

#### DIS

- `enabled` FALSE stops an EspduTransform or radio node from sending and reading.
- Entities that a DISEntityManager creates have their first state at once, antenna locations are in
  DIS axes, and angular velocity has the right sign after half a turn.

#### Bindings, tools and X3DRC

- Python: closing a session while another thread calls it no longer crashes, and text that is not
  UTF-8 can be read.
- X3DRC clients keep changes that arrive right behind a reply, and requests cut off by a disconnect
  raise `ConnectionClosed`.
- X3DRC policies cover Background urls, Inline `load` and ProgramShader; a field under several rules
  must satisfy all of them.
- `x3d view` reloads in folders with more than 5,000 files, and undo also resets the editor.
- `x3d` prints control characters from a scene as `\xNN`.
