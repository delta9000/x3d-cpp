---
title: Seam matrix
summary: Interfaces, available implementations, and contract tests.
tags: [seam, reference]
updated: 2026-12-23
related: []
---

# Seam matrix

This matrix lists implementations and tests in the source tree. Optional tests
require their backend flags and `X3D_CPP_BUILD_TESTS`. Contract and parity tests
cover their fixtures, not every X3D obligation. Conformance status belongs in
`docs/conformance/findings.yaml`; subsystem pages own behavior details.

| Seam | Interface policy | Implementations | Contract or comparison tests |
|---|---|---|---|
| ScriptEngine | Stable abstract backend contract | QuickJS; optional Duktape | `x3d_quickjs_swap` |
| AssetResolver | Stable callback | Confined local files; optional curl HTTP/FTP | `x3d_fileresolver_test`, `x3d_assetresolver_swap` |
| External geometry | C++ request callback and versioned [C handler](c-api/render-feed.md#external-geometry) | Binary STL in ext, host-decoded packed geometry | `x3d_ext_external_geometry_e2e`, `x3d_c_api_doctest_c_api_feed_external` (ext preset) |
| PhysicsBackend | Experimental | Optional Jolt | `x3d_physics_jolt`, `x3d_physics_system`, `x3d_physics_session`, `x3d_physics_edit` |
| AudioBackend | Stable abstract backend contract | BuiltinDsp | `x3d_sound_system`, `x3d_sound_immersive_classic` and focused DSP tests |
| AudioDecoder | Stable callback | Reference WAV decoder; optional MP3 through the system libmpg123 | `x3d_sound_immersive_wav_decoder`, `x3d_mpg123_tests` |
| FontMetrics | Stable callback | Monospace stub; optional stb_truetype metrics and atlas | `x3d_text_tests`, `x3d_text_atlas_tests` |
| TextureResolver | Stable callback | Optional stb_image, Wuffs and KTX2 (Basis Universal) | `x3d_texture_tests` |
| GeoProjection | Frozen mathematical interface; context-owned | Built-in ellipsoid conversion; optional PROJ | `x3d_geometry_scene` (`geo_projection_test.cpp`), `x3d_proj_geo_swap` |
| MovieDecoder | Stable callback | Optional pl_mpeg MPEG-1 | `x3d_movie_tests` |
| ImportSource | Experimental abstract backend; registry by priority | Built-in cgltf glTF, BVH and splat captures; optional Assimp and tinyusdz USD | `x3d_import` (glTF round-trip oracle and BVH playback), `x3d_import_assimp` (agreement with glTF on `twobox.glb`, round trips), `x3d_import_usd` |
| RenderDelta | Experimental in-process feed | CPU, OpenGL, SVG and native-host examples in C++; browser WebGPU and native wgpu hosts through the C API | `x3d_native_host_contract` and example suites |

## ScriptEngine

The differential suite runs authored scripts through QuickJS and Duktape and
compares observable traces. It does not establish every scripting
requirement. See [ADR-0022](../explanation/decisions/0022-scriptengine-second-backend-swap-test.md)
and [Script runtime](subsystems/system-script.md).

## AssetResolver

File and curl resolvers return bytes through one callback. The curl contract
test uses an in-process HTTP server. See
[ADR-0023](../explanation/decisions/0023-assetresolver-second-backend-swap-test.md) and
[Asset IO](subsystems/system-asset-io.md).

The optional `AssetResolverWithBase(url, kind, baseUrl)` callback passes the
requesting node's source base alongside the authored URL for LoadSensor byte
fetches. It sits beside the stable callback and does not change it; the
comparison tests above cover the plain callback only. See
[ADR-0063](../explanation/decisions/0063-resolver-base-urls.md).

## PhysicsBackend

Jolt is enabled with `X3D_CPP_BUILD_PHYSICS`. The core interface and optional
backend are described in [ADR-0019](../explanation/decisions/0019-physics-seam.md) and
[Physics](subsystems/physics.md).

## AudioBackend

BuiltinDsp supplies the dependency-free implementation. Sound tests check graph
behavior and samples. See [ADR-0020](../explanation/decisions/0020-sound-seam.md), the
[backend amendment](../explanation/decisions/0026-audiobackend-second-backend-swap-test.md),
and [Sound](subsystems/sound.md).

## FontMetrics

The default stub supplies advances; stb_truetype supplies metrics and a glyph
atlas when configured. See
[ADR-0025](../explanation/decisions/0025-fontmetrics-second-backend-swap-test.md) and
[Font metrics](subsystems/system-font-metrics.md).

## TextureResolver

- The comparison suite checks decoded pixels from stb_image and Wuffs on
  shared fixtures.
- Format routing and lifecycle are described in
  [ADR-0024](../explanation/decisions/0024-textureresolver-second-backend-swap-test.md)
  and [Texture decode](subsystems/system-texture-decode.md).
- The optional `TextureResolverWithBase(url, baseUrl)` callback receives the
  node's source base with the authored URL; it does not change the stable
  callback.
- See [ADR-0063](../explanation/decisions/0063-resolver-base-urls.md).

## GeoProjection

PROJ tests compare numeric conversions with explicit tolerances. Each context
retains one immutable projection. See
[ADR-0053](../explanation/decisions/0053-geo-projection-seam.md),
[ADR-0058](../explanation/decisions/0058-context-owned-geo-projection.md), and
[Geospatial](subsystems/geospatial.md).

## MovieDecoder

The pl_mpeg tests check decoder lifecycle and resolver composition. See
[ADR-0041](../explanation/decisions/0041-moviedecoder-seam-royalty-free-defaults.md). The SDK
does not fetch movie bytes; hosts that do can resolve relative URLs against
`TextureRef::baseUrl`.

## RenderDelta

The native-host example checks a CPU mirror of the in-process feed. It does not validate a Vulkan or CAVEOS
renderer. See [ADR-0015](../explanation/decisions/0015-extraction-pull-per-path.md) and
[Native host integration](native-host-contract.md).

Switch and LOD selection changes keep unaffected placement IDs and mesh
references, and `lightsChanged` is set only when the published light list
differs. See [ADR-0069](../explanation/decisions/0069-selection-deltas-and-cheap-ticks.md).
