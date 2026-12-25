# cmake/x3d/fuzz.cmake — libFuzzer harnesses (X3D_CPP_FUZZ, Clang only).
#
#   x3d_parse_fuzz   parseDocument over every encoding
#   x3d_shader_fuzz  GLSL of scene shaders through the translator for WebGPU hosts
#   x3d_script_fuzz  Script-driven scene edits on Duktape (needs the Script backend)
#   x3d_lifecycle_fuzz  Scripts, Inlines and PROTO instances that load, leave and shut down (Script backend)
#   x3d_live_edit_fuzz  edits of a running scene against a new session of the edited document
#   x3d_field_value_fuzz  extreme field values in the suite scenes (needs Jolt and the Script backend)
#   x3d_decode_fuzz  DDS/NRRD/DICOM/.vol/WAV decoders and the glTF/BVH/splat importers
#   x3d_ktx2_fuzz    KTX2 texture decoding (needs the Basis Universal backend)
#   x3d_tiles_fuzz   3D Tiles manifests, subtrees and legacy containers
#   x3d_tileset_fuzz the 3D Tiles streaming controller with a hostile host
#   x3d_draco_fuzz   Draco payloads in a glTF envelope (needs Draco)
#   x3d_media_fuzz   fonts and MPEG-1 movies (needs the stbtt and pl_mpeg backends)
#   x3d_dis_fuzz     DIS datagrams into a scene with every DIS node (needs the DIS backend)
#   x3d_x3drc_fuzz   X3DRC request handling over a loopback channel (needs X3DRC)
#
# Expected exceptions are caught in each harness; sanitizer reports and crashes
# fail the run. The compiled libraries get coverage + ASan/UBSan from
# compiler-flags.cmake; each harness adds the libFuzzer driver.
if(X3D_CPP_FUZZ)
    function(x3d_add_fuzzer name source)
        add_executable(${name} "${CMAKE_CURRENT_SOURCE_DIR}/${source}")
        target_compile_options(${name} PRIVATE
            -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
        target_link_options(${name} PRIVATE -fsanitize=fuzzer,address,undefined)
    endfunction()

    x3d_add_fuzzer(x3d_parse_fuzz runtime/parse/tests/parse_fuzz.cpp)
    target_link_libraries(x3d_parse_fuzz PRIVATE x3d_cpp::sdk)

    x3d_add_fuzzer(x3d_shader_fuzz runtime/extract/tests/shader_fuzz.cpp)
    target_link_libraries(x3d_shader_fuzz PRIVATE x3d_cpp::sdk)
    target_include_directories(x3d_shader_fuzz PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract")

    if(TARGET x3d_quickjs)
        x3d_add_fuzzer(x3d_script_fuzz runtime/script/tests/script_ops_fuzz.cpp)
        target_link_libraries(x3d_script_fuzz PRIVATE x3d_cpp::sdk x3d_quickjs)
        target_include_directories(x3d_script_fuzz PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse")
        x3d_add_fuzzer(x3d_lifecycle_fuzz runtime/script/tests/lifecycle_fuzz.cpp)
        target_link_libraries(x3d_lifecycle_fuzz PRIVATE x3d_cpp::sdk x3d_quickjs)
        target_include_directories(x3d_lifecycle_fuzz PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support"
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse")
    endif()

    x3d_add_fuzzer(x3d_live_edit_fuzz runtime/extract/tests/live_edit_fuzz.cpp)
    target_link_libraries(x3d_live_edit_fuzz PRIVATE x3d_cpp::sdk)
    target_include_directories(x3d_live_edit_fuzz PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
    target_compile_definitions(x3d_live_edit_fuzz PRIVATE
        X3D_SCENE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes")

    if(TARGET x3d_physics_jolt AND TARGET x3d_quickjs)
        x3d_add_fuzzer(x3d_field_value_fuzz tools/field_value_fuzz.cpp)
        target_sources(x3d_field_value_fuzz PRIVATE
            tools/scene_run_json.cpp tools/scene_run_script_host.cpp ${_x3d_builtin_dsp_sources})
        _x3d_configure_scene_runner(x3d_field_value_fuzz)
        target_include_directories(x3d_field_value_fuzz PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
        target_compile_definitions(x3d_field_value_fuzz PRIVATE
            X3D_SCENE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes")
    endif()

    if(TARGET x3d_ktx2)
        x3d_add_fuzzer(x3d_ktx2_fuzz runtime/io/tests/ktx2_fuzz.cpp)
        target_link_libraries(x3d_ktx2_fuzz PRIVATE x3d_ktx2)
    endif()
    if(TARGET x3d_stbtt AND TARGET x3d_plmpeg)
        x3d_add_fuzzer(x3d_media_fuzz runtime/io/tests/media_fuzz.cpp)
        target_link_libraries(x3d_media_fuzz PRIVATE x3d_stbtt x3d_plmpeg)
    endif()
    x3d_add_fuzzer(x3d_tiles_fuzz runtime/import/tiles/tests/tiles_fuzz.cpp)
    target_sources(x3d_tiles_fuzz PRIVATE
        runtime/import/tiles/Metadata.cpp
        runtime/import/tiles/Subtree.cpp
        runtime/import/tiles/TileTree.cpp
        runtime/import/tiles/TileContainer.cpp
        runtime/extract/ShaderDataUrl.cpp)
    target_link_libraries(x3d_tiles_fuzz PRIVATE x3d_cpp_headers x3d_cpp_nodes)
    x3d_add_fuzzer(x3d_tileset_fuzz runtime/import/tiles/tests/tileset_fuzz.cpp)
    target_link_libraries(x3d_tileset_fuzz PRIVATE x3d_cpp::sdk x3d_cpp::import)

    x3d_add_fuzzer(x3d_decode_fuzz runtime/io/tests/decode_fuzz.cpp)
    target_link_libraries(x3d_decode_fuzz PRIVATE x3d_cpp::sdk x3d_cpp::import)
    target_include_directories(x3d_decode_fuzz PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dds"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dicom"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/nrrd"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/vol"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/wav"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound")

    if(X3D_CPP_BUILD_DRACO)
        x3d_add_fuzzer(x3d_draco_fuzz runtime/import/tests/draco_fuzz.cpp)
        target_link_libraries(x3d_draco_fuzz PRIVATE x3d_cpp::import)
        target_include_directories(x3d_draco_fuzz PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import")
    endif()

    if(TARGET x3d_dis_udp)
        x3d_add_fuzzer(x3d_dis_fuzz runtime/io/dis/tests/dis_fuzz.cpp)
        target_link_libraries(x3d_dis_fuzz PRIVATE x3d_dis_udp x3d_cpp::sdk)
    endif()

    if(TARGET x3drc)
        x3d_add_fuzzer(x3d_x3drc_fuzz adapters/x3drc/tests/x3drc_fuzz.cpp)
        target_link_libraries(x3d_x3drc_fuzz PRIVATE x3drc x3d_cpp::sdk)
    endif()

    message(STATUS "x3d_cpp: X3D_CPP_FUZZ=ON -> libFuzzer harnesses with ASan + UBSan")
endif()
