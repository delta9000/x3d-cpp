---
title: SDK capabilities
summary: Index of the current SDK surface, one row per capability, with the page that states its contract.
tags: [reference, sdk, capabilities]
updated: 2026-12-02
related:
  - native-host-contract.md
  - seam-matrix.md
---

# SDK capabilities

This is an index of the current SDK surface. Subsystem pages describe contracts
and configuration; the findings register (`docs/conformance/findings.yaml`) owns
conformance status and remaining gaps. Availability does not imply complete
component or profile conformance.

The render feed is experimental. See the
[native host contract](native-host-contract.md) for ownership, mutation,
resource, and identity rules.

| Capability | Current surface | Reference |
|---|---|---|
| Parsing | XML, ClassicVRML, VRML97, JSON, and gzip input. | [Parsing](subsystems/parse-readers.md) |
| Document model and bindings | Typed X3D 4.1 nodes, fields, and reflection; each node type and field reports the version that introduced it, and readers and `x3d validate` report content newer than the declared version. 4.1-only nodes are typed and round-trip; gaps in their runtime behaviour are tracked as `V41-*` findings. | [Document model and bindings](subsystems/generated-bindings.md) |
| C API adapter | C99 ABI for document loading, validation and conversion, runtime ticks, named fields and listeners, and a render feed: transforms, deltas, mesh arrays with texture coordinates, colours and tangents, skinned meshes, materials and textures, camera, lights with per-placement scope, Background and Fog. | [C API](c-api.md) |
| Node inspection | `sdk::forEachNode` visits each reachable node once; `sdk::readField<T>` returns an owned copy of a named field. | [SDK facade](subsystems/sdk-facade.md) |
| Scene authoring | `SceneBuilder` creates nodes by C++ type or X3D type name, attaches children by containerField, sets fields from text or typed values, and adds ROUTEs, rejecting unknown fields, malformed values, and ROUTEs with the wrong direction or type. Child node types and value ranges are not checked by the builder. | [Authoring and SceneBuilder](subsystems/authoring.md#scenebuilder) |
| Serialization | XML, canonical XML, JSON, ClassicVRML, and VRML97 writers. | [Serialization](subsystems/codecs-writers.md) |
| Prototype expansion | Local and resolved external declarations, instance fields, IS connections, and nested routes. | [Prototype expansion](subsystems/proto-expand.md) |
| Inline composition | Inline and X3D 4.1 InlineGeometry (a geometry node from a url, including mesh files through `meshInlineResolver`). Parse-time expansion, IMPORT/EXPORT, and resolver-driven runtime replacement. Asset-loaded deferred Inlines keep source ancestry to bound self and mutual cycles, and fetched documents forward their reader, range, and expansion warnings with source context. | [Inline composition](subsystems/inline-expand.md) |
| Execution | Host-driven ticks, routes, event cascades, dirty-aware field writes inside and between ticks, and optional per-phase tick timings. | [Execution](subsystems/execution-context.md) |
| External control primitives | Whole-batch retained ingress with per-input outcomes, generation-checked `NodeId`s, `NodePath` names by DEF, Inline context or position, value-carrying field listeners with removal tokens, and node-detach notices. | [Execution](subsystems/execution-context.md#node-identity-and-paths) |
| Time and media lifecycle | TimeSensor and shared start/stop/pause/resume handling. | [Time and media lifecycle](subsystems/system-time.md) |
| Interpolation | Scalar, vector, color, orientation, spline, geospatial, and NURBS systems. | [Interpolation](subsystems/system-interpolators.md) |
| Event utilities | Filters, toggles, sequencers, and triggers. | [Event utilities](subsystems/system-eventutility.md) |
| Followers | Chasers and dampers registered through the standard runtime. | [Followers](subsystems/system-followers.md) |
| Navigation | EXAMINE, FLY, WALK, LOOKAT, NONE, host head pose, an absolute viewer world-pose override, and a default viewer at the world origin when no Viewpoint is bound. | [Navigation](subsystems/system-navigation.md) |
| Input and sensors | Pointer, drag, key-device, environmental, and load-state systems. | [Input and sensors](subsystems/sensors.md) |
| Pick sensors | Line, Point, Primitive and Volume pick sensors with BOUNDS and exact GEOMETRY tests, sort order, and PickableGroup `objectType` and `pickable` filtering. | [Pick sensors](subsystems/system-picksensor.md) |
| Pointer interaction | Independent installation of pointing sensors, Anchors and SDK navigation, a target query for host-owned navigation, and a provenance-aware Anchor callback. | [Session options](runtime-session.md#behavior-and-input) |
| Extraction | Per-path render items, shared meshes, packed output, and incremental deltas. Switch and LOD selection changes keep unaffected placement IDs and GeomIds. | [Extraction pipeline](subsystems/extract.md) |
| NURBS geometry | Tessellated curves, patch surfaces, trimmed surfaces with contour holes, and swept and swung surfaces. | [NURBS](subsystems/extract-geometry.md#nurbs) |
| Layout | Layout rectangles in FRACTION and PIXEL units, LayoutGroup, LayoutLayer, ScreenGroup and ScreenFontStyle frames against a host-set surface, in the render feed and in picking. | [Layout](subsystems/layout.md) |
| Layering | Layer render list in `LayerSet.order` with per-item layer ordinals, ADR-0035 viewport regions, and per-layer binding stacks, cameras, Background, Fog, lights, view-dependent nodes and picking; `activeLayer` selects navigation. Both example renderers consume the layered feed. | [Layering](subsystems/layering.md) |
| External geometry | Host mesh resolution with source-document provenance and typed failures, plus checked CPU access to packed attributes, indices, and bounds. | [Geometry extraction](subsystems/extract-geometry.md#external-geometry) |
| glTF export | `sdk::writeGlb` and `x3d extract -o out.glb` write extracted items as binary glTF 2.0: world-matrix nodes, shared meshes, lines and points, PBR/unlit materials, textures (PNG/JPEG files embedded through a host read callback or referenced by url, PixelTextures and host-decoded images embedded as PNG), lights as `KHR_lights_punctual`, viewpoints and GeoViewpoints as cameras, Background, TextureBackground, Fog and LocalFog as `extras.x3d`, and interpolator animation of Transforms, viewpoint and light poses, and (through `KHR_animation_pointer`) material, light and camera properties, coordinate, normal, texture-coordinate and TextureTransform animation as morph targets, and H-Anim humanoids as glTF skins with identity metadata and joint, HAnimMotion and displacer animation; movie, multi, cube, 3D and rendered textures (and a RenderedTexture's scene) are dropped. | [glTF export](subsystems/gltf-export.md) |
| Mesh import | `sdk::importFile` and `x3d import` read glTF (built in) and, with the optional source-tree backends, OBJ, FBX, Collada and other Assimp formats and USD/USDA/USDC/USDZ into X3D: Transform hierarchy, IndexedTriangleSet/LineSet/PointSet with every UV set and vertex colours, Physical/Phong/Unlit materials with textures written once each, viewpoints, lights, `extras.x3d` backgrounds and fog, skins as HAnimHumanoid, morph targets and TRS, weight, material, light and camera animation as interpolators and ROUTEs. Built-in BVH import emits a joint hierarchy and an HAnimMotion. Values X3D cannot hold are clamped or approximated and reported; ior, clearcoat and the specular workflow reach a renderer only through per-material GLSL. | [Mesh import](subsystems/asset-import.md) |
| Materials and lights | Phong, Physical, and Unlit descriptors with scoped lights (also as a revisioned `LightFrame` of deduplicated per-placement sets), X3D 4.1 EnvironmentLight image-based lighting (irradiance coefficients, environment cube textures and frame, scope; [Textures](subsystems/extract-textures.md#environmentlight-x3d-41)) and render state. | [Materials and lights](subsystems/materials.md) |
| Textures | Texture descriptors, multi-UV data, cube-map images, 3D textures (PixelTexture3D, ImageTexture3D and ComposedTexture3D volumes, 3D texture coordinates and the 3D texture transform, with sampling helpers), render-to-texture descriptors for GeneratedCubeMapTexture and RenderedTexture (a separate scene with its own camera, lights, Background and Fog, a draw schedule and file output), host decoding, base-URL-aware resolver callbacks, and MovieTexture frames through a MovieDecoder callback (optional pl_mpeg MPEG-1 backend). | [Textures](subsystems/extract-textures.md) |
| Text | Scene and single-node glyph preparation, layout with host font extents, and single-atlas glyph meshes with targeted revision updates. An optional stb atlas is available, and X3D 4.1 FontLibrary fonts are listed by the extractor and loaded by the optional stb_truetype backend. | [Text](subsystems/extract-text.md) |
| Particle systems | §40 ParticleSystem simulated after each tick's cascade: every emitter (point, cone, explosion, polyline, surface, volume), force, wind and bounded physics, lifetimes and variation, colour and texture-coordinate ramps, `isActive`. Renderers read the live particles per RenderItem as raw arrays (`particleFrame`) or as a mesh for any `geometryType` (`particleMesh`); QUAD, TRIANGLE and GEOMETRY particles are hit by pointer picking, pick sensors and viewer collision, and bounds follow the live particles. Both example renderers draw them. | [Particle systems](subsystems/particles.md) |
| Volume rendering | §41 VolumeData, IsoSurfaceVolumeData and SegmentedVolumeData as box RenderItems carrying a `VolumeDesc` (data kind, resolved voxel, gradient, segment and style textures, and the full render style tree), bounds and box picking, and a reference evaluator of every render style (`traceVolume`). The CPU and OpenGL example renderers ray-march them. | [Volume rendering](subsystems/extract-volume.md) |
| Gaussian splats | X3D 4.1 GaussianSplats as point RenderItems carrying scales, orientations, opacities and spherical harmonics, sorted screen-space splats for renderers (`projectSplats`), bounds, pointer picking with `pointerEvents`, and glTF `KHR_gaussian_splatting` export and import. The CPU and OpenGL example renderers draw them. | [Gaussian splats](subsystems/extract-splats.md) |
| Author shaders | GLSL selection, resolved stage sources, and scalar, array, and texture field bindings. | [Author shaders](subsystems/shaders.md) |
| Geospatial | Context-owned projection (built-in backend, optional PROJ backend), geospatial nodes, and resolver-driven GeoLOD tiles. | [Geospatial](subsystems/geospatial.md) |
| H-Anim | Skinning, displacers (joint, humanoid, Segment and Site), motion playback, HAnimPose transitions and fractions, joint limits, skeleton validation, and import name mapping. | [H-Anim](subsystems/hanim.md), [HAnim import](subsystems/asset-import.md#hanim-import) |
| Audio | AudioBackend interface and a dependency-free BuiltinDsp implementation (mono and stereo rendering with synthesis, decoded PCM, Analyser snapshots, partitioned convolution, channel routing, and Doppler spatial sound), plus an AudioDecoder callback for `AudioClip` and `BufferAudioSource` PCM (reference WAV decoder in the source tree), and host hooks for live stream and microphone input and StreamAudioDestination output. | [Audio](subsystems/sound.md) |
| Distributed Interactive Simulation | §28 EspduTransform, TransmitterPdu, ReceiverPdu and SignalPdu read and write PDUs per `networkMode` through a host `dis::Network`; readers dead-reckon (IEEE 1278.1 algorithms 1–9) from arrival and time out after 12 s or on a deactivated appearance; writers send Entity State, Fire, Detonation, Collision, CreateEntity and RemoveEntity PDUs; DISEntityManager adds and removes entities by type mapping, up to a cap. `geoCoords` switch an EspduTransform to geocentric coordinates. Exercise filter, bounded buffers, non-finite input zeroed. `LoopbackNetwork` in the core; optional UDP backend (open-dis-cpp + asio) with multicast, relay and RTP headers. | [DIS](subsystems/dis.md) |
| Physics | PhysicsBackend interface and optional Jolt implementation: rigid bodies, all six §37 joints with motors, stops and joint outputs, contacts. | [Physics](subsystems/physics.md) |
| Asset loading | Host byte resolution with file and optional libcurl adapters, and resolver callbacks that receive the requesting node's source base URL. | [Asset loading](subsystems/system-asset-io.md) |
| Image decoding | Optional stb and Wuffs implementations of TextureResolver; both decode DDS layers, cube maps and volumes, and NRRD volumes. | [Image decoding](subsystems/system-texture-decode.md) |
| Script execution | ScriptEngine interface, Duktape implementation, optional QuickJS comparison engine, bounded script heaps, and length-preserving string fields and scene creation. | [Script execution](subsystems/system-script-sai.md) |
| SAI SDK | Portable C++20 SAI provider contract (`sai/`) with a reference backend, reference-only kernel extensions and its own UOM-driven generator; builds and installs separately from the runtime. | [SAI SDK](../sai/index.md) |
| Native SAI provider | Opt-in portable service over a bounded native node subset, with named-node discovery, presentation materials and deltas, session adoption, and queued live ROUTE addition. | [Native SAI provider](../sai/reference/native-provider.md) |
| Extensions | Opt-in registration of host-native EXTERNPROTO nodes, foreign geometry support, and physical-room and tracked-device sensors behind a separate header and target. | [Extensions](subsystems/ext-firewall.md) |

## Related

- [Seam matrix](seam-matrix.md)
