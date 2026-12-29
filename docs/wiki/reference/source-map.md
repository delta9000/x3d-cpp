---
title: Source map
summary: Where to look for each kind of question, and the primary source paths behind every subsystem page.
tags: [reference]
updated: 2026-12-12
related: []
---

# Source map

## Where to look

| Question | Source |
|---|---|
| What does the standard require? | Versioned ISO prose and the UOM metadata |
| Where is the behavior implemented? | Current C++ source |
| How does a subsystem work? | The subsystem page, found through the table below |
| Why was a design chosen? | The decision records (ADRs) |
| What conformance gaps remain? | The [findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml) and the generated [node reference](nodes/index.md) |
| What can I run? | `mise tasks`, described in [Build and mise tasks](build-and-tasks.md) |
| Which docs might a code change affect? | The pages that cite the changed files, found by grep, then source review |

The old dated specs and plans are at
[commit db23737](https://github.com/delta9000/x3d-cpp/tree/db23737f43f9ec16d983583834c40c70c810bf63/docs).

## Subsystem sources

| Subsystem page | Primary sources |
|---|---|
| [generator](subsystems/generator.md) | `src/x3d_cpp_gen/` |
| [templates](subsystems/templates.md) | `src/x3d_cpp_gen/templates/` |
| [generated-bindings](subsystems/generated-bindings.md) | `generated_cpp_bindings/` |
| [scene-graph](subsystems/scene-graph.md) | `runtime/X3DScene.hpp`, `runtime/X3DScene.cpp`, `runtime/X3DDocument.hpp`, `runtime/X3DRuntime.hpp`, `runtime/scene/` |
| [hanim](subsystems/hanim.md) | `runtime/hanim/`, `runtime/extract/SceneExtractor.cpp`, `runtime/extract/SkinBindings.cpp`, `runtime/extract/RenderPlacement.hpp` |
| [reflection](subsystems/reflection.md) | `src/x3d_cpp_gen/emit/`, `runtime/X3DRangeValidate.hpp`, `runtime/X3DRangeValidate.cpp` |
| [execution-context](subsystems/execution-context.md) | `runtime/events/X3DExecutionContext.hpp`, `runtime/events/X3DExecutionContext.cpp`, `runtime/events/X3DSceneBridge.hpp` |
| [activation-ownership](subsystems/activation-ownership.md) | `runtime/events/X3DExecutionContext.hpp` |
| [dirty-bounds-transform](subsystems/dirty-bounds-transform.md) | `runtime/scene/` |
| [codecs-writers](subsystems/codecs-writers.md) | `runtime/codecs/`, `runtime/FieldValue.hpp`, `runtime/FieldValue.cpp` |
| [canonical-xml](subsystems/canonical-xml.md) | `runtime/codecs/CanonicalXmlWriter.hpp`, `runtime/codecs/CanonicalXmlWriter.cpp`, `runtime/codecs/XmlGraphBuilder.cpp` |
| [parse-readers](subsystems/parse-readers.md) | `runtime/parse/`, `runtime/X3DAuthoredScalarFields.hpp`, `runtime/X3DVersionFit.hpp`, `runtime/X3DVersionFit.cpp` |
| [asset-loader-policy](subsystems/asset-loader-policy.md) | `runtime/parse/` |
| [proto-expand](subsystems/proto-expand.md) | `runtime/X3DProtoExpand.hpp`, `runtime/X3DProtoExpand.cpp`, `runtime/X3DProtoClone.hpp`, `runtime/X3DProto.hpp`, `runtime/parse/X3DProtoResolver.hpp` |
| [inline-expand](subsystems/inline-expand.md) | `runtime/InlineExpand.hpp`, `runtime/InlineExpand.cpp`, `runtime/events/InlineRuntimeSystem.hpp`, `runtime/events/InlineRuntimeSystem.cpp`, `runtime/X3DImportExport.hpp` |
| [event-cascade](subsystems/event-cascade.md) | `runtime/events/X3DEventCascade.hpp`, `runtime/events/X3DEventCascadeDecl.hpp`, `runtime/events/X3DEventCascade.cpp`, `runtime/events/X3DEventGraph.hpp`, `runtime/events/X3DFieldAddress.hpp` |
| [ROUTEs](subsystems/routes.md) | `runtime/X3DRoute.hpp`, `runtime/DynamicField.hpp`, `runtime/DynamicField.cpp` |
| [system-time](subsystems/system-time.md) | `runtime/events/TimeSensorSystem.hpp`, `runtime/events/X3DTimeDependentSystem.hpp` |
| [system-interpolators](subsystems/system-interpolators.md) | `runtime/events/InterpolatorSystem.hpp`, `runtime/math/Interpolation.hpp`, `runtime/events/SplineInterpolatorSystem.hpp`, `runtime/events/SplineInterpolation.hpp`, `runtime/events/InterpolatorRegistration.hpp` |
| [system-followers](subsystems/system-followers.md) | `runtime/events/FollowerSystem.hpp`, `runtime/events/FollowerArith.hpp`, `runtime/events/FollowerRegistration.hpp` |
| [Geospatial](subsystems/geospatial.md) | `runtime/math/GeoProjection.hpp`, `runtime/math/GeoFrame.hpp`, `runtime/geometry/GeoNodes.hpp`, `runtime/io/proj/` |
| [system-eventutility](subsystems/system-eventutility.md) | `runtime/events/EventUtilitySystem.hpp` |
| [system-viewdependent](subsystems/system-viewdependent.md) | `runtime/events/ViewDependentSystem.hpp`, `runtime/events/ViewDependentSystem.cpp`, `runtime/scene/Billboard.hpp`, `runtime/scene/LODSelection.hpp`, `runtime/extract/SceneExtractor.cpp` |
| [system-viewpointbind](subsystems/system-viewpointbind.md) | `runtime/events/ViewpointBindSystem.hpp`, `runtime/scene/BindingSystem.hpp`, `runtime/scene/BindingStack.hpp`, `runtime/events/ViewpointMarks.hpp`, `runtime/events/ViewpointOffset.hpp` |
| [system-navigation](subsystems/system-navigation.md) | `runtime/events/NavigationSystem.hpp`, `runtime/events/HeadPose.hpp` |
| [system-pointing](subsystems/system-pointing.md) | `runtime/events/PointingSensorSystem.hpp`, `runtime/events/PointingSensorSystem.cpp`, `runtime/events/AnchorSystem.hpp`, `runtime/events/X3DSceneBridge.hpp`, `runtime/events/PointerState.hpp`, `runtime/events/drag/`, `runtime/scene/PickSystem.hpp` |
| [system-keydevice](subsystems/system-keydevice.md) | `runtime/events/KeyDeviceSensorSystem.hpp`, `runtime/events/KeyState.hpp` |
| [system-loadsensor](subsystems/system-loadsensor.md) | `runtime/events/LoadSensorSystem.hpp`, `runtime/io/file/FileResolver.hpp` |
| [system-script](subsystems/system-script.md) | `runtime/script/` |
| [system-asset-io](subsystems/system-asset-io.md) | `runtime/AssetResolver.hpp`, `runtime/io/` |
| [system-texture-decode](subsystems/system-texture-decode.md) | `runtime/geometry/TextureResolver.hpp`, `runtime/extract/MultiFormatTextureResolver.hpp`, `runtime/io/stb/`, `runtime/io/wuffs/` |
| [system-font-metrics](subsystems/system-font-metrics.md) | `runtime/geometry/FontMetrics.hpp`, `runtime/io/stbtt/`, `runtime/io/tests/font_metrics_tests.cpp` |
| [sensors](subsystems/sensors.md) | `runtime/events/X3DSystem.hpp` |
| [extract](subsystems/extract.md) | `runtime/extract/SceneExtractor.hpp`, `runtime/extract/SceneExtractor.cpp`, `runtime/extract/SceneExtractorQueries.cpp`, `runtime/extract/scene_extractor/SceneExtractorDetail.hpp`, `runtime/extract/MeshCache.cpp`, `runtime/extract/RenderPlacement.hpp`, `runtime/geometry/MeshBuilder.hpp`, `runtime/geometry/PackedMesh.hpp`, `runtime/geometry/RenderItem.hpp`, `runtime/geometry/RenderItem.cpp`, `runtime/geometry/RenderItemRefs.hpp`, `runtime/geometry/RenderItemMesh.hpp`, `runtime/geometry/RenderItemView.hpp`, `runtime/geometry/RenderItemShader.hpp`, `runtime/extract/CameraFit.hpp` |
| [extract-deltas](subsystems/extract-deltas.md) | `runtime/extract/SceneExtractor.cpp`, `runtime/extract/SceneExtractorDelta.cpp`, `runtime/extract/SceneExtractorScopedUpdates.cpp`, `runtime/extract/scene_extractor/SceneExtractorDetail.hpp`, `runtime/geometry/RenderItem.hpp`, `runtime/geometry/RenderItemRefs.hpp` |
| [layout](subsystems/layout.md) | `runtime/scene/LayoutFrames.hpp`, `runtime/extract/SceneExtractor.cpp`, `runtime/extract/RenderPlacement.hpp`, `runtime/scene/PickSystem.cpp`, `runtime/events/X3DExecutionContext.hpp` |
| [layering](subsystems/layering.md) | `runtime/scene/Layering.hpp`, `runtime/extract/SceneExtractor.cpp`, `runtime/extract/SceneExtractorQueries.cpp`, `runtime/extract/RenderPlacement.hpp`, `runtime/geometry/RenderItem.hpp`, `runtime/geometry/RenderItemView.hpp`, `runtime/geometry/RenderItem.cpp`, `runtime/scene/BindingSystem.hpp`, `runtime/scene/PickSystem.cpp` |
| [extract-geometry](subsystems/extract-geometry.md) | `runtime/geometry/MeshBuilder.hpp`, `runtime/geometry/MeshBuilder.cpp`, `runtime/geometry/NurbsEval.hpp`, `runtime/geometry/NurbsEval.cpp`, `runtime/geometry/ConstrainedTriangulation.hpp`, `runtime/geometry/PackedMeshView.hpp` |
| [extract-volume](subsystems/extract-volume.md) | `runtime/extract/Volume.hpp`, `runtime/extract/VolumeTrace.hpp`, `runtime/extract/VolumeTrace.cpp`, `runtime/extract/SceneExtractor.cpp`, `runtime/extract/RenderPlacement.hpp` |
| [particles](subsystems/particles.md) | `runtime/events/ParticleSystemSim.hpp`, `runtime/geometry/Particles.hpp`, `runtime/geometry/Particles.cpp`, `runtime/extract/SceneExtractor.cpp`, `runtime/extract/RenderPlacement.hpp` |
| [dis](subsystems/dis.md) | `runtime/dis/`, `runtime/events/DisSystem.hpp`, `runtime/io/dis/` |
| [gltf-export](subsystems/gltf-export.md) | `runtime/extract/GltfWriter.hpp`, `runtime/extract/GltfWriter.cpp` |
| [extract-textures](subsystems/extract-textures.md) | `runtime/events/TextureExtract.hpp`, `runtime/events/TextureExtract.cpp`, `runtime/geometry/TextureResolver.hpp`, `runtime/extract/MaterialSystem.hpp`, `runtime/extract/MaterialSystem.cpp`, `runtime/extract/LightSystem.hpp`, `runtime/extract/LightSystem.cpp`, `runtime/extract/SceneExtractor.cpp`, `runtime/extract/SceneTextures.cpp`, `runtime/extract/RenderPlacement.hpp` |
| [extract-text](subsystems/extract-text.md) | `runtime/geometry/TextExtract.hpp`, `runtime/extract/TextGlyphRequest.hpp`, `runtime/extract/TextGlyphRequest.cpp`, `runtime/geometry/TextLayout.hpp`, `runtime/geometry/FontMetrics.hpp` |
| [extract-topology](subsystems/extract-topology.md) | `runtime/geometry/Topology.hpp`, `runtime/geometry/RenderItemMesh.hpp` |
| [ext-firewall](subsystems/ext-firewall.md) | `runtime/ext/`, `runtime/ext/ExtensionRegistry.hpp`, `include/x3d/ext.hpp` |
| [room-and-device-input](subsystems/room-and-device-input.md) | `runtime/ext/`, `include/x3d/ext.hpp` |
| [math](subsystems/math.md) | `runtime/math/` |
| [sdk-facade](subsystems/sdk-facade.md) | `include/x3d/sdk.hpp`, `include/x3d/document.hpp`, `include/x3d/import.hpp`, `include/x3d/extract.hpp`, `include/x3d/session.hpp` |
| [python-c-api](subsystems/python-c-api.md) | `adapters/c_api/python/x3d_c/`, `adapters/c_api/python/generate.py` |
| [rust-crate](subsystems/rust-crate.md) | `adapters/c_api/rust/` |
| [cli-suite](subsystems/cli-suite.md) | `tools/x3d_cli.cpp` (dispatch), `tools/x3d_cli/` (handlers and shared helpers), `tools/x3d-cli/` (support code and tests) |
| [x3drc-server](subsystems/x3drc-server.md) | `adapters/x3drc/`, `cmake/x3d/x3drc.cmake` |
| [conformance-infra](subsystems/conformance-infra.md) | `scripts/conformance_view.py`, `src/x3d_cpp_gen/conformance/`, `docs/conformance/`, `tools/corpus_sweep.cpp` |
| [Scene suite](scene-suite.md) | `tests/scenes/`, `tools/scene_run*.cpp`, `scripts/scene_suite.py` |
| [Spec models](spec-models/index.md) | `tests/spec_models/`, `scripts/spec_oracle.py` |
| [physics](subsystems/physics.md), [contacts](subsystems/physics-contacts.md) | `runtime/physics/` |
| [Jolt physics backend](subsystems/physics-jolt.md) | `runtime/physics/jolt/` |
| [sound](subsystems/sound.md) | `runtime/sound/` |
| [materials](subsystems/materials.md) | `runtime/extract/MaterialSystem.hpp`, `runtime/extract/MaterialSystem.cpp`, `runtime/geometry/RenderItem.hpp`, `runtime/geometry/RenderItem.cpp`, `runtime/geometry/RenderItemShader.hpp` |
| [shaders](subsystems/shaders.md) | `runtime/events/ShaderExtract.hpp`, `runtime/events/ShaderExtract.cpp`, `runtime/extract/ShaderDataUrl.cpp`, `runtime/events/ShaderSystem.hpp`, `runtime/extract/ShaderUniformVocabulary.hpp`, `runtime/extract/ShaderBindingPlan.hpp`, `runtime/geometry/RenderItem.hpp`, `runtime/geometry/RenderItemShader.hpp` |
| [asset-import](subsystems/asset-import.md) | `runtime/import/`, `cmake/x3d/import.cmake` |
| [authoring](subsystems/authoring.md) | `include/x3d/authoring.hpp`, `runtime/SceneBuilder.hpp`, `scripts/authoring-footprint.sh` |
