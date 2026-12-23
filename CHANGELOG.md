# Changelog

Notable changes to x3d-cpp. Entries since the last fold are in `changelog.d/`. Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/);
versioning is [SemVer](https://semver.org) with the 0.x caveats in
[API stability](docs/wiki/reference/api-stability.md).

## [Unreleased]

### Added

- ECMAScript node handles have `getNodeName`, `getNodeType`,
  `getFieldDefinitions`, `toXMLString` and `toVRMLString`, with the
  `X3DConstants` object. `Browser.createX3DFromURL` also takes a callback, and
  with a url alone returns the scene.
- Scripts read and edit the scene's PROTO and EXTERNPROTO declarations and make
  instances of them: `protos`, `externprotos`, `getProtoDeclaration`,
  `updateProtoDeclaration`, `removeProtoDeclaration`, `createProto` and
  `newInstance` in ECMAScript, and the matching Java methods, which threw
  `NotSupportedException`. ROUTEs, Script fields and PROTO bodies in the text
  given to `createX3DFromString` now work.
- Gaussian splat captures import as GaussianSplats: `.spz` (versions 1 to 4),
  3D Gaussian Splatting `.ply` and SuperSplat compressed `.ply`, from
  `importFile`, `x3d import`, Inline urls and `importSplats` for fetched bytes.
  A `.ply` without splat properties still goes to the Assimp backend.
- glTF import reads SPZ-compressed splats
  (`KHR_gaussian_splatting_compression_spz_2` and its earlier name), as splat
  tilesets carry them.
- Gaussian splat level of detail in the SDK: `SplatHierarchy` and
  `selectSplats` give a renderer merged splats within a pixel threshold and a
  budget. The CPU rasterizer and the browser renderer now share it, and the
  native wgpu host gains it (`--splat-lod`, `Session::splat_lod`).
- The browser renderer and the native wgpu host pick the splats of a level of
  detail on the GPU, so a moving camera no longer waits for the CPU. Splats
  outside the view no longer use up the budget. The browser view's
  `splatCutMs` and `splatSelected` are gone.
- C ABI minor 5: `x3d_splats_parents` and `x3d_splats_lod_rows` give a host the
  splat hierarchy and the per-view input for its own cut.
- C ABI minor 4: `x3d_splats_cut` and `x3d_splat_data.positions`.
- Python C API binding: every C struct, callback type and constant is in
  `x3d_c.abi`; 59 structs had no declaration. New classes and methods cover
  load and session options, documents (validate, import, write), node handles,
  listeners, scene edits, ROUTEs, textures, lights, camera, environment,
  input, viewpoints, audio, GLB export and cancellation.
- C ABI minor 3: `x3d_doc_import_splats`.
- C ABI minor 2: `x3d_load_options.max_cloned_field_bytes` raises the 512 MiB
  bound on what PROTO instances copy. `x3d_session_options` sets the physics
  clock, body capacity and worker threads, the Script time and memory limits,
  the `Browser` name and version, extraction limits, tessellation and
  `max_voices`. New calls: `x3d_session_invalidate_text` and
  `x3d_session_set_layer_rays`.
- `x3d --version`. `x3d view` lists what Scripts print and the errors they raise
  while running, and says when the scene's folder holds too many files to watch.
- `SessionOptions::parseLimits` bounds each document a session loads while it
  runs. A C session takes the limits of its document. The defaults applied
  before, whatever the host had asked for.
- Scripts can assign `currentScene.rootNodes`, compare nodes with `equals()`,
  and use `getNamedNode`, `updateNamedNode` and `removeNamedNode` on a scene
  from `createX3DFromString`.
- `x3d run`: the `dis` directive connects the scene to an in-process DIS
  network, `at T pdu` delivers a PDU, and each tick lists the PDUs the scene
  sent. Mesh output adds a skin's streams in the current pose, and a Script's
  `loadURL` and `replaceWorld` show as events.

### Changed

- EnvironmentLight `diffuseCoefficients` are coefficients of irradiance, as in
  glTF: the example renderers and `irradianceCoefficients()` divide them by π.
  The descriptor and the C ABI still give them as authored.
- `Browser.createX3DFromString` throws `InvalidX3DException` for text with an
  unknown node type or field, a malformed value, or a ProtoInstance without a
  declaration.
- A Script on the browser's engine or in a JVM that is stopped for running too
  long says so in its log, so the web viewer's console shows it.
- A RenderedTexture with `update` ALWAYS captures once per `updateInterval`
  (default 0.1 s; 0 for every frame) instead of every tick.
- EnvironmentLight `diffuseCoefficients` are coefficients of irradiance, as in
  glTF: the example renderers and `irradianceCoefficients()` divide them by π.
  The descriptor and the C ABI still give them as authored.
- `x3d::runtime::resolvePointingSensors` and `PointingSensorSystem::resolve`
  take the execution context as their first argument.
- `x3d extract` without `-o` refuses to write binary to a terminal.
  `x3drc-serve` says which argument is missing, warns when no client can log
  in, and names the file in a policy error. `x3drc-mcp` reports a failed start
  in one line, and refuses options that belong to its other mode.
- PROTO instances and repeated Inlines share their field data with the
  declaration until a field is written, and share meshes that carry a
  `TextureTransform`. 400 instances of a 29,000-point mesh take 29 MB, down
  from 380 MB; 400 textured instances of a 6,400-point mesh take 26 MB, down
  from 787 MB. A reference returned by a node getter is valid until that field
  is written; it used to read the new value.
- WebGPU and native wgpu renderers: Gaussian splats keep a list of splats per
  screen tile in place of one bit per splat and tile, so a pixel reads only the
  splats near it and memory no longer grows with splats times tiles. The images
  are the same. A million splats at 1280 × 720 take the native host 4.5 s on a
  four-core software adapter, down from 62 s, loading included. A moved
  placement uploads only its own splats, the native host keeps splat buffers
  between frames, and the browser keeps a level-of-detail cut until the view
  changes and computes a new one about four times faster.
- Copies of one geometry share its render mesh in more cases: after equal
  writes, when an Inline arrives late, when a Switch or LOD selects a branch,
  and for Text, NURBS, 2D and geospatial geometry, Gaussian splats and
  primitives. Different DEF names or metadata no longer keep copies apart. 200
  copies of a 6,400-point mesh that all change each frame hold 2 MB of meshes,
  down from 406 MB, and extract in 7 ms, down from 330 ms.
- PROTO instances and repeated Inlines with equal geometry also share the mesh
  that picking and avatar collision search. Picking each of 400 instances of a
  6,400-point mesh adds 2 MB, down from 420 MB.
- Ray picking searches a tree of world boxes in place of testing every object
  in the scene. The hits are the same. In a scene of 10,000 still objects a
  pick takes about 9 µs, down from 95 µs.
- Avatar collision in WALK and FLY searches an index of the collidable
  geometry in place of walking the scene. In that scene a check takes under
  5 µs, down from 14 ms; the first check after the hierarchy changes takes
  about 20 ms.
- Picking and avatar collision search boxes over a mesh's triangles in place of
  testing each one. Over a 1000 by 1000 ElevationGrid a downward pick takes
  about 4 µs and a WALK step about 10 µs, down from 360 ms for the step. The
  first pick after the grid changes tessellates it, in about 240 ms.
- `SceneExtractor::environmentLights()` and `projectors()`, and their C calls,
  read only the paths to an EnvironmentLight or texture projector. They used to
  walk the whole scene on each call.
- `SceneExtractor::generatedCubeMaps()` and `x3d_session_generated_cube_maps`
  read only the placements that sample a generated cube map and the paths to
  EnvironmentLights. They walked the whole scene on every call, also for a cube
  with `update` NONE. In a scene of 10,000 shapes a call takes under 1 µs, or
  about 40 µs with a cube on an EnvironmentLight, down from about 20 ms.
- Picking resolves only the Billboards and particle systems the ray comes near,
  and searches boxes over an IndexedFaceSet of triangles from the second pick
  on. A pick among 10,000 Billboards takes about 40 µs, down from 12 to 17 ms,
  and one among 1,000 particle systems about 10 µs, down from 0.6 to 1 ms. A
  pick on an IndexedFaceSet of a million triangles takes under 5 µs, down from
  14 to 19 ms; the second pick after an edit builds the boxes, in about 30 ms.
- Native wgpu host: the CAVE path keeps its surfaces when a texture projector
  casts shadows, when an EnvironmentLight samples a generated cube map and when
  the first layer is not the active one. It drew the whole scene again for every
  eye. For an inactive first layer of 1,600 shapes, twelve eyes take 8.5 ms of
  CPU time per frame, down from 1.3 s.

### Fixed

- WALK and FLY no longer pass through a wall they are pressed against. Rounding
  could leave the stopped eye inside the avatar's clearance, more often further
  from the origin, and the next move went through.
- A viewpoint transition reaches a viewpoint that moves while it runs, and head
  tracking during the transition no longer stays in the view.
- Changing `LayerSet.activeLayer` leaves each layer's view where it was. It
  used to fly from the other layer's view and drop the user's offset. Binds in
  an inactive layer follow the offset and transition rules.
- A viewpoint unbound and bound in one timestamp drops the user's offset.
- EXAMINE can leave a view from straight above or below, without a quarter
  turn, and a long drag stops at the pole. WALK and dragging no longer reverse
  when a view is authored just past vertical.
- LOOKAT keeps the viewpoint's own up direction and fits an OrthoViewpoint's
  `fieldOfView` to the object.
- A bind, layer switch or mode change ends the previous view's fall in WALK.
- VisibilitySensor tests an OrthoViewpoint's extents.
- `RenderItem::beyondVisibilityLimit` follows Layout edits and surface sizes.
- An EnvironmentLight `diffuseTexture` with faces of one or two pixels no longer
  gives too much light, a PhysicalMaterial no longer reflects more than its
  environment holds, and a Material keeps irradiance above 1.
- A slanted straight Extrusion no longer twists at random, and a finely stepped
  bend a few centimetres long keeps its shape. An authored empty `spine` or
  `crossSection` draws nothing.
- Concave faces with a hole reached through a bridge, or with a corner authored
  twice, are drawn in full.
- NURBS spheres and other surfaces with poles have proper normals there, and
  NurbsSwungSurface normals are exact at its ends and seam.
- Bounds hold weighted NURBS curves, an ElevationGrid that leaves out one
  dimension, and vertical or stretched Text measured without a font.
- Smoothing a vertex shared by thousands of triangles no longer costs the square
  of their number. NURBS orders above 128 draw nothing, and a mesh keeps at most
  32 texture coordinate sets and 32 vertex attributes.
- Primitives with a negative size are no longer inside out.
- An entity that a DISEntityManager creates has the acceleration and
  articulation parameters of its first Entity State PDU at once.
- A pick hits a line or a point within 3 pixels, or as wide as LineProperties and
  PointProperties draw it. Before, anywhere in the bounding box counted, which
  hid what was behind, and an axis-aligned line or a single point was all but
  impossible to hit.
- A pick finds small Gaussian splats that are far away. Rounding made it miss
  them, or hit beside them.
- Picks no longer work out every §36 layout frame again while the camera is
  still: 3 ms becomes 3 us with 1,000 LayoutGroups. Splats, lines and points
  are searched through boxes from the second pick on: 21 ms becomes 0.2 ms for
  a million splats.
- Dampers of large values, or with tolerance 0, reach their destination and
  end. Before, a damper at Earth radius stopped 13 m short and stayed active.
- Followers run on a host clock below zero. A damper destination sent before the
  first tick no longer jumps on an epoch clock.
- CoordinateChaser and TexCoordChaser2D move points that a longer destination
  adds from the old last point, not from 0.
- Raising a TimeSensor's `cycleInterval` after very many short cycles no longer
  makes `fraction_changed` coarse.
- Linear interpolators send exactly `keyValue[i]` at `key[i]`. With fewer
  keyValues than keys, interpolators no longer send zeros or an empty array.
- A moving classic `Sound` shifts in pitch when the active `ListenerPointSource`
  has `dopplerEnabled`. Only `SpatialSound` did before.
- `x3d validate` reports a `Contour2D` whose segments do not join or close, which
  rendering ignores, and a `CADFace` whose LOD or Transform holds a node other
  than the shapes §32.4.2 allows.
- The browser viewer opens `world.x3d#Name` at the viewpoint with that DEF.
- XML: CR LF and CR in Script, ShaderPart and ShaderProgram text read as LF, as
  XML requires. A scene file saved with Windows line ends kept the CRs.
- `Tileset::tick` called from one of the tileset's own resolvers throws
  `std::logic_error`. The nested tick freed the tile being fetched. The C ABI
  already refused it.
- The MP2 decoder for movie sound (`makePlMpegMovieAudioDecoder`) refuses a
  track of more than 1 GiB of PCM. It had no limit.
- USD import opens the model's path as written. Shell variables in it were
  expanded, and a path over 2048 bytes was cut short.
- `x3d run` plays MP3 in a build with `X3D_CPP_BUILD_MPG123=ON`, as
  `x3d_scene_run` does. The `ci-backends` preset did not link with that option.
- An EnvironmentLight `diffuseTexture` with faces of one or two pixels no longer
  gives too much light, a PhysicalMaterial no longer reflects more than its
  environment holds, and a Material keeps irradiance above 1.
- An entity that a DISEntityManager creates has the acceleration and
  articulation parameters of its first Entity State PDU at once.
- USD composition counts every kind of content it copies. Relationship targets,
  text, metadata and variants were barely counted, so a 36 KB file could take
  5 GB, and animation keys counted too much, so long animations were refused.
- USD import finds a mesh's material without walking the stage, and reads an
  animated transform without copying its keys for every key. 8,000 meshes took
  a minute in a debug build and take two seconds.
- Malformed files no longer read or write outside buffers in the MPEG-1 movie
  and font backends, or use freed memory in the USD backend. USD composition,
  glyph outlines, images and fonts have limits on nesting, work and memory.
- glTF, Assimp and USD imports open only files in the model's directory tree. A
  model could name `../` or absolute paths and have their bytes imported.
- A small glTF file that repeats an accessor, image, instance or morph key many
  times is refused in place of taking gigabytes. JSON nested past 1000 levels
  and node chains past 1000 are refused at once; they took minutes.
- Importing an animated model adds its ROUTEs in one pass over the scene. It
  walked the scene once per ROUTE.
- 3D Tiles: wide metadata schemas are searched by index; `noData` cells, content
  records and long URLs count against the budgets; a model over a parse limit
  fails alone and no longer ends every tick of its tileset.
- Splats with overflowing positions are left out of `projectSplats`; they came
  back as NaN.
- Python C API binding: closing a session while another thread calls it no
  longer crashes the interpreter. A call that meets a resolver on another
  thread raises `X3DError` (busy) in place of a wrong `RuntimeError`, and text
  that is not UTF-8 can be read.
- X3DRC Python client: a subscription keeps the changes that arrive right
  behind its answer; they were lost. An exception in an `on_done` callback no
  longer closes the connection, a refused hello closes the transport, and
  `next()`, `write()` and `wait_idle()` raise `ConnectionClosed` after a drop.
  Long stdio lines are read in blocks, not one byte at a time.
- `x3drc-mcp` answers deeply nested JSON and invalid UTF-8 with a parse error
  and goes on. Deep JSON ended it.
- Java Scripts: an output read before it was sent has its default value; it
  threw. A Script that reads `System.in` no longer takes the wire's messages,
  a bad MF index throws `ArrayIndexOutOfBoundsException`, and a Script finds
  itself equal to the node that names it.
- `enabled` FALSE stops an EspduTransform, TransmitterPdu, ReceiverPdu or
  SignalPdu from sending and reading PDUs. The field had no effect.
- An entity turned by half a turn keeps its rotation axis, so an EspduTransform
  writer sends the right angular velocity for it. Two components of the axis
  could have the wrong sign.
- TransmitterPdu `antennaLocation` and `relativeAntennaLocation` go to and from
  the network as they are. The node defines them in DIS axes, and they were
  converted as if they were in X3D axes.
- A spatialized Sound pans every channel of a quad or 5.1 input. The centre and
  surround channels played on both speakers wherever the source was.
- A SpatialSound with `spatialize` FALSE keeps the channels of a wide input.
- An Analyser mixes a 5.1 input to mono by the speaker equations. It averaged
  all six channels.
- Turning `enableHRTF` off and on again no longer replays earlier audio.
- A Delay takes memory for the audio it has received. Twenty Delays with
  `maxDelayTime` 180 took 1.3 GB on the first block.
- A PeriodicWave with thousands of terms plays from a table, and terms from the
  8,192nd on are ignored. 8,192 terms took five times real time.
- A skin without normals takes its generated normals from `skinBindingCoords`
  when the humanoid has them. They came from `skinCoord`, whose points may be in
  another pose.
- A skin geometry with a Normal node of its own keeps it. The humanoid's
  `skinNormal` replaced it, in meshes and in glTF export.
- RenderedTexture `update` NEXT_FRAME_ONLY goes back to NONE at the next tick
  and sends the event.
- `createX3DFromString` throws `InvalidX3DException` for invalid text and
  returns an empty scene for valid text without nodes.
- A TouchSensor or drag sensor directly under `<Scene>`, or at the root of an
  inlined scene, senses the other root nodes. It never fired.
- `x3d view` reloads on a save of the scene when its folder holds more than
  5,000 files. Undo in `x3d view --edit` also resets the editor, so the next
  edit no longer brings back the undone value, and the viewpoint menu follows
  the bound viewpoint.
- A write to a GeoOrigin moves the pick surface of still content under a
  GeoLocation, GeoTransform or EspduTransform.
- TouchSensor `hitTexCoord_changed` on a Cone's side runs from 0 at the base to
  1 at the apex, as the drawn texture does. It was upside down.
- Picking a Cone or Cylinder tells its caps from its side at any scale. With
  dimensions in the hundreds or in the ten-thousandths, some hits returned the
  normal and texture coordinate of the wrong surface.
- An unauthored `TextureProperties.magnificationFilter`, `minificationFilter`
  or `textureCompression` is `DEFAULT`, as in the standard's field table, in
  place of the `FASTEST` the object model gives.
- ProjectionVolumeStyle MAX with an `intensityThreshold` shows the first maximum
  past the threshold. It stopped on a level stretch that went on to rise. The
  CPU, OpenGL and WebGPU renderers share the rule.
- A looping BufferAudioSource no longer plays the frame at `loopEnd`, and a
  processing node's `tailTime` no longer runs one sample long, when the time in
  single precision lies just past a whole frame.
- Scripts: two references to one node are equal under `==`, `===` and `indexOf`.
- A scene from Java's `createX3DFromString` knows the DEF names in its text.
- The avatar collides with the LOD level that is displayed. It always collided
  with the first level, so it met detail that was not drawn, and was stopped by
  an object whose far level is empty.
- CartoonVolumeStyle multiplies a voxel's opacity by the alpha of its colour,
  interpolated between `parallelColor` and `orthogonalColor`. The alpha was
  ignored. The CPU, OpenGL and WebGPU renderers share the rule.
- Scripts: `addRoute` returns an X3DRoute that `deleteRoute` accepts, and
  SFImage has `width` and `height`.
- Native wgpu host: the CAVE path draws the cube maps of an EnvironmentLight
  that is switched on after the scene has loaded. It drew none until another
  edit replaced an item or a material.
- The node and copied-byte limits hold for the PROTO instances of an
  EXTERNPROTO that arrives after the session starts. They were not counted.
- `x3d_doc_load_file` with `extensions` set reads gzip-compressed files.
- `JoltOptions::maxBodiesPerWorld` below 4 no longer gives Jolt a contact cache
  smaller than it accepts.
- A pick between the removal of a Shape held by a field other than `children`
  (`CADFace.shape`, `HAnimHumanoid.skin`) and the next tick read freed memory. So
  did a world transform asked for a shared node after its first ancestor was
  destroyed.
- Picks follow a GeoLocation, GeoTransform or EspduTransform whose GeoOrigin
  moves.
- `invalidateText` (C: `x3d_session_invalidate_text`) lays out a Text again that
  had glyphs, lost them to an earlier font change and has them back. It stayed
  missing until its fields changed.
- Geometry that became empty inside a Switch or LOD choice, and was then
  deselected, no longer appears when it gets content again while hidden.
- `MeshBuildOptions::maxMeshVertices` applies to Text.
- `x3d_world_document` keeps `x3d_load_options.extensions`, so the session made
  from it accepts room input and expands the SDK's extension EXTERNPROTOs.
- `x3d_session_options.physics_fixed_step` above 1 second is
  `X3D_ERR_ARGUMENT`. A huge step ended in poses that are not finite.
- Rays hit Cylinder and Cone sides under a scale of a million or more, and find
  the nearest object whatever the length of their direction. In a frame with a zero scale a pick hits nothing; it reported
  points off the ray.
- Picks see a geometry edit smaller than 0.00001 units under a large scale, and
  all of a Text in a context without font metrics.
- After a tick that throws, as from a host system, the next tick propagates the
  writes it left. World transforms, bounds and picks kept the old values.
- A pick ray, and WALK's ground search, meet the surface of an ElevationGrid,
  GeoElevationGrid, Extrusion, NURBS patch, swept or swung surface, quad set,
  Text and filled 2D geometry. They met its bounding box, so a pointer above a
  slope hit the air at the height of the summit, and the avatar sank into the
  slope. These hits now carry a surface normal, texture coordinate and triangle.
- A tick that removes and destroys a Transform no longer crashes when an LOD
  below it stays in the scene through another USE.
- An HAnim skin follows a skinCoord or joint edit made in a tick that no delta
  read, and a joint added below a Segment or a Group of the skeleton. It also
  follows an edit written just before the humanoid leaves and returns in one tick.
- `RenderDelta::fogChanged` is set when a Switch or LOD choice changes the
  LocalFog list. Hosts that read the list on the flag kept the old fog.
- An external geometry that turns Ready while a delta places another USE of it
  also appears at the placements that waited for it.
- Native wgpu host: the CAVE path draws an edited or moved TextureProjector or
  EnvironmentLight, and an edited Background or Fog of a layer that is not
  active. They stayed as they were until another edit rebuilt the lights.
- Native wgpu host: the CAVE path draws an image that the runtime wants once, a
  RenderedTexture with `update` NONE or a cube map with NEXT_FRAME_ONLY, also
  when the host does not draw in that tick. The image stayed missing.
- Native wgpu host: the CAVE path takes any number of deltas between two draws.
  Moved items could outgrow an upload buffer and stop the host with a panic.
- Browser WebGPU viewer: shapes under a mirroring Transform show their front
  faces. The viewer culled those and drew the inside.
- Browser WebGPU viewer: an edited or moved TextureProjector, and a Fog or
  Background edit in a layer that is not active, are drawn at the next delta.
- Browser WebGPU viewer: `destroy()` no longer throws after a dashed line that
  followed another item.
- A host system can edit the scene in `attach`, `detach` and `beforeDetach`.
  Such an edit could leave removed nodes in the scene, leave new ones out, drop
  a write to a node that was arriving, or attach a node twice, also while an
  Inline loads or unloads.
- `delta()` no longer reads freed memory when a node outside the scene is
  written in a tick and destroyed before the delta.
- An Inline whose roots share a node through USE attaches that node once in a
  scene with a PROTO of several body nodes. Systems got two `attach` calls.
- Text bounds in a session follow `meshOptions.fontMetrics` when no
  `fontShaper` is set.
- Writing one geometry node no longer drops the cached pick mesh of the others.
- A light that arrives, leaves or is switched through a Switch, an LOD, an
  Inline or a child list no longer removes and re-adds every placement. The
  delta sets `lightsChanged` alone; read each placement's light indices again
  then, as after a write to a light's `on` field.
- Dragging or picking a small Sphere, Cone, Cylinder, CylinderSensor or
  SphereSensor far from the viewer uses the exact surface point: the
  intersection no longer loses the radius to single-precision rounding.
- Native wgpu host: a fog edit and a scene with more than one layer no longer
  reload the whole scene on every frame. `cave::apply_delta` updates fog and
  each layer in place; `Apply::SnapshotRequired` now means a truncated delta
  or a changed layer set.
- Native wgpu host: a particle system, volume, Gaussian splat,
  RenderedTexture, generated cube map or second layer no longer turns retained
  drawing off for the whole scene. The full renderer draws those parts over
  the kept surfaces. `Cache::draw_into` takes `impl cave::Source` (`&Scene` or
  `Retained`); a `Retained` cannot draw a cache that `needs_scene()`.
- Native wgpu host: materials that name one image share one GPU texture, and
  a material edit no longer decodes its image files again.
- JSON: Script and shader source is read from `#sourceCode`, the Web3D schema's
  name, as well as `#sourceText`. Files from the Web3D converter lost their
  programs. Written files now follow the schema: `#sourceCode`, one object for an
  SFNode field, `encoding`, and ROUTE, IMPORT and EXPORT inside `-children`.
- ClassicVRML: inline Script and shader source is written in `url`, where other
  browsers read it, not in a `sourceCode` field. EXTERNPROTO urls with quotes or
  backslashes are escaped, and field values of undeclared prototypes are kept.
- VRML97: a Script field that refers to a node around the Script no longer stops
  the writer.
- XML: ShaderPart and ShaderProgram source is written as CDATA.
- PROTO bodies: USE of an instance named in the same body shares it, and IS works
  on nodes given as field values of a nested instance. An instance held in a
  Script field and its USE elsewhere are one node.
- The largest float no longer draws an out-of-range warning when read back.

### Added

- [Spec models](docs/wiki/reference/spec-models/index.md) check rendered audio
  samples (filters, delay, wave shaping, convolution, compression, oscillators,
  buffer playback, channel mixing, spatial sound), contact response, Script
  value types and scene services, HAnimPose, HAnimMotion channels, LOOKAT
  navigation, PolylineEmitter, touch hits on curved primitives, GeoTouchSensor,
  nested PROTOs, ComposedShader fields, Appearance children, TextureProperties,
  displayed bounding boxes and four more volume styles.
- `x3d run`: the scenario action `at T samples` reports the audio at each sound
  destination, and feeds carry samplers, material properties, shader programs,
  bounding boxes, rendered textures, generated cube maps and environment lights.

- The browser WebGPU viewer draws opaque items with equal meshes and textures
  as [instances](docs/wiki/reference/examples/webgpu.md#instanced-drawing), and
  geometry nodes with equal data share one upload.
- `RenderDelta::replacement` and `x3d_render_changes.replacement` (C ABI minor 1)
  say why a delta removed and re-added every placement, and `x3d_cave_bench`
  counts the [reasons](docs/wiki/reference/subsystems/extract-deltas.md#replacement-reasons).
- `x3d validate --assets` also warns (`asset` category) about texture, movie
  and Script url lists naming only local files that cannot be read; C++ hosts
  set `ValidateOptions.assetFiles`.
- C ABI minor 8 covers what a tracked-room host had to take from the C++
  runtime: `x3d_session_submit_room_frame` and `x3d_session_room_diagnostics`
  feed and check the [room and device
  sensors](docs/wiki/reference/c-api/sessions.md#room-and-device-input),
  `x3d_session_set_viewer_pose` places the camera from an absolute tracked
  pose, `x3d_session_visible_bounds` bounds the visible scene without an
  extraction, `x3d_session_route_report` counts bound ROUTEs and lists the
  rejected ones, and `x3d_doc_meta_count` and `x3d_doc_meta_at` read the head's
  meta statements.
- The native wgpu host's `LoadOptions` gains `extensions` and an `adapt`
  callback that rewrites document bytes before they are parsed.
- The `install` preset builds the C library with X3DRC, external Script hosts
  and the extension nodes, and installs `x3drc-serve`, its console page and the
  Java Script host. `cmake --install` adds the browser viewer for `x3d view`
  when `mise run web` has staged it. Physics stays an option
  (`-DX3D_CPP_BUILD_PHYSICS=ON`). See
  [Build, embed and install](docs/wiki/how-to/build-and-install.md#install-the-c-library-and-the-tools).

- C++ hosts: `RuntimeSession::setViews` takes one `ViewVolume` per view, each
  with its own depth range, eye and pixel size, and
  `SceneExtractor::visiblePlacements` now takes the same records.
  `SceneExtractor::localBounds` gives a placement's box in its mesh's frame.
  `AssetResult::finalUrl` reports a redirect, and the relative URLs of the X3D,
  glTF or 3D Tiles document it delivered resolve from there; the curl resolver
  sets it.

- [Host document adaptation](docs/wiki/reference/c-api/render-feed.md#host-document-adaptation)
  documents and tests how a C host can load private geometry syntax through
  the existing resource and packed mesh handlers (ADR-0130).

- C ABI minor 7 adds `x3d_session_x3drc_listen` and
  `x3d_session_x3drc_disconnect` for token-authenticated loopback control of
  an existing session. Check `X3D_FEATURE_X3DRC` for availability (ADR-0129).
- The [native wgpu host](docs/wiki/reference/examples/wgpu-host.md#drawing-into-host-targets)
  accepts host-timed deltas and rectangular eye cameras across devices. One
  visibility query supplies retained shadow casters. Hosts can draw the
  full renderer into the same views, configure document loading and
  headlights, and supply a pipeline cache.
  A submission that faults mid-tick fails the session, and the failure names
  the submission, tick and exception. Disconnect works on a failed session.

- **Python binding covers the whole C ABI.** `adapters/c_api/python/generate.py`
  now writes the ctypes signature of every `x3d_c.h` function, and
  `Library.native` exposes them with `Session.handle` for raw calls; a pytest
  checks the generated file against the header. New high-level calls:
  `Session.item_mesh` (flat `array` copies of every vertex stream and the
  indices) and `Session.item_material` (every `x3d_material_data` member).
  SFImage and MFImage fields read and write as `Image(width, height,
  components, pixels)`.

- Live scene edits (ADR-0126, C ABI minor 6): `RuntimeSession::childNodes`,
  `createNodes`, `insertNode`, `removeNode`, `addRoute` and `removeRoute`,
  and in C `x3d_session_child_count`, `x3d_session_child`,
  `x3d_session_create_nodes`, `x3d_session_insert`, `x3d_session_remove`,
  `x3d_session_add_route` and `x3d_session_remove_route`. Created text keeps
  its ROUTEs, PROTO interfaces and Script fields. SFImage and MFImage values
  cross the C field calls as `x3d_image`. `codec::parseSceneText` is the
  parser behind both `createNodes` and `makeStringSceneFactory`.

- C ABI MovieTexture reports: `x3d_material_texture_node` names a texture's
  node and `x3d_session_report_movie` sends a host-decoded movie's frame size,
  colour depth, duration and `hasSound`.
- C ABI texture decoding: `x3d_session_options.texture_decoder` hands the
  session a host's decoded images, which fill `x3d_texture_data` pixels, the
  X3D 4.1 texture size outputs, and ComposedTexture3D volumes.
- C ABI sessions and tilesets are caller-synchronized (ADR-0125): any thread
  may call them, one at a time, and destroy works from any thread while no
  call is in progress. A call that meets another thread's call returns
  `X3D_ERR_BUSY`; `X3D_ERR_THREAD` is retired. QuickJS moves its stack limit
  when the calling thread changes. The Python binding drops its owner-thread
  checks, and its finalizer releases a session on any thread.
- C ABI: `x3d_session_failure` returns the status and text of the tick,
  extraction or audio render that failed a session first, and the
  `X3D_ERR_SESSION_FAILED` message now ends with that text.
- C ABI minor version: `X3D_C_API_MINOR` and `x3d_abi_minor()` count additive
  changes within a major, and `x3d_get_build_info` reports the SDK release,
  Script engine, physics backend and optional features in one call. The ABI
  layout record now holds the minor and the function list, and the layout
  check fails when a function or struct member is added without a minor bump.
- GPU skinning input for HAnim skins: `SceneExtractor::skinStream` and
  `skinFrame`, reached from C as `x3d_session_item_skin` and
  `x3d_session_item_skin_pose`. The WebGPU renderer skins in a compute pass
  and uploads only the pose each frame instead of the deformed mesh. The
  native wgpu host runs the same compute module, and a CAVE frame applies a
  new pose in place without re-reading the placement.
- C ABI: node paths (`x3d_session_node_path`, `x3d_session_find_path`, the
  X3DRC path text now in `runtime/NodePath`), RigidBody engine state
  (`x3d_session_body_state`), and typed Inline and Anchor load reports
  (`x3d_session_inline_diagnostics`, `x3d_session_anchor_diagnostics`).
- C ABI: model import (`x3d_doc_import_file`, `x3d_doc_import_gltf`), glTF
  export (`x3d_session_write_glb`), profile and version fit
  (`x3d_doc_fitting_profile`, `x3d_doc_profile_shortfalls`,
  `x3d_doc_required_version`) and camera fit (`x3d_session_bounds`,
  `x3d_fit_camera`, `x3d_fit_clip_planes`).
- C ABI: H-Anim name tables, humanoid mass and joint-chain IK
  (`x3d_hanim_name_get`, `x3d_session_hanim_mass`, `x3d_session_hanim_ik`) and
  tick phase timings (`x3d_session_tick_timed`). The C++-only list in the C API
  reference now holds only features that take C++ types.
- Learn X3D in the browser: ten wiki lessons, each embedding the X3D playground
  (`examples/web/web/playground.html`), a source editor beside the running world
  with validation, a Script console and exercises checked against the running
  world. GitHub Pages publishes the browser viewer with the wiki.
- `x3d_session_script_log` returns what a session's Scripts printed or raised;
  `x3d_doc_validate` reports Script programs the linked engine does not compile
  (`X3D_DIAGNOSTIC_SCRIPT`); XML parse errors name their line and column.

- `X3D_CPP_HARDEN` (default ON): bounds-checked standard containers in every
  build, FORTIFY_SOURCE=3 and stack protection in optimized builds.
- libFuzzer harnesses for Script-driven scene edits, binary decoders and
  importers, and X3DRC requests beside the parser harness; `scripts/fuzz.sh`
  runs them, and CI fuzzes each nightly for 15 minutes.

- Preserve author-declared Script fields in older X3D documents when their names
  became built-in fields in a later edition.

- Resume deferred EXTERNPROTO instances during session ticks, including instances
  in mounted Inline content and active PROTO bodies. Enable deferred loading
  through the C API.
- Resolve Inline, Anchor, GeoLOD, GeoMetadata and MovieTexture resources through
  ordered URL candidates. Skip incompatible candidate worlds and preserve the
  source document base for movie playback.
- Extract shaped Text runs and separate shape and atlas coordinates. Use the
  active projection for Layout anchoring and validate live text and layout values.
- Export selected 3D texture streams and 2D fallbacks with their mappings,
  transforms and packed texels. Enforce StaticGroup assignment boundaries across
  direct writes, event routes and PROTO peers.
- Extract attenuated point sizes and render textured point sprites in the CPU
  reference consumer. Apply light-frame attenuation and correct fog depth and
  mirrored tangent frames.

- Check PNG channels and opacity on ordinary textures and cube faces.
  Check inline and external ProgramShader stages and invalid-shader fallback
  against rendered pixels. The requirements report reads escaped section
  signs in JSON-form scene expectations.

- **NURBS geometry spec models.** Check rational curves, patch and trimmed
  surfaces, and swept and swung surfaces in extracted mesh streams.

- **Texture descriptor pixel models.** Added ordered MultiTexture stages,
  generated 2D texture coordinates, perspective and parallel projection, and
  composed cube direction-to-face checks.
- **Rigid-body physics spec models.** Check double-axis hinge stops,
  CollisionSensor contact reports through a CollisionSpace, and RigidBody
  automatic sleeping.
- **HAnim spec models.** Check the composition of humanoid and joint
  transforms, weighted segment deformation, and motion frame selection,
  channel mapping, and elapsed time.
- **ParticleSystems spec model.** Checks lifecycle, emitter sample support,
  physics and age-keyed color ramps. Newborn particles now integrate from
  their birth position through the remaining step, including collisions.
  An explosion reports that it has stopped after its last particle expires.

- **Sound conformance checks.** Added AudioClip and audio-graph lifecycle
  models. The scene runner can decode PCM WAV and compare Sound ellipsoid
  attenuation, SpatialSound distance curves, voice priority and channel
  selection through an offline audio backend.
- **DIS mode and transform spec models.** Check network role flags on
  EspduTransform, ReceiverPdu, SignalPdu and TransmitterPdu, plus local
  EspduTransform geometry after a translation update.
- **Volume rendering spec models.** Check local and transformed volume bounds,
  opacity transfer and segment selection, isosurface presence, and normal
  textures used for tone mapping.

- **Layered transparency pixel model.** `LayeredTransparency` checks
  `Appearance.alphaMode`, MASK coverage at `alphaCutoff`, and the alpha
  from Material, ColorRGBA and diffuse textures on overlapping faces. It
  checks the depth-order reading `ALPHA-BLEND-LAYER-ORDER` on the CPU and
  GL renderers.
- **Clip plane and scoped fog pixel models.** `tests/spec_models/clip_fog.py`
  checks transformed clip-plane intersections, the choice of local and global
  fog, and per-vertex fog depths on the CPU and OpenGL renderers.

- **Physical material pixel model.** PhysicallyLitFace checks X3D 4.0
  metallic-roughness lighting, material texture slots, tangent-space normals,
  emission and alpha modes against the CPU and GL reference consumers.
- **Curved geometry pixel models.** Compare lit and textured Sphere, Cylinder
  and Cone with analytic surface predictions, including cap and side visibility,
  texture wraps and cap orientation. Check IndexedFaceSet crease shading on two
  joined faces.
- **Statement and name-scope spec models.** Check external prototype URL
  resolution and instance fields, Inline length units, and fragment-only
  Anchor links. Verify that component declarations extend a profile only
  with their own nodes.
- **Text and FontStyle spec model.** Checks line and text bounds, orientation,
  spacing, justification, and redraws from §15. Fixed empty
  `FontStyle.justify` slots carrying the wrong alignment after parsing.

- **Follower spec models (`Orientation*`, `Coordinate*`, `TexCoord*2D`) and `FOL-ORIENTATION-DIST-ZERO`.**
  `tests/spec_models/followers.py` now covers all 14 Clause 39 follower nodes,
  adding `OrientationDamper`, `CoordinateDamper`, `TexCoordDamper2D`,
  `OrientationChaser`, `CoordinateChaser`, and `TexCoordChaser2D`. Fixed
  `FOL-ORIENTATION-DIST-ZERO` in `FollowerArith<SFRotation>::dist` where
  `2 * acos(|dot|)` returned a nonzero angle for equal rotations (`1 - eps`),
  causing `OrientationDamper` and `OrientationChaser` to activate on equal
  initial values and `OrientationDamper` to fail to deactivate on convergence.
- **Pick sensor spec models.** `tests/spec_models/picking.py` adds
  `PointPickSensor`, `PrimitivePickSensor` (`Box`, `Sphere`, `Cylinder` and
  `Cone`, including ignored cap/side flags), and `VolumePickSensor` (convex
  box and octahedron hulls) with `PickableGroup.pickable`, `objectType`,
  `matchCriterion`, `enabled`, and `sortOrder`. Recorded `PICK-MODEL-READINGS`.
- **Requirements register.** `docs/conformance/requirements.json` counts the
  700 sentences of ISO/IEC 19775-1:2023 that say "shall", per clause, by hash
  and without the text. `scripts/requirements_register.py report` shows the
  share whose clause a spec model, a scene or only a finding cites, and lists
  the clauses nothing tests.
- **Scene relations.** `scripts/scene_relations.py check` runs every suite
  scene beside nine rewrites that cannot change its behaviour (the XML,
  ClassicVRML and JSON writers' output, other DEF names, a wrapping group,
  reversed attribute and ROUTE order, added metadata, the clock 4096 s later)
  and compares every delivered event, field change, render delta and feed
  value. CTest `x3d_scene_relations`; `mise run scenes` runs it too.
- **Layout pixel model and `LayoutLayer` clipping.** `tests/spec_models/layout.py`
  (`LayoutRectangles`, 21 rules) checks §36.4.1–§36.4.5 layout rectangles,
  alignment, offsets, `scaleMode`, `ScreenGroup`, `LayoutLayer` clipping and
  §35.4.2 `LayerSet.order` per pixel. Fixed `LAYOUT-LAYER-CLIP` (§36.4.3):
  `RenderItem.clip` carries each `LayoutLayer`'s clip rectangle in surface
  fractions (`clipRegion()` / `intersect()` in `RenderItem.hpp`), `cpu_raster`
  and `poc_renderer` scissor to it, and the C ABI exposes
  `x3d_session_item_clip`.

- **Physics spec models.** `tests/spec_models/physics.py` models RigidBody
  motion and the six joints from clause 37: gravity, forces, torques,
  damping, run-time `fixed` and `enabled`, velocity and pose writes, hinge
  and slider stops, motors and `forceOutput`. The models need a runner
  built with physics; the Jolt CI job runs them with `--requires physics`.
  `framework.check_backends` skips a model whose backend the runner lacks.

- **Spec models.** `tests/spec_models/` states the behaviour of 20 nodes
  (the linear and spline interpolators, EaseInEaseOut, the event utilities
  and TimeSensor) as executable readings of their clauses.
  `scripts/spec_oracle.py` generates random configurations and input scripts,
  runs them in `x3d_scene_run` and compares every event and stored value with
  the model's prediction; each prediction names a clause rule, and a run
  reports how many were checked, how many rest on a stated reading and how
  many the clause leaves open. A difference is shrunk to the fewest inputs,
  and a self-check falsifies every rule to show the comparison can fail
  (`mise run models`, CTest `x3d_spec_models` and
  `x3d_spec_models_selfcheck`, ADR-0110). Models also drive pointer, button,
  key and viewer input, each such case in a scene of its own. The TouchSensor
  model checks hover, activation, touchTime and hit point, normal and Box
  texture coordinate for rays through nested Transforms and past a blocking
  Box. The PlaneSensor, CylinderSensor and SphereSensor models check the
  tracking surfaces, clamps, `axisRotation`, disk and cylinder modes and
  `autoOffset` over random drags. The KeySensor and StringSensor models
  check keys, modifiers, strings, deletion, termination and the keyboard
  hand-off between three key device sensors. The ProximitySensor model moves
  the viewer in and out of a box in a translated, rotated and scaled frame and
  checks entry, exit, the interpolated enter and exit times, the pose outputs,
  enabling, disabling and boxes moved onto or off the viewer. The
  TransformSensor model moves a target and the sensor's frame and checks the
  same outputs for the target. The VisibilitySensor model turns the viewer
  towards and away from a box. Binding-stack models cover Viewpoint,
  OrthoViewpoint, GeoViewpoint, NavigationInfo, Background, TextureBackground
  and Fog, and a viewpoint's `navigationInfo`.
- **Spec models of the event cascade and of Script.** `cascade.py` builds
  random ROUTE networks among event utilities, with fan-in, fan-out, loops
  and repeated routes, and predicts every order a cascade allows (§4.4.8).
  `scripting.py` drives an ECMAScript Script through `initialize()`,
  `prepareEvents()`, input functions, `eventsProcessed()` and `directOutput`
  writes and reads (§29.2).
- **Spec models of LOD, metadata, layered binding and GeoPositionInterpolator.**
  `navigation.py` checks LOD `level_changed` for viewer poses in a moved,
  turned and scaled Transform (§23.4.3); `core.py` the four numeric metadata
  nodes (§7.2.4); `LayerBinding` one binding stack per layer (§35.2.3); and
  `geospatial.py` GeoPositionInterpolator in the GD, UTM, GC and WM frames on
  all 23 ellipsoids, with and without a GeoOrigin (§25.2, §25.3.7). The
  harness reads SFVec3d values, and `Want.atol` also takes one bound per
  component of a vector.
- **Spec models for the followers.** `tests/spec_models/followers.py` models
  ScalarDamper, PositionDamper, PositionDamper2D and ColorDamper from §39.2,
  §39.3.2 and §39.3.3: the filter cascade of Equation (5) for every `order`,
  the end test before each step, `set_destination` and `set_value` during and
  after a transition, and `tau` and `tolerance` changed at run time. The
  ScalarChaser, PositionChaser, PositionChaser2D and ColorChaser models sum
  the overlapping transitions of Equation (1) (§39.3.1).
- **LinePickSensor spec model.** `tests/spec_models/picking.py` picks Box
  targets with a segment in a moved, turned and scaled frame and checks
  `isActive`, `pickedPoint` and `pickedNormal` in the sensor's coordinates
  under CLOSEST, ALL and ALL_SORTED as targets and segment move (§38.2.2,
  §38.4.1).
- **TimeSensor pause spec model.** `tests/spec_models/timepause.py` pauses
  and resumes a TimeSensor through `pauseTime` and `resumeTime` and checks
  `isPaused`, the frozen clock, `fraction_changed` and `elapsedTime` on
  resume, and the reported pause and resume times (§8.2.4.4).
- **Navigation in the spec models and the scene runner.** `x3d_scene_run`
  takes a `navigation` scenario line, which installs SDK navigation, and
  `nav-move F R U` and `nav-key N down|up` actions. The FlyNavigation model
  checks travel under a NavigationInfo's type list and speed, scaled by the
  viewpoint's transformation, as a ProximitySensor around the world sees it
  (§23.4.4). The CollisionEvents model flies the avatar into a box and checks
  Collision `isActive` and `collideTime`, with nested, disabled and proxy
  Collision nodes and a plain box in the way (§23.4.2).
- **Viewpoint transition spec model.** ViewpointTransition binds a second
  Viewpoint under each `transitionType` and `transitionTime`, with `jump` TRUE
  and FALSE, and checks the path a ProximitySensor sees, `transitionComplete`
  and the enter time of a jump into a sensor (§23.3.1, §23.4.4).
- **Switch and Billboard spec models.** `tests/spec_models/grouping.py`
  checks which child a Switch traverses through a TouchSensor on each child's
  box, for every `whichChoice` from -1 to past the last child, and that events
  still flow under a child that is not chosen (§10.4.3); and where a Billboard
  turns a box beside its origin for each kind of `axisOfRotation`, before and
  after the viewer moves (§23.4.1).
- **Inline and LoadSensor spec models.** `tests/spec_models/networking.py`
  routes through a node an Inline's file EXPORTs and the main scene IMPORTs,
  under `load` and `url` changes, and checks what three LoadSensors on two
  Inlines report as files load, fail, reload and unload (§9.2.5, §9.4.2,
  §9.4.3). A model can now give files its scene loads from beside it.
- **Spec models for the NURBS interpolators.** `tests/spec_models/nurbs.py`
  models NurbsPositionInterpolator, NurbsOrientationInterpolator and
  NurbsSurfaceInterpolator from §27.2.3, §27.4.5, §27.4.7 and §27.4.9:
  clamped, unclamped and defaulted knot vectors, interior knot repeats,
  rational weights and fractions past the knot domain.
- **Pixel models and the reference renderer gate.** `tests/spec_models/pixels.py`
  checks a renderer against clause equations pixel by pixel: a model draws a
  random scene whose geometry is known in closed form and predicts the colour
  of sampled pixels. `lighting.py` models one lit face under the §17.2.2 unlit
  and Phong equations with 36 rules: light scope and `global`, attenuation and
  radius in the light's coordinate system, the spot factor, the headlight,
  fog, culling and vertex colours. `spec_oracle.py run --renderer BIN` reports
  pixels checked, pixels under a stated reading and pixels the clause leaves
  open, shrinks a differing scene and names the rule whose falsified colour
  the image shows. The CPU rasterizer is the reference renderer and passes
  them (CTest `x3d_cpuraster_spec_pixels` and
  `x3d_cpuraster_spec_pixels_selfcheck`, ADR-0027).
- **The GL example renderer is checked against the pixel models.**
  `x3d_poc_renderer` takes `-o`, `-w` and `-H` as `x3d_cpu_raster` does, and
  CTest `x3d_poc_spec_pixels_gl` runs the 500 lighting cases against it under
  software GL. `spec_oracle.py run --renderer BIN --jobs J` renders `J` seeds
  at a time.
- **The node reference lists the spec models that check each field.**
  `scripts/conformance_view.py` reads every model's `covers`
  (`tests.spec_models.field_coverage()`): a node page names the models beside
  each field, and the index counts the fields a model decides, the fields a
  scene reads or sends, and the fields with neither. The conformance gate
  fails until the pages are regenerated after a model changes.
- **A pixel model for texturing.** `tests/spec_models/texturing.py` models one
  textured face with 47 rules: PixelTexture images of one to four components,
  boundary modes and filters, `repeatS` and `repeatT`, TextureCoordinate and
  default coordinates, TextureTransform, the texture `Appearance.texture` and
  the material fields supply, the emissive, specular, ambient, shininess and
  occlusion textures of a Material, Color and ColorRGBA nodes, transparency,
  and `alphaMode` with `alphaCutoff` (§5.3.6, §12.2.5, §12.4.2, §13.3.6,
  §17.2.2, §18.2.3, §18.4.9, §18.4.10). The CPU rasterizer passes it in
  `x3d_cpuraster_spec_pixels` and the GL renderer in
  `x3d_poc_spec_texture_pixels_gl`. `spec_oracle.py --tolerance STEPS` sets
  the pixel tolerance for a renderer with fixed-point stages; the GL texturing
  gate runs at 1.52 8-bit steps.
- **`AlphaMode::Auto`, `MaterialDesc::blended()` and
  `MeshData::colorsHaveAlpha`.** `Appearance.alphaMode` AUTO reaches hosts as
  its own value (`X3D_ALPHA_AUTO` in the C ABI) and `blended()` gives the
  choice the example renderers and the glTF writer make for it.
  `colorsHaveAlpha` (`x3d_mesh_data.color_alpha`) says whether per-vertex
  colours came from a ColorRGBA node and so replace the material's alpha.
  Both within C ABI major 3.
- **`ex::lightApplies`.** `SceneExtractor.hpp` exposes the light scope test
  (`global`, parent group, layer, RenderedTexture scene) for one light and one
  render item, for a host that keeps its own light list.
- **Spec model backends.** A model names the backends it needs in `requires`;
  a runner without one raises `Skipped` and the run says which models were
  skipped. `spec_oracle.py --requires BACKEND` selects the models that need a
  backend and fails if they are skipped.
- **Spec models of extracted meshes.** `at T mesh` in `x3d_scene_run` dumps
  each item's streams and texture descriptors, and geometry models compare
  them with a reading of the node's clause: triangles by position and
  facing, then the normal, colour and texture coordinate at each corner.
  `tests/spec_models/rendering.py` models the triangle, line and point set
  nodes of clause 11, and `tests/spec_models/geometry3d.py` models
  IndexedFaceSet, whose polygons are checked as tiled by triangles on their
  own corners, ElevationGrid, Extrusion, Box, Cone, Cylinder and Sphere.
  `tests/spec_models/geometry2d.py` models the eight Geometry2D nodes; arcs
  and circles are checked as segments joining points of the curve in order.
  `tests/spec_models/cad.py` models QuadSet and IndexedQuadSet.
- **C shader programs and the remaining material and mesh data.**
  `x3d_session_item_shader` copies a placement's §31 program: stages with
  their resolved sources, author fields as GLSL uniform values (SFImage as
  the Table I.3 `int[]`) and node fields' sampler textures
  (`x3d_shader_view`, `x3d_shader_stage_get`, `x3d_shader_field`,
  `x3d_shader_field_texture`, `x3d_shader_field_texture_stage`,
  `x3d_shader_free`). C sessions fetch shader part urls through
  `resource_handler` (`X3D_RESOURCE_SHADER`), else the document's directory,
  and `x3d_session_options.shader_validator` is the host's compile check.
  `x3d_mesh_vertex_attribute` reads FloatVertexAttribute and
  Matrix3/4VertexAttribute streams; `x3d_mesh_data` gains
  `vertex_attribute_count` and `fog_depths` (FogCoordinate),
  `x3d_texture_data` the MultiTexture `multi_source`, `multi_function`,
  `multi_color` and `multi_alpha`, and `x3d_material_data`
  `back_material_constraint_met`. Field descriptions report SFImage and
  MFImage as `X3D_SFIMAGE` and `X3D_MFIMAGE` instead of 0. All within C ABI
  major 3.
- **BufferAudioSource.bufferLength.** The UOM spells the output `bufferlength`;
  the §16.4.5 name is added from the standard (FIELD_ADDITIONS) and sent beside it,
  so a ROUTE from `bufferLength` works.
- **4.1 draft fields the UOM lacks or declares differently.** `Sound.children`
  adds audio-graph inputs after `source`; RenderedTexture gains `dimensions`
  (width, height, components) and `update` (NONE, NEXT_FRAME_ONLY, ALWAYS);
  `InlineGeometry.smooth` is inputOutput and a change reloads the geometry;
  GaussianSplats `castShadow` and `pointerEvents` default FALSE. Node pages
  show ≈ for a node whose only open findings are deliberate deviations or
  interpretations.
- **Scene-supplied physics contacts.** Contact nodes sent to
  `RigidBodyCollection.set_contacts` act on the next tick's steps as impulses
  (`runtime/physics/ContactSolver.hpp`): bounce, friction, user friction
  direction, surface speed, slip, softness and depth correction per
  `appliedParameters`. `PhysicsBackend` gains `getBodyDynamics`,
  `applyImpulse` and `setBodyShape` (defaults do nothing, so other backends
  still build); `PhysicsSystem::lastAppliedContactCount()` and
  `ignoredContactCount()` report them.
- **Sound `enabled` and MovieTexture audio levels.** `enabled` FALSE silences a
  Sound or SpatialSound (`SoundVoice::enabled`), turns a channel node into a
  plain connection and drops a PeriodicWave from its oscillator. A movie's
  sound track plays at MovieTexture `gain` and `speed` × `pitch`.
- **Sound voice priority.** `SoundSystem::setMaxVoices` plays only the
  highest-ranked Sound and SpatialSound voices by the §16.2.2 keys (priority,
  recency above 0.5, level at the listener); `voices()` reports the ranking.
- **AcousticProperties in the render feed.** `MaterialDesc::acoustic` and the
  C call `x3d_material_acoustic` carry an Appearance's AcousticProperties to
  the host.
- **ViewpointGroup in the viewpoint list (§23.4.7).** `ViewpointDesc`
  carries the enclosing ViewpointGroups (`ViewpointGroupDesc`: description,
  `displayed`, `retainUserOffsets`, `inRange` for the `center`/`size`
  proximity box) and `usable` / `listed`; `X3DExecutionContext::viewpointGroupsOf`
  returns them for one viewpoint. The C ABI adds
  `x3d_session_viewpoint_group_count` and `x3d_session_viewpoint_group`.
  A group's `retainUserOffsets` TRUE keeps the stored offset of its
  viewpoints on bind.
- **Layer objectType in picking (§35.3.1).** Pick sensors match a Layer's or
  LayoutLayer's `objectType` and honour its `pickable`, as for a
  PickableGroup.
- **autoRefresh on every url node.** `UrlRefreshSystem` (installed by
  `attachStandardRuntime`, or `attachUrlRefresh`) applies §9.3.2
  `autoRefresh` / `autoRefreshTimeLimit` to Inline, InlineGeometry,
  AudioClip, BufferAudioSource, ImageTexture, ImageTexture3D,
  ImageCubeMapTexture, MovieTexture, ShaderPart, ShaderProgram,
  PackagedShader and FontLibrary; Script keeps its own clock on the shared
  `UrlRefreshTimer`. `TextureRef::refreshGeneration` and
  `FontLibraryDesc::refreshGeneration` tell hosts that load movies and fonts
  to load them again; `resolveTextureRefs` takes an optional `stale` map that
  keeps a refreshed texture's previous surface until the new one is Ready.
  **C ABI major 3:** `x3d_texture_data` gains `refresh_generation`
  (`libx3d_c.so.3`, version node `X3D_C_3`); rebuild C hosts.
- **Renderer data for fields the runtime ignored.** `TwoSidedMaterial` sets
  `MaterialDesc::doubleSided` and, with `separateBackColor`, a Phong
  `backMaterial` from its back* fields. `SceneExtractor::boundingBoxDisplays()`
  lists every placement with `bboxDisplay` TRUE and its box, and
  `disPduVisuals()` the radio PDU placements to draw for `whichGeometry`.
  `ExtendedSamplerParams` carries TextureProperties `borderWidth`,
  `texturePriority` and `textureCompression`. `FontKey::language` and
  `TextGlyphRequest::language` carry FontStyle and ScreenFontStyle
  `language` to the font backend. NurbsSet members are tessellated as a unit
  scaled by `tessellationScale` (`nurbsSetSegments`). `hanim::solveJointChainIK`
  is a CCD inverse kinematics solver weighted by HAnimJoint `stiffness`, and
  `hanim::massProperties` / `humanoidMassProperties` combine HAnimSegment
  mass, centre of mass and inertia. Text `solid` reaches the glyph mesh,
  radio PDU `geoCoords` place their visuals on the globe, and
  GeoProximitySensor `center` (the X3D 3.3 name of `geoCenter`) places its
  box; it is no longer scaled by UNIT length.
  In the same C ABI major 3, `x3d_texture_data` also gains `border_width`,
  `texture_priority` and `texture_compression` after `refresh_generation`,
  and `x3d_session_bbox_display*` and `x3d_session_pdu_visual*` list the
  boxes and PDU visuals.
- **C load limits and cancel.** `x3d_load_options` with
  `x3d_doc_load_memory_with_options` and `x3d_doc_load_file_with_options`
  sets the parse work limits and a timeout. An `x3d_cancel`, requestable
  from any thread, stops loads, `x3d_session_create`, ticks and extraction
  (`x3d_session_options.cancel`) with the new `X3D_ERR_CANCELLED`.
- **C struct layout gate.** `scripts/c_abi_layout.py` and
  `adapters/c_api/abi/x3d_c_layout.json` fail a layout change within an ABI
  major.
- **Node reference and errata page.** `mise run conformance` now writes one
  wiki page per X3D node and per component under `docs/wiki/reference/nodes/`:
  the field table the bindings use (type, access, default, range, the version
  that introduced the field), extraction and behaviour status, the node's
  findings and the scenes that cover it, with the number of scenes asserting
  each field. `docs/wiki/reference/errata.md` lists the UOM corrections, the
  fields the UOM omits, unresolved UOM disagreements and deliberate
  deviations. Findings take `kind: deviation | interpretation | uom` and
  `fields: [Node.field]`; every node page shows a support status from its
  open findings. Fields that no runtime code reads are recorded as open
  findings: TwoSidedMaterial back-face fields, NurbsSet, autoRefresh on every
  url node but Script, AcousticProperties and sound priority,
  RigidBodyCollection.set_contacts, CollisionSpace.useGeometry,
  ViewpointGroup, Layer objectType, FontStyle language, HAnimJoint.stiffness,
  PDU whichGeometry, and bboxDisplay and three TextureProperties hints in the
  render feed. A wired event-driven node with a scene and no open
  finding now counts as verified (✓). The generated `docs/conformance/INDEX.md`,
  `docs/conformance/components/` and the 4.0 baseline
  `x3d4-requirements-nodes.csv` are removed.
  A second audit traced every field read with the node's own type, which
  finds fields read on one node but ignored on another with the same name:
  `enabled` on Sound, SpatialSound, the channel nodes and PeriodicWave,
  MovieTexture `gain` and `pitch`, `Text.solid`, `GeoProximitySensor.center`,
  radio PDU `geoCoords`, and HAnimSegment mass properties are recorded as
  open findings, and the fields left unread on purpose as interpretations.
- **Shader stages, samplers and image fields (Annex I).** The GL PoC links
  GEOMETRY, TESS_CONTROL and TESS_EVALUATION parts and draws patches for a
  tessellated program; the CPU host reports such programs invalid so the next
  shader draws. Both hosts bind 3D texture fields to `sampler3D` and cube map
  fields (generated ones included) to `samplerCube`. SFImage and MFImage
  author fields reach `ShaderFieldBinding::elements` as int arrays.
- **DICOM and .vol volume textures.** ImageTexture3D now loads every format
  §33.4.2 recommends. The stb and Wuffs texture resolvers and the GL PoC
  decode DICOM Part 10 files (uncompressed, deflated and RLE transfer
  syntaxes; monochrome with rescale and window, RGB and YBR_FULL; one slice
  per frame) and Paul Bourke `.vol` files (1 to 32 bits per cell) to
  `TexturePixels` depth slices. JPEG-compressed and palette DICOM fail.
- **Sound HRTF, tails, wide buses and live routing (ADR-0105).**
  `SpatialSound.enableHRTF` renders each ear through a spherical-head
  structural HRTF (interaural delay, head shadow, pinna echoes) sized by
  `ListenerPointSource.interauralDistance`. A stopped processor rings out for
  its `tailTime` (Gain and Analyser have none). Buses carry 1 to 32 channels
  with the Web Audio speaker rules for quad and 5.1, mergers and splitters
  take up to 32 inputs or outputs, and `SoundSystem::renderChannels` and
  `renderStreams` render any width. Changing `children`, a Sound's `source`
  or a splitter's `outputs` rewires the graph on the next update. WaveShaper
  `2X` and `4X` oversample the curve. `AudioBackend` gains `clearInputs` and
  `renderChannels`.
- **Physics collision shapes, stops and sleep (ADR-0104).** A RigidBody
  collides through every enabled collidable: Box, Sphere and Cylinder exact,
  any other surface geometry (Cone, IndexedFaceSet, Extrusion, ...) as its
  rendered tessellation, each placed by its CollidableShape and nested
  CollidableOffset offsets. Fixed bodies collide with the exact triangles,
  moving ones through the convex hull; Contact geometry names the touching
  CollidableShape. DoubleAxisHingeJoint applies stop1Bounce,
  stop1ErrorCorrection and stop1ConstantForceMix. Auto-disable honours each
  body's own disable speeds and time and disableAngularSpeed.
  massDensityModel sets the inertia, and preferAccuracy doubles the solver
  steps. `PhysicsSystem::skippedCollidableCount()` counts collidables with no
  surface. `PhysicsBackend` gains `setBodyActive` and loses
  `setBodyAllowSleeping` and `setSleepSettings`. Jolt builds cross-platform
  deterministic, so `x3d sim` physics traces match on every compiler.
- **Script Browser services (ADR-0103).** `Browser.currentScene` (rootNodes,
  worldURL, getNamedNode, createNode, addRootNode, removeRootNode, addRoute,
  deleteRoute), `createX3DFromURL`/`createVrmlFromURL`, `getWorldURL`,
  `currentSpeed`, and the `name`, `version` and `currentSpeed` properties, on
  Duktape and QuickJS. Root changes attach or detach the subtree on the spot
  (`X3DExecutionContext::addRootNode`/`removeRootNode`). `loadURL` and
  `replaceWorld` are handed to the host after the tick
  (`ScriptOptions::browserHandler`, C `browser_handler`); the host builds the
  next world with `codec::documentFromNodes` (C `x3d_world_document`), a copy
  that shares no node with the running scene. `ScriptOptions::worldUrl` and C
  `world_url` answer `getWorldURL`.
- **Scripts in sessions and the C ABI (ADR-0102).** `SessionOptions::scripts`
  attaches a `ScriptSystem` that runs every Script node, including those in
  Inlines loaded later, and fetches url entries through the session's
  contextual asset resolver (`AssetKind::Script`, pending answers retried).
  The C library embeds one engine chosen by `X3D_C_API_SCRIPT_ENGINE`;
  `x3d_session_options.scripts` turns it on, `x3d_script_engine()` names it,
  and the resource handler receives `X3D_RESOURCE_SCRIPT` requests.
- **Asynchronous resource loading (ADR-0101).** An Inline or InlineGeometry
  whose asset resolver answers `Pending` stays unloaded, is listed in
  `Scene::pendingInlines` with no warning, and loads on the tick its bytes
  arrive; LoadSensor waits for it. A pending EXTERNPROTO makes the Inline that
  needs it pending; in the loaded document it makes `loadDocument` return
  `LoadResult::Status::Pending` (`X3D_PENDING` in C). The C API takes an
  `x3d_resource_handler` in `x3d_doc_load_memory_with_resources` and
  `x3d_session_options`.

- **C render feed parity (C ABI major 2).** The C API carries item info
  (kind, role, layer, viewport, LocalFog, clip planes), layers, LocalFog,
  texture projectors, EnvironmentLights, RenderedTextures, particles, volumes
  with their render styles, Gaussian splats, texture samplers and
  TextureCoordinateGenerator, Line/Point/Fill properties and
  `emit_collision_proxies`. `x3d_texture_data`, `x3d_material_data` and
  `x3d_session_options` grew, so the ABI major is 2.

- **Physics in the session (ADR-0100).** `SessionOptions::physics` attaches
  a `PhysicsSystem` and `SessionOptions::systems` attaches host systems.
  `PhysicsSystem::bodyState` reads pose, velocities and sleeping; a write to a
  fixed body's pose moves it kinematically; `JoltOptions::maxBodiesPerWorld`
  sets capacity. `x3d_cpp::physics_jolt` installs. Collision geometry is no
  longer drawn, and `MeshBuildOptions::emitCollisionProxies` emits it as
  collision-proxy items. CI runs the physics build.

- **Session, extraction and glTF budgets.** `SessionOptions`,
  `MeshBuildOptions` and `GltfWriteOptions` take a `Budget`. Light, LocalFog
  and geometry walks have separate visit caps, `maxMeshVertices` caps
  tessellation, `RenderDelta::truncated` reports a capped view and
  `GltfWriteOptions::maxBytes` caps a GLB (ADR-0099).

- **Parse budgets and cancellation.** `ParseLimits` adds `maxNodes`,
  `maxProtoInstances`, `maxInlineLoads`, `maxFieldElements` and a `Budget`
  with a deadline and cancel flag; `LoadResult` reports `Cancelled`. One
  top-level parse reads each file or asset URL once, and
  `X3DDocument::parseStats` records the counts (ADR-0099).

- **Every PROTO body statement order writes in ClassicVRML and JSON
  (PROTO-NESTED-WRITE).** Statements are grouped by field, and a declaration
  that moves is renamed when needed so names still bind to the same nodes.
  The writers no longer reject these bodies.

- **UNIT statements cover every dimensional field (REQ-UNIT).** The length,
  angle, mass and force map covers every authorable field of the built-in
  nodes, including mixed fields and `-1` sentinels. The XML, canonical XML,
  JSON and ClassicVRML writers convert values back to the document's UNITs
  instead of throwing after normalization.

- **Unknown nodes survive every encoding (READ-UNKNOWN-NODE-PASSTHROUGH).**
  The ClassicVRML and JSON readers keep a node type the bindings do not know
  as `runtime::UnknownNode`, like the XML reader, and all three writers
  re-emit it with its values, children, character data, author fields and IS
  connections. PROTO expansion clones unknown nodes and writes IS values into
  them. `x3d convert` accepts these conversions.

- **`sdk::validate`.** Document validation moved from the CLI into the runtime
  (`runtime/validate/`): one call returns every diagnostic with a typed
  category and a stable token, the profile fit and the version fit. The CLI,
  the import verifier, the cli-gate and the C API call it, and the copies in
  `tools/x3d-cli/` and the C adapter are gone. New checks: a profile
  exceedance now honours `<component>` statements, and a DEF name that is not
  an XML Name is a `def` warning. `fittingProfile` and `profileShortfalls`
  are in `x3d/authoring.hpp` too.
- **Non-throwing loads.** `sdk::loadFile` and `sdk::loadDocument` return a
  `LoadResult` whose status tells an unreadable file (`IoError`, thrown as
  `FileReadError` by `parseFile`), a parse failure and an exceeded
  `ParseLimits` budget apart. The C API returns the new `X3D_ERR_IO` for an
  unreadable file (formerly `X3D_ERR_PARSE`), and `x3d_doc_validate` reports
  the new `PROFILE`, `DUPLICATE_META`, `UNUSED_PROTO`, `COORD_INDEX`, `HANIM`
  and `DEF_NAME` categories.
- **Typed field values.** `sdk::FieldValue` holds a value of any X3D field
  type, tagged with its type (SFTime distinct from SFDouble, enums as tokens),
  with flat float/double spans over tuple types and conversion to and from the
  reflection `std::any`. `writeField` and `postEvent` take it and report
  `TypeMismatch` on a wrong tag; `FieldEvent::fieldValue()` gives a listener's
  value. `parseFieldValue`/`formatFieldValue` are a strict text codec that
  names the offending component. The C API converts values through it
  (ADR-0095).
- **X3DRC 0.1 control protocol.** `adapters/x3drc` (`X3D_CPP_BUILD_X3DRC`,
  on in the dev, ci and san presets) serves a scene to other processes over
  JSON-RPC 2.0 on WebSocket or stdio: `scene.query`, `scene.describe`,
  `scene.read`, `events.subscribe` with `latest` or `every` frames, and
  `update.submit`, whose ops compose per field, are checked on receipt and
  again at their tick, and enter one tick together with per-op outcomes.
  Tokens map to observer, operator, editor and admin roles over a policy's
  exposed surface. `x3drc-serve` runs a scene, and `adapters/x3drc/python`
  holds a stdlib client and an MCP adapter; `--console` serves a browser
  console. Field observers now hear a Script's outputOnly fields.
- **Control primitives for out-of-process hosts.** The retained ingress
  (`tick(now, ingress)`) checks the whole batch before storing anything and
  throws `invalid_argument` without advancing the tick when an entry is not a
  canonical inputOutput field with a value of the field's type (enum fields
  also take known token strings). A new `tick` overload reports an
  `IngressOutcome` (`Applied` or `Filtered`) per entry. The execution context
  issues generation-checked `NodeId`s (`idOf`, `nodeById`) and exposes
  `sceneNodes()`; `pathOf` and `findByPath` name a node by DEF, Inline context
  or position (ADR-0094).
- **Listener tokens and field events (breaking).** Field-write listeners
  receive a `FieldEvent` (address, node, field, delivered value, time, turn,
  lazily resolved type and access) instead of a bare address; listeners that
  take `const FieldAddress &` still compile. Every registration returns a
  `ListenerId` that `removeListener` removes. `observe(node, field, l)` hears
  one readable field by any write path, and node-detach listeners hear each
  released node. A listener removed during a dispatch is not called again.
  The C API's handles and field listeners use these.
- **Distributed Interactive Simulation (§28).** `DisSystem` runs
  EspduTransform, TransmitterPdu, ReceiverPdu, SignalPdu and DISEntityManager
  over a host `dis::Network` (`SessionOptions::disNetwork`). Readers match
  their entity, post every PDU field, dead-reckon with IEEE 1278.1 algorithms
  1–9 from each PDU's arrival and go inactive after 12 s or on a deactivated
  appearance; writers send CreateEntity, Entity State every `writeInterval`,
  Fire, Detonation, Collision, and a deactivated Entity State plus
  RemoveEntity on stop, with articulation inputs. An EspduTransform with
  `geoCoords` uses geocentric coordinates. `SessionOptions::disOptions` sets
  the timeout, exercise ID and filter, and the entity and buffer caps;
  non-finite network numbers are zeroed. DISEntityManager creates reader EspduTransforms with
  the most specific DISEntityTypeMapping model and posts `addedEntities` and
  `removedEntities`. EspduTransform is a transform. `LoopbackNetwork` serves
  tests and in-process scenes; `-DX3D_CPP_BUILD_DIS=ON` adds a UDP backend
  (open-dis-cpp + asio) with multicast, relay fallback and RTP headers
  (ADR-0092).
- **Scene suite.** `tests/scenes/` holds end-to-end behaviour scenes with
  assertions derived from ISO/IEC 19775-1 clause text and a recorded baseline
  per scene. `x3d_scene_run` runs a scene under timed input (events, viewer,
  pointer, keys) and prints the event log, field changes, render deltas and
  render-feed snapshots; `scripts/scene_suite.py` lints, checks, mutates and
  reports node coverage (`mise run scenes`). `EventCascade::addDeliveryTap`
  and `X3DExecutionContext::addDeliveryTap` observe every admitted delivery.
- **Particle systems (§40).** `ParticleSystemSim` simulates every
  ParticleSystem after each tick's event cascade: Point, Cone, Explosion,
  Polyline, Surface and Volume emitters, Force, Wind and Bounded physics
  models, lifetimes with variation, the `maxParticles` cap, colour and
  texture-coordinate ramps keyed by age, `enabled`, `createParticles` and
  `isActive`. Each ParticleSystem is a RenderItem (`RenderItem::particles`);
  `SceneExtractor::particleFrame` returns the live particles and
  `particleMesh` expands them for POINT, LINE, QUAD, TRIANGLE, SPRITE and
  GEOMETRY. QUAD, TRIANGLE and GEOMETRY particles are hit by pointer picking,
  pick sensors and viewer collision (§40.2.5), bounds follow the live
  particles, glTF export skips particles (`skippedParticles`), and both
  example renderers draw them.
- **Live audio (§16.4.14, §16.4.19, §16.4.20).** StreamAudioSource and
  MicrophoneSource pull PCM from a host `AudioInputOpener`
  (`AudioStreams.hpp`), reopened when `streamIdentifier` or `mediaDeviceID`
  changes, and run the shared sound lifecycle. StreamAudioDestination graphs
  render through `SoundSystem::renderStreams` to a host `AudioOutputSink`.
  Destinations honour `enabled`, report `isActive` while rendered, and expose
  `mediaDeviceID`. BufferAudioSource adds the `loopStart`/`loopEnd` loop
  region, reverse playback for a negative rate, the `length` and
  `bufferlength` outputs, and `url` loading when `buffer` is empty.
- **Volume rendering (§41).** VolumeData, IsoSurfaceVolumeData and
  SegmentedVolumeData placements are RenderItems whose mesh is the box of
  `dimensions` and whose `RenderItem::volume` (`VolumeDesc`) carries the data
  kind, every texture resolved and the render style tree with all ten styles'
  fields. `traceVolume()` (`VolumeTrace.hpp`) is a reference evaluator of the
  §41 equations: compositing with opacity correction, iso-surfaces with
  contour steps and surface tolerance, segments, MAX/MIN/AVERAGE and LMIP
  projection, lit and shadowed Shaded, Cartoon, edge, silhouette, boundary,
  tone-mapped and blended styles. Volumes have bounds and picking, glTF export
  skips them (`skippedVolumes`), and the CPU and OpenGL example renderers
  ray-march them.
- **GaussianSplats (X3D 4.1).** Each placement is a point RenderItem (centres,
  degree-0 colour with opacity) whose `MeshData::splats` carries scales,
  orientations, opacities and spherical harmonics up to degree 3.
  `projectSplats()` gives renderers splats sorted back to front in screen
  space (2D conic, 3-sigma radius, view-dependent colour); `splatColor`,
  `splatCovariance` and `raySplat` are public helpers. Splats have bounds and
  pointer picking (`pointerEvents`), glTF export and the glTF importer read and
  write `KHR_gaussian_splatting`, and the CPU and OpenGL example renderers draw
  them.
- **HAnimPose and HAnimSite displacers (X3D 4.1).** `HAnimPoseSystem` runs
  the poses in `HAnimHumanoid.children`: commencePose and set_startTime blend
  the named skeleton joints to the pose over transitionDuration (isActive),
  set_fraction blends by fraction, resetAllJoints restores the binding pose,
  and loa filters joints. `HAnimPose.set_fraction` is SFFloat (UOM erratum).
  HAnimSite `coord`/`displacers` displace the Site's own geometry, as a
  Segment's do, and export as glTF morph targets.
- **EnvironmentLight (X3D 4.1).** `SceneExtractor::environmentLights()`
  returns world-resolved `EnvironmentLightDesc` values (colour, intensities,
  diffuse coefficients, resolved diffuse and specular cube textures, origin,
  environment frame and scope). `runtime/extract/EnvironmentLight.hpp` gives
  renderers `irradianceCoefficients` (authored, or projected from the diffuse
  cube), `evalIrradiance`, `environmentDirection` and `environmentLightApplies`.
  Both example renderers light with them, including GeneratedCubeMapTexture
  environments drawn from the light's origin.
- **3D textures (§33).** ImageTexture3D loads a volume through the
  TextureResolver (`TexturePixels::depth`); the stb and Wuffs backends and the
  OpenGL example decode DDS volumes and NRRD (`runtime/io/nrrd`). Meshes carry
  TextureCoordinate3D/4D as `MeshData::texcoords3`, texture refs carry the
  TextureTransform3D / TextureTransformMatrix3D matrix, and
  `runtime/extract/Texture3D.hpp` gives renderers `volumeOf`, `sampleVolume`,
  `texCoords3Of` (with the §33.2.4 default) and `applyTexture3DMatrix`.
  ImageTexture3D reports width, height, depth and colorDepth; both example
  renderers sample 3D textures; LinePickSensor reports r in
  pickedTextureCoordinate.
- **Compound joints and joint outputs (§37).** UniversalJoint and
  DoubleAxisHingeJoint (axis1 limits, desiredAngularVelocity/maxTorque motors,
  suspension spring) run on the Jolt backend; MotorJoint torques and
  SliderJoint.sliderForce are applied each substep. All six joints post their
  `forceOutput`-selected outputs (angles, rates, separation, anchor points and
  axes), hinge and slider stopBounce gives a soft stop, and run-time joint
  field changes update or rebuild the constraint (`JointDriver`,
  `PhysicsBackend::updateConstraint`/`replaceConstraint`).
- **Pick sensors (§38).** LinePickSensor, PointPickSensor,
  PrimitivePickSensor and VolumePickSensor test their pickingGeometry against
  their pickTarget shapes each tick, with BOUNDS and exact GEOMETRY tests,
  `sortOrder`, PickableGroup `objectType`/`matchCriterion`/`pickable`
  filtering, and picked points, normals and texture coordinates in the
  sensor's frame. `convex::Volume` and GJK `convex::intersects()` test
  primitives and hulls under any affine transform.
- **InlineGeometry (X3D 4.1).** Inline expansion and `InlineRuntimeSystem`
  load an InlineGeometry's url and put the document's geometry node (the url
  fragment's node, else the first one) in the Shape's geometry slot, with
  `solid` and `smooth` applied; writers emit the InlineGeometry, and `load`
  and url changes take effect at run time. `importer::meshInlineResolver()`
  imports mesh files (glTF; OBJ, STL, PLY, USD, ... with the optional
  backends) for Inline and InlineGeometry urls, and the `x3d` CLI uses it. A
  `parseFile` overload takes the PROTO and Inline loaders.
- **FontLibrary (X3D 4.1).** `SceneExtractor::fontLibraries()` lists each
  FontLibrary (alias, url candidates, base url) for the host's font backend,
  and `invalidateText()` lays Text out again when its fonts change.
  `StbttFontLibrary` loads the urls (`AssetKind::Font`) and serves each file's
  family names and the alias through FontMetrics, Pending while loading, with
  an optional rebaked glyph atlas; the PoC renderer uses it. New
  `makeStbttFaceMetrics`, `makeStbttFaceAtlas` and `stbttFacesOf` work on
  in-memory faces with styles.
- **RenderedTexture (X3D 4.1 §18.4.7).** A `TextureRef::Source::Rendered` ref
  the consumer draws from the texture's `children`, which become a separate
  scene: items tagged `RenderItem::renderedTexture`, lit only by that scene's
  lights, kept out of the main scene's placements, picking and bindings.
  `SceneExtractor::renderedTextures()` gives each texture's camera, Background,
  Fog, headlight, size and this tick's draw and file-output decision;
  `RenderedTextureSystem` schedules draws and output series and sends
  `isActive`. Both reference renderers draw the textures (ADR-0086).
- **Number precision for the writers.** `WriterOptions::significantDigits`
  (1 to 17) caps the significant digits of float and double fields in the
  XML, ClassicVRML and JSON writers; `x3d convert --precision N` passes it
  through. Unset keeps the shortest round-trip output. Time fields, integers
  and canonical XML are not rounded.
- **Layers and viewport regions in the render feed.** `SceneExtractor::layers()`
  lists the layers to draw in `LayerSet.order`, each with its viewport region,
  `pickable` and active-layer flags; every `RenderItem` carries its layer
  ordinal and its composed viewport (`Layer.viewport`, Viewport grouping nodes,
  `LayoutGroup.viewport`). `viewportRegion()` turns a region into the pixel
  rectangle and aspect ratio of ADR-0035, now accepted.
- **Layout component (§36).** `Layout` rectangles in FRACTION and PIXEL units
  (align, offset, size, scaleMode, WORLD inheritance, nesting), `LayoutGroup`,
  `LayoutLayer` (with a default OrthoViewpoint), `ScreenGroup` (one unit per
  pixel) and `ScreenFontStyle` (text sized in points) now place their content in
  the render feed, in picking, for pointing sensors and for proximity,
  visibility and LOD tests. Hosts set the drawing surface with
  `X3DExecutionContext::setSurface` (ADR-0081).
- **Per-layer bindings, cameras and picking (§35.2.3).** Each layer has its own
  Viewpoint, NavigationInfo, Background and Fog stacks, and `LayerSet.activeLayer`
  selects the layer that navigation, head tracking and `setViewerWorldPose` move.
  `LayerDesc` carries each layer's camera, Background, Fog and headlight. Lights
  stay in their layer; Billboard, LOD, ProximitySensor, VisibilitySensor and the
  Sound listener use their own layer's viewer. Pointer input takes one ray per
  layer (`setPointerLayerRays`, built with `cameraRay()`), and the topmost hit
  wins. The x3d-public HUD test scene is a fixture.
- **Mesh import in the SDK, and `x3d import`.** `x3d_cpp::import`
  (`runtime/import/`, re-exported as `sdk::importFile`) reads glTF into an
  X3D 4.0 document: the node hierarchy, triangle, line and point meshes with
  every UV set and vertex colours, Physical, Phong and Unlit materials with
  their textures (written once each to `assets/`), viewpoints, lights, skins
  as `HAnimHumanoid`, morph targets, and TRS, weight, material, light and
  camera animation as interpolators and ROUTEs. The Assimp (OBJ, FBX,
  Collada, ...) and USD (USDA, USDC, USDZ) backends are rewritten to the same
  intermediate scene and build as the source-tree libraries
  `x3d_import_assimp` (`X3D_CPP_BUILD_ASSIMP`) and `x3d_import_usd`
  (`X3D_CPP_BUILD_USD`). `x3d import model.glb -o out.x3d` is the CLI. With
  `x3d extract -o model.glb`, static, animated, morphing and skinned scenes
  round-trip through glTF; a frame-by-frame round-trip oracle checks that in
  the behavior suite, and a new `import` CI job and preset gate the Assimp and
  USD backends. The tinyusdz patch now also reads colour, intensity and
  exposure on every UsdLux light type, and SkelAnimation blend-shape weights
  that have only time samples. Light intensity passes through unclamped
  (X3D 4.0 allows [0,∞)), `KHR_materials_transmission` becomes blended
  `PhysicalMaterial` transparency, and every other unread glTF extension is
  reported. ADR-0078.
- **X3D 4.1 typed bindings (ADR-0077).** The bindings are generated from the
  X3D 4.1 UOM. `EnvironmentLight`, `FontLibrary`, `HAnimPose`, `InlineGeometry`,
  `RenderedTexture`, `Tangent` and the 4.1 fields (`IndexedFaceSet.tangent`,
  `OscillatorSource.periodicWave`, `ImageTexture.width`, …) read and write
  typed in XML, ClassicVRML and JSON; before, XML kept them opaque and the
  other readers dropped them. Each node type reports `introducedIn()` and each
  `FieldInfo` carries `since`. Readers add a `ReaderWarning::Kind::Version` for
  authored content newer than the declared version (node types, fields, ROUTE
  and IS endpoints, HAnim `loa` 5), and `x3d validate` reports it as a
  `version` error and prints `version fit`. A new `X3DDocument` defaults to
  version 4.1. A `TextureProjector` without `upVector` in a file declaring an
  older version keeps the 4.0 default `0 0 1` (`applyVersionDefaults`).
- **`OscillatorSource.periodicWave` drives the oscillator.** `SoundSystem`
  reads the field at attach and re-sends the waveform through the new
  `AudioBackend::setWaveform` when the field or the wave changes. Custom
  `AudioBackend` implementations must add `setWaveform`.
  `SoundSystem::setPeriodicWave` is removed.
- **`TextureProjectorParallel.upVector`** (X3D 4.1) orients the parallel
  projection volume.
- **X3D 4.1 `Tangent`.** Authored tangents ride `MeshData::tangents`
  (indexed like normals), are skinned by `deformedMesh`, and are written as
  glTF `TANGENT`.
- **X3D 4.1 texture load outputs.** `RuntimeSession` sends `ImageTexture`
  `width`/`height`/`colorDepth` after a load; `SoundSystem` sends
  `MovieTexture.hasSound` TRUE when it decodes the audio track; hosts report
  movie frame sizes and `ImageTexture3D` with `reportTextureLoaded` /
  `reportMovieHasSound` (`TextureOutputs.hpp`). `TexturePixels` gains
  `components`. `MovieTexture.hasSound` is `SFBool` through a cited UOM
  erratum (the UOM declares SFInt32).
- **X3D 4.1 UOM re-pinned to the 2026-11-08 copy.** New `GaussianSplats`
  node (typed and round-tripped; not yet extracted) and the
  `SFQuaternion`/`MFQuaternion` field types, carried by every reader,
  writer, PROTO declaration, both script backends and shader uniforms. 4.1's
  respelled enum tokens (`SPHERE-LOCAL` to `SPHERE_LOCAL`,
  `CAMERASPACENORMAL` to `CAMERA_SPACE_NORMAL`, `SPEED-1` to `SPEED_1`, ...)
  read in either spelling and are written in the spelling of the declared
  version, so 4.0 files round-trip unchanged. Also from the new UOM:
  `HAnimHumanoid.displacers` (applied to the bind mesh before skinning),
  `HAnimSite.coord`/`displacers` (typed only), `HAnimJoint` as an
  `X3DGroupingNode`, `FontLibrary.family` as `SFString`, and
  `RenderedTexture.update` removed.
- **X3D 4.1 draft fields the UOM lacks**, as cited `FIELD_ADDITIONS`:
  `TimeSensor.cycleComplete`/`cycleCompleteTime`/`cycleCount` (sent at the
  end of each cycle, `cycleCount` 0 at start) and `BooleanTrigger.triggerFalse`
  (FALSE on every `set_triggerTime`).

- **Installed ECMAScript backend.** The Duktape `ScriptEngine` installs and
  exports as `x3d_cpp::ecmascript`, with `EcmaScriptBackend.hpp` and the two
  Duktape headers it includes. Before, `EcmaScriptBackend.hpp` was installed
  without the headers it includes, and a `find_package(x3d_cpp)` consumer
  could not link a script engine.
- **External geometry resolvers can say Unsupported or Failed.**
  `MeshBuildOptions::externalGeometryResolver` returns an
  `ExternalGeometryResult` (`Ready`, `Pending`, `Unsupported`, `Failed`).
  Before, the only "no" was an empty `PackedMesh`, read as Pending: once a
  resolver was installed, unsupported geometry was never counted in
  `skippedGeometryCounts()` and was offered to the resolver again on every
  `delta()`. Unsupported now counts there, Failed counts in the new
  `failedGeometryCounts()`, and neither is retried until a field edit.
  Resolvers returning `PackedMesh` still compile and keep their meaning.
  `makeExternalGeometryResolver` answers Unsupported for other node types and
  non-STL urls, and Failed for failed fetches and malformed STL.
- **Background faces are resolved.** `SceneExtractor::background()` resolves
  panorama face urls through the session's `TextureResolver`, as shape
  textures and projectors are, sharing the same decode memo. Before, faces
  arrived with `resolvedPixels` unset and every host decoded them itself.

- **Engine-wide script memory cap.** `ScriptEngine::setTotalMemoryLimit()`
  (default 1 GiB) bounds the heaps of all of one engine's scripts together,
  on top of the 256 MiB per-script cap, in both Duktape and QuickJS. Before,
  each script had its own cap and nothing bounded their sum, so a document
  with many Scripts could allocate many times the per-script cap.
  `totalMemoryUsed()` reports the current sum.
- **glTF export.** `sdk::writeGlb(extractor, snapshot.added)` and
  `x3d extract scene.x3d -o scene.glb` (or `-f glb`) write the extracted scene
  as binary glTF 2.0: one node per placed shape with its world matrix, meshes
  shared across DEF/USE, normals, texture coordinates, vertex colours, lines
  and points, and materials (`PhysicalMaterial` directly, `Material`
  approximated, `UnlitMaterial` as `KHR_materials_unlit`). PNG/JPEG
  `ImageTexture` files are embedded (the CLI reads them; SDK hosts pass
  `GltfWriteOptions::readImage`) or referenced by url; `PixelTexture`s and
  host-decoded images are embedded as PNG. Textures on unlit surfaces become
  the base colour texture. Lights are written as `KHR_lights_punctual` and
  `Viewpoint`/`OrthoViewpoint` nodes as cameras. A Transform driven by a
  `PositionInterpolator` or `OrientationInterpolator` is exported as an
  animated node, one glTF animation per `TimeSensor`; so are a viewpoint's
  `position`/`orientation`, a point or spot light's `location`, a light's
  `direction`, and a Transform's `center` and `scaleOrientation`; lights
  and cameras below an animated Transform move with it. Material colours,
  transparency, metallic, roughness and shininess, light colour,
  intensity, radius and cone angles, and a Viewpoint's field of view
  animate through `KHR_animation_pointer`. HSV colour, spline, squad and
  NURBS-curve interpolators are sampled. Coordinate, normal and
  texture-coordinate interpolators (and ones driving a geometry's own
  MFVec3f/MFVec2f fields, such as `Extrusion.spine`) become morph targets,
  and so does an animated `TextureTransform` (PositionInterpolator2D,
  ScalarInterpolator and their spline forms); morph targets keep the shape's
  TextureTransform.
  H-Anim humanoids become glTF skins (every influence, inverse bind matrices
  from the binding); joint interpolators, HAnimMotion (as `STEP` channels)
  and Joint and Segment displacer weights animate.
  Not exported: movie, multi, cube and 3D textures;
  `GltfWriteReport` counts what was dropped. Light intensity has no unit
  conversion.
- **`SceneBuilder`: checked scene construction.** `x3d/authoring.hpp` (and
  `sdk::SceneBuilder`) gains a fluent builder:
  `b.add<Transform>().def("T").add<Shape>().add<Sphere>()`,
  `node.set("translation", "0 1 0")`, `b.route(clock, "fraction_changed", interp,
  "set_fraction")`. A child goes into the field its containerField names, and an
  unknown field, malformed value, duplicate DEF, or a ROUTE with the wrong
  direction or mismatched types throws `std::invalid_argument` where it is
  written. Nodes can also be created by X3D type name. Header-only
  (`runtime/SceneBuilder.hpp`); child node types and value ranges are not
  checked by the builder.
- **Scripts can create scene content (SCRIPT-BROWSER-SERVICES, partial).**
  `Browser.createX3DFromString` and `Browser.createVrmlFromString` parse a
  document or fragment and return the new nodes, which a `directOutput` script
  can insert with `group.children = nodes`. The parser reaches the script layer
  through a new seam, `ScriptSystem::setSceneFactory`, filled by
  `codec::makeStringSceneFactory()`; `x3d sim` wires it. ROUTEs and Script
  author fields inside the created text are not carried over, and no url in it
  is fetched. Node handles now have a string form.
- **Scripts can read and write node fields (SCRIPT-SFNODE-FIELD-ACCESS).** An
  SFNode in a script exposes the node's fields as properties:
  `target.translation.add(v)`, `target.translation = v`, `target.set_scale = v`.
  Writes to another node go through the existing `directOutput` gate and throw
  when it is `FALSE`. Works on Duktape (Proxy) and QuickJS (exotic class hooks).
- **ECMAScript field-type objects (SCRIPT-FIELD-TYPE-OBJECTS).** Scripts can now
  use the ISO/IEC 19777-1 constructors and methods: `new SFVec3f(1, 2, 3)`,
  `a.add(b).cross(c)`, `v[0]`, `new SFRotation(from, to).multVec(v)`,
  `color.setHSV(...)`, `new MFVec3f(...)`. Values a script receives carry the
  same methods. Implemented once in `runtime/script/FieldTypesPrelude.hpp` for
  both Duktape and QuickJS. `Browser.println` is an alias of `print`. Matrix
  methods, string-constructed `SFNode` and the scene-building `Browser`
  services are still missing (SCRIPT-BROWSER-SERVICES).
- **Unknown nodes survive XML conversion (READ-UNKNOWN-NODE-PASSTHROUGH).** The
  XML reader keeps an element of unknown type (an X3D 4.1 node, an extension, a
  misspelling) as an opaque `runtime::UnknownNode` instead of discarding it, and
  the XML and canonical XML writers re-emit it unchanged, children and DEF/USE
  included. The runtime and extractor ignore it. ClassicVRML and JSON still
  drop unknown nodes on read and write only the type name and DEF. Test:
  `unknown_node_passthrough_test`.
- **`x3d validate` checks values and ROUTEs (VALIDATE-VALUE-SYNTAX,
  VALIDATE-ROUTES).** Readers record a `ReaderWarning{Kind::Value}` when they
  coerce a malformed authored value: an unparsable number, a wrong SF tuple
  arity, or a trailing partial MF tuple. `x3d validate` reports these as `value`
  warnings. It also reports ROUTEs to an undefined DEF, and ROUTEs the runtime
  bridge rejects, as `route` errors. The new `checkValueSyntax` helper in
  `FieldValueIO.hpp` is usable on its own. Tests: `value_syntax_test`,
  `x3d_validate_checks_test`.
- **SAI SDK folded back in (`sai/`, ADR-0076).** The portable SAI provider
  contract, reference backend, kernel extensions, generator, register and docs
  moved here from the `x3d-sai` repository with their history. `sai/` stays a
  separate CMake project and uv package; the runtime build does not add it.
  New `mise run sai-*` tasks (`sai-ci` is part of `ci`, `sai-provider` of
  `ci-all`), and CI jobs `sai` and `sai-adapter` build the SDK and the native
  provider against it on every C++ or SAI change. `verify_sai_provider.sh` and
  `verify_sai_coexistence.sh` default their SAI source to `sai/`.
  The SAI generator (`x3d-sai-gen`) now imports the UOM parser, type model and
  field descriptors from `x3d-cpp-gen` instead of carrying a fork of them, and
  reads the runtime generator's vendored UOM. Its generated files are unchanged.

- **Authored fog depths (`FogCoordinate`, §24.4.3, REQ-LOCALFOG).**
  `MeshData::fogDepths` carries a geometry's `fogCoord` depth for every emitted
  vertex (composed, line and point sets and `ElevationGrid`; a short list
  repeats its last depth). cpu_raster and the GL PoC blend each fragment by its
  interpolated depth toward the applicable Fog or LocalFog colour instead of
  the distance-derived amount. Tests: `mesh_builder_fog_coordinate_test`,
  `render_smoke_test`, `local_fog_gl_test.py`.
- **Interactive profile (Annex C) acceptance suite.**
  `runtime/extract/tests/interactive_profile_test.cpp` drives XML scenes
  through `RuntimeSession` and the public input seam: pointing, key-device and
  environmental sensors, viewpoint binding and transitions, EXAMINE/FLY/LOOKAT,
  event utilities and Anchor activation.
- **Scene-authored shaders (§31, REQ-SHADER).** `selectShader()`
  (`runtime/extract/ShaderExtract.hpp`) picks each Appearance's first valid
  GLSL ComposedShader/ProgramShader, resolving part sources from CDATA,
  `data:` urls or `ShaderOptions::resolver`, and `SceneExtractor` now sets
  `RenderItem::shaderProgram` with the author fields' current values. The new
  `ShaderSystem` emits `isSelected`/`isValid` and handles `activate`.
  `MeshBuildOptions::shaders` carries the url resolver and the host's compile
  check (`ShaderOptions::validator`); `attachStandardRuntime` takes the same
  options. `AssetKind::Shader` and `ShaderProgramDesc::language` are new.
  cpu_raster runs the selected fragment stage in its GLSL interpreter and the
  GL PoC validates programs with its compiler and uploads every SF uniform type.
- **`SessionOptions::anchorHandler`** (and an optional `attachInteractive`
  argument) delivers Anchor activations whose url is not an in-scene viewpoint.
- **Zero-copy reflection reads.** `FieldInfo::view` returns a type-tagged
  pointer to a generated field's stored member. `runtime/FieldRead.hpp` adds
  `fieldPtr<T>`, `FieldRef<T>` (borrows when it can, boxes through `get` for
  author fields) and `forEachChildNode`. The runtime's scene walks (transform,
  bounds, binding, pick, pointing, light, extraction, Inline expansion, PROTO
  cloning) now borrow child lists instead of copying them. ADR-0049.
- **`operator==`/`!=` on the generated value structs** (`SFVec3f`, `SFColor`,
  `SFRotation`, the matrix types, `SFImage`, …) — C++20 defaulted, exact
  member-wise comparison. Equality is vocabulary, not math: no epsilon, and
  arithmetic stays out of `x3d::core` per ADR-0012.

### Removed

- `X3DExecutionContext::visibleSoundPlacements`, which nothing used (use
  `visibleSoundInstances`), and the static `SceneExtractor::visibleGeometryBounds`,
  `visibleSoundPlacements` and `visibleSoundInstances`. The context no longer
  depends on the extractor; the queries are free functions in
  `runtime/events/VisiblePlacements.hpp`.

- **C++ compatibility shims.** `SessionOptions::interactive`,
  `SessionOptions::pointingSensors` and `SessionOptions::anchorHandler` are
  gone: select systems with `SessionOptions::interaction` and handle Anchors
  with `anchorActivationHandler` (or `anchorCandidateHandler`).
  `AnchorSystem::AnchorHandler`, `adaptAnchorHandler`, `setAnchorHandler`,
  `attachPointingSensors` and `attachInteractive` are gone too; use
  `attachInteraction`. `MeshBuildOptions` has one external-geometry callback,
  `externalGeometryResolver(const ExternalGeometryRequest &)` (formerly
  `externalGeometryResolverWithContext`); the `(node, AssetResolver)` form and
  the matching `ext::makeExternalGeometryResolver(bytesResolver)` signature are
  replaced. The C ABI is unchanged. `x3d/sdk.hpp` now shows the
  `RuntimeSession` path.

- **The installed C++ package (ADR-0127).** `cmake --install` provides the C
  library with the runtime linked in (`libx3d_c`, exporting only the C entry
  points), `x3d/x3d_c.h`, the `x3d_cpp::c_api` package, the `x3d` tool, the
  web viewer, the ext fallback PROTOs and the licences. No C++ header, C++
  library, `x3d_cpp::c_api_static` or package version file is installed. C++
  hosts add the source tree with `add_subdirectory` or FetchContent, where
  `X3D_CPP_SHARED_NODES` now defaults to OFF. An install of a build with
  shared runtime libraries stops with an error; the new `install` preset is
  the install build. `scripts/verify_install_embed.sh` (`mise run
  build-install`) checks the prefix with a C99 host; `examples/embed_minimal`
  builds from the source tree and its programs run in-tree as
  `x3d_embed_consumer`, `x3d_embed_script` and `x3d_ext_embed_example`.
  `tests/cmake/installed_targets` and `tests/cmake/package_version` are gone.

- **The three.js viewer.** `examples/web/web/x3d-three.js` (`X3DThreeView`) and
  its import maps are gone. The `<x3d-viewer>` element, the demo page, the
  playground and the `x3d view` page draw with WebGPU only; without WebGPU, or
  after a failed start or a lost device, they show "WebGPU required." with the
  reason (`startWebGPUCanvas`).

- **Never-set extraction fields.** `MaterialDesc::extensions` with
  `MaterialExtensionDesc` and `MaterialExtensionField` (no X3D 4.1 node fills
  them), and `ShaderProgramDesc::isSelected`, `isValid`, `lastError` and
  `attributeBindings` (only a selected, valid program reaches a RenderItem;
  vertex inputs are `MeshData::vertexAttributes`), and the unused
  `ShaderStageDesc::Stage::Compute`.
- **The `sai/` SDK and its native provider (ADR-0098).** `sai/`,
  `adapters/sai_provider/`, `examples/sai_host/`, `tests/cmake/sai_provider/`,
  `tests/cmake/sai_coexistence/`, `scripts/verify_sai_*.sh`, the `sai` and
  `sai-adapter` CI jobs, the `sai-*` mise tasks other than `sai-services`, and
  the SAI SDK documentation are gone. Hosts embed through the C++ SDK or the C
  API; other processes control a scene over X3DRC. The Script SAI surface
  (`SaiContext`, the Java Script API) is unchanged, and its reference page is
  now `reference/subsystems/system-script.md`.
- **`examples/asset_import` and `x3d_asset_import`.** Replaced by
  `x3d_cpp::import` and `x3d import`. The `fixture:` backend,
  `X3D_CPP_BUILD_ASSET_IMPORT`, `X3D_CPP_BUILD_CGLTF` (glTF is always built)
  and `mise run asset-import` (now `mise run build-import`) are gone, and so is
  the procedural torus-knot showcase.

### Changed

- C++ hosts write key input through `X3DExecutionContext::keys()`, a `KeyState`:
  `setKey`, `pushCharacter` (was `pushKeyCharacter`), `pushActionKey`,
  `pushModifierKey`, `pushTerminator` and `pushDeletion` (were
  `pushStringTerminator` and `pushStringDeletion`). `keyState()` is `keys()`,
  `boundBindable` is gone (use `boundFog` and the like), and the internal
  viewpoint marks are private. The C ABI is unchanged.
- Adding nodes to a running scene costs in proportion to what is added. The
  bounds index drops the nodes that left and indexes only the subtrees that
  arrived, and the layer index grows in place, so five shapes added to a scene
  of 10,000 take about 2 ms instead of about 100 ms.
- Removing children walks only what leaves, and the next delta removes just
  those placements instead of replacing all of them: five shapes removed from
  10,000 take about 1 ms instead of about 350 ms. Both also hold in a scene
  with lights. See [scoped structural
  deltas](docs/wiki/reference/subsystems/extract-deltas.md#scoped-structural-deltas).
- Loading or unloading an Inline updates only its own subtree when nodes in the
  scene are shared with USE or children were edited before; that used to walk
  the whole scene again. With 10,000 shapes and one shared node, a load goes
  from about 340 ms to 1 ms and an unload from about 225 ms to 4 ms.

- The WebGPU renderer's shaders are `.wgsl` files in `examples/web/shaders/`.
  `gen_shaders.py` joins them for the browser site and the native wgpu host,
  which no longer runs the page modules to capture shader text. A page site
  staged by hand needs the generated `webgpu/shaders.js`.
- **C ABI 7** (breaking, ADR-0131). Every C host rebuilds and changes its
  calls; the ADR has a
  [table of each old call and its replacement](docs/wiki/explanation/decisions/0131-c-abi-7.md#from-abi-6-to-abi-7).
  - A call that fills a struct takes the host's `sizeof` last, so
    [those structs can grow](docs/wiki/reference/c-api/index.md#struct-growth)
    without a new major.
  - One form each of load, create, snapshot, delta, pick and visibility, with
    an options pointer and a view index. `x3d_session_set_views` takes
    `x3d_view` records, each with its own depth range, eye and size.
  - `x3d_item_info` carries the clip rectangle, render target, mesh identity
    and local bounds, so culling needs no mesh copy.
  - Resource handlers answer through `x3d_resource_reply` and can report the
    URL a redirect ended at. Bytes over the load's limit stop it with
    `X3D_ERR_LIMIT`.
  - `x3d_session_options.interaction` turns sensors, Anchors and navigation on
    separately, and one `anchor_handler` decides each external url.
  - Matrices are column-major everywhere but inside an `x3d_value`, and
    indexed calls end in `_at`.
  - The Python binding has `Session.set_views` with `View` records in place of
    `set_view_volumes`.
- A tick that loads or unloads several independent Inlines can keep the
  render IDs and meshes outside those paths, including under unchanged root
  lights. Mixed loads and unloads, shared sites and changes to light scope
  still replace the baseline. A single Inline URL swap can stay scoped.
- The three largest wiki pages are split by area. Spec models has harness,
  behaviour, geometry and pixel pages, and every wiki build renders
  `reference/spec-models/rules.md` from `tests/spec_models/` (each module's
  summary, its models and every rule); node pages link each model there. The
  C API is `reference/c-api/` with one page per area. The browser viewer and
  the WebGPU renderer have a page each.
- QuickJS is the default ECMAScript engine (ADR-0124). quickjs-ng 0.15.1 is
  vendored (`X3D_CPP_BUILD_QUICKJS`, ON, no download) and runs Scripts in the
  CLI, the scene runner, `x3drc-serve` and the C ABI. It installs as
  `x3d_cpp::quickjs`. Duktape is opt-in: `X3D_CPP_BUILD_SCRIPT` is renamed
  `X3D_CPP_BUILD_DUKTAPE` (OFF), `x3d_cpp::ecmascript` is `x3d_cpp::duktape`,
  the C ABI engine value `ECMASCRIPT` is `DUKTAPE`, and `x3d_script_engine()`
  returns `"duktape"` for it.
- QuickJS writes a component or element of a peer node's field value
  (`node.translation.x = 5`) through to the node, as Duktape does.

- **Breaking C ABI change.** Reverse-Z added `x3d_camera_data.far_limited`,
  increasing the sizes of `x3d_camera_data` and `x3d_layer_data` and moving
  `x3d_rendered_texture_data.write`. Rebuild clients and regenerate bindings
  for ABI 6 (`libx3d_c.so.6`, ELF symbol version `X3D_C_6`).

- **LayerSet compatibility.** Closed `LAY-ORDINAL-BASE` as an intentional
  deviation. Layer 0 holds content outside the LayerSet, and the first
  explicit layer is 1. Layering and Layout fixtures enforce that convention.

- **Generated conformance view is no longer committed.** `model.json`, the
  node reference under `docs/wiki/reference/nodes/` and
  `docs/wiki/reference/errata.md` are git-ignored; an mkdocs hook
  (`scripts/mkdocs_hooks.py`) renders them before every wiki build, and
  `conformance_view.py check` now validates findings and renders in memory
  instead of diffing a committed copy. `scene_suite.py` reads node names from
  the generated headers. `tests/spec_models/__init__.py` finds model modules by itself, and
  `CHANGELOG.md` uses git's union merge driver, so parallel branches stop
  conflicting on these files.

- **Spec models check the optional events a node sends.** A prediction of
  presence `may` (an event or none) was left open even when the event came,
  and an event with another value was reported only as an event with no
  cause. A sent event is now checked under its rule, a wrong value differs
  as "expected X or no event", the self-check falsifies `may` values, and a
  rule that only allows events no case sent is reported as unable to fail.
- **Rotated drag sensors report in their own frame, and a disk drag starts at
  the press point (§20.4.1, §20.4.2).** A PlaneSensor or CylinderSensor with
  an `axisRotation` now sends `trackPoint_changed`, `translation_changed`,
  `rotation_changed` and `offset` in the sensor's own coordinate system, so
  they route straight into a Transform beside it; `axisRotation` turns only
  the tracking surface and the clamp (finding CS-AXIS-FRAME). CylinderSensor
  disk mode tracks the plane through the press point instead of the Y=0
  plane, where a small move near a knob's centre could turn it by tens of
  degrees (CS-DISK-PLANE, reversing DS-1). `planeDrag` and `cylinderDrag`
  take the parent frame and the `axisRotation` separately.
- **TextureTransform follows the matrix of §18.4.10 as written.**
  `Tc' = −C × S × R × C × T × Tc` leaves the point `−center` in place under
  rotation and scale; the SDK had pivoted about `+center`. TextureTransform3D
  already followed its matrix, so the two nodes now agree. A scene that sets
  `center` to turn a texture about that point of the image needs the negated
  point (finding `TEX-TRANSFORM-CENTRE`).
- **Disabling an active environmental sensor sends exitTime.** A
  ProximitySensor, VisibilitySensor or TransformSensor that receives
  `enabled` FALSE while active now sends `exitTime` with its `isActive` FALSE,
  as removing it from the scene already did (§22.4.1: exitTime is generated
  whenever isActive FALSE is).
- **CollisionSpace.useGeometry is honoured.** A CollidableShape under a
  CollisionSpace in a RigidBodyCollection's `collider` now collides by the box
  bounding its geometry unless the space sets `useGeometry TRUE` (the §37.4.6
  default is FALSE). Shapes outside any space keep their geometry.
  `buildBodyShape` takes the bounds-only set as an optional argument.
- `x3d_session_bind_viewpoint` returns `X3D_ERR_ARGUMENT` for a viewpoint
  whose ViewpointGroup the viewer is outside of; `set_bind` events still
  bind it.
- C session calls that only read take `const x3d_session *`:
  `x3d_session_find_def`, `node_type`, `field_count`, `field_desc`,
  `find_field`, `viewpoint_count`, `viewpoint`, `pointer_target` and
  `rendered_texture`.
- **Unbound viewer at (0 0 10) (ADR-0106).** With no bound Viewpoint the
  camera starts at the Viewpoint default position looking down −Z
  (`X3DExecutionContext::defaultViewerPose()`, `viewerBasePose()`), and head
  tracking composes after it. A `SpatialSound` without a `ListenerPointSource`
  listens from the current view, as `Sound` does.
- **`collectRangeWarnings` moved into `x3d::runtime`.** It was declared in the
  global namespace; `x3d::authoring` and `x3d::sdk` re-export it. Code that
  called it unqualified adds `x3d::runtime::` or a using-declaration.
- **`ReaderWarning::Kind` gains `UnknownField` and `Syntax`, and
  `DiagnosticCategory` gains `UnknownField` (`field`) and `Syntax`
  (`syntax`).** Existing values keep their meaning; the C ABI reports both as
  `X3D_DIAGNOSTIC_READER`.
- **`sdk::findField` is exported**, so a host can read any field by name with
  `sdk::readFieldValue(node, *sdk::findField(node, name))`.

- **`ScriptSystem::setResolverWithBase(resolver, baseUrl)` drops its scene
  argument.** Pass the scene with `ScriptSystem::setScene`, which also gives
  Scripts `Browser.currentScene`.
- **Packed geometry is shared across placements.** `Geometry::packed` is now a
  `PackedMeshRef` (`shared_ptr<const PackedMesh>`, non-null on packed items),
  so USE'd external geometry holds one payload like `RenderItem::mesh`. Read
  it as `item.geometry_ext.packed->…`.
- **Extrusion `ccw=FALSE` reverses the normals, not the winding.** It now
  matches the composed sets and ElevationGrid: vertex order is kept,
  `MeshData::ccw` says which winding is front, and generated normals point out
  of the front face. Before, the winding swap and `MeshData::ccw` cancelled
  out and the normals disagreed with the triangles.
- **C ABI exports and SOVERSION (ABI change).** `libx3d_c` exports only the
  functions `x3d_c.h` declares, from an explicit list in
  `adapters/c_api/x3d_c.map` (the macOS export list is derived from it). The
  internal Duktape hooks `x3d_duktape_date_now_ms` and
  `x3d_duk_exec_timeout_check` are no longer exported. The shared library's
  `SOVERSION` and ELF symbol version now follow `X3D_C_API_VERSION`:
  `libx3d_c.so.2` with version node `X3D_C_2` (was `libx3d_c.so.1`, `X3D_C_1`).
  Hosts linked against the old soname must relink.
- **Exclusive UOM bounds are enforced (generated bindings).** The 55
  `minExclusive`/`maxExclusive` bounds (e.g. `Sphere.radius > 0`,
  `Viewpoint.fieldOfView` in (0, 3.1416), `X3DVolumeDataNode.dimensions > 0`)
  now produce range diagnostics, and the typed public setters of those
  `inputOutput` fields throw `std::out_of_range`; reflection writes keep the
  authored value through `set<Name>Unchecked()`. Range diagnostics carry the
  node's DEF name.
- **`JustifyChoices` holds tokens.** The combined members (`MIDDLE_BEGIN`,
  `BEGIN_BEGIN`, ...) are gone; a justify value is a vector of `BEGIN`,
  `FIRST`, `MIDDLE` and `END`, so it round-trips through `getEnumString`.
  `from_string("H-Anim")` gives `ComponentNameChoices::H_ANIM`.
- **x3d CLI.** `extract --glb` embeds only texture files inside the input
  file's directory (ADR-0038) and at most 256 MiB; `extract` STL skips line
  and point meshes, drops a triangle with a bad index whole, and transforms
  normals by the inverse transpose. `sim` rejects non-finite `--fps` and
  `--duration` and runs at most 1,000,000 ticks. `validate --json` escapes
  control characters.
- **Per-event field lookups no longer copy the field table.** Dirty
  classification, `postEvent` type checks, `postOutputEvent`, ROUTE delivery
  and Script SAI field access used `effectiveFields()`, which copies the
  node's whole generated `FieldTable` on every call. They now use the new
  `findEffectiveField()`, which copies only the matching entry. A Release
  tick of 200 TimeSensor, interpolator and Transform chains drops from about
  1.4 ms to 1.05 ms.

- **X3DRC documentation.** X3DRC now has a tutorial (watch and change a running
  scene), how-to guides for serving a scene, writing a policy, the Python
  client, MCP agents, the browser console and embedding the server, reference
  pages for `x3drc-serve` and the Python client and MCP adapter, and an
  explanation page (Why X3DRC). `how-to/control-a-scene-with-x3drc.md` is split
  into those pages.
- **LayerSet ordinals follow §35.4.2.** Ordinal 1 is now the first
  `LayerSet.layers` entry and 0 the content outside the LayerSet, which renders
  only when `order` lists 0 (the default `order` `[0]` shows only that content).
  Ordinal 0 used to mean the first layer, and content outside the LayerSet
  always rendered. A repeated ordinal no longer emits its placements twice.
- **Layout enums hold tokens.** `LayoutAlignChoices`, `LayoutUnitsChoices` and
  `LayoutScaleModeChoices` now list tokens (`LEFT`, `TOP`) instead of tuples
  (`LEFT_TOP`), so authored `align`, `offsetUnits`, `sizeUnits` and `scaleMode`
  values are no longer dropped on parse.
- **Layered scenes answer for the active layer.** `boundViewpoint()`,
  `viewMatrix()`, `SceneExtractor::camera()`, `background()` and `fog()` now
  answer for `LayerSet.activeLayer` instead of the first node in the scene, and
  picks no longer hit layers absent from `LayerSet.order` or with `visible`
  FALSE. Scenes without a LayerSet are unchanged.

- **Large scenes stay cheap while idle and under a pointer.** The extractor
  reads the eye and up vectors once per pass, re-collects and re-tags lights
  only when the published light list changed or a light was written, and
  treats head motion as a light change only for lights under a Billboard. The
  context memoizes the bound viewpoint's ancestor frame. The pick index refits
  world matrices along its cached paths when a transform animates (it re-walks
  only on a hierarchy change), caches tessellated pick meshes until a geometry
  write, and tests candidates nearest first. New calls:
  `X3DExecutionContext::addNodeFieldWriteListener()`,
  `TransformSystem::structureRevision()` and `cachedLocal()`,
  `PickSystem::invalidateMeshes()`.

- **Remaining hand-rolled test mains are doctest.** The script backend shared
  cases (one `SUBCASE` each), the codec round-trip and PROTO expansion audits,
  the CAVE extension cases (one ctest per `--test-suite`) and the SAI provider
  evidence tests now run under the shared doctest main, so a failing assertion
  names its case and file:line. Opaque case names (`mesh builder t3`,
  `fontmetrics_backend_a_stbtt`, …) are now descriptive.

- **One documentation tree.** All prose docs now live under `docs/wiki/`,
  organised by Diataxis: `tutorials/`, `how-to/`, `reference/` (subsystem
  pages in `reference/subsystems/`, example pages in `reference/examples/`)
  and `explanation/` (ADRs in `explanation/decisions/`), with the SAI SDK as
  the same four directories under `sai/`. `docs/sdk/`, `docs/wiki/guides/`,
  `docs/wiki/subsystems/` and `docs/wiki/decisions/` moved into it, the
  README, CONTRIBUTING and example READMEs became pointers, and two runtime
  tutorials and nine how-to guides were added. Paths cited in code comments
  were updated; the rules are in `docs/wiki/reference/doc-conventions.md`.
- **SAI documentation reorganised.** The SAI SDK and native provider docs are
  now one tree, `docs/wiki/sai/`, split into tutorials, how-to guides,
  reference and explanation. The topic pages under `sai/docs/` and the two
  wiki subsystem pages moved there; `sai/docs/` keeps only the service
  register, and the SAI READMEs are short pointers into the tree.

- **OpenGL PoC MultiTexture limits lifted (REQ-MULTITEXTURE-2).** The unlit,
  Phong and PBR programs combine eight stages (was four) over eight UV sets
  (was four), and each stage and material texture slot samples its own UV set
  or `TextureCoordinateGenerator` (`shaders/texgen.glsl` mappings) instead of
  the material's first generator. Contexts with fewer than 20 fragment texture
  units keep four stages. `multitexture_gl_test.py` gains the three cases.

- **Every generated getter returns `const T&` to its member** (previously only
  `MFNode` getters did). Reading an MF field, a string or an `SFNode` no longer
  copies it or bumps a refcount. `auto x = node.getX();` still copies. A
  reference bound with `const auto& x = node.getX();` now aliases the member:
  it sees later writes and must not outlive the node. Callers that mutated the
  returned temporary (a silent no-op before) now fail to compile; take an
  explicit copy if you need one. `decltype(node.getX())` is now a reference
  type. ADR-0049.

- The binding generator now **fails closed when the UOM contains a field type
  it doesn't support**, listing the affected fields instead of silently
  shrinking the generated API; `--allow-unsupported-fields` is the explicit
  opt-out.
- **`x3d::sdk::RuntimeSession`** — the recommended entry point. Owns the
  document, context, and extractor, and does the wiring you can silently forget:
  `buildSceneGraph` (skip it and no Viewpoint binds, so the camera is identity),
  `buildFrom` (skip it and authored ROUTEs never fire), and
  `attachStandardRuntime` (skip it and the ROUTEs resolve but nothing drives
  them, so the scene renders one static frame forever). `SessionOptions` names
  what it turns on. The low-level path stays public and reachable via
  `context()` / `extractor()` / `scene()`.
- `X3DExecutionContext::tickGeneration()` — a monotonic count of completed
  advances, independent of the simulation clock.
- A supported-platform table in the README, and the two X3D version axes stated
  where a reader meets them rather than only in `CONTRIBUTING.md`.
- `CONTRIBUTING.md`, `CHANGELOG.md`, and a PR template.
- A plain `cmake` build-and-install path in the README.
- Contract tests for the package version file, dev-tooling isolation, and the
  installed imported-target set.

### Fixed

- Moving a light no longer walks the whole scene, twice, to collect the lights.
- Lights, LocalFog and picking work in a GeoLOD's URL tiles, and the authored
  `rootNode` those tiles replace can no longer be picked or collided with.
- Picks, collision and view sensors no longer find a node a second time at the
  frame of a sensor or HAnimHumanoid list that names it, and pointer picks no
  longer hit `Collision.proxy`. Every scene walk now reads one table of
  [scene edges](docs/wiki/reference/subsystems/scene-graph.md#scene-edges).
- A view sensor no longer rebuilds its whole-scene reachability index on ticks
  where only an LOD level or Switch choice changed.
- A pick no longer re-tessellates meshes because an unrelated object moved, and
  refits only the placements under moved transforms or with changed bounds. A
  `GeoOrigin` write and `markBoundsChanged` now drop the cached pick meshes.
- A `forceTransitions` LOD steps through a cached set of paths instead of
  walking the whole scene each tick and per view.
- With `farDistance` or `visibilityLimit`, a head-motion delta retests only
  the placements near enough to the limit to cross it.
- One Switch in a scene no longer turns off the cached LOD frames in `delta()`,
  and LOD level selection reuses unchanged inverse matrices.
- `visiblePlacements` bounds an animated skin from per-joint boxes instead of
  skinning it on the CPU.
- Equal geometry in distinct nodes (PROTO instances, Inline copies) shares one
  mesh. 400 instances of a 10,000-vertex IndexedFaceSet went from 1449 MB peak
  and a 1.9 s first snapshot to 144 MB and 0.1 s.
- PROTO expansion has a cumulative budget for the field data it copies,
  `ParseLimits::maxClonedFieldBytes` (512 MiB by default).
- A PROTO instance with an interface field, or with fields connected by IS in a
  scene without UNIT statements, no longer sends session creation down the
  general multi-pass path: 160,000 instances create in 5.5 s instead of 15.7 s.
- Loading a document below X3D 4.1 walks its nodes for version defaults only
  when it holds a TextureProjector.
- Nodes of one document share one base URL string, and `parseFile` no longer
  holds a second copy of the file while parsing it. C++ hosts:
  `Scene::nodeBaseUrls` maps to `SharedUrl`, which converts to
  `const std::string &`.

- `x3d extract` exits 1 for an output name other than `.stl` or `.glb` unless
  `-f` is given, instead of writing STL into it; it names an Inline that did not
  load, and its help and skip notes describe what STL leaves out.
- A Script whose url entries all fail to load says so once in its log.
- The installed CMake package has a version file, so
  `find_package(x3d_cpp 0.1 CONFIG)` works.
- `x3d import` of an OBJ, FBX, Collada, PLY, STL, 3DS or USD file without that
  backend names the CMake option that adds it.
- The Python binding's library load error names `X3D_C_LIBRARY`.
- The browser WebGPU viewer uploads one texture for all items that draw the
  same image, and a material change or full sync no longer uploads it again.
- In the same viewer a Background panorama from URLs draws while a Fog or
  Background animates; it used to be replaced by white before every frame.
- In the same viewer a static EnvironmentLight is prepared once, not every
  frame.
- In the same viewer an item entering or leaving the view no longer uploads the
  uniforms of the items drawn after it.
- In the same viewer a light change no longer re-reads every item's mesh,
  material and textures, a moved volume or clipped item re-reads only its
  placement, and volume voxels upload again only when they change.
- A light or LocalFog loaded through an Inline under a Switch or LOD is added
  to and removed from the render feed's deltas when the selection changes.
  Only full snapshots showed it before.
- LoadSensor no longer reports a texture as loaded when its bytes do not
  decode: in a session with a texture resolver or C `texture_decoder`, a
  texture child loads when its image decodes (§9.4.3).
- **Spec sample probe gaps.** Events a Script's `initialize()` sends are stamped
  before a first tick at the load time. ECMAScript Scripts get `X3DException` and
  the ISO/IEC 19777-1 exception objects, which Browser, scene and node-field
  errors are thrown as. `alphaMode` AUTO blends a surface whose colour texture
  has an alpha channel or whose vertex colours are RGBA, in the CPU reference
  renderer, the PoC renderer and glTF export, and the stb seam reports each
  image's channel count. The CPU reference renderer draws LineProperties
  linetypes 1 to 5.
- **Node lifetime across system detach.** The execution context owns each
  scene node until its systems detach it, so a node dropped by a direct
  generated setter, or a `Scene` destroyed before its context, no longer
  leaves systems holding freed node pointers.
- **Sound graph meter events.** Channel counts and destination activity are
  delivered in graph enrollment order.
- **ECMAScript direct field writes.** Duktape forwards vector component
  assignments and MF field index assignments on another node. Multiple
  writes in one callback merge and emit the complete field on return.
- **Volume rendering.** A disabled top-level VolumeData style now suppresses
  drawing. One- and two-component vector textures use implicit gradients.

- **PhysicalMaterial light and occlusion (§12.4.6, §17.2.2.6).** The CPU and
  GL reference renderers apply the metal fraction once to diffuse reflection
  and apply occlusion to the sum of light contributions before adding emission.
- **NurbsSwungSurface axes and swept/swing normals.** Keep the swung
  trajectory and radial bounds in XZ and use Y for the profile height.
  Reverse swept and swung surface normals when `ccw` is false.

- **Shared MultiTexture coordinates (§18.4.5).** Each stage now applies its own
  transform when several stages share one texture coordinate set.
- **Damper steps and end test (§39.3.2).** A damper stepped in the first
  system pass of a tick and ran again in every later pass, testing the end on
  the output it had just stepped, so a transition ended a frame early; a
  `set_value` that came by a ROUTE after the step left ROUTEs with the step
  instead of the value; and the step depended on whether an input came in the
  host's batch or by a ROUTE. Dampers now step once per timestamp in the new
  `System::endTick`, after the timestamp's inputs.
- **Chaser inputs in the frame a transition ends (§39.3.1).** A Chaser
  computed its output before inputs that came by a ROUTE, so a
  `set_destination` in the frame its transition finished sent `isActive`
  FALSE and TRUE, and a `set_value` there left ROUTEs with the destination.
  An event's time was the previous frame's when it came in the host's batch.
  Chasers now compute their output once per timestamp in `System::endTick`,
  and every event of a timestamp takes its time.
- **TimeSensor paused at its start (§8.2.4.4).** A sensor paused in the tick
  it activated sent `fraction_changed` 1 on resume; it now sends 0.
- **Physics takes the same number of steps per tick whatever the clock's
  origin.** The carried time was compared with `fixedStep` exactly, so a tick
  a whole number of steps long could measure a few units in the last place
  short: near t = 4096 a 0.1 s tick took 5 steps and then 7. A step is now
  due within the rounding of the clock.
- **Several Text nodes send `origin`, `lineBounds` and `textBounds` in scene
  order.** The order followed the nodes' addresses, so it changed with DEF
  names, attribute order and encoding.
- **A fixed RigidBody ignores velocity writes (§37.4.10).** After a pose
  write, a `linearVelocity` or `angularVelocity` sent to a fixed body moved
  it. The write no longer reaches the engine; the next step reports the body
  at rest.
- **Fast bodies keep their speed (§37.4.10).** Jolt's default limits held a
  body to 500 m/s and 47 rad/s. The limits are now 1e5 m/s and 1e4 rad/s,
  only to keep a hostile scene's speeds finite.

- **ProximitySensor entry and pose (§22.4.1).** Enabling a sensor after the
  viewer walked into its box while it was disabled sent an `enterTime` from
  before the enable; it is now the enable time. Entering again sent only the
  pose outputs that differed from those sent before the viewer left, and
  enabling or moving the box back around a still viewer sent no pose; every
  entry now sends `position_changed` and `orientation_changed`. A head turn
  sent a `position_changed` that differed only by rounding: the viewer
  position now comes from the camera pose (`cameraPose`) instead of the
  inverse of the view matrix.
- **TransformSensor region and pose (§22.4.2).** A sensor under a rotated
  Transform tested its target against the world-aligned bounds of its box, so
  a target outside the box near a corner was active; the target's bounds are
  now tested against the box in the sensor's coordinate system.
  `position_changed` was measured from `center`; it is now in the sensor's
  coordinate system, as ProximitySensor's is. The exit now sends the pose
  outputs that changed, and every entry sends both.
- **UniversalJoint and DoubleAxisHingeJoint keep their axes perpendicular
  (§37.4.8, §37.4.14).** On Jolt, axis1 and axis2 drifted apart once the
  bodies turned about both (a UniversalJoint always, a DoubleAxisHingeJoint
  under the default constantForceMix or with body1 the world), and the
  DoubleAxisHinge motor1 lost its grip as body2 spun. body1Axis and body2Axis
  are now given in each body's frame when the joint was built (§37.2.5.1), as
  the anchor points are.
- **Viewer-dependent nodes see a navigation move in its own tick (§22.4.1,
  §23.4.3).** SDK navigation ran after LOD, Billboard and the environmental
  sensors, so a ProximitySensor reported a move a tick late, and lost a move
  that followed another. Navigation now runs ahead of them.
- **FLY rises along the viewpoint's +Y (§23.3.1).** Up travel followed the
  view's up vector, so a pitched view rose at a slant.
- **A Collision reports an avatar already colliding when the scene is read
  (§23.4.2).** Collision was only found along a move, so an avatar within
  `avatarSize[0]` of a Collision's geometry at load, or geometry moved into a
  still avatar, sent no `collideTime`. FLY and WALK now probe around the eye
  on the first tick and whenever placements or the scene structure change.
- **Viewer-dependent nodes see a viewpoint bind in its own tick (§23.3.1,
  §23.4.4).** The bind rules ran after LOD, Billboard and the environmental
  sensors, so in the bind tick they saw the new viewpoint's authored pose: a
  `jump` FALSE bind flashed there for one tick, and a LINEAR transition started
  a tick late. The rules now also run ahead of those nodes.
- **IMPORT and EXPORT inside a node (§9.2.5, §9.2.6).** Both statements may
  stand wherever a ROUTE may, but among a node's XML children or in a
  ClassicVRML node body they were not read, so ROUTEs through the imported
  name never connected.
- **An Inline reloads for a url event with the loaded value (§9.4.2).** Such
  an event did nothing; the content is now read again.
- **A USEd Inline loads once (§9.4.2, §9.4.3).** An Inline in several places,
  such as the scene and a LoadSensor's `children`, was loaded once per place.
  A reload replaced only one copy, so only one LoadSensor watching it reported
  the new load. Every place now holds the same content.
- **LoadSensor reopens only for a load (§9.4.3).** A url set on an Inline whose
  `load` is FALSE, or the Inline unloading, made its LoadSensors report again.
- **Events initialize() sends come before the first tick (§29.2.3).** They
  were delivered in the first tick's cascade, so an event of that tick to a
  field `initialize()` had also written was dropped as a second event in one
  timestamp. They are now delivered as the session starts, in a cascade of
  their own.
- **Run-time RigidBody, collection and collider field changes reach the
  engine (§37.4.10, §37.4.11).** These fields were read once when the
  collection was built: a body made fixed kept falling, a disabled body kept
  moving, mass, inertia, centre of mass, massDensityModel and geometry changes
  were ignored, and a new gravity, solver setting or contact response never
  reached Jolt. Each now applies from the next step. A body authored disabled
  waits outside the simulation instead of being left out, so a joint on it no
  longer pins its other body to the world.
- **A disabled pointing sensor sends nothing (§20.4.4).** A sensor disabled
  while the pointer was over it sent `isOver` FALSE at the next pointer move
  or button change, while disabled. It now sends `isOver` FALSE in the tick
  it is disabled, as an active one already did, and then nothing until it is
  enabled.
- **NurbsOrientationInterpolator sends the curve's own tangent (§27.4.5).**
  The tangent was a difference quotient over 1/1000 of the knot domain, one
  sided at the domain's ends, and was off by up to 1.5 degrees at the ends
  and at knots where the curvature jumps. It is now the analytic derivative of
  the rational curve.
- **NurbsSurfaceInterpolator sends the point where the normal is undefined
  (§27.4.9).** Where a row or column of the control net collapses to one
  point, dS/du x dS/dv vanishes and neither output was sent. `position_changed`
  is now sent and only `normal_changed` is withheld.
- **Light attenuation distance is measured in the light's coordinate system
  (§17.2.2.3).** `LightDesc.attenuation` held the authored coefficients beside
  a world-space radius, so a PointLight or SpotLight under a scaled Transform
  was attenuated by the world distance. The coefficients are now resolved to
  world units, (c1, c2 / s, c3 / s²) for an ancestor scale s, in the C++ feed
  and the C ABI (`x3d_light_data.attenuation`); a host keeps evaluating them on
  world distances.
- **The CPU rasterizer applies light scope (§17.2.1.2).** It shaded every item
  with every light; a light with `global` FALSE now lights only the
  descendants of its parent group, in surface and volume rendering.
- **The CPU rasterizer's specular term follows §17.2.2.5.** The term is no
  longer multiplied by a step on N·L, and `shininess` 0 is the power 0.
- **The GL example renderer follows the lighting clause where the pixel models
  check it.** It lit every draw with every light; each draw now masks the
  lights out of its scope (§17.2.1.2), in the surface, volume and author
  shader paths. A light's ambient term was multiplied by its intensity
  (§17.2.2.5). With `solid` FALSE and `ccw` FALSE a face was lit from the
  wrong side, and an unlit face with `solid` TRUE was drawn from behind
  (§11.2.3, §12.2.3). The Phong specular term is evaluated as written.
- **Triangle and quad sets ignore colorPerVertex (§11.4.7 to §11.4.15,
  §32.4.5, §32.4.6).** With `colorPerVertex` FALSE they coloured per triangle,
  fan, strip or quad. Each vertex now takes its own colour, as the node
  clauses say.
- **IndexedFaceSet counts each face once when it smooths normals (§11.2.3).**
  A smoothed normal summed one face normal per triangle at the vertex, so a
  polygon fanned from its first corner weighed n-2 times there. Each face now
  counts once, and a cube at creaseAngle π gets its diagonals.
- **IndexedFaceSet and the elevation grids keep one generated normal per face
  when normalPerVertex is FALSE (§11.3.2, §13.3.4).** `creaseAngle` smoothed
  them anyway.
- **Extrusion places and shades its cross-sections as §13.3.5 says.** An
  orientation value rotates the cross-section within its SCP, so (0 1 0)
  twists about a bent spine; a wholly collinear spine takes the rotation of +Y
  onto its first segment (ADR-0031 revised: a spine along Z had its
  cross-section turned 90 degrees); coincident spine points share one SCP; a
  concave side quad is split inside itself. With `creaseAngle`, caps keep
  their own normal, a closed crossSection's seam is smooth, each quad counts
  once and collinear slivers add nothing.
- **Cylinder and Cone cap textures are upright (§13.3.2, §13.3.3).** The top
  cap put the top of the image at its +Z rim and the bottoms at their -Z rim;
  each is now upright when the cylinder is tilted as the clauses describe.
- **QuadSet and IndexedQuadSet triangles and normals (§32.4.5, §32.4.6).** A
  concave quad is split along the diagonal inside it. An IndexedQuadSet
  quad weighs once in a vertex's averaged normal instead of once per
  triangle, and QuadSet keeps its generated normals per face.
- **Geometry2D faces and full turns (§14.2.1, §14.3.2).** A TriangleSet2D
  triangle listed clockwise faced -Z while its normal said +Z; it is now
  wound to face +Z. ArcClose2D and Arc2D angles 2π or more apart drew a
  wedge or a sliver instead of the whole circle. ArcClose2D texture
  coordinates span the exact shape's box instead of the chords'.
- **Concave polygons with a corner on a diagonal triangulate inside (§13.3.6).**
  Ear clipping could take an ear that covered a reflex corner lying on its
  edge, leaving a triangle facing away; containment is now tested in double
  with a small tolerance.
- **An ElevationGrid one vertex deep draws nothing (§13.3.4).** A dimension of
  1 was replaced by one inferred from the height count; only a dimension left
  at 0 is inferred now.
- **TriangleFanSet and TriangleStripSet smooth their generated normals
  (§11.4.13, §11.4.15).** With `normalPerVertex` TRUE and no Normal node they
  sent flat normals. Each vertex now takes the average of the triangles in its
  fan or strip that share it.
- **A viewpoint's NavigationInfo follows every bind of the viewpoint
  (§23.3.1).** The read bound the first viewpoint but left its
  `navigationInfo` to the first tick, after that tick's events, so a
  `set_bind` to another NavigationInfo in the first timestamp was undone. A
  viewpoint bound and unbound within one timestamp passed neither event to
  its NavigationInfo, and viewpoints outside the navigation layer passed
  none. The read now binds the first viewpoint's NavigationInfo, and every
  viewpoint transition, in any layer, sends `set_bind` to it in the same
  timestamp.
- **Appearance.texture is used whenever the material's mixed texture is NULL
  (§12.2.5).** A Material with an emissive, specular, normal or other texture
  but no `diffuseTexture` lost the shape's `Appearance.texture`; the same held
  for `PhysicalMaterial.baseTexture` and `UnlitMaterial.emissiveTexture`.
- **alphaMode OPAQUE and MASK are honoured with transparency (§12.4.2).** AUTO
  was reported as OPAQUE and the example renderers and the glTF writer blended
  whenever `transparency` was above 0, so an OPAQUE or MASK surface with
  transparency was blended. A back material now carries the Appearance's
  `alphaMode` and `alphaCutoff`, and both renderers' unlit shaders apply the
  MASK discard.
- **A Color node keeps the material's alpha and a ColorRGBA node replaces it
  (§17.2.2.3).** The CPU rasterizer's Phong shader ignored ColorRGBA alpha,
  its unlit shader and the GL renderer lost `transparency` under a Color node,
  and the glTF writer multiplied a ColorRGBA alpha by `1 - transparency`.
- **The CPU rasterizer applies Material.occlusionTexture (§17.2.2.3).** The
  summed light contributions are scaled towards the texture's red by
  `occlusionStrength`; the emissive term is not.
- **CLAMP with NEAREST_PIXEL shows the last pixel at coordinates of 1 and
  above (§18.2.3, §18.4.9).** The CPU rasterizer showed the border colour.
- **The GL example renderer applies TextureProperties to 2D textures and a
  Material's ambient, shininess and occlusion textures (§17.2.2.3, §18.4.9).**
  Every 2D texture was filtered linearly and wrapped by REPEAT or its edge
  pixel, and the three Material textures were not sampled.
- **A time-dependent node whose run ended before the scene was read sends no
  events (§8.2.4.3).** A non-looping TimeSensor whose one cycle was already
  over at the first tick still sent `isActive` TRUE and FALSE, `cycleTime`,
  `time` and `fraction_changed` 1, so under a wall-clock time base every
  default TimeSensor fired at load and snapped its routed animation to the
  end. Such a node now stays silent, as does one added later or enabled at
  run time. AudioClip, MovieTexture and BufferAudioSource follow the same rule
  when their duration is known by then. Enabling a node decides its activity
  from the fields as they are then.
- **TimeSensor final values (§8.4.1).** A sensor disabled or stopped in a
  later cycle after `set_loop` FALSE sends the cycle fraction, not 1. When a
  non-looping cycle end and a later `stopTime` both pass between two ticks,
  the final `time` and `elapsedTime` are those of the cycle end.
- **Sequencer fraction past a repeated last key (§30.2.4).** BooleanSequencer
  and IntegerSequencer select the last key value for a fraction past the last
  key, repeated or not; a fraction equal to a repeated key still selects the
  first value given for it.

- **constantForceMix softens Jolt's contacts and joints (§37.4.11, §37.4.4).**
  `RigidBodyCollection.constantForceMix` and `errorCorrection` act as ODE's
  constraint force mixing and error reduction on engine contacts and on every
  joint, so a load makes them give by h CFM F / ERP; the collider's
  `softnessConstantForceMix` / `softnessErrorCorrection` replace them for
  contacts when `appliedParameters` selects `CONSTANT_FORCE` /
  `ERROR_REDUCTION`, and `maxCorrectionSpeed` caps a soft contact's correction
  speed. Hinge and slider stops are ODE's limit rows softened by the
  collection's constantForceMix. Jolt gains a normal spring on contacts
  (`runtime/physics/jolt/jolt-soft-contacts.patch`, applied to the fetched
  v5.5.0 source), and every joint is a six-DOF constraint. A run-time write
  applies from the next step. `PhysicsBackend` gains `setContactSoftness` and
  `ConstraintDesc` carries `constantForceMix` and `errorCorrection`.
- **A sleeping RigidBody stays asleep (§37.4.10).** The step's own position,
  orientation and velocity reports no longer count as author writes while the
  other half of the pair is still in flight, so they no longer wake the body.
- **Profile and component levels follow the standard's tables.** Every profile
  table (`x3d validate`, `Browser.getProfile`, `supportedComponents`, the X3DRC
  `profiles` reply) is now the annex table of ISO/IEC 19775-1: Full was the
  highest UOM node level per component (Shape 5; HAnim, Lighting,
  ParticleSystems, Sound, Time and VolumeRendering one level low), and Core,
  CADInterchange and MedicalInterchange were inferred from UOM prose
  (CADInterchange Rendering 4 and Navigation 3, MedicalInterchange
  VolumeRendering 4 were missed). `Browser.getComponent('Sound', 3)` no longer
  throws. Nodes an annex node table requires above its profile's component
  level (MultiTexture, FillProperties, PointProperties, StringSensor,
  VisibilitySensor, MovieTexture) fit that profile. Eleven node levels the UOM
  states differently from the support-level tables (AcousticProperties,
  PointProperties, TwoSidedMaterial, EnvironmentLight, MultiTexture,
  MovieTexture, HAnimMotion, HAnimPose, ParticleSystem, ComposedVolumeStyle,
  TextureProjector) are corrected by the `COMPONENT_LEVELS` overlay, so
  `componentLevel()` changes for those nodes.
- **Rigid-body `enabled` fields take effect.** A RigidBodyCollection's
  `enabled` was read once at load, so setting it FALSE did not stop the model
  and a collection authored disabled never ran; it now decides each frame
  (§37.4.11), and a restarted collection resumes from its bodies' current
  fields. A disabled collider CollisionCollection or CollisionSpace now takes
  its collidables out of collision detection instead of only silencing
  CollisionSensors (§37.4.4, §37.3.2), and a run-time change to a collidable's
  `enabled` now applies. `PhysicsBackend::setBodyShape` makes a body that no
  longer collides a ghost, and back.
- **AudioClip honours `load` FALSE.** It read its url regardless; it now waits
  until `load` is TRUE, as BufferAudioSource and MovieTexture do (§9.3.2).
- **A click shorter than a frame is no longer lost.** The pointer button was a
  level read once per tick, so a press and release between two ticks never
  reached TouchSensors, drag sensors, Anchors or LOOKAT, and a drag started and
  ended within one frame did nothing. Every button change is now queued with
  the pointer of its moment (`PointerState::edges`) and each tick takes one, so
  `isActive` TRUE and FALSE land in consecutive ticks (§4.4.8.3 allows one event
  per field per timestamp). The C ABI's `x3d_session_set_pointer` applies
  `present` before `button`, so the queued press carries it.
- **Pointing sensors send hit and drag outputs only for movement.** A press or
  release where the pointer stood still re-sent `hitPoint_changed`,
  `hitNormal_changed`, `hitTexCoord_changed`, `trackPoint_changed` and the drag
  value (§20.4: they follow each movement of the bearing).
- **A child node in a field that cannot hold it no longer fails the load.**
  JSON `"-addChildren"`, ClassicVRML `addChildren [ ... ]`, and a JSON child
  whose fallback field was input-only (`"-coord"` under NurbsTrimmedSurface)
  threw `std::bad_function_call` and the whole document failed to load. The
  child is now dropped with an `UnknownField` reader warning, as XML already
  did (XML printed to stderr instead). A child whose containerField or JSON key
  names no field of its parent is still placed in `children` or the first
  storage node field, and now with a preserved `UnknownField` warning, so
  `x3d validate` reports content that other browsers drop (a Coordinate
  without `containerField="controlPoint"` under a NURBS node). All three
  readers share `build::childField`. Thirty-seven scene-suite elements gain
  the containerField they relied on the fallback for.
- **Deep node chains no longer overflow the stack on teardown.** A Script can
  nest nodes far deeper than any parser allows; destroying the session, or
  removing such a subtree, recursed once per level through the node
  destructors and crashed near 20,000 levels. Generated node destructors now
  hand their SFNode/MFNode children to `x3d::core::releaseNodeRefs`, which
  destroys a chain of any depth in a loop.
- **Codec and importer hardening from a fuzzing audit.** The ClassicVRML and
  VRML97 writers throw on a name written bare that is not one identifier token
  (a crafted XML or JSON DEF could add a Script node to converted output); the
  XML reader refuses element and attribute names that are not XML Names and the
  XML writers refuse to write them. The ClassicVRML and JSON readers no longer
  copy an inline Script url into `sourceCode`, which `scriptSource()` prefers:
  the copy kept the old program running after `set_url` and made the XML and
  JSON writers emit the body twice. The glTF importer refuses buffer views
  past their buffer (cgltf read sparse indices out of bounds), accessors not
  aligned to their component size, and accessors without a buffer view that
  claim more elements than the file's buffers back (300 bytes of JSON sized a
  4.8 GB array); joint indices past `int` no longer overflow a cast. The DDS
  decoder refuses a cube map with no faces (a 128-byte header sized 6 GiB) and
  the .vol decoder checks its data type before casting it.
- **JSON documents cost at most about 13 times their size in memory.** The
  JsonLite DOM behind the X3D-JSON reader, glTF extras and X3DRC allocated a
  136-byte node per value, so a 1 MiB X3DRC message of small numbers took
  75 MB while it was parsed. A counting pass now sizes one block for the whole
  tree and each value is a 24-byte view into it (14 MB for the same message).
  API change: `x3d::json::parse` and `parseComplete` return a `Document`;
  `Value::str`, `numberLexeme`, `array` and `object` are accessors returning
  views (`std::string_view`, element and member ranges of `Value`).
- **Wide nodes read in linear time.** Every reader appended each MFNode child
  by copying the parent's whole child list, so one Group with 20,000 children
  took seconds to minutes. The XML, ClassicVRML and JSON readers now collect a
  parent's children while reading its body and write each field once.
- **Text outputs are events.** `TextSystem` (attached by
  `attachStandardRuntime`) sends Text `origin`, `lineBounds` and `textBounds`
  at the timestamp of each redraw, so ROUTEs from them run in the same tick;
  extraction no longer writes them to the node. `extract::setTextOutputs` is
  removed.
- `NurbsSet.bboxDisplay` defaults to TRUE, as the §27.4.8 signature declares;
  the 4.1 UOM's FALSE is recorded in the errata overlay, which can now
  correct a field's default.
- `x3d sim` rejects an `--fps` whose tick times overflow to infinity and
  non-finite `--move` coordinates or durations, so `--json` stays valid JSON;
  `x3d_scene_run` rejects non-finite `fps`, `t0`, action times and numbers.
- `x3d validate`, `extract` and `sim` exit 2 when writing to stdout fails.
- `x3d sim --watch` with a spec that names no traced field is a usage error
  instead of an empty trace.
- `x3d extract`, `canonicalize` and `import` reject a second `-o`.
- `x3d import -o model.wrl` is a usage error instead of writing X3D
  ClassicVRML into a `.wrl` file, and a failed import no longer creates the
  output directory.
- `--help` and `-h` work anywhere among an `x3d` subcommand's arguments.
- Human-readable `x3d validate` and `sim` output print scene control bytes as
  `\xNN` instead of passing terminal escape sequences through.
- `x3d validate --help` lists the `hanim` and `def` categories.
- `x3d_corpus_sweep` and `x3d_corpus_audit` exit 64 on an unknown flag, a
  missing flag value or a second directory instead of ignoring them.
- `x3d_runtime_tick_profile` names a bad `N_TICKS` instead of printing `stoi`.
- The native-host how-to and contract cover `setPointerPresent` and
  `setSurface`; the import snippet includes `<fstream>`; the CMake target
  table lists `ext`, `physics_jolt`, `node_headers` and `authoring_headers`.
- **X3DRC with `--console`.** A WebSocket upgrade without an `Origin` header is
  accepted again, so the Python client and the MCP adapter connect to a server
  that also serves the browser console.
- **X3DRC strings.** A string value with a lone surrogate or bytes that are not
  UTF-8 fails with `invalid_value`, a WebSocket text message that is not UTF-8
  closes with 1007, and every message the server writes is valid UTF-8.
- **X3DRC request ids.** A request whose `id` is not a string, number or null
  is answered with `"id": null`.
- **X3DRC field tables.** `scene.describe` no longer lists the XML encoding
  attributes `DEF`, `USE`, `class`, `id`, `style` and `IS`, and they cannot be
  addressed or written.
- **X3DRC policy checks.** `hosts` match the `Host` header in any letter case.
  The server refuses to start on an expose rule that names an unknown node
  type, a node the scene does not hold, or a field the node does not have;
  `x3drc-serve` reports it instead of aborting.
- **X3DRC Java Scripts.** `scene.read` of a Java Script's outputOnly field
  returns the value the Script last sent.
- **`x3drc-serve --rate`.** The argument must be a number, with nothing after it, from
  0.001 to 1000 ticks per second; `5x` and `1e-12` are refused.
- **x3drc Python client.** A request cut off by a disconnect raises
  `ConnectionClosed`, and `Writer` keeps that batch for the next write.
- **x3drc MCP adapter.** `--serve` passes `--stdio-role` only when `--role` is
  given, so a policy's `stdio` role applies. Tool arguments that do not match
  the tool's input schema are a `-32602` error before any X3DRC request.
- **C ABI render feed.** `x3d_delta_truncated` reports a delta cut short by the
  walk or mesh-vertex budget (a new symbol in ABI 2). A texture's
  `texcoord_set` never exceeds the mesh's `texcoord_set_count` (a MultiTexture
  stage past the last set uses the last one), and `multi_mode` is `""` for a
  texture that is not a MultiTexture stage. The header and reference now say
  that a material's MultiTexture arrives as one texture per stage, which
  interaction calls need `interactive`, and how long field-description names
  last.
- Unknown field names are reported by every reader as `field` diagnostics,
  and ClassicVRML/VRML97 syntax recoveries as `syntax` diagnostics;
  `x3d validate` no longer calls such a file valid, and `x3d convert` refuses
  the discarded content without `--allow-lossy`.
- A ClassicVRML unknown-node warning names the line of the node type, not the
  line of the next token.
- The ClassicVRML and JSON readers copy an inline `ecmascript:` url body into
  `Script.sourceCode` only when it is the first url entry, so an inline
  fallback no longer runs ahead of the preferred external script.
- `inf`, `nan` and out-of-range number tokens read as 0, as the `value`
  warning says; a float-typed value beyond float range is reported and
  rejected by `SceneBuilder::set` and `parseFieldValue`. `writeGlb` never
  writes a node matrix that does not decompose into TRS.
- Malformed UTF-8 in names and strings is written as U+FFFD by the XML,
  canonical XML, X3D-JSON and GLB writers, and reading such input records a
  `value` warning.
- `SceneBuilder::route` and `routeUnchecked` reject an endpoint that is not in
  the builder's document (a detached node, or another builder's).
- One bad IS mapping on an inputOutput PROTO field gives one
  InterfaceMismatch warning, not two.
- Negative zero is written as `-0` and reads back with its sign.
- `parseFieldValue` accepts double-quoted SFEnum/MFEnum tokens
  (`"LEFT" "TOP"`), the XML attribute form the readers accept.

- A host reaches an IS-connected PROTO interface field on the instance's
  primary node: `writeField`, `postEvent`, `fieldType`, `observe` and retained
  ingress write, queue, type and observe its body fields, and the C ABI
  `x3d_session_find_field`, `get_field`, `set_field`, `post_event` and
  `add_field_listener` accept the interface field name.
- `postEvent(node, field, std::any)` returns `TypeMismatch` for a value of the
  wrong type and `UnknownField` for an unknown field, instead of `Ok` followed
  by a `bad_any_cast` out of the next `tick()`.
- TimeSensor `time`, `fraction_changed` and `elapsedTime` (and the other
  time-dependent nodes' continuous outputs) reach observers once per tick
  instead of twice.
- A TimeSensor that gets `set_loop FALSE` in its second or later cycle reports
  the cycle fraction until that cycle ends, instead of 1.
- `X3DExecutionContext::tick` and `RuntimeSession::tick` reject a NaN or
  infinite time, and `setHeadPose` rejects a non-finite pose, with
  `std::invalid_argument`.
- A ROUTE to an IMPORTed PROTO instance's interface field binds, whether its
  Inline loaded while parsing or later at run time. A ROUTE that a runtime
  Inline load binds gets the full ROUTE checks, and a rejected one is listed
  in `RuntimeSession::routes()`.
- Unloading a runtime Inline drops its nodes from `Scene::nodeBaseUrls`,
  `deferredInlineResolvers` and `unitFieldSources`, so reload cycles no longer
  grow them.
- Structural edits no longer scan every removed node a host retains; the scan
  for destroyed removed nodes runs, past 64 of them, when their number doubles.
- Script errors (handler throws, load errors, interrupts, memory errors) go to
  the Script's `SaiContext` log in both engines instead of stderr.
- A `delta()` on a tick where a Switch or LOD selection changes reports
  `cameraChanged`, `fogChanged` and `backgroundChanged` when those changed.
- A structural replacement delta sets `cameraChanged`, `fogChanged` and
  `backgroundChanged` only when the value changed since the previous delta.
- A node listed twice under one parent (DEF and USE siblings, or a repeated
  root) is one render item: `added` and `removed` name its ID once, and nested
  repeats no longer multiply the geometry, light and LocalFog walks.
- `GeomId` content versions never repeat for an extractor's lifetime; a full
  baseline moves each geometry to a new version instead of restarting at 0.
- A `delta()` taken after a skipped tick that changed the scene is a
  replacement delta, so those edits reach the host and the extractor's own
  records. `X3DExecutionContext::droppedDirtyGeneration()` reports the latest
  tick whose changes were cleared unread.
- A TransformSensor's `targetObject` is no longer emitted as an extra render
  item.
- LOD level selection computes the viewer distance in double precision, so
  distances past about 1.8e19 no longer overflow and pick the wrong level.
- An ImageTexture whose new surface is allocated at the freed address of its
  previous one still sends `width`, `height` and `colorDepth`.
- **Extraction on hostile input.** Grid size estimates saturate instead of
  wrapping past `maxMeshVertices`; fan, strip and line counts are clamped to
  the coordinates; ear clipping, the Extrusion spine check, the NURBS trim
  sweep, texture container nesting (`refOf`), MultiTextureCoordinate nesting
  and volume ray marching are bounded; `sampleVolume` and the `CameraFit.hpp`
  helpers accept non-finite coordinates and out-of-range fields of view.
- **SceneExtractor state.** `sceneWorldBounds()` includes packed items; a
  reused item id no longer keeps a previous placement's packed payload,
  volume, particles or skin; skin-change lookups no longer grow maps on every
  tick; skin bindings and camera/fog/background hand-out state for nodes that
  left the scene are dropped at each full walk.
- **glTF export.** Numbers are written independently of `LC_NUMERIC`, and
  sampler wrap modes follow a `TextureProperties` node (including
  `MIRRORED_REPEAT`).
- **X3DRC policy, limits and transports.** The denylist below admin now
  covers the Background `*Url` fields, `load` on url-bearing nodes (Inline)
  and ProgramShader. When several policy rules bound one field, a write must
  satisfy all of their ranges (the first match alone applied). A `scene.read`
  reply stays within `maxMessageBytes` (fields past it get
  `resource_limit`). An `events.frame` larger than the soft outgoing cap was
  never sent and its selections stayed dirty forever; frames are now built
  within the cap (`latest` values past it carry `resource_limit`, `every`
  changes drop with `events.overflow`). The WebSocket listener caps
  connections still in the HTTP upgrade (`maxPendingHandshakes`, 16) and the
  frames of one message (`maxMessageFragments`, 1024; empty continuation
  frames bypassed `maxMessageBytes`). The stdio writer no longer blocks in
  `write` on a blocking stdout whose reader stopped, which hung shutdown.
  `x3drc-serve --listen` rejects ports outside 0-65535 (they wrapped) and
  `--limit` rejects signs and suffixes.
- **External Script hosts.** A Script may name only node handles the runtime
  gave it; a guessed `$n-<slot>-<gen>` reached any node in the context.
  `sai.loadClass` fetches as `AssetKind::Script` (was `Inline`) and refuses
  paths that climb above the Script url's directories. A Script retired by a
  nested call during its load no longer leaves an empty slot behind. The Java
  host reports inputOnly fields as unreadable and refuses JSON nested deeper
  than 256 levels instead of dying with `StackOverflowError`.
- **X3DRC Python client and MCP adapter.** The client accepts `wss://` URLs,
  brackets IPv6 literals in `Host`, checks `Sec-WebSocket-Accept` and the
  chosen subprotocol, raises `TimeoutError` (not `queue.Empty`) when a request
  gets no answer, wakes `Submission.wait()` when the connection drops, guards
  its request and subscription tables with its lock, bounds `notifications`
  and stops tracking finished submissions. `Writer` keeps a batch whose
  submit timed out instead of dropping it. Malformed tool arguments, request
  timeouts and unexpected exceptions in the MCP adapter give error results
  instead of ending the server.
- **C API enum writes, viewpoint indices and cube-map Background faces.**
  `x3d_session_set_field` and `x3d_session_post_event` accept `X3D_SFENUM` and
  `X3D_MFENUM` values (unknown tokens fail with `X3D_ERR_ARGUMENT`); they were
  rejected as unsupported. `x3d_navigation_data::bound_viewpoint` was -1
  unless a viewpoint enumeration call came first, and indexed calls used the
  last enumeration while the count walked the scene again; every viewpoint
  call now walks the current scene. `x3d_session_environment` dropped
  TextureBackground faces authored as cube-map textures.

- **MSVC conversion warnings.** Generated `float` defaults (SFFloat, MFFloat
  and the single-precision vector, colour and rotation types) are written as
  `float` literals, and the Layout frame and MFDouble-to-MFFloat helpers
  convert explicitly, removing about 900 truncation warnings from a Windows
  build.
- **XML child slots.** A metadata child without `containerField` fills
  `metadata` (its `value` default applies only under MetadataSet), and a child
  with no matching slot never lands in `IS` or `metadata`, so a Shape under
  CADFace is its `shape`.
- **ROUTEs between enum-backed and plain SFString fields (§4.4.8.2)**, such as
  GeneratedCubeMapTexture `update_changed` to a `description`, are accepted;
  an enum event travels as its token string.
- **TransformSensor with an empty target (§22.4.2)** tracks the target's
  origin.
- **Enabling a KeySensor or StringSensor sets `isActive` TRUE (§21.2)**.
- **NURBS interpolators take `set_fraction` as the knot parameter (§27.4.7)**,
  not a fraction of the domain.
- **LoadSensor sends `isActive` TRUE then FALSE for a load that fails between
  evaluations (§9.4.3).**
- **Pick sensors report at the start of the next frame (§38.2.2)** through the
  new `System::beginTick`, and a LinePickSensor segment lying in a polygon picks
  its edges or its start (§38.4.1).
- **A USE'd pointing sensor reports hits in the picked occurrence's frame
  (§20.2.1).**
- **A Script `url` event replaces the program (§29.2.2)**: the old one shuts
  down and the new one initializes at that timestamp.
- **A RigidBody with no geometry moves (§37.4.10)** as a non-colliding body.
- **Rigid body physics follows the scene (§37.2.2.1, §37.4.10).** The step
  runs after the timestamp's ROUTEs settle; author writes to a body's pose or
  velocities move it; changed velocities are reported; Jolt's own damping is
  off unless autoDamp asks for it; joint anchor outputs are in each body's
  initial frame; `forceOutput` NONE wins over listed names.
- **Collidables draw where their body is (§37.3.1, §37.4.11)**, at their
  authored offset, and a RigidBodyCollection's children are not drawn.
- **A Script's shutdown() outputs reach the scene on a url change (§29.2.3)**,
  and the new program does not re-send its output defaults.
- **Removing an active environmental sensor reports isActive FALSE
  (§22.4.3)**, and a TransformSensor in a moved frame reports in that tick.
- **A removed node keeps its ROUTEs (§4.4.3)** while it is still referenced,
  so reinserting it reconnects them; they go when the node is destroyed.
- **Zero scale hides child geometry (§10.4.4).** A Transform with a zero scale
  component no longer draws its children flattened.
- **Spline `closed` ignored when §19.2.3 says so**, with end velocities given
  or differing end values.
- **Viewpoint `nearDistance` / `farDistance` (§23.3.1)** set the camera's
  clipping planes.
- **LoadSensor resets on an Inline url change (§9.4.3)** and reports the new
  content's load.
- **ImageCubeMapTexture with an empty url (§34.4.3)** adds no texture.
- **Script events from `eventsProcessed()` (§29.2.4)** reach a lazy Script in
  the same tick instead of the next.
- **Geometry `set_` inputs (§4.4.2.2).** An event to an inputOnly field that
  stands beside an initializeOnly field of the same name changed nothing:
  Extrusion `set_spine`, `set_scale`, `set_crossSection`, `set_orientation`,
  ElevationGrid and GeoElevationGrid `set_height`, the `set_*Index` inputs of
  the indexed sets and of PolylineEmitter and VolumeEmitter. The event now
  replaces the stored value and the mesh is rebuilt.
- **Inline `visible` and `bboxDisplay` (§9.4.2).** Both were ignored, so the
  content of a hidden Inline was drawn. They now apply to the loaded content,
  authored or sent.
- **Picking in a hidden layer (§35.4.2).** A Layer with `visible` FALSE took
  no part in picking. Every layer listed in `order` and pickable is picked.
- **LoadSensor (§9.4.3).** A watched Inline whose content holds an Inline with
  an empty `url` no longer counts as failed. A child that loads between two
  evaluations of the sensor now gives `isActive` TRUE, then the completion
  events at the next evaluation.
- **Arc2D and ArcClose2D with equal angles (§14.3.1, §14.3.2)** are a full
  circle. They built no geometry.
- **EspduTransform articulation outputs (§28.3.3).** A
  `set_articulationParameterValueN` input sends
  `articulationParameterValueN_changed`.
- **ParticleSystem render item.** Writing a field of the emitter or of a
  physics model removed the system's item while no particle was alive.
- **Follower `set_value` keeps the destination (§39.3.3).** A chaser or damper
  that received `set_value` took the value as its destination and stayed
  there. It now outputs the value and runs a new transition towards the
  destination that is set. A `set_value` that stops a running transition
  sends `isActive` FALSE in that timestamp and TRUE on the next tick.
- **Script outputs that are inexact in single precision.** An outputOnly
  Script field holding a value such as 0.2 was re-sent on every later tick,
  and the stale event displaced the next real assignment in its timestamp, so
  ROUTEs kept the old value. Both ECMAScript backends compare the script's
  value in the field's own type.
- **Script inputOutput fields call `set_<field>`.** An event to a Script
  inputOutput field refreshed the script's variable and ran no function. It
  now runs `set_<field>(value, timestamp)` (ISO/IEC 19777-1 4.3.5.2.1).
- **Pick sensor fields are not placements.** The render feed, pointer picking
  and viewer collision walked a pick sensor's `pickTarget` and
  `pickedGeometry` as scene content, so a USE'd target was drawn twice and a
  picked node collided at the sensor's frame. OutputOnly node fields and
  `pickTarget` are no longer walked.
- **Script fields declared without a value.** A Script field with no `value`
  (and an outputOnly field before its first assignment) was `undefined` in
  both engines, so `s.length`, `m[0] = 'a'` or `r.multiply(...)` threw. It
  now reads as its type's default; the default is not emitted as an event.
- **Script outputOnly values are not re-sent.** A value a Script assigned to
  an outputOnly field on one call was emitted again after every later call,
  re-driving its ROUTEs. Now an assignment emits (even the same value), and
  otherwise the field emits only if the script changed it in place
  (`out.x = 1`, `out[0] = 1`). Same in Duktape and QuickJS.
- **Refused external geometry is counted on edits too.** An Unsupported or
  Failed answer from the external geometry resolver after a field edit now
  counts in `skippedGeometryCounts()` / `failedGeometryCounts()`, as it does
  in a full walk.
- **glTF export of 2D interpolators and textured morphs.** A
  `CoordinateInterpolator2D` or `PositionInterpolator2D` route was skipped
  silently (its type name ends in `2D`), so texture-coordinate animation by
  CoordinateInterpolator2D was never exported and the dropped routes were not
  counted. Morph targets now also carry the shape's TextureTransform; before,
  a coordinate animation on a shape with a TextureTransform undid it once the
  animation played.
- **Install build with tests off.** The documented
  `-DX3D_CPP_BUILD_TESTS=OFF` build failed in `x3d_corpus_audit_selftest`, a
  doctest suite built with the examples, until the examples were also turned
  off. The selftest now needs the tests; a configure-only contract test
  (`x3d_no_tests_build_contract`) keeps test-only targets out of that build.
- **Enclosing USE leak.** A USE inside the body of the node it names, such as
  `DEF A Transform { children [ USE A ] }` or the same node as a ProtoInstance
  `fieldValue` nested in it, made the node contain itself and leaked the
  document when it was only parsed. The XML, ClassicVRML, VRML97 and JSON
  readers now drop that USE and report a `CyclicUse` reader warning, shown by
  `x3d validate` as a `use` diagnostic. Found by the libFuzzer gate.
- **Duktape string fields.** SFString and MFString values preserve their explicit
  lengths in both directions, retaining embedded NULs and the text after them.
- **QuickJS allocation errors.** Returning multi-value fields and newly created
  scene roots releases partial arrays and propagates allocation failures, so
  exhausting the script heap cannot appear to succeed with an incomplete result.
- **Docs-drift service failures.** Advisory suggestions retain literal citation
  results and clearly mark semantic checks unavailable when the embedding
  service or vector store cannot be reached.
- **Scene-source string boundaries.** Both script engines pass the complete
  `createX3DFromString`/`createVrmlFromString` source to the host factory,
  including bytes after embedded NULs. The default factory handles a leading
  UTF-8 BOM before choosing the input encoding.
- **`x3d extract` on physics scenes in debug builds.** The extractor read
  `RigidBody.geometry` (an MFNode of collidables) as a shape's SFNode geometry,
  which tripped a type assertion in debug builds; release builds were
  unaffected. It now reads only SFNode geometry.
- **Shader texture and array uniforms (REQ-SHADER-2).** `ShaderFieldBinding`
  now carries MF author fields as array `elements` and SFNode/MFNode texture
  fields as resolved `textures`, refreshed when the field or its texture
  changes. The XML reader reads node-valued author-field defaults (Script and
  shaders), and the XML writer re-emits a Script's node fields. cpu_raster and
  the OpenGL PoC bind them to `sampler2D`/`sampler2D[]` and uniform arrays.
  Previously both arrived empty and stayed unbound.
- **Texture projectors (REQ-PROJECTION, ADR-0061).** `SceneExtractor::projectors()`
  surfaces TextureProjector and TextureProjectorParallel as world-resolved
  `ProjectorDesc` values with their projection volume, range, scope and resolved
  texture, and the new `TextureProjectorSystem` emits `aspectRatio` for a
  PixelTexture. cpu_raster and the OpenGL PoC light the scene through them as
  lights filtered by the projected texel, in Phong and PBR. Previously they were
  ignored.
- **GeneratedCubeMapTexture (REQ-CUBE, ADR-0060).** The SDK surfaces it as a
  cube ref the consumer renders (`TextureRef::generatedCube`), and the new
  `GeneratedCubeMapSystem` resets `update` NEXT_FRAME_ONLY to NONE at the start
  of the next frame. cpu_raster and the OpenGL PoC render its six faces from
  the geometry's local origin without the Shapes that use it, and keep them
  while `update` is NONE. Previously it drew white.
- **Cube maps turn with their geometry (ADR-0060).** Both reference hosts now
  look cube maps up in the geometry's local frame; before, a rotated Shape's
  cube stayed fixed to the camera.
- **ImageCubeMapTexture (REQ-CUBE).** The SDK extracts it as a url cube ref
  and the texture decode seam returns a cube image as six layers
  (`TexturePixels::layers`, ADR-0059). The stb and wuffs backends, and the GL
  PoC, decode DDS (uncompressed and BC1-BC3, 2D or cube) with the new
  std-only `runtime/io/dds/DdsDecode.hpp`. Both reference hosts render it as an
  environment map. Previously it drew white.
- **Cube-map environment textures (REQ-CUBE, ComposedCubeMapTexture).** cpu_raster
  and the OpenGL PoC sample a ComposedCubeMapTexture (base-colour slot or
  MultiTexture stage) by the camera-space reflection vector, or by the
  geometry's TextureCoordinateGenerator direction, with the Figure 34.1 face
  layout. Previously it drew white. New tests `cube_map_test` (cpu_raster) and
  `cube_map_gl_test.py` (Xvfb). Image and generated cube maps remain open.
- **Light shadows in the OpenGL PoC (REQ-SHADOW).** Lights with `shadows`
  TRUE now cast shadows from `castShadow` shapes in the Phong and PBR
  programs, scaled by `shadowIntensity`: a depth map per directional or spot
  light and a six-face cube per point light (`shaders/shadow.glsl`). New Xvfb
  pixel gate `shadow_gl_test.py`.
- **All TextureCoordinateGenerator modes in the OpenGL PoC (TXF-2).** The
  unlit, Phong and PBR programs evaluate every Table 18.6 mode per fragment
  (`shaders/texgen.glsl`), including SPHERE-LOCAL, COORD, NOISE, NOISE-EYE
  and the SPHERE-REFLECT modes, and apply the TextureTransform to generated
  coordinates. Previously those modes fell back to authored UVs. New Xvfb
  pixel gate `texgen_local_gl_test.py`.
- **MultiTexture in the OpenGL PoC (REQ-MULTITEXTURE).** The unlit, Phong and
  PBR programs combine up to four base-colour stages with every §18.4.3 mode,
  source and function (`shaders/multitexture.glsl`), each stage sampling the
  UV set its channel selects. Previously only the first stage drew. New Xvfb
  pixel gate `multitexture_gl_test.py`; the stage and UV-set caps are
  REQ-MULTITEXTURE-2.
- **LocalFog in the OpenGL PoC (REQ-LOCALFOG).** Phong, PBR and unlit draws
  now use the item's in-scope `LocalFog` (`RenderItem::localFog`) instead of
  always the bound global `Fog`. New Xvfb pixel gate `local_fog_gl_test.py`.
- **ClipPlane in the OpenGL PoC (REQ-CLIP).** The built-in Phong, PBR and
  unlit programs now clip with `gl_ClipDistance` against each item's planes in
  eye space, and author programs receive them as the `numClipPlanes` /
  `clipPlane[]` vocabulary uniforms. New Xvfb pixel gate
  `clip_plane_gl_test.py`.
- **CylinderSensor rotated against the drag.** Disk and cylinder drags now
  report the right-handed rotation about +Y (§20.4.1); `minAngle`/`maxAngle`
  clamp the correct side.
- **BooleanToggle** flips once per TRUE input even when several arrive in one
  cascade, publishing one `toggle_changed` with the final state.
- **Sequencers** send one `value_changed` per key interval (§30.2.4).
- **OpenGL PoC texture generation** (#140): COORD-EYE uses camera-space
  positions and CAMERASPACEREFLECTIONVECTOR uses the position-to-eye vector.
- **UNIT** now converts bounding boxes, PlaneSensor `axisRotation` and light
  `attenuation`.

- **Codec string/value hardening** — seven encoding findings closed in one
  sweep (regression-tested end-to-end in `codec_string_hardening_test`):
  - ClassicVRML writer escapes `"` and `\` in META statements; an embedded
    quote no longer truncates the value and swallows following lines
    (ENC-VRML-STRING).
  - MFString / ClassicVRML string readers keep the backslash on escapes other
    than `\"` and `\\` — `c:\new\tex` no longer reads back as `c:newtex`
    (ENC-MFSTRING-READ).
  - The ClassicVRML reader consumes SFImage's `width*height` pixel words; an
    inline PixelTexture survives the `.x3dv` hop instead of collapsing to
    `2 0 0` (ENC-VRML-SFIMAGE).
  - The XML and canonical writers split a literal `]]>` in character content
    across consecutive CDATA sections; Script source containing `]]>` is no
    longer silently truncated (ENC-CDATA-SCRIPT).
  - The X3D-JSON writer emits the head `unit` array (the reader always read
    it); UNIT declarations survive the JSON hop instead of silently changing
    every angle/length's meaning (ENC-JSON-UNIT).
  - The X3D-JSON writer escapes control characters as `\u00XX` per RFC 8259
    (ENC-JSON-CTRL).
  - X3DC14N escapes tab/newline/CR in attribute values (`&#x9; &#xA; &#xD;`)
    so canonical output is portable across conformant parsers (ENC-C14N-ATTR).

- **Extraction no longer duplicates per placement.** `RenderItem` held `MeshData`
  by value and `buildLocalMesh()` ran once per *placement*, so N `USE`s of one
  DEF'd geometry re-tessellated identical content N times and retained N copies —
  to hand the consumer N descriptors it would immediately dedupe using `GeomId`,
  the key the SDK had already computed. Measured on 200 `USE`s of one
  19,602-triangle `IndexedFaceSet`: **702 MiB → 3.3 MiB** RSS and **1085 ms →
  8.7 ms**. Decoded textures had the same shape (200 resolver calls and 200 MiB
  for one image) and are now memoized by URL. See ADR-0045.
- **`SceneExtractor::delta()`'s contract is now total.** It asserted
  `ctx.now() != lastDeltaNow_`, which failed a paused / fixed-timestep / replay
  consumer for doing nothing wrong (a clock may legitimately repeat), and
  asserts compile out under `NDEBUG` — so a release build behaved differently
  from the debug build it was tested against. The guard keys on
  `tickGeneration()`; `delta()` before any `fullSnapshot()` returns the snapshot,
  and a second `delta()` with no intervening `tick()` returns an empty delta.
- **`ctx.writeField` reports instead of guessing.** It returned `void`, so a null
  node, a typo'd field name, and an unwritable field were one silent nothing; a
  wrong-typed `std::any` was worse, escaping as an uncaught `std::bad_any_cast`
  from inside the generated setter. It now returns a `[[nodiscard]]`
  `FieldWriteResult`. (Note: `outputOnly` fields *are* writable — their thunk
  routes to the field's emitter.)
- Documentation that contradicted the code: the SDK header and wiki called the
  product by the generator's name (`x3d-cpp-gen`); the wiki still claimed the
  generator emits "spec-correct" bindings after the README correctly narrowed
  that; and both the wiki and the façade's own banner marked all five embedder
  seams `[EXPERIMENTAL]` while four are `[STABLE]` with second-backend swap-test
  proofs. Example 03 claimed façade-only use while including a core header.
- The unqualified "versions 3.0–4.1" claim. The parser reads 3.0–4.1; the
  generated node model targets 4.0, so the **six** 4.1-only node types
  (`EnvironmentLight`, `FontLibrary`, `HAnimPose`, `InlineGeometry`,
  `RenderedTexture`, `Tangent`) are absent. Previously stated only in
  `CONTRIBUTING.md`, and under-counted at one node in the capability matrix.
- The installed CMake package no longer declares `ARCH_INDEPENDENT` and now uses
  `SameMinorVersion`. It ships compiled shared libraries, so `ARCH_INDEPENDENT`
  wrongly deleted CMake's pointer-size guard — a consumer with a different
  pointer size silently accepted a mismatched ABI. `SameMajorVersion` was also
  wrong at 0.x, where the major is `0`: installed 0.1.0 satisfied a request for
  0.0.9, making every 0.y look interchangeable.
- Shared library `SOVERSION` now tracks `major.minor` instead of `major`, which
  was `0` for every 0.x — the loader would have accepted a 0.2 runtime for a 0.1
  consumer that `find_package` had just refused.
- The generator no longer reports success when the smoke test never ran (missing
  compiler, empty `--compiler`, missing generated main). `--no-test` remains the
  one explicit skip.
- Removed the `--namespace` generator option, which was parsed and then ignored.
- The docs site pointed at the wrong repository owner and name.
- Corrected two false public claims: the SDK's "no file IO" (it exports
  `parseFile`, which opens a file) and "spec-correct by construction" (generation
  from the UOM constrains declarations, not runtime semantics).

### Changed

- Adding x3d-cpp via `add_subdirectory()` no longer writes the ccache launcher
  into the shared cache or defines a global Ninja job pool, so it no longer
  reaches the consumer's own targets. Gated behind `X3D_CPP_ENABLE_DEV_TOOLING`,
  off for subprojects. (`-Wall -Wextra` is unaffected: it is directory-scoped and
  never reached consumers.)
- **CMake floor raised to 3.21.** `PROJECT_IS_TOP_LEVEL` was already in use while
  the floor said 3.20, where it silently evaluates empty and
  `X3D_CPP_BUILD_TESTS` / `X3D_CPP_BUILD_EXAMPLES` defaulted OFF.
- The golden formatter is pinned exactly (clang-format 22.1.8) with a committed
  `.clang-format`; the golden gate now fails on a version mismatch instead of
  skipping when the formatter is absent.
- Project identity settled: product/repository `x3d-cpp`, Python generator
  package and command `x3d-cpp-gen`, CMake project `x3d_cpp`. The
  `urn:x3d-cpp-gen:ext:ExternalGeometry` wire-format constant is unchanged.
- The Python package publishes its own README instead of the C++ runtime's, and
  ships `LICENSE` + `NOTICE` in the sdist.
