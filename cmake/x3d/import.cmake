# cmake/x3d/import.cmake — optional mesh-import backends and the import tests.
#
# x3d_cpp::import (IR, emit, texture plan, material GLSL, glTF, BVH and splat backends)
# is always built (cmake/x3d/libraries.cmake). The Assimp and USD backends are
# optional source-tree libraries that bring a system or fetched third-party
# dependency; the x3d tool links them when they are built.

option(X3D_CPP_BUILD_ASSIMP "Build the Assimp mesh-import backend (OBJ, FBX, Collada, ...; needs a system Assimp)" OFF)
option(X3D_CPP_BUILD_USD "Build the USD mesh-import backend (fetches tinyusdz and applies runtime/import/usd/tinyusdz.patch)" OFF)

set(_x3d_import_src "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import")
# Apply the cgltf v1.14 vendor patch to a private build-tree copy.
set(_cgltf_vendor "${_x3d_import_src}/gltf/vendor")
set(_cgltf_build "${CMAKE_CURRENT_BINARY_DIR}/generated/import/cgltf")
set(_cgltf_patch "${_cgltf_vendor}/cgltf-draco-ids.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_cgltf_patch}")
# Patch a copy, so that a configure without changes leaves the included header
# and everything built from it alone.
set(_cgltf_stage "${_cgltf_build}/stage")
configure_file("${_cgltf_vendor}/cgltf.h" "${_cgltf_stage}/cgltf.h" COPYONLY)
execute_process(COMMAND "${GIT_EXECUTABLE}" --git-dir=. --work-tree=. apply "${_cgltf_patch}"
    WORKING_DIRECTORY "${_cgltf_stage}" COMMAND_ERROR_IS_FATAL ANY)
file(COPY_FILE "${_cgltf_stage}/cgltf.h" "${_cgltf_build}/cgltf.h" ONLY_IF_DIFFERENT)

option(X3D_CPP_BUILD_DRACO "Decode KHR_draco_mesh_compression with Google Draco 1.5.9" OFF)
if(X3D_CPP_BUILD_DRACO)
    include("${CMAKE_CURRENT_LIST_DIR}/draco.cmake")
endif()


if(X3D_CPP_BUILD_ASSIMP)
    find_package(assimp CONFIG QUIET)
    if(NOT assimp_FOUND)
        x3d_missing_package(X3D_CPP_BUILD_ASSIMP "Assimp" libassimp-dev assimp-devel assimp)
    endif()
    add_library(x3d_import_assimp STATIC "${_x3d_import_src}/assimp/AssimpSource.cpp")
    target_link_libraries(x3d_import_assimp PUBLIC x3d_cpp::import PRIVATE assimp::assimp)
    target_include_directories(x3d_import_assimp PUBLIC "${_x3d_import_src}/assimp")
endif()

