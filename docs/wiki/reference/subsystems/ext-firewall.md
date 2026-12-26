---
title: Ext firewall
summary: How binary meshes, STL, ExternalGeometry and room and device input stay out of the core, behind one directory and one CMake flag.
tags: [subsystem, ext-firewall, binary, stl, external-geometry, externproto, cave]
updated: 2026-12-25
related:
  - ../../explanation/architecture.md
  - ../../explanation/decisions/0001-ext-firewall.md
  - extract.md
  - ../../explanation/decisions/0068-room-frame-sensor-composition.md
  - ../../how-to/register-an-extension-node.md
  - ../../explanation/decisions/0083-native-extension-registration.md
---

# Ext firewall

## Purpose

The extension firewall isolates opt-in foreign geometry under `runtime/ext/`. Core headers do not include that directory. Optional resource backends live separately under `runtime/io/` and other subsystem directories. The boundary problem it solves: the VR CAVE consumer needs typed binary geometry (`PackedMesh`) routed via an `ExternalGeometry` dialect node, but the generated bindings, golden layer, and conformance gate must remain ISO 19775-1-pure.

## Behavior

- The firewall makes that containment structural: a one-way dependency (ext
  may include core; core must never include ext), an opt-in CMake flag
  (`X3D_CPP_BUILD_EXT`, default `OFF`), and a resolver seam that the embedder
  opts into explicitly at parse time.
- X3D files that use `ExternalGeometry` declare it via a standard
  `<ExternProtoDeclare>` and degrade gracefully in parsers that do not install
  the ext resolver.
