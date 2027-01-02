# cmake/x3d/libraries.cmake — compiled node + runtime libraries and the x3d::sdk facade.

# Compile generated reflection definitions and the node factory once.
file(GLOB X3D_CPP_NODE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/generated_cpp_bindings/x3d/nodes/*.cpp")

# Exclude the generated smoke program: its main() is not a node definition.
set(_x3d_generated_test_source
    "${CMAKE_CURRENT_SOURCE_DIR}/generated_cpp_bindings/x3d/nodes/test.cpp")
list(REMOVE_ITEM X3D_CPP_NODE_SOURCES "${_x3d_generated_test_source}")

# Shared runtime libraries shorten relinks in this checkout. A project that adds
# x3d-cpp with add_subdirectory or FetchContent links it statically by default,
# and an install needs the static build (ADR-0127).
if(WIN32 OR NOT PROJECT_IS_TOP_LEVEL)
    set(_x3d_shared_nodes_default OFF)
else()
    set(_x3d_shared_nodes_default ON)
endif()
option(X3D_CPP_SHARED_NODES
    "Build the node and runtime libraries as shared libraries (build tree only; cmake --install needs OFF)"
    ${_x3d_shared_nodes_default})
unset(_x3d_shared_nodes_default)

if(X3D_CPP_SHARED_NODES)
    if(WIN32)
        message(FATAL_ERROR
            "X3D_CPP_SHARED_NODES=ON is unsupported on Windows because the C++ runtime exceeds the DLL export table limit of 65,535 symbols.")
    endif()
    set(_x3d_node_library_type SHARED)
else()
    set(_x3d_node_library_type STATIC)
endif()

add_library(x3d_cpp_nodes ${_x3d_node_library_type} ${X3D_CPP_NODE_SOURCES})
add_library(x3d_cpp::nodes ALIAS x3d_cpp_nodes)

# Unity builds share framework-header parsing across generated node sources.
set_target_properties(x3d_cpp_nodes PROPERTIES UNITY_BUILD ON)
if(MSVC)
    # Unity batches of generated nodes exceed the default COFF section count.
    target_compile_options(x3d_cpp_nodes PRIVATE /bigobj)
endif()
target_link_libraries(x3d_cpp_nodes PUBLIC x3d_cpp_node_headers)
target_compile_features(x3d_cpp_nodes PUBLIC cxx_std_20)

# Compiled hand-written runtime layers. They follow the generated node
# library's linkage mode so an implementation graph is either entirely shared
# or entirely static. Mixing modes can absorb the same generated symbols into
# multiple DSOs.
add_library(x3d_cpp_authoring_runtime ${_x3d_node_library_type}
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/X3DScene.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/SceneBuilder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/FieldValueIO.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/FromChars.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/UrlLists.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/Utf8.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/ChildOrder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/XmlGraphBuilder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/XmlWriter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/JsonWriter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/VrmlWriter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/Vrml97Writer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/CanonicalXmlWriter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/DynamicField.cpp"
    # Shader sources and imported buffers share the data URL decoder.
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/ShaderDataUrl.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/FieldValue.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/X3DRangeValidate.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/X3DScene.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/HAnimNames.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/ProfileFit.cpp")
add_library(x3d_cpp::authoring_runtime ALIAS x3d_cpp_authoring_runtime)
target_link_libraries(x3d_cpp_authoring_runtime PUBLIC x3d_cpp::nodes x3d_cpp_authoring_headers)
# Its sources reach further (hanim, scene); consumers do not.
target_link_libraries(x3d_cpp_authoring_runtime PRIVATE x3d_cpp_headers)
target_compile_features(x3d_cpp_authoring_runtime PUBLIC cxx_std_20)

set(_x3d_scene_extractor_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/MeshBoxes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/PlacementVisibility.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/LightScopes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/PlacementOrder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/MeshCache.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/PublishedViewState.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SceneTextures.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SkinBindings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/BaseUrls.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GeometryVersions.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SceneExtractor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SceneExtractorDelta.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SceneExtractorQueries.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SceneExtractorScopedUpdates.cpp")

set(_x3d_mesh_builder_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/GeometryContent.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBudget.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderAttributes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderComposed.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderElevationGrid.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderExtrusion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderGeometry2D.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderLinesAndPoints.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderNurbs.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/MeshBuilderPrimitives.cpp")

# Built-in DSP backend sources, shared with the C ABI and web targets.
set(_x3d_builtin_dsp_nodes
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/dsp/BuiltinDspBackendAnalysis.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/dsp/BuiltinDspBackendProcessing.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/dsp/BuiltinDspBackendSources.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/dsp/BuiltinDspBackendSpatial.cpp")
set(_x3d_builtin_dsp_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/dsp/BuiltinDspBackend.cpp"
    ${_x3d_builtin_dsp_nodes})

add_library(x3d_cpp_runtime ${_x3d_node_library_type}
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/X3DParse.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/BrowserServices.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/ScriptSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/ForwardUses.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/NodeBuilder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/ClassicVrmlReader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/JsonReader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/NumberRun.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/Vrml97Reader.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/XmlReaderAdapter.cpp"
    ${_x3d_mesh_builder_sources}
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/ConstrainedTriangulation.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/CoordDisplacers.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/LightSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/MaterialSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/NurbsEval.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/Particles.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/RenderItem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/ShaderExtract.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/TextureExtract.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SplatLod.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/VolumeTrace.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/TextGlyphRequest.cpp"
    ${_x3d_scene_extractor_sources}
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/RuntimeSession.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/SessionView.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/ManagedChildren.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/RuntimeSessionEdits.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DEventCascade.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContext.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContextCascade.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContextFieldWrites.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContextInline.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContextNodes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContextRoutes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/SceneFragment.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/AuthoredScene.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/LiveDocument.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/SceneStage.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContextSpatial.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/VisiblePlacements.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DExecutionContextViewpoints.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/execution_context/ProtoInterfaces.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/execution_context/AnimationFields.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/execution_context/FieldListeners.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/execution_context/HostViews.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/AvatarSweep.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/BoundsSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/BoxTree.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/CollisionIndex.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/FontScopes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry/GeometryBounds.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/NodeKind.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/PickMesh.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/DrawnRegion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/PickSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/PrimitiveBoxes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/SceneEdge.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/PlacementTraversal.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/TransformSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/ViewDependentSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/DisSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/InlineRuntimeSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/FollowerSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/LoadSensorSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/NavigationSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/ParticleSystemSim.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/TriangleSegmentIndex.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/PickSensorSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/PointingSensorSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DSceneBridge.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/X3DTimeDependentSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/UrlRefreshSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/BrowserState.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/BodyShape.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/ContactReporter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/ContactSolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/ContactTracker.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/JointDriver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/PhysicsBackend.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/PhysicsSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/AudioBackend.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/SoundSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/SoundSystemProcessing.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/SoundSystemSources.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/SoundSystemSpatial.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/AssetResolver.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/NodePath.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/X3DVersionFit.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/X3DProtoExpand.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/InlineExpand.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/SceneNames.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/NativeMemory.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/NodeTypes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/ProtoDeclarations.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/SceneInfo.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/GeoMetadataSummary.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/HAnimJointLimits.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/HAnimIK.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/HAnimMass.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/HAnimMotionSystem.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/HAnimSkinImpl.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/SceneHints.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/Validate.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/ValidateGeometry.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/ValidateProfile.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/ValidateScene.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GlslPreprocessor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/ShaderTranslate.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/ShaderUniformData.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriter.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriterAnimation.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriterBinary.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriterExtras.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriterMaterials.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriterMeshes.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriterScene.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/GltfWriterSkins.cpp")
add_library(x3d_cpp::runtime ALIAS x3d_cpp_runtime)
target_link_libraries(x3d_cpp_runtime PUBLIC x3d_cpp::authoring_runtime x3d_cpp_headers)
target_include_directories(x3d_cpp_runtime PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(x3d_cpp_runtime PUBLIC cxx_std_20)
if(MSVC)
  # X3DSceneBridge.cpp instantiates enough templates to pass the COFF section limit.
  target_compile_options(x3d_cpp_runtime PRIVATE /bigobj)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES
   AND NOT X3D_CPP_SAN AND NOT X3D_CPP_FUZZ AND NOT X3D_CPP_WERROR
   AND NOT MSVC)
    set_source_files_properties(
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/FieldValueIO.cpp"
        ${_x3d_mesh_builder_sources}
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/RuntimeSession.cpp"
        ${_x3d_scene_extractor_sources}
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/NodeBuilder.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/NumberRun.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/X3DParse.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/XmlReaderAdapter.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/SceneHints.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/Validate.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/ValidateGeometry.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/ValidateProfile.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/ValidateScene.cpp"
        PROPERTIES COMPILE_OPTIONS "-O2")
endif()

# Mesh import: the ImportScene IR, emit, texture plan, material GLSL and the
# glTF, BVH and splat backends. Optional Assimp / USD backends are separate
# source-tree libraries (cmake/x3d/import.cmake).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/shaders/usd_preview_surface.frag"
    X3D_USD_PREVIEW_SURFACE_FRAG_CONTENT)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/shaders/usd_preview_surface_embed.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/import/usd_preview_surface_embed.hpp"
    @ONLY)
# meshoptimizer v1.3
set(_x3d_meshoptimizer_dir "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/gltf/vendor/meshoptimizer")
set(_x3d_meshoptimizer_sources
    "${_x3d_meshoptimizer_dir}/vertexcodec.cpp"
    "${_x3d_meshoptimizer_dir}/indexcodec.cpp"
    "${_x3d_meshoptimizer_dir}/vertexfilter.cpp")
# Zstandard v1.5.7, decoder only, for .spz version 4
set(_x3d_zstd_source "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/splats/Zstd.c")
if(MSVC)
    set_source_files_properties(${_x3d_meshoptimizer_sources} ${_x3d_zstd_source} PROPERTIES COMPILE_OPTIONS /w)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(${_x3d_meshoptimizer_sources} ${_x3d_zstd_source} PROPERTIES COMPILE_OPTIONS -w)
endif()
add_library(x3d_cpp_import ${_x3d_node_library_type}
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/AssetImport.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/ImportEmit.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/TexturePlan.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/MaterialGlsl.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/bvh/BvhSource.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/gltf/CgltfSource.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/gltf/FeatureMetadata.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/splats/SplatSource.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tiles/Metadata.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tiles/Subtree.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tiles/TileTree.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tiles/TileContainer.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tiles/Tileset.cpp"
    ${_x3d_meshoptimizer_sources} ${_x3d_zstd_source})
add_library(x3d_cpp::import ALIAS x3d_cpp_import)
target_link_libraries(x3d_cpp_import PUBLIC x3d_cpp::authoring_runtime x3d_cpp_headers)
target_include_directories(x3d_cpp_import PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/import")
target_compile_features(x3d_cpp_import PUBLIC cxx_std_20)

if(X3D_CPP_SHARED_NODES)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Resolve references to functions defined in the same DSO at link time.
        # Data symbols such as RTTI and vtables retain normal interposition.
        foreach(_runtime_target IN ITEMS
                x3d_cpp_nodes x3d_cpp_authoring_runtime x3d_cpp_runtime)
            target_link_options(${_runtime_target} PRIVATE "LINKER:-Bsymbolic-functions")
        endforeach()
    endif()
endif()

# Consumers of the complete interface receive all compiled definitions through
# the full runtime's public dependency chain.
target_link_libraries(x3d_cpp INTERFACE x3d_cpp::runtime)

# Authoring slim target: node reflection + writers + range-validate only.
# INTERFACE facade over the compiled authoring library: its include path is
# x3d_cpp_authoring_headers (runtime root, codecs, events, math, validate) plus
# include/, and omits parse/extract/script/sound/import/dis/physics/scene.
add_library(x3d_cpp_authoring INTERFACE)
add_library(x3d_cpp::authoring ALIAS x3d_cpp_authoring)
target_link_libraries(x3d_cpp_authoring INTERFACE
    x3d_cpp::authoring_runtime)
target_include_directories(x3d_cpp_authoring INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_compile_features(x3d_cpp_authoring INTERFACE cxx_std_20)

add_library(x3d_cpp_sdk INTERFACE)
add_library(x3d_cpp::sdk ALIAS x3d_cpp_sdk)
target_include_directories(x3d_cpp_sdk INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_link_libraries(x3d_cpp_sdk INTERFACE x3d_cpp::x3d_cpp x3d_cpp::import)
