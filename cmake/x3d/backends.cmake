# cmake/x3d/backends.cmake — flag-gated backends for each seam (physics, script, asset, texture, font, movie) + their swap-tests.

# FetchContent dependencies build static, but backends.cmake is include()d into
# the top-level directory: setting BUILD_SHARED_LIBS (or a policy default) here
# would change every later add_library() of this project and of a parent that
# uses add_subdirectory(). Save and restore around each dependency.
macro(x3d_dependency_scope_begin)
    set(_x3d_saved_bsl_defined FALSE)
    if(DEFINED BUILD_SHARED_LIBS)
        set(_x3d_saved_bsl_defined TRUE)
        set(_x3d_saved_bsl "${BUILD_SHARED_LIBS}")
    endif()
    set(_x3d_saved_cmp0077 "${CMAKE_POLICY_DEFAULT_CMP0077}")
    set(BUILD_SHARED_LIBS OFF)
endmacro()
macro(x3d_dependency_scope_end)
    if(_x3d_saved_bsl_defined)
        set(BUILD_SHARED_LIBS "${_x3d_saved_bsl}")
    else()
        unset(BUILD_SHARED_LIBS)
    endif()
    set(CMAKE_POLICY_DEFAULT_CMP0077 "${_x3d_saved_cmp0077}")
endmacro()