- The same layer provides nonstandard physical room and tracked-device sensors
  for CAVE hosts (see [Physical room and device
  input](#physical-room-and-device-input)); they also enter through
  EXTERNPROTO URNs with portable fallbacks.

## Key files

| File / directory | Role |
|---|---|
| `runtime/ext/ExternalGeometry.hpp` | Hand-written `X3DNode` subclass — the `ExternalGeometry` dialect node; holds `url`, `bboxCenter`, `bboxSize`, `contentType`; appends inherited descriptors from `X3DNode::fields()`; `defaultContainerField()` is `"geometry"` |
| `runtime/ext/ExtensionRegistry.hpp` | Native node specifications, field mirroring, URN registration, and resolver installation and decoration |
| `runtime/ext/ExtResolver.hpp` | Built-in registration for ExternalGeometry and the versioned CAVE URNs. The ExternalGeometry interface and IS connections come from the body node's `initializeOnly` field descriptors |
| `runtime/ext/CaveSensors.hpp` | Native `TrackedDeviceSensor` and `RoomFrameSensor`, with reflected fields and ordinary output events |
| `runtime/ext/CaveProtos.hpp` | Sensor declarations and the composed `RoomGroup` declaration: Transform, auxiliary RoomFrameSensor, and three ROUTEs |
| `runtime/ext/CaveInputSystem.hpp` | Owner-thread frame submission, sensor behavior, and RoomGroup placement and input warnings |
| `runtime/ext/protos/cave-fallbacks.x3d` | Portable inactive sensor PROTOs and identity RoomGroup fallback; distribute this file with your scene |
| `runtime/ext/ExternalGeometryResolver.hpp` | `makeExternalGeometryResolver()` supplies the binary STL callback for `MeshBuildOptions::externalGeometryResolver` |
| `runtime/ext/codecs/StlReader.hpp` | Binary STL codec: `parseStlBinary(data, len)` and `parseStlBinary(vector)` — reads the 84 + N×50 byte layout, produces a non-indexed `PackedMesh` (Position + Normal, `Topology::Triangles`, `ccw=true`, `solid=true`); truncated input or a failed allocation gives an empty mesh (`noexcept`) |
| `include/x3d/ext.hpp` | Opt-in embedder façade for native extension registration, ExternalGeometry, and CAVE input |
| `runtime/ext/tests/` | Ext-gated registration, geometry, and CAVE tests (see "How it is tested") |

## Interfaces and seams

### Exposed interface

The embedder surface is exported from `include/x3d/ext.hpp` under `namespace x3d::ext`:

```cpp
// 1. Parse-time: install the EXTERNPROTO interceptor.
//    Create per-loader/world at setup, before parseDocument/parseFile.
x3d::codec::ProtoDeclarationResolver
x3d::ext::install(x3d::codec::ProtoDeclarationResolver base =
                      x3d::codec::localFileProtoResolver);

// 2. Activation constant — the URN in <ExternProtoDeclare url='…'/>
inline constexpr const char* x3d::ext::kExternalGeometryUrn =
    "urn:x3d-cpp-gen:ext:ExternalGeometry";

// 3. Extract-time: supply the host's byte callback and install the STL resolver.
x3d::sdk::SessionOptions options;
options.assetResolverWithBase = hostByteResolver;
options.meshOptions.externalGeometryResolver =
    x3d::ext::makeExternalGeometryResolver();

// 4. The node type itself (advanced use: build scenes programmatically).
class x3d::ext::ExternalGeometry : public X3DNode { … };
```

Canonical embedder usage (from the `include/x3d/ext.hpp` file header):

```cpp
#include "x3d/sdk.hpp"        // core surface — include this first
#include "x3d/ext.hpp"        // ext add-on (requires x3d_cpp::ext link)

auto resolver = x3d::ext::install();
auto doc = x3d::sdk::parseDocument(text, x3d::sdk::Encoding::XML, "", resolver);
```

### Linking the extension layer

- With `X3D_CPP_BUILD_EXT=ON`, a C++ host built with the source tree links
  `x3d_cpp::ext` beside `x3d_cpp::sdk` and includes `<x3d/ext.hpp>`.
- An install of that build puts the portable fallback at
  `share/x3d_cpp/ext/cave-fallbacks.x3d` under the default GNU install
  directories; the C library reaches the extensions through
  `x3d_load_options.extensions`.
- Copy that file beside authored scenes when distributing them.

For a confined recursive loader, decorate the factory callback:

```cpp
#include <AssetDocumentResolvers.hpp>
auto loaders = x3d::codec::assetResolversFrom(
    assets, x3d::codec::Encoding::Unknown,
    [](auto base) { return x3d::ext::install(std::move(base)); });
auto doc = x3d::sdk::parseDocument(text, encoding, baseDirectory,
                                 loaders.proto, loaders.inlineScene);
```

The decorator applies inside Inline and external PROTO documents as well as
at the top level. It delegates unrecognized URLs to the same asset policy.

### Native extension registration

Register host-owned nodes in `x3d::ext` using the following API.
[Register a native extension node](../../how-to/register-an-extension-node.md)

| API | Contract |
|---|---|
| `ExtensionNodeSpec{urn, name, factory, fields, access}` | `name` is the PROTO declaration name. `factory` returns a fresh node each time, with a stable native type name distinct from standard node types. `fields` is an optional list of reflected names in interface order. An omitted list selects every field in reflection order. An empty list selects no fields. `metadata` is never exposed, because every PROTO instance has it already. `access` optionally limits that selection to one `AccessType`. |
| `makeExtensionProto(spec)` | Builds a single-node declaration and clone factory. Each selected field mirrors its reflected name, type and access and receives a same-name IS connection. A missing name or factory, null factory result, or unknown or repeated explicit field name throws `std::invalid_argument`. |
| `ExtensionRegistry::add(spec)` | Registers the literal URN. An empty or duplicate URN throws `std::invalid_argument`. A version suffix is part of the URN. |
| `install(registry, base)` | Creates fresh declarations for the registry and returns a resolver that reuses them across calls. The first exact registered match in the URL list wins. With no match, the resolver forwards the original URL list and base URL to `base`. To include the built-in extensions, pass `install(base)` as the base. |
| `decorateProtoResolver(registry)` | Takes a registry snapshot and returns a `ProtoResolverDecorator` for `assetResolversFrom`. Each application creates a resolver with fresh declarations and wraps the asset-backed base callback. |

The interface copies defaults from readable non-node `initializeOnly` and
`inputOutput` fields. For exposed node-valued fields of those access types, the
interface starts with `NULL` for `SFNode` and an empty list for `MFNode`. IS
applies that empty value on expansion unless the instance supplies a
`fieldValue`.

### Seam points

- `ProtoDeclarationResolver` seam — `install(base)` wraps any existing `ProtoDeclarationResolver` (default: `x3d::codec::localFileProtoResolver`). The returned resolver intercepts `kExternalGeometryUrn` and returns its resolver-local `ProtoDeclaration` whose body is an `ExternalGeometry` node with four IS-wired fields (`url`, `bboxCenter`, `bboxSize`, `contentType`); it intercepts the three versioned CAVE URNs the same way. All other URL lists are forwarded to `base`. No new parameters on `parseDocument` — the existing resolver argument is the exact opt-in gap.

- `makeExternalGeometryResolver()` supplies the contextual callback for
  `ExternalGeometry` nodes. It considers non-empty `url` entries in authored
  order and asks the request's byte resolver for `.stl` candidates using
  `AssetKind::ExternalGeometry`. An accepted mesh or a Pending fetch ends the
  attempt. Other entries, failed fetches, and malformed bytes allow fallback.
  An STL candidate without a configured byte resolver returns Pending. When
  all candidates are exhausted, malformed STL takes precedence over failed
  resolution of an STL candidate. A list without non-empty entries is `Unresolved`.
  Other node types and lists containing only unsupported extensions produce
  `Unsupported`. The host byte resolver controls caching for contextual calls.
  [External geometry contract](extract-geometry.md#external-geometry)

- `makeExternalGeometryResolver(bytesResolver)` reads through the captured byte
  callback instead of the request's resolver and caches successful meshes by
  base URL plus authored URL across copies. With an empty captured callback,
  it uses the request's resolver.

- Declaration-local clone factory — each native declaration supplies `ProtoDeclaration::createNode`, and expansion passes it through `CloneContext` so `deepClone` can instantiate the native node by type name. Opting one resolver into extensions never changes another world's cloning.

### C ABI

With `X3D_CPP_BUILD_EXT`, the C adapter links `x3d_cpp::ext`.
`x3d_load_options.extensions` applies `install()` through the document's
asset loaders, and a session without an `external_geometry` handler uses
`makeExternalGeometryResolver()` with the session's resource handler or
local files. Without the flag, `extensions` returns `X3D_ERR_UNSUPPORTED`
and no ext header is compiled. See [C API](../c-api/render-feed.md#external-geometry).
A session made from such a document has the
[room and device input](room-and-device-input.md) system installed, fed by
`x3d_session_submit_room_frame`.

The same declaration can carry a host key for a private geometry format.
[Host document adaptation](../c-api/render-feed.md#host-document-adaptation)
uses the existing decorator, including for delayed Inline content.

### Data flow summary

```
X3D file
  <ExternProtoDeclare url='"urn:x3d-cpp-gen:ext:ExternalGeometry"'/>
  <Shape>
    <ProtoInstance name='ExternalGeometry'>
      <fieldValue name='url' value='"chair.stl"'/>
    </ProtoInstance>
  </Shape>
         │
         ▼  parseDocument( …, install() )
  EXTERNPROTO expansion (core machinery, no ext code)
         │  intercepts kExternalGeometryUrn → factory ProtoDeclaration
         │  IS-wires url → ExternalGeometry.url
         ▼
  ExternalGeometry node in scene graph
         │
         ▼  SceneExtractor + contextual external geometry callback
  makeExternalGeometryResolver():
    resolve the authored STL candidate through the host callback
    parseStlBinary(bytes) → PackedMesh
         ▼  validate packed slab layout and indices
  RenderItem { geometry_ext.kind = Packed, geometry_ext.packed = shared PackedMesh }
```

## Physical room and device input

The nonstandard physical-room and tracked-device sensors that live in this
layer are documented in [Room and device input](room-and-device-input.md).

## How it is tested

- Ext tests are registered only inside the `if(X3D_CPP_BUILD_EXT)` block in
  `cmake/x3d/ext.cmake`, so they are absent from the default `ctest` run.
- The `ext` preset (`build-ext/`, warnings as errors) enables the option in
  its own tree: `mise run build-ext` builds the `x3d_ext_tests` aggregate and
  runs `ctest --preset ext`.
- `mise run ci` depends on it, and the GitHub `variants` job runs the same steps.

- `x3d_c_api_doctest_c_api_feed_external` in the ext preset exercises a host XML adapter, EXTERNPROTO and Inline provenance, pending mesh buffers and the built-in STL reader.
- `x3d_c_api_doctest_c_api_room` drives a RoomGroup and a tracked wand through `x3d_session_submit_room_frame` and checks the room diagnostics and struct validation.
- `x3d_ext_stl_reader` (`runtime/ext/tests/stl_reader_test.cpp`) — binary STL layout, attributes, AABB, and malformed-input handling.
- `x3d_ext_external_geometry_node` (`runtime/ext/tests/external_geometry_node_test.cpp`) — `ExternalGeometry` defaults, accessors, reflection table, and DEF/USE inheritance.
- `x3d_ext_external_geometry_roundtrip` (`runtime/ext/tests/external_geometry_roundtrip_test.cpp`) — EXTERNPROTO expansion with `install()`, `expandedSources`, XML round-trip without a raw `<ExternalGeometry>` element, graceful degradation without `install()`, and URN delegation.
- `x3d_ext_external_geometry_e2e` (`runtime/ext/tests/external_geometry_e2e_test.cpp`) — lazy materialization to a packed `RenderItem`, ordered fallback, provenance, typed failures, and cache reuse.
- `x3d_ext_extension_registration` (`runtime/ext/tests/extension_registration_test.cpp`) — reflected field selection and defaults, exact URNs and fallback delegation, native instance expansion and runtime IS routing, and recursive Inline and EXTERNPROTO resolution.
- `x3d_stl_write_test` and `x3d_extract_oracle_test` (`tools/x3d-cli/`) — binary STL writing and the differential extraction oracle.
- `x3d_ext_cave_tests` (`runtime/ext/tests/cave_extensions_test.cpp`) is a doctest binary; each behavior is a doctest case tagged with its suite, and CMake registers one CTest case per suite (`--test-suite=<name>`):

| CTest name | Assertions |
|---|---|
| `x3d_ext_cave_proto_routes` | Native output passes through an exposed EXTERNPROTO and renamed enclosing PROTO output to a standard Transform; room-frame output routes too; native instances survive XML round-trip. |
| `x3d_ext_cave_room_same_tick` | Moving translation, rotation, and uniform scale cancel after one tick per submission, in the first snapshot and in later transform deltas; a world ray from the same room snapshot hits the fixed room child. |
| `x3d_ext_cave_tracking_lifecycle` | Loss releases buttons and zeros the joystick while preserving pose; recovery republishes state through a ROUTE; disabled and unknown devices stay inactive; disabled room sensors, re-enabling, and detach/attach work. |
| `x3d_ext_cave_invalid_room` | Shear, non-uniform or zero scale, reflection, perspective, NaN, infinity, and host-invalid frames deactivate the sensor; valid frames recover, and positive uniform scale produces reciprocal scale. |
| `x3d_ext_cave_room_placement` | Structural groups are accepted; identity Transform and Billboard ancestors warn; enclosing PROTOs, child edits, and shared placement paths remain diagnosable. |
| `x3d_ext_cave_room_rotation_order` | With the room rotated about X and the device about Y, world orientation and position match `worldFromRoom * roomFromDevice`. |
| `x3d_ext_cave_room_drift` | A float-accumulated navigation matrix with skew and column-length error beyond 1e-5 stays active and places room children within float tolerance; 5e-3 shear and 0.5% non-uniform scale are rejected. |
| `x3d_ext_cave_placement_fields` | `TransformSensor.targetObject` references, a transformed `Collision.proxy`, and an author sensor reusing the `RoomGroupFrame` DEF do not warn; a `CADFace.shape` Transform and a LayerSet layer do. |
| `x3d_ext_cave_placement_inline_same_tick` | With the Inline loader installed before CAVE input, a sensor in a freshly loaded Inline activates in its load tick. |
| `x3d_ext_cave_metadata` | Scenes that use the native or the fallback declarations validate without errors, and `metadata` given to an instance reaches the sensor, also in scenes that declare the field. |
| `x3d_ext_cave_recursive_resolver` | Native sensor declarations resolve inside an external PROTO loaded through an Inline; only document URLs reach the asset backend. |
| `x3d_ext_cave_placement_cache` | Ancestry visits across repeated updates and TRS animation; child replacement, reparenting, SFNode `Collision.proxy` edits, same-tick cascade edits, route replacement, detach, and device recovery with cached placement warnings. |
| `x3d_ext_cave_placement_idle` | An idle tick without CAVE sensors and an update without RoomGroup anchors perform zero ancestry visits. |
| `x3d_ext_cave_placement_inline` | Deferred Inline and enclosing-PROTO RoomGroups enroll, unload drops borrowed warnings and releases nodes, and reload diagnoses the new placement. |
| `x3d_ext_cave_placement_geolod` | GeoLOD child-tile arrival enrolls RoomGroups; retirement releases old anchors and warnings; returning to the tile rebuilds warnings. |
| `x3d_ext_cave_input_diagnostics` | Rejection messages identify room or device input, distinguish transform and sample failures, and clear on recovery. |
| `x3d_ext_cave_fallback` | The file resolver reads fallback fragment URLs without ext interception; no native sensors appear, output ROUTEs remain legal, children extract at identity room placement, and the fallback XML round-trips. |

`x3d_ext_embed_example` builds `examples/embed_minimal/ext.cpp`, which resolves
a native declaration and reads the fallback PROTOs from `runtime/ext/protos`.
An install of an ext-enabled build puts `cave-fallbacks.x3d` in
`share/x3d_cpp/ext`.

## Related

- [ADR-0001: External-Code Firewall](../../explanation/decisions/0001-ext-firewall.md)
- [ADR-0068: Room-frame sensor composition](../../explanation/decisions/0068-room-frame-sensor-composition.md)
- [ADR-0083: Native extension registration through EXTERNPROTO resolvers](../../explanation/decisions/0083-native-extension-registration.md)
- [Architecture](../../explanation/architecture.md)
- [Extract subsystem](extract.md)
- [GitHub Project](https://github.com/users/delta9000/projects/2)
