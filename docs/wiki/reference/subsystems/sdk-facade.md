---
title: SDK facade
summary: The SDK umbrella and focused headers for documents, model import, extraction and sessions.
tags: [subsystem, sdk, facade, public-api]
updated: 2026-12-25
related:
  - ../../explanation/architecture.md
  - cli-suite.md
  - ../../explanation/decisions/0001-ext-firewall.md
  - ../gates.md
---

# SDK facade

Link `x3d_cpp::sdk` and include the header for the operations you use.
Every header below includes the document operations in `x3d::sdk`.

| Header | SDK surface |
|---|---|
| `x3d/document.hpp` | Parse, load, validate, check profile fit and serialize documents |
| `x3d/import.hpp` | Import models and resolve inline meshes |
| `x3d/extract.hpp` | Inspect nodes, drive an execution context, extract render items, prepare glyphs and write glTF |
| `x3d/session.hpp` | Use the extraction API, run a session with interaction, physics and Script options, and access node paths and typed field values |
| `x3d/sdk.hpp` | All of the above plus `SceneBuilder`, range and version checks and H-Anim |

### Which namespace a name is in

| Namespace | Holds |
|---|---|
| `x3d::sdk` | The names a host uses: loading, sessions, input, every type that the render feed or a session returns, and the resource callbacks |
| `x3d::core` | Field value types: `SFVec3f`, `SFRotation`, `MFString` |
| `x3d::nodes` | Node classes, one header each: `x3d/nodes/Transform.hpp` |
| `x3d::runtime`, `x3d::codec` | Where `x3d::sdk` takes its names from. Named here only: optional backends, such as a font or image decoder, `BrowserState` and `RenderingProperties`, and the types of [batch edits](../runtime-session.md#live-scene-edits) (`SceneEdit`, `NodeSlot`, `SceneTextProblem`, `AuthoredScene`) |

The examples write `namespace sdk = x3d::sdk;`. Those on the reference pages
are compiled and run by the `x3d_sdk_reference_examples` test.

## Loading and execution

Use `parseFile` for local-file loading or `parseDocument` with explicit
resolvers for host-controlled loading. See [Parse readers](parse-readers.md).

`RuntimeSession::create` owns a document, context, and extractor and attaches
the standard runtime by default. Its signatures, configuration defaults and
accessors are in [RuntimeSession and SessionOptions](../runtime-session.md).
Call `fullSnapshot()` once, then `tick(now)` and `delta()` from the host loop.
Low-level `X3DExecutionContext` and
`SceneExtractor` remain available. See [Execution context](execution-context.md)
and [extraction](extract.md) for lifetime, mutation, and delta contracts.

`sdk::PhysicsOptions` (`SessionOptions::physics`) attaches §37 physics, and
`sdk::PhysicsSystem::bodyState` returns an `sdk::BodyState`. The Jolt engine
is in `x3d/physics.hpp` (`sdk::JoltBackend`, `sdk::JoltOptions`,
`sdk::makeJoltBackend`), linked through `x3d_cpp::physics_jolt`. See
[Physics](physics.md#in-a-session).

`sdk::ScriptOptions` (`SessionOptions::scripts`) attaches an
`sdk::ScriptSystem` that runs the scene's Script nodes on the given engines. See
[Scripts in a session](../runtime-session.md#scripts-in-a-session).

`sdk::InteractionOptions` selects pointing sensors, Anchors and navigation.
`sdk::InteractionTargets` is the result of the pick-based query described in
[Host-owned navigation](system-pointing.md#host-owned-navigation).

An execution session can resume pending EXTERNPROTO attachments during ticks,
including instances inside active PROTOs and mounted Inlines. The C facade
exposes deferred loading alongside the resource callback.

## Resource interfaces

Applications supply resource policy through these interfaces:

| Interface | Contract reference |
|---|---|
| AssetResolver | [Byte loading](system-asset-io.md) |
| AnchorActivationHandler | [Anchor handoff](../runtime-session.md#anchor-activation) |
| TextureResolver | [Image decoding](system-texture-decode.md) |
| FontMetrics | [Glyph metrics](system-font-metrics.md) |
| `textGlyphRequests`, `textGlyphRequest` | [Glyph preparation](extract-text.md#glyph-preparation) |
| ScriptEngine | [Script execution](system-script.md) |
| PhysicsBackend | [Rigid-body physics](physics.md) |
| GeoProjection | [Context-owned geospatial conversion](geospatial.md) |
| AudioBackend | [Sound](sound.md) |
| MovieDecoder | [Movies](extract-textures.md#movies) |

`AssetResolverWithBase` and `TextureResolverWithBase` are experimental
variants that receive the requesting node's source base URL with the authored
URL. See [ADR-0063](../../explanation/decisions/0063-resolver-base-urls.md).

`sdk::AnchorActivation` carries `sdk::ResourceRequest` candidates. The
session reports missed viewpoint targets as `sdk::ResourceDiagnostic` entries.

Not every resource implementation is re-exported by `sdk.hpp`; optional
backend factories have their own headers and build options.

## Package boundaries

`x3d_cpp::authoring` and `x3d/authoring.hpp` provide nodes, the document model,
`SceneBuilder`, and writers without simulation or extraction. See
[Authoring and SceneBuilder](authoring.md#scenebuilder). `sdk.hpp` re-exports the builder as
`sdk::SceneBuilder`.

`x3d_cpp::import` includes the glTF, BVH and splat backends. `x3d/import.hpp` exposes
`sdk::importer`, `sdk::importFile`, `sdk::ImportOptions` and `sdk::ImportResult`. The
Assimp and USD backends are source-tree libraries. See [Mesh import](asset-import.md).

Extensions use `x3d/ext.hpp` and the separate opt-in extension target.
See [the extension firewall](ext-firewall.md).

## Node inspection

The experimental `sdk::forEachNode(scene, visit)` and
`sdk::readField<T>(node, name)` let a host discover nodes and read field values
without naming runtime helpers. See
[ADR-0071](../../explanation/decisions/0071-public-node-inspection.md).

```cpp
--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:node-inspection"
```

- The walk visits each node identity once, before its children, starting with
  scene roots and then PROTO peers.
- It follows generated SFNode/MFNode fields in reflection order, including
  inactive branches and loaded Inline children.
- Shared nodes and cycles are guarded; nulls are skipped.
- It does not fetch resources or visit uninstantiated PROTO declarations or
  author-declared Script fields.
- Callback pointers are borrowed: don't change the graph during the walk or
  keep pointers after their nodes are removed.
- This enumerates node identities, not rendered placements.
- `readField<T>` returns an owned `std::optional<T>` copy through the
  generated reflected getter.
- Missing or unreadable fields and exact C++ type mismatches return `nullopt`.
- Empty strings and false booleans are present values.
- Names are exact X3D field names, without ROUTE aliases, and no numeric or
  enum-token conversion is applied.
- Getter and copy exceptions propagate.
- Author-declared Script fields stay on the context-aware Script APIs (`SaiContext`, the author-field store).
- The `x3d_sdk_node_inspection` test
  (`include/x3d/tests/sdk_node_inspection_test.cpp`) covers both functions.

## Validation and loading

`sdk::validate`, `ValidationReport`, `Diagnostic`, `fittingProfile`,
`profileShortfalls`, `isValidDefName`, `loadFile`, `loadDocument` and
`LoadResult` are described in [Validation](validation.md). `sdk::ParseLimits`,
`ParseResourceLimitError`, `Budget` and `OperationCancelled` are described in
[Parsing](parse-readers.md).

## Typed field values

`sdk::FieldValue` (`runtime/FieldValue.hpp`, [ADR-0095](../../explanation/decisions/0095-typed-field-value.md))
holds a value of any X3D field type, tagged with its `X3DFieldType`, so a host that
handles values generically needs one switch instead of an `any_cast` per C++ type.

| Call | Contract |
|---|---|
| `FieldValue(type)` | The type's default value |
| `FieldValue::of(type, v)` | `v` as a value of `type`; throws `invalid_argument` when `v` is not the type's storage type |
| `get<T>()`, `type()`, `isMF()` | The stored value when `T` is the storage type (SFTime and SFDouble both store `double`; SFString and SFEnum both store `std::string`; MFEnum stores one token per element) |
| `floats()`, `doubles()` | Float or double tuple types (scalars, vectors, colours, rotations, quaternions, matrices, SF and MF) as one flat span aliasing the storage |
| `toAny()`, `fromAny(type, any)` | Conversion to and from the reflection thunks' `std::any` |
| `sdk::findField(node, name)` | The reflected `FieldInfo` for an X3D field name, or null; pass it to `readFieldValue` |
| `sdk::readFieldValue(node, info)` | A reflected field's current value, enum fields as tokens |
| `ctx.writeField(node, field, FieldValue)`, `ctx.postEvent(node, field, FieldValue)` | As the `std::any` overloads, plus `TypeMismatch` when `type()` differs from the declared field type |
| `FieldEvent::fieldValue()` | A listener's delivered value as a `FieldValue` |
| `sdk::parseFieldValue(type, text)`, `sdk::formatFieldValue(v)` | The strict text codec ([codecs](codecs-writers.md#strict-text-codec)) |

The C++ SDK is a source-level interface for code built with the runtime. Hosts
outside the source tree use the [C API](../c-api/index.md), which lists the
[C++ SDK features without a C entry point](../c-api/index.md#c-sdk-features-without-a-c-entry-point)
([ADR-0122](../../explanation/decisions/0122-api-roles.md)).

The public headers are in `include/x3d/`. The CMake targets are defined
in `cmake/x3d/libraries.cmake`. The [native host contract](../native-host-contract.md)
describes the experimental render-feed boundary.

## Related

- [Architecture](../../explanation/architecture.md)
- [CLI suite](cli-suite.md)
- [ADR-0001: External-Code Firewall](../../explanation/decisions/0001-ext-firewall.md)
- [Gate system](../gates.md)