if(X3D_CPP_BUILD_USD)
    include(FetchContent)
    FetchContent_Declare(tinyusdz
        GIT_REPOSITORY https://github.com/lighttransport/tinyusdz.git
        GIT_TAG 11a2d361a9b6a0c4bf8918027233858d80ed17c5
        # No CMakeLists.txt there: MakeAvailable only populates, so the patch
        # below applies before tinyusdz is added.
        SOURCE_SUBDIR x3d-populate-only)
    FetchContent_GetProperties(tinyusdz)
    if(NOT tinyusdz_POPULATED)
        x3d_announce_fetch(X3D_CPP_BUILD_USD tinyusdz "tinyusdz")
        FetchContent_MakeAvailable(tinyusdz)
        # The vendored patch adds USD composition (references, payloads,
        # inherits, variants) on top of the pinned commit, reads the full
        # UsdLuxLightAPI inputs (color, intensity, exposure, ...) on every
        # light type, and lets Tydra read a SkelAnimation whose
        # blendShapeWeights carry only time samples. It also bounds recursion,
        # composition growth and allocations on malformed files.
        set(_x3d_tinyusdz_patch "${_x3d_import_src}/usd/tinyusdz.patch")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_x3d_tinyusdz_patch}")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${_x3d_tinyusdz_patch}"
            WORKING_DIRECTORY "${tinyusdz_SOURCE_DIR}"
            RESULT_VARIABLE _x3d_tinyusdz_patched
            OUTPUT_QUIET ERROR_QUIET)
        if(NOT _x3d_tinyusdz_patched EQUAL 0)
            # A fetched tree may hold an older version of the patch.
            if(NOT FETCHCONTENT_SOURCE_DIR_TINYUSDZ)
                execute_process(COMMAND "${GIT_EXECUTABLE}" checkout --quiet -- src WORKING_DIRECTORY "${tinyusdz_SOURCE_DIR}")
            endif()
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" apply "${_x3d_tinyusdz_patch}"
                WORKING_DIRECTORY "${tinyusdz_SOURCE_DIR}"
                RESULT_VARIABLE _x3d_tinyusdz_apply)
            if(NOT _x3d_tinyusdz_apply EQUAL 0)
                message(FATAL_ERROR "could not apply ${_x3d_tinyusdz_patch} to ${tinyusdz_SOURCE_DIR}")
            endif()
        endif()
    endif()
    set(TINYUSDZ_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(TINYUSDZ_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(TINYUSDZ_NO_WERROR ON CACHE BOOL "" FORCE)
    # tinyusdz appends its own ccache to CMAKE_CXX_COMPILER_LAUNCHER, which
    # already holds ours (with a sloppiness= argument); ccache then sees
    # itself as the compiler and fails with "Recursive invocation".
    set(TINYUSDZ_USE_CCACHE OFF CACHE BOOL "" FORCE)
    add_subdirectory("${tinyusdz_SOURCE_DIR}" "${tinyusdz_BINARY_DIR}" EXCLUDE_FROM_ALL)
    # Third-party code: X3D_CPP_WERROR's directory-wide -Werror must not apply.
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(tinyusdz_static PRIVATE -w -fno-strict-aliasing)
    endif()

    add_library(x3d_import_usd STATIC
        "${_x3d_import_src}/usd/UsdSource.cpp"
        "${_x3d_import_src}/usd/UsdFiles.cpp"
        "${_x3d_import_src}/usd/UsdCompose.cpp"
        "${_x3d_import_src}/usd/UsdStage.cpp")
    target_link_libraries(x3d_import_usd PUBLIC x3d_cpp::import PRIVATE tinyusdz_static)
    target_include_directories(x3d_import_usd PUBLIC "${_x3d_import_src}/usd")
    target_include_directories(x3d_import_usd PRIVATE "${tinyusdz_SOURCE_DIR}/src")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_import_usd PRIVATE -Wno-unused-parameter -Wno-deprecated-declarations)
    endif()
endif()

if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    set(_x3d_import_fixtures "${_x3d_import_src}/tests/fixtures")
    add_executable(x3d_tiles_tests "${_x3d_import_src}/tiles/tests/tiles_test.cpp")
    target_link_libraries(x3d_tiles_tests PRIVATE x3d_cpp::sdk x3d_doctest_main)
    target_compile_definitions(x3d_tiles_tests PRIVATE
        "X3D_IMPORT_FIXTURES=\"${_x3d_import_fixtures}\""
        "X3D_TILES_FIXTURES=\"${_x3d_import_src}/tiles/tests/fixtures\"")
    set(X3D_TILES_SAMPLE_DIR "" CACHE PATH "Optional local CesiumGS/3d-tiles-samples checkout")
    option(X3D_CPP_FETCH_TILES_SAMPLES "Fetch Cesium sample tilesets for importer tests" OFF)
    if(X3D_CPP_FETCH_TILES_SAMPLES AND NOT X3D_TILES_SAMPLE_DIR)
        include(FetchContent)
        FetchContent_Declare(x3d_tiles_samples
            URL https://codeload.github.com/CesiumGS/3d-tiles-samples/tar.gz/a30bfdf2d6cc55f4c3078e8aea3a793af6ebfd56
            URL_HASH SHA256=54889e1c8784b951266141891e0c086b6123f3fd7286cea1514f9a4c4e140675
            INACTIVITY_TIMEOUT 60 # a stalled download fails and is tried again
            SOURCE_SUBDIR x3d-data-only)
        x3d_announce_fetch(X3D_CPP_FETCH_TILES_SAMPLES x3d_tiles_samples "the Cesium 3D Tiles samples")
        FetchContent_MakeAvailable(x3d_tiles_samples)
        set(X3D_TILES_SAMPLE_DIR "${x3d_tiles_samples_SOURCE_DIR}")
    endif()
    if(X3D_TILES_SAMPLE_DIR)
        target_compile_definitions(x3d_tiles_tests PRIVATE
            "X3D_TILES_SAMPLE_DIR=\"${X3D_TILES_SAMPLE_DIR}\""
            "X3D_TILE_TEST_DIR=\"${CMAKE_CURRENT_BINARY_DIR}\"")
    endif()
    add_test(NAME x3d_tiles COMMAND x3d_tiles_tests)
    add_executable(x3d_import_tests
        "${_x3d_import_src}/tests/registry_test.cpp"
        "${_x3d_import_src}/tests/emit_test.cpp"
        "${_x3d_import_src}/tests/texture_plan_test.cpp"
        "${_x3d_import_src}/tests/material_glsl_test.cpp"
        "${_x3d_import_src}/tests/bvh_source_test.cpp"
        "${_x3d_import_src}/tests/cgltf_source_test.cpp"
        "${_x3d_import_src}/tests/splat_source_test.cpp"
        "${_x3d_import_src}/tests/draco_test.cpp"
        "${_x3d_import_src}/tests/roundtrip_test.cpp"
        "${_x3d_import_src}/tests/inline_import_test.cpp")
    target_link_libraries(x3d_import_tests PRIVATE x3d_cpp::sdk x3d_doctest_main)
    target_include_directories(x3d_import_tests PRIVATE
        "${_x3d_import_src}"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
    target_compile_definitions(x3d_import_tests PRIVATE
        "X3D_IMPORT_FIXTURES=\"${_x3d_import_fixtures}\""
        "X3D_REPO_ROOT=\"${CMAKE_CURRENT_SOURCE_DIR}\"")
    if(X3D_CPP_BUILD_DRACO)
        target_compile_definitions(x3d_import_tests PRIVATE X3D_HAVE_DRACO=1)
    endif()
    if(TARGET x3d_ktx2)
        target_link_libraries(x3d_import_tests PRIVATE x3d_ktx2)
        target_compile_definitions(x3d_import_tests PRIVATE X3D_CPP_BUILD_KTX2=1)
    endif()
    if(TARGET x3d_stb)
        target_link_libraries(x3d_import_tests PRIVATE x3d_stb)
        target_compile_definitions(x3d_import_tests PRIVATE X3D_IMPORT_HAVE_STB=1)
    endif()
    add_test(NAME x3d_import COMMAND x3d_import_tests)
    set_tests_properties(x3d_import PROPERTIES TIMEOUT 300)

    if(TARGET x3d_import_assimp)
        add_executable(x3d_import_assimp_test "${_x3d_import_src}/tests/assimp_source_test.cpp")
        target_link_libraries(x3d_import_assimp_test PRIVATE x3d_import_assimp x3d_cpp::sdk x3d_doctest_main)
        target_include_directories(x3d_import_assimp_test PRIVATE "${_x3d_import_src}")
        target_compile_definitions(x3d_import_assimp_test PRIVATE
            "X3D_IMPORT_FIXTURES=\"${_x3d_import_fixtures}\"")
        add_test(NAME x3d_import_assimp COMMAND x3d_import_assimp_test)
    endif()

    if(TARGET x3d_import_usd)
        add_executable(x3d_import_usd_test
            "${_x3d_import_src}/tests/usd_source_test.cpp"
            "${_x3d_import_src}/tests/usd_stage_test.cpp")
        target_link_libraries(x3d_import_usd_test PRIVATE x3d_import_usd x3d_cpp::sdk x3d_doctest_main)
        target_include_directories(x3d_import_usd_test PRIVATE "${_x3d_import_src}")
        target_compile_definitions(x3d_import_usd_test PRIVATE
            "X3D_IMPORT_FIXTURES=\"${_x3d_import_fixtures}\""
            "X3D_TINYUSDZ_MODELS=\"${tinyusdz_SOURCE_DIR}/models\"")
        add_test(NAME x3d_import_usd COMMAND x3d_import_usd_test)
    endif()
endif()