# §25.2.3 ellipsoid projections and optional WGS84 geoid (ADR-0053).
option(X3D_CPP_BUILD_PROJ "Build PROJ GeoProjection backend (OFF default)" OFF)
if(X3D_CPP_BUILD_PROJ)
    find_package(PROJ QUIET)
    if(NOT PROJ_FOUND)
        x3d_missing_package(X3D_CPP_BUILD_PROJ "PROJ" libproj-dev proj-devel proj)
    endif()
    add_library(x3d_proj STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/proj/ProjGeoProjection.cpp")
    target_link_libraries(x3d_proj PUBLIC x3d_cpp::x3d_cpp PRIVATE PROJ::proj)
    target_include_directories(x3d_proj PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/proj"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/math")
    if(X3D_CPP_BUILD_TESTS)
        enable_testing()
        add_executable(x3d_proj_geo_swap
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/proj/tests/proj_geo_swap_test.cpp")
        target_link_libraries(x3d_proj_geo_swap PRIVATE x3d_proj x3d_doctest_main)
        target_compile_definitions(x3d_proj_geo_swap PRIVATE
            X3D_PROJ_TEST_GRID="${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/proj/tests/sample_geoid.gtx")
        add_test(NAME x3d_proj_geo_swap COMMAND x3d_proj_geo_swap)
    endif()
endif()

# Optional Jolt implementation of PhysicsBackend.
option(X3D_CPP_BUILD_PHYSICS "Build Jolt Physics backend (OFF default; fetches Jolt v5.5.0 and applies the patches in runtime/physics/jolt/)" OFF)

if(X3D_CPP_BUILD_PHYSICS)
    include(FetchContent)
    # Jolt honors normal variables (CMP0077); keep these defaults in our subtree
    # while preserving the parent's cache. Disable upstream flag overrides,
    # -Werror, and LTO to avoid applying them to SDK compilation.
    x3d_dependency_scope_begin()
    set(OVERRIDE_CXX_FLAGS OFF)
    set(ENABLE_ALL_WARNINGS OFF)
    set(INTERPROCEDURAL_OPTIMIZATION OFF)
    set(ENABLE_INSTALL OFF)
    set(TARGET_UNIT_TESTS OFF)
    set(TARGET_HELLO_WORLD OFF)
    set(TARGET_PERFORMANCE_TEST OFF)
    set(TARGET_SAMPLES OFF)
    set(TARGET_VIEWER OFF)
    set(GENERATE_DEBUG_SYMBOLS OFF)
    if(X3D_CPP_FUZZ)
        set(USE_ASSERTS ON) # a failed check of Jolt's own stops the harness
    endif()
    # The same scene and ticks give the same bodies on every compiler and
    # host: no fused multiply-add, no float contraction in Jolt.
    set(CROSS_PLATFORM_DETERMINISTIC ON)
    # Jolt's CMakeLists lives in Build/, and its target is "Jolt". There is no
    # CMakeLists.txt in SOURCE_SUBDIR, so MakeAvailable only populates and the
    # patch below applies before Jolt is added.
    FetchContent_Declare(JoltPhysics
        GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
        GIT_TAG v5.5.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR x3d-populate-only)
    x3d_announce_fetch(X3D_CPP_BUILD_PHYSICS JoltPhysics "Jolt Physics 5.5.0")
    FetchContent_MakeAvailable(JoltPhysics)
    # Vendored patches (see the physics subsystem page), in the order they
    # apply: a normal spring in Jolt's ContactSettings, so a contact can be soft
    # (§37 constantForceMix); bodies that stay finite when the solver overflows;
    # friction with its own direction, a second coefficient and slip (§37
    # frictionCoefficients, slipFactors); sphere contact correction along the
    # normal through the centre; and the impulse of each solved contact. The
    # newest patch already in the tree tells which ones a populated source
    # still needs.
    set(_x3d_jolt_missing "")
    foreach(_x3d_jolt_patch IN ITEMS jolt-contact-impulses jolt-sphere-contact
                                     jolt-contact-friction jolt-finite-bodies
                                     jolt-soft-contacts)
        set(_x3d_jolt_patch "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/${_x3d_jolt_patch}.patch")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${_x3d_jolt_patch}"
            WORKING_DIRECTORY "${joltphysics_SOURCE_DIR}"
            RESULT_VARIABLE _x3d_jolt_patched
            OUTPUT_QUIET ERROR_QUIET)
        if(_x3d_jolt_patched EQUAL 0)
            break()
        endif()
        list(PREPEND _x3d_jolt_missing "${_x3d_jolt_patch}")
    endforeach()
    foreach(_x3d_jolt_patch IN LISTS _x3d_jolt_missing)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" apply "${_x3d_jolt_patch}"
            WORKING_DIRECTORY "${joltphysics_SOURCE_DIR}"
            RESULT_VARIABLE _x3d_jolt_apply)
        if(NOT _x3d_jolt_apply EQUAL 0)
            message(FATAL_ERROR "could not apply ${_x3d_jolt_patch} to ${joltphysics_SOURCE_DIR}")
        endif()
    endforeach()
    add_subdirectory("${joltphysics_SOURCE_DIR}/Build" "${joltphysics_BINARY_DIR}")
    x3d_dependency_scope_end()

    add_library(x3d_physics_jolt STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/JoltWorld.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/JoltBodies.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/JoltJoints.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/JoltContacts.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/JointGroup.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/JointConstraint.cpp")
    # JointConstraint derives from Jolt classes, and Jolt builds without RTTI:
    # with it, the derived class would need base typeinfo Jolt never emits.
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt/JointConstraint.cpp"
        PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/GR-,-fno-rtti>")
    if(X3D_CPP_SAN OR X3D_CPP_FUZZ)
        # UBSan's vptr check needs the typeinfo Jolt does not emit.
        target_compile_options(x3d_physics_jolt PRIVATE -fno-sanitize=vptr)
    endif()
    # Keep Jolt architecture flags private: leaking -mfma changes rounding in
    # unrelated code. The static archive still links transitively.
    add_library(x3d_cpp::physics_jolt ALIAS x3d_physics_jolt)
    target_link_libraries(x3d_physics_jolt PUBLIC x3d_cpp::sdk)
    target_link_libraries(x3d_physics_jolt PRIVATE Jolt)
    target_include_directories(x3d_physics_jolt PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/jolt>")
    target_compile_definitions(x3d_physics_jolt PUBLIC X3D_HAVE_PHYSICS=1)
    # Jolt headers are warning-noisy; silence them on this target only.
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_physics_jolt PRIVATE -w)
    endif()

    # The installed C library and tools link Jolt; its licence ships with them.
    install(FILES "${joltphysics_SOURCE_DIR}/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/x3d_cpp" RENAME JOLT_LICENSE)

    # Physics tests (only when the test build is also on). enable_testing() runs
    # in the X3D_CPP_BUILD_TESTS block below; CTest tolerates add_test before it.
    if(X3D_CPP_BUILD_TESTS)
        enable_testing()
        # (a) JoltBackend free-fall + rest-on-ground + determinism (engine proof).
        add_executable(x3d_physics_jolt_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/jolt_backend_test.cpp")
        target_link_libraries(x3d_physics_jolt_test PRIVATE x3d_physics_jolt x3d_doctest_main)
        add_test(NAME x3d_physics_jolt COMMAND x3d_physics_jolt_test)

        # (b) PhysicsSystem unit: §37 scene -> attach + tick -> RigidBody.position
        #     updated and position_changed delivered to a routed Transform.
        add_executable(x3d_physics_system_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/physics_system_test.cpp")
        target_link_libraries(x3d_physics_system_test PRIVATE x3d_physics_jolt x3d_doctest_main)
        add_test(NAME x3d_physics_system COMMAND x3d_physics_system_test)

        # (d) §37 through RuntimeSession: SessionOptions::physics, body state,
        #     kinematic bodies, world capacity, step clock.
        add_executable(x3d_physics_session_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/physics_session_test.cpp")
        target_link_libraries(x3d_physics_session_test PRIVATE x3d_physics_jolt x3d_doctest_main)
        add_test(NAME x3d_physics_session COMMAND x3d_physics_session_test)

        # (e) Scene edits while the simulation runs: bodies, joints and geometry
        #     that come and go, sleeping bodies, hostile field values.
        add_executable(x3d_physics_edit_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/physics_edit_test.cpp")
        target_link_libraries(x3d_physics_edit_test PRIVATE x3d_physics_jolt x3d_doctest_main)
        add_test(NAME x3d_physics_edit COMMAND x3d_physics_edit_test)

        # (c) §37 compound joints, motors, stops and joint outputs on Jolt.
        add_executable(x3d_physics_joint_engine_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/joint_engine_test.cpp")
        target_link_libraries(x3d_physics_joint_engine_test PRIVATE x3d_physics_jolt x3d_doctest_main)
        add_test(NAME x3d_physics_joint_engine COMMAND x3d_physics_joint_engine_test)
    endif()
endif()

# Optional DIS UDP network (ADR-0092): IEEE 1278.1 v6 PDUs via open-dis-cpp,
# UDP sockets via standalone asio. Both stay private to UdpDisNetwork.cpp.
option(X3D_CPP_BUILD_DIS "Build the open-dis-cpp + asio UDP DIS network backend (OFF default)" OFF)

if(X3D_CPP_BUILD_DIS)
    include(FetchContent)
    # open-dis-cpp's own CMake project installs OpenDIS6 unconditionally, which
    # would leak into `cmake --install` of the SDK. Fetch its sources only and
    # build the DIS 6 codec as a private static library here.
    FetchContent_Declare(open_dis_cpp
        GIT_REPOSITORY https://github.com/open-dis/open-dis-cpp.git
        GIT_TAG d1288ace9ea9a5630c10d9d458c01be889833345 # v1.2.0
        SOURCE_SUBDIR no-cmake-project)
    # asio ships no CMake project; fetch its headers only.
    FetchContent_Declare(asio_standalone
        GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
        GIT_TAG 231cb29bab30f82712fcd54faaea42424cc6e710 # asio-1-36-0
        SOURCE_SUBDIR no-cmake-project)
    x3d_announce_fetch(X3D_CPP_BUILD_DIS open_dis_cpp "open-dis-cpp 1.2.0")
    x3d_announce_fetch(X3D_CPP_BUILD_DIS asio_standalone "asio 1.36.0")
    FetchContent_MakeAvailable(open_dis_cpp asio_standalone)

    file(GLOB _x3d_opendis6_sources CONFIGURE_DEPENDS
        "${open_dis_cpp_SOURCE_DIR}/src/dis6/*.cpp"
        "${open_dis_cpp_SOURCE_DIR}/src/dis6/utils/*.cpp")
    add_library(x3d_opendis6 STATIC ${_x3d_opendis6_sources})
    set_target_properties(x3d_opendis6 PROPERTIES POSITION_INDEPENDENT_CODE ON)
    include(GenerateExportHeader)
    generate_export_header(x3d_opendis6 BASE_NAME OPENDIS6
        EXPORT_FILE_NAME "${CMAKE_CURRENT_BINARY_DIR}/opendis6/dis6/opendis6_export.h")
    target_compile_definitions(x3d_opendis6 PUBLIC OPENDIS6_STATIC_DEFINE)
    target_include_directories(x3d_opendis6 SYSTEM PUBLIC
        "${open_dis_cpp_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_BINARY_DIR}/opendis6")
    if(WIN32)
        target_link_libraries(x3d_opendis6 PRIVATE ws2_32)
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_opendis6 PRIVATE -w)
    endif()

    find_package(Threads REQUIRED)
    add_library(x3d_dis_udp STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dis/UdpDisNetwork.cpp")
    target_link_libraries(x3d_dis_udp PUBLIC x3d_cpp::x3d_cpp)
    target_link_libraries(x3d_dis_udp PRIVATE x3d_opendis6 Threads::Threads)
    if(WIN32)
        target_link_libraries(x3d_dis_udp PRIVATE ws2_32 mswsock)
    endif()
    target_include_directories(x3d_dis_udp PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dis")
    target_include_directories(x3d_dis_udp SYSTEM PRIVATE
        "${asio_standalone_SOURCE_DIR}/asio/include")
    target_compile_definitions(x3d_dis_udp PRIVATE ASIO_STANDALONE ASIO_NO_DEPRECATED)
    target_compile_definitions(x3d_dis_udp PUBLIC X3D_HAVE_DIS_UDP=1)

    if(X3D_CPP_BUILD_TESTS)
        enable_testing()
        # Codec round trips for every PDU type, then EspduTransform writer ->
        # UDP socket -> EspduTransform reader in one scene.
        add_executable(x3d_dis_udp_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dis/tests/udp_dis_network_test.cpp")
        target_link_libraries(x3d_dis_udp_test PRIVATE x3d_dis_udp x3d_cpp::sdk x3d_doctest_main)
        add_test(NAME x3d_dis_udp COMMAND x3d_dis_udp_test)
        set_tests_properties(x3d_dis_udp PROPERTIES TIMEOUT 120)
    endif()
endif()

# Optional libcurl AssetResolver; keep backend dependencies private.
option(X3D_CPP_BUILD_CURL "Build libcurl HTTP AssetResolver backend (OFF default)" OFF)

if(X3D_CPP_BUILD_CURL)
    find_package(CURL QUIET)
    if(NOT CURL_FOUND)
        x3d_missing_package(X3D_CPP_BUILD_CURL "the libcurl development files"
            libcurl4-openssl-dev libcurl-devel curl)
    endif()
    add_library(x3d_curl STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/curl/HttpResolver.cpp")
    target_link_libraries(x3d_curl PUBLIC x3d_cpp::x3d_cpp)
    target_link_libraries(x3d_curl PRIVATE CURL::libcurl)
    target_include_directories(x3d_curl PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/curl")
    # libcurl headers are warning-noisy on some toolchains; silence on this TU.
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_curl PRIVATE -w)
    endif()

    if(X3D_CPP_BUILD_TESTS)
        enable_testing()
        add_executable(x3d_assetresolver_backend_a_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/curl/tests/asset_resolver_backend_a_test.cpp")
        target_link_libraries(x3d_assetresolver_backend_a_test PRIVATE x3d_curl x3d_doctest_main)
        add_test(NAME x3d_assetresolver_backend_a COMMAND x3d_assetresolver_backend_a_test)
        add_executable(x3d_http_address_guard_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/curl/tests/http_address_guard_test.cpp")
        target_link_libraries(x3d_http_address_guard_test PRIVATE x3d_cpp::x3d_cpp CURL::libcurl x3d_doctest_main)
        add_test(NAME x3d_http_address_guard COMMAND x3d_http_address_guard_test)
    endif()
endif()

# Check HTTP fixture bytes and missing assets through the AssetResolver seam.
if(TARGET x3d_curl AND X3D_CPP_BUILD_TESTS)
    enable_testing()
    add_executable(x3d_assetresolver_swap
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/asset_resolver_swap_test.cpp")
    target_link_libraries(x3d_assetresolver_swap PRIVATE x3d_curl x3d_doctest_main)
    target_compile_definitions(x3d_assetresolver_swap PRIVATE
        FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/fixtures")
    add_test(NAME x3d_assetresolver_swap COMMAND x3d_assetresolver_swap)
endif()

# Local-file reads are confined to the permitted root (ADR-0038).
if(X3D_CPP_BUILD_TESTS)
    enable_testing()
    add_executable(x3d_fileresolver_test
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/file_resolver_test.cpp")
    target_link_libraries(x3d_fileresolver_test PRIVATE
        x3d_cpp::sdk x3d_doctest_main)
    target_compile_definitions(x3d_fileresolver_test PRIVATE
        FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/fixtures")
    add_test(NAME x3d_fileresolver_test COMMAND x3d_fileresolver_test)
endif()

# KTX2 support uses only the transcoder and the zstd decoder from the same release.
option(X3D_CPP_BUILD_KTX2 "Build the Basis Universal KTX2 texture decoder" OFF)
if(X3D_CPP_BUILD_KTX2)
    include(FetchContent)
    FetchContent_Declare(basis_universal
        URL https://codeload.github.com/BinomialLLC/basis_universal/tar.gz/refs/tags/v2_50
        URL_HASH SHA256=216e49e1f4213d4bfa4afaa07527e16bac28533dddd444197d3aa19230ac130c
        INACTIVITY_TIMEOUT 60 # a stalled download fails and is tried again
        SOURCE_SUBDIR x3d-populate-only)
    x3d_announce_fetch(X3D_CPP_BUILD_KTX2 basis_universal "Basis Universal 2.50")
    FetchContent_MakeAvailable(basis_universal)
    add_library(x3d_basisu STATIC
        "${basis_universal_SOURCE_DIR}/transcoder/basisu_transcoder.cpp"
        "${basis_universal_SOURCE_DIR}/zstd/zstddeclib.c")
    target_compile_features(x3d_basisu PRIVATE cxx_std_17)
    set_target_properties(x3d_basisu PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(x3d_basisu SYSTEM PUBLIC "${basis_universal_SOURCE_DIR}/transcoder")
    if(MSVC)
        target_compile_options(x3d_basisu PRIVATE /w)
    else()
        target_compile_options(x3d_basisu PRIVATE -w -fno-strict-aliasing)
    endif()

    add_library(x3d_ktx2 STATIC runtime/io/ktx2/Ktx2TextureResolver.cpp)
    set_target_properties(x3d_ktx2 PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(x3d_ktx2 PUBLIC x3d_cpp::headers PRIVATE x3d_basisu)
    target_include_directories(x3d_ktx2 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/ktx2")
    target_compile_definitions(x3d_cpp_import PRIVATE X3D_CPP_BUILD_KTX2=1)
endif()

# Optional stb_image decoder (ADR-0024).
option(X3D_CPP_BUILD_STB "Build stb_image TextureResolver decode backend (OFF default)" OFF)

function(x3d_add_stb_decoder target)
    add_library(${target} STATIC ${ARGN}
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/stb/StbTextureResolver.cpp")
    target_link_libraries(${target} PUBLIC x3d_cpp::x3d_cpp)
    target_include_directories(${target} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/stb")
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dds"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dicom"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/nrrd"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/vol")
    # stb_image.h is PRIVATE: only StbTextureResolver.cpp needs it; the factory
    # returns a std::function exchanging std types, so consumers linking x3d_stb
    # inherit no stb headers (decoder-free StbTextureResolver.hpp).
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -w)  # stb is warning-noisy.
    endif()
endfunction()

# The CPU rasterizer decodes PNG and JPEG textures through it.
if(X3D_CPP_BUILD_STB OR X3D_CPP_BUILD_CPURASTER)
    x3d_add_stb_decoder(x3d_stb)
endif()

# Optional Wuffs decoder (ADR-0024). Compile its amalgamation in one translation
# unit to avoid duplicate codec definitions.
option(X3D_CPP_BUILD_WUFFS "Build wuffs TextureResolver decode backend (OFF default)" OFF)

if(X3D_CPP_BUILD_WUFFS)
    add_library(x3d_wuffs STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/wuffs/WuffsTextureResolver.cpp")
    target_link_libraries(x3d_wuffs PUBLIC x3d_cpp::x3d_cpp)
    target_include_directories(x3d_wuffs PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/wuffs")
    target_include_directories(x3d_wuffs PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dds"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dicom"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/nrrd"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/vol")
    # The wuffs amalgamation lives under runtime/io/wuffs/vendor and is included
    # by the TU relative to its own dir (PRIVATE — decoder-free public header).
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_wuffs PRIVATE -w)  # vendored amalgamation.
    endif()
endif()

if(TARGET x3d_ktx2)
    foreach(_decoder IN ITEMS x3d_stb x3d_wuffs)
        if(TARGET ${_decoder})
            target_link_libraries(${_decoder} PRIVATE x3d_ktx2)
            target_compile_definitions(${_decoder} PRIVATE X3D_CPP_BUILD_KTX2=1)
        endif()
    endforeach()
endif()

# Copy a vendored header to the build tree and apply its local patch there, as
# import.cmake does for cgltf. Sets `out` to the directory holding the copy.
function(x3d_patched_header out vendor_dir header patch)
    set(_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/vendor/${header}.d")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${vendor_dir}/${patch}")
    configure_file("${vendor_dir}/${header}" "${_dir}/${header}" COPYONLY)
    execute_process(COMMAND "${GIT_EXECUTABLE}" --git-dir=. --work-tree=. apply "${vendor_dir}/${patch}"
        WORKING_DIRECTORY "${_dir}" COMMAND_ERROR_IS_FATAL ANY)
    set(${out} "${_dir}" PARENT_SCOPE)
endfunction()

# Optional stb_truetype glyph metrics (ADR-0025).
option(X3D_CPP_BUILD_STBTT "Build stb_truetype FontMetrics backend (OFF default)" OFF)

# The PoC renderer consumes the stbtt glyph atlas (StbttGlyphAtlas) to render
# Text, so build this backend whenever the PoC is on, not only on explicit opt-in.
if(X3D_CPP_BUILD_STBTT OR X3D_CPP_BUILD_POC)
    add_library(x3d_stbtt STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/stbtt/StbttFontMetrics.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/stbtt/StbttGlyphAtlas.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/stbtt/StbttFontLibrary.cpp")
    target_link_libraries(x3d_stbtt PUBLIC x3d_cpp::x3d_cpp)
    target_include_directories(x3d_stbtt PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/stbtt")
    # stb_truetype.h is PRIVATE: only the .cpp files need it; the factories
    # return std::functions exchanging std types (decoder-free headers). The
    # patch bounds its reads by the font file.
    x3d_patched_header(_x3d_stbtt_dir "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/stbtt/vendor"
        stb_truetype.h stb_truetype-bounds.patch)
    target_include_directories(x3d_stbtt PRIVATE "${_x3d_stbtt_dir}")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_stbtt PRIVATE -w)  # stb is warning-noisy.
    endif()
endif()

# Test the raster helper against local font fixtures.
if(TARGET x3d_stbtt AND X3D_CPP_BUILD_TESTS)
    enable_testing()
    add_executable(x3d_text_atlas_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/glyph_atlas_tests.cpp")
    target_link_libraries(x3d_text_atlas_tests PRIVATE x3d_stbtt x3d_doctest_main)
    target_include_directories(x3d_text_atlas_tests PRIVATE "${_x3d_stbtt_dir}")
    target_compile_definitions(x3d_text_atlas_tests PRIVATE
        FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts")
    # Exercise the whole-line SDK callback against a real shaper when present.
    find_package(harfbuzz CONFIG QUIET)
    if(TARGET harfbuzz::harfbuzz)
        target_link_libraries(x3d_text_atlas_tests PRIVATE harfbuzz::harfbuzz)
        target_compile_definitions(x3d_text_atlas_tests PRIVATE X3D_TEST_HARFBUZZ)
    endif()
    add_test(NAME x3d_text_atlas_tests COMMAND x3d_text_atlas_tests)
    set_tests_properties(x3d_text_atlas_tests PROPERTIES TIMEOUT 120)
endif()

# Optional pl_mpeg MPEG-1 decoder (ADR-0041).
option(X3D_CPP_BUILD_MPG123 "Build libmpg123 MP3 AudioDecoder backend (OFF default)" OFF)
if(X3D_CPP_BUILD_MPG123)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(MPG123 QUIET IMPORTED_TARGET libmpg123)
    endif()
    if(NOT MPG123_FOUND)
        x3d_missing_package(X3D_CPP_BUILD_MPG123 "pkg-config and libmpg123"
            "pkg-config libmpg123-dev" "pkgconf-pkg-config mpg123-devel" "pkgconf mpg123")
    endif()
    add_library(x3d_mpg123 STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/mpg123/Mpg123AudioDecoder.cpp")
    set_target_properties(x3d_mpg123 PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(x3d_mpg123 PUBLIC x3d_cpp::x3d_cpp PRIVATE PkgConfig::MPG123)
    target_include_directories(x3d_mpg123 PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/mpg123")
    if(X3D_CPP_BUILD_TESTS)
        enable_testing()
        add_executable(x3d_mpg123_tests
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/mpg123/tests/mpg123_decoder_test.cpp")
        target_link_libraries(x3d_mpg123_tests PRIVATE x3d_mpg123 x3d_doctest_main)
        target_include_directories(x3d_mpg123_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/wav")
        target_compile_definitions(x3d_mpg123_tests PRIVATE
            X3D_MPG123_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/mpg123/tests/fixtures")
        add_test(NAME x3d_mpg123_tests COMMAND x3d_mpg123_tests)
    endif()
endif()

option(X3D_CPP_BUILD_PLMPEG "Build pl_mpeg MovieDecoder backend (OFF default)" OFF)

# The PoC renderer consumes the pl_mpeg decoder to play MovieTextures, so build
# this backend whenever the PoC is on, not only on explicit opt-in.
if(X3D_CPP_BUILD_PLMPEG OR X3D_CPP_BUILD_POC)
    add_library(x3d_plmpeg STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/plmpeg/PlMpegMovie.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/plmpeg/PlMpegMovieDecoder.cpp")
    target_link_libraries(x3d_plmpeg PUBLIC x3d_cpp::x3d_cpp)
    target_include_directories(x3d_plmpeg PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/plmpeg")
    # pl_mpeg.h is PRIVATE: only PlMpegMovie.cpp needs it. The patch bounds its
    # reads and writes on corrupt streams, stops it moving the whole file for
    # every picture and returns the last picture of a stream that ends in B pictures.
    x3d_patched_header(_x3d_plmpeg_dir "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/plmpeg/vendor"
        pl_mpeg.h pl_mpeg-bounds.patch)
    target_include_directories(x3d_plmpeg PRIVATE "${_x3d_plmpeg_dir}")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(x3d_plmpeg PRIVATE -w)  # pl_mpeg is warning-noisy.
    endif()
endif()

# Check glyph metrics on local font fixtures (ADR-0025).
if(TARGET x3d_stbtt AND X3D_CPP_BUILD_TESTS)
    enable_testing()
    add_executable(x3d_text_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/font_metrics_tests.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/font_library_tests.cpp")
    find_package(Threads REQUIRED)
    target_link_libraries(x3d_text_tests PRIVATE
        x3d_stbtt x3d_doctest_main Threads::Threads)
    target_include_directories(x3d_text_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract")
    target_compile_definitions(x3d_text_tests PRIVATE
        FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts")
    add_test(NAME x3d_text_tests COMMAND x3d_text_tests)
    set_tests_properties(x3d_text_tests PROPERTIES TIMEOUT 120)
endif()

# Compare decoded pixels on local image fixtures (ADR-0024).
if(TARGET x3d_stb AND TARGET x3d_wuffs AND X3D_CPP_BUILD_TESTS)
    enable_testing()
    add_executable(x3d_texture_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/texture_decode_tests.cpp")
    target_link_libraries(x3d_texture_tests PRIVATE
        x3d_stb x3d_wuffs x3d_doctest_main)
    if(TARGET x3d_ktx2)
        target_link_libraries(x3d_texture_tests PRIVATE x3d_ktx2)
        target_compile_definitions(x3d_texture_tests PRIVATE X3D_CPP_BUILD_KTX2=1)
    endif()
    target_include_directories(x3d_texture_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract")
    target_compile_definitions(x3d_texture_tests PRIVATE
        FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tests/fixtures/texture"
        TEMP_DIR="${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME x3d_texture_tests COMMAND x3d_texture_tests)
    set_tests_properties(x3d_texture_tests PROPERTIES TIMEOUT 120)
endif()

# Apply the decoder lifecycle contract to each reference clip (ADR-0041).
if(TARGET x3d_plmpeg AND X3D_CPP_BUILD_TESTS)
    enable_testing()
    add_executable(x3d_movie_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/plmpeg/tests/movie_decoder_tests.cpp")
    target_link_libraries(x3d_movie_tests PRIVATE x3d_plmpeg x3d_doctest_main)
    target_include_directories(x3d_movie_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract")
    target_compile_definitions(x3d_movie_tests PRIVATE
        PLMPEG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/plmpeg/tests/fixtures")
    add_test(NAME x3d_movie_tests COMMAND x3d_movie_tests)
    set_tests_properties(x3d_movie_tests PROPERTIES TIMEOUT 120)
endif()
