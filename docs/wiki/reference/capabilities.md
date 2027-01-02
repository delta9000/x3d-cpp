---
title: SDK capabilities
summary: What the SDK does, one row per capability, with the page that states its contract.
tags: [reference, sdk, capabilities]
updated: 2026-12-29
related:
  - native-host-contract.md
  - seam-matrix.md
  - api-stability.md
---

# SDK capabilities

Each row says what a capability covers and links the page with its contract, options
and limits. To look up one X3D node or field, use the [node reference](nodes/index.md).
Known gaps against the standard are on the [conformance status](conformance-status.md)
page: a row here does not claim that a component or profile is complete.

The interfaces can change until the first release ([API stability](api-stability.md)).
"Optional" means a backend that is off in a default build; the
[option table](build-and-tasks.md#cmake-options) has the switches.

| Go to | For |
|---|---|
| [Ways in](#ways-in) | C++, C, Python, Rust, the command line, another process |
| [Read and write](#read-and-write) | Encodings, validation, editing, import and export |
| [Run a scene](#run-a-scene) | Time, events, animation, Scripts, prototypes, Inlines |
| [Input and navigation](#input-and-navigation) | Pointer, keys, sensors, cameras, picking |
| [Simulate](#simulate) | Physics, characters, particles, sound, DIS |
| [Draw](#draw) | What a renderer gets |
| [Supply resources](#supply-resources) | Files, images, fonts, extension nodes |
| [Programs in the repository](#programs-in-the-repository) | The desktop browser and the example renderers |

## Ways in

| Capability | What it covers | Contract |
|---|---|---|
| C++ SDK | `RuntimeSession` holds a document, its running context and its extractor. Full access to typed nodes; source only | [Runtime session](runtime-session.md), [SDK facade](subsystems/sdk-facade.md) |
| C API | A C99 ABI for loading, validating, editing, importing and saving documents, running sessions, input, resources and the whole render feed. What only C++ reaches is listed there | [C API](c-api/index.md) |
| Python | A package over the C API: load, edit, tick, listen, send input, read the render feed and write files. Every C struct and function also has a ctypes declaration | [Python API](python-api.md) |
| Rust | The `x3d` crate over the C API: worlds, resources, input, typed fields, body states, contacts, a sound queue, the render feed, live edits and field listeners. Particles, volumes, splats and author shaders go through its raw bindings | [Rust crate](subsystems/rust-crate.md) |
| Another process | X3DRC 0.2, JSON-RPC over WebSocket or stdio: query, read, watch and write under access rules, insert, move and remove nodes where the policy allows it, get [pictures and press sensors](x3drc.md#pictures-and-clicks). With a server tool, a Python client, an MCP adapter and a browser console | [X3DRC](x3drc.md), [x3drc-serve](x3drc-serve.md), [Python client](x3drc-python.md) |
| Command line | `x3d` validates, converts, simulates, clicks, draws, imports, exports and serves scenes | [The x3d command line](subsystems/cli-suite.md) |

## Read and write

| Capability | What it covers | Contract |
|---|---|---|
| Encodings read | XML, ClassicVRML, VRML97 and JSON, gzipped or not, under limits for size, depth, node count and time, with a cancel flag | [Parse readers](subsystems/parse-readers.md) |
| Encodings written | XML, canonical XML, JSON, ClassicVRML and VRML97 | [Codec writers](subsystems/codecs-writers.md) |
| Node types | Every node of the X3D 4.1 draft as a typed class with reflection. Each type and field knows the version that introduced it | [Generated bindings](subsystems/generated-bindings.md) |
| Validation | Syntax recoveries, unknown content, value ranges, ROUTEs, H-Anim, names, and the profile and version that fit | [Validation](subsystems/validation.md) |
| Field values | `FieldValue` for every field type: checked writes, flat tuple spans and a strict text form | [Typed field values](subsystems/sdk-facade.md#typed-field-values) |
| Scene authoring | `SceneBuilder` creates and edits nodes, DEF names and ROUTEs and refuses unknown fields, malformed values and mismatched ROUTEs. It does not check child node types or value ranges | [SceneBuilder](subsystems/authoring.md#scenebuilder) |
| Model import | glTF, BVH and Gaussian splat captures. Optional: Draco and Basis textures in glTF, OBJ, FBX, Collada and more through Assimp, and USD. What X3D cannot hold is approximated and reported | [Mesh import](subsystems/asset-import.md) |
| glTF export | Meshes, materials, textures, lights, cameras, skins and interpolator animation as a `.glb`. Movies and multi, cube, 3D and rendered textures are left out | [glTF export](subsystems/gltf-export.md) |

## Run a scene

| Capability | What it covers | Contract |
|---|---|---|
| Ticks and events | The host sets the time. Each tick settles the whole ROUTE cascade; optional timings per phase | [Execution context](subsystems/execution-context.md), [Event cascade](subsystems/event-cascade.md) |
| Editing while it runs | Field writes, and inserting, moving and removing nodes and ROUTEs as one change or none. The running scene can be written out again | [Runtime session](runtime-session.md) |
| Node identity | `NodeId`s that never name another node, `NodePath` names by DEF, Inline or position, field listeners and notices of removal | [Node identity and paths](subsystems/execution-context.md#node-identity-and-paths) |
| Time | TimeSensor, with the 4.1 cycle outputs and `reverse`, and start, stop, pause and resume shared with media nodes | [Time](subsystems/system-time.md) |
| Animation | Scalar, vector, colour, orientation, spline, geospatial and NURBS interpolators; chasers and dampers; filters, toggles, sequencers and triggers | [Interpolators](subsystems/system-interpolators.md), [Followers](subsystems/system-followers.md), [Event utilities](subsystems/system-eventutility.md) |
| Scripts | ECMAScript on QuickJS, with time and memory limits and the `Browser` services. Optional: Duktape, Java Scripts in a Java machine, or an engine the host brings | [Script execution](subsystems/system-script.md), [Script API](script-api.md) |
| Prototypes | PROTO and EXTERNPROTO, instance fields, IS connections and nested ROUTEs | [PROTO expansion](subsystems/proto-expand.md) |
| Inlines | Inline and the 4.1 InlineGeometry, loading at parse time or while running, IMPORT and EXPORT, model files as content, and a guard against files that include each other | [Inline expansion](subsystems/inline-expand.md) |
| Refresh | `autoRefresh` on every node with a url | [Asset resolution](subsystems/system-asset-io.md#autorefresh) |
| Geospatial | GeoOrigin, projections, geospatial nodes and GeoLOD tiles. Optional: PROJ | [Geospatial](subsystems/geospatial.md) |

## Input and navigation

| Capability | What it covers | Contract |
|---|---|---|
| Sensors | Pointing, drag, key, environment and load sensors | [Sensors overview](subsystems/sensors.md) |
| Pointer and Anchors | Pointing sensors, Anchors and navigation switch on separately. A host that owns navigation can ask what is under the pointer | [Behavior and input](runtime-session.md#behavior-and-input) |
| Pick sensors | Line, Point, Primitive and Volume pick sensors, by bounds or exact geometry | [Pick sensors](subsystems/system-picksensor.md) |
| Navigation | EXAMINE, EXPLORE, FLY, WALK, LOOKAT and NONE, with collision, zoom, pan, stick input, View All and reset. The host can add a head pose or set the viewer's pose itself | [Navigation](subsystems/system-navigation.md) |
| Viewpoints | Binding, transitions, and a list with ViewpointGroups for a menu | [Viewpoint binding](subsystems/system-viewpointbind.md) |
| Several views | Up to 16 views at once, such as the walls of a CAVE: LOD, Billboard, picking and visibility for each | [Multiple views](subsystems/system-viewdependent.md#multiple-views), [Placement visibility](c-api/views.md#placement-visibility) |

## Simulate

| Capability | What it covers | Contract |
|---|---|---|
| Rigid bodies | Optional, on Jolt, and part of the browser viewer: every collidable, all six joints with motors and stops, chains and loops of joints, contacts with their impulse, and kinematic bodies | [Physics](subsystems/physics.md) |
| H-Anim | Skinning on the CPU or with data for the GPU, displacers, motion playback, poses, joint limits, inverse kinematics and name mapping for imported skeletons | [H-Anim](subsystems/hanim.md) |
| Particles | Every emitter and force of ParticleSystem, bounded physics, colour and texture ramps. Particles can be picked and collided with | [Particle systems](subsystems/particles.md) |
| Sound | A built-in processor for the Sound component, rendering 1 to 32 channels with HRTF, Doppler and convolution. The host plays the samples and feeds a microphone. WAV decoding; optional MP3 | [Sound](subsystems/sound.md) |
| DIS | Entities, radio signals and an entity manager that exchange PDUs through a network the host gives. Optional: UDP | [DIS](subsystems/dis.md) |
| Room and tracked devices | Opt-in extension nodes for a physical room and its trackers | [Room and device input](subsystems/room-and-device-input.md) |

## Draw

The runtime draws nothing itself. A renderer takes one snapshot, then a delta after each
tick ([Native host contract](native-host-contract.md)).

| Capability | What it covers | Contract |
|---|---|---|
| Placements and deltas | One item for each path to a Shape, with a stable ID and shared meshes. Deltas list only what changed, across Switch, LOD and Inline changes too | [Extraction pipeline](subsystems/extract.md), [Delta contracts](subsystems/extract-deltas.md) |
| Geometry | Meshes for every geometry node, NURBS included, with normals, tangents, colours and several sets of texture coordinates, as arrays or packed buffers | [Geometry extraction](subsystems/extract-geometry.md) |
| Host geometry | A callback that decodes geometry formats of your own | [External geometry](subsystems/extract-geometry.md#external-geometry) |
| Materials | Phong, physical and unlit, two-sided, with line, point, fill and acoustic properties | [Materials](subsystems/materials.md) |
| Lights | Every light with its scope, shadow fields and projectors, and the 4.1 EnvironmentLight | [Texture, material and light extraction](subsystems/extract-textures.md) |
| Textures | Images, movies, MultiTexture, 3D and cube maps, projected coordinates, and textures drawn from the scene | [Texture, material and light extraction](subsystems/extract-textures.md) |
| Shaders | Authors' GLSL with its uniforms and textures, the names X_ITE, Castle and X3DOM define, and a translation for WebGPU and Vulkan | [Shaders](subsystems/shaders.md) |
| Text | Layout with the host's font metrics, glyph atlas meshes, and the 4.1 FontLibrary | [Text extraction](subsystems/extract-text.md) |
| Cameras and backgrounds | Camera, clip planes, Background and Fog, each with a flag that it changed, and helpers that frame a box | [Extraction pipeline](subsystems/extract.md) |
| Layers and layout | LayerSet, viewports, and layouts in pixels or fractions, for drawing and for picking | [Layering](subsystems/layering.md), [Layout](subsystems/layout.md) |
| Volumes | Every volume node as a box with its voxels and render styles, and a reference ray marcher | [Volume rendering](subsystems/extract-volume.md) |
| Gaussian splats | The 4.1 GaussianSplats node, sorted and with a level of detail | [Gaussian splats](subsystems/extract-splats.md) |
| 3D Tiles | Selection and streaming of tilesets, with their metadata as X3D metadata | [3D Tiles](subsystems/3d-tiles.md) |
| Limits | Walks and vertices are capped, a cut snapshot says so, and a cancel flag or deadline stops an extraction | [Extraction pipeline](subsystems/extract.md) |

## Supply resources

| Capability | What it covers | Contract |
|---|---|---|
| Files and urls | Callbacks that get each url with the address of the file that names it. A resolver for local files; optional HTTP and FTP through curl | [Asset resolution](subsystems/system-asset-io.md) |
| Images | Optional decoders: stb_image and Wuffs, with DDS, NRRD, DICOM and `.vol` files, and KTX2 | [Texture decoding](subsystems/system-texture-decode.md) |
| Movies | A decoder callback; optional MPEG-1 through pl_mpeg | [Texture, material and light extraction](subsystems/extract-textures.md) |
| Fonts | A metrics callback; optional stb_truetype | [Font metrics](subsystems/system-font-metrics.md) |
| Extension nodes | Native nodes of the host, named by a URN in an EXTERNPROTO. Off unless a load asks for them | [Ext firewall](subsystems/ext-firewall.md) |

[Seam matrix](seam-matrix.md) lists every callback with its implementations and tests.

## Programs in the repository

| Program | What it is | Page |
|---|---|---|
| X3D Browser | A window for worlds from files and the web on Linux, macOS and Windows | [Desktop browser](desktop-browser.md) |
| Web viewer | The runtime in WebAssembly, drawing with WebGPU or WebGL2, with a playground | [Browser viewer](examples/web.md), [WebGPU renderer](examples/webgpu.md) |
| wgpu host | A native renderer with the web viewer's shaders, for images, windows and CAVEs | [Native wgpu host](examples/wgpu-host.md) |
| CPU rasterizer | The reference picture the other renderers are compared with | [CPU rasterizer](examples/cpu-raster.md) |
| OpenGL and SVG | Two smaller renderers to build on | [Examples](examples/index.md) |
