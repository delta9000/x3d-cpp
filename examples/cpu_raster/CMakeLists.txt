# Headless CPU rasterizer consuming the runtime extraction API.

cmake_minimum_required(VERSION 3.21)

# The CPU rasterizer CLI. X3D_CPP_BUILD_CPURASTER builds the stb decoder
# backend (ADR-0024) for its PNG/JPEG textures.

# PNG output: the consumer-side stb_image_write encoder, shared in third_party (not
# an SDK seam — output/encoding is the consumer's concern). Compiled in its one
# TU; warnings silenced (stb is noisy). PPM output stays dependency-free.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/cpuraster/ImageWrite.cpp"
    PROPERTIES COMPILE_OPTIONS "-w")
add_executable(x3d_cpu_raster
    "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/cpuraster/ImageWrite.cpp")
target_link_libraries(x3d_cpu_raster PRIVATE x3d_cpp::sdk x3d_cpp::import x3d_stb)
x3d_utf8_executable(x3d_cpu_raster)
if(TARGET x3d_curl)
    target_link_libraries(x3d_cpu_raster PRIVATE x3d_curl)
    target_compile_definitions(x3d_cpu_raster PRIVATE X3D_CPURASTER_CURL=1)
endif()
if(TARGET x3d_quickjs)
    target_link_libraries(x3d_cpu_raster PRIVATE x3d_quickjs)
    target_compile_definitions(x3d_cpu_raster PRIVATE X3D_CPURASTER_SCRIPT=1)
endif()
target_include_directories(x3d_cpu_raster PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party")
target_compile_features(x3d_cpu_raster PRIVATE cxx_std_20)
# The rasterizer is in headers, so main.cpp holds the per-pixel code. The pixel
# models and scene comparisons start this program thousands of times: optimize
# it when the build type is unset.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES
   AND NOT X3D_CPP_SAN AND NOT X3D_CPP_FUZZ AND NOT MSVC)
    target_compile_options(x3d_cpu_raster PRIVATE -O2)
endif()
target_compile_definitions(x3d_cpu_raster PRIVATE
    "X3D_CPURASTER_ASSET_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/assets\""
    "X3D_CPURASTER_SHADER_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/shaders\"")

message(STATUS "x3d_cpp: CPU rasterizer target x3d_cpu_raster configured "
               "(dependency-free, headless)")

# CPU tests.
set(CPURASTER_TESTS
    glsl_test
    rasterizer_test
    clip_plane_test
    material_shader_test
    multi_texture_test
    cube_map_test
    texture_3d_test
    environment_light_test
    generated_cube_map_test
    rendered_texture_test
    splat_render_test
    volume_render_test
    particle_render_test
    texture_projector_test
    fog_shader_test
    glsl_interp_test
    render_smoke_test
    text_render_test
    texture_render_test
    texcoord_gen_test
    interchange_test
    linepoint_style_test
    positional_light_test
    shadow_map_test
    light_ambient_test
    tier1_features_test
    skybox_test
    demo_animation_test
    author_shader_test)

add_custom_target(x3d_cpuraster_tests)
foreach(t IN LISTS CPURASTER_TESTS)
    add_executable(x3d_cpuraster_${t} "${CMAKE_CURRENT_SOURCE_DIR}/tests/${t}.cpp")
    target_link_libraries(x3d_cpuraster_${t} PRIVATE x3d_cpp::x3d_cpp x3d_stb)
    target_include_directories(x3d_cpuraster_${t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_features(x3d_cpuraster_${t} PRIVATE cxx_std_20)
    target_compile_definitions(x3d_cpuraster_${t} PRIVATE
        "X3D_CPURASTER_ASSET_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/assets\""
        "X3D_CPURASTER_SHADER_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/shaders\""
        "X3D_CPURASTER_TEST_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests\""
        "X3D_IMPORT_SHADER_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/../../runtime/import/shaders\"")
    add_dependencies(x3d_cpuraster_tests x3d_cpuraster_${t})
    add_test(NAME x3d_cpuraster_${t} COMMAND x3d_cpuraster_${t})
endforeach()

# A glTF Inline draws, and one that does not load is named.
set(_x3d_inline_glb "${CMAKE_CURRENT_SOURCE_DIR}/../../runtime/import/tests/fixtures/inline_glb.x3d")
add_test(NAME x3d_cpuraster_inline_glb COMMAND x3d_cpu_raster --headless "${_x3d_inline_glb}")
set_tests_properties(x3d_cpuraster_inline_glb PROPERTIES
    PASS_REGULAR_EXPRESSION "render_items=1 .*textured=1")
add_test(NAME x3d_cpuraster_inline_missing COMMAND x3d_cpu_raster --headless "${_x3d_inline_glb}")
set_tests_properties(x3d_cpuraster_inline_missing PROPERTIES
    PASS_REGULAR_EXPRESSION "Inline 'Missing' not loaded: could not load 'missing.glb'")

# --animate runs the scene's Scripts and prints what they print.
if(TARGET x3d_quickjs)
    add_test(NAME x3d_cpuraster_animate_script COMMAND x3d_cpu_raster --animate --fps 2 --duration 1
        --frames-dir "${CMAKE_CURRENT_BINARY_DIR}" -w 32 -H 24
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/assets/animate_script.x3d")
    set_tests_properties(x3d_cpuraster_animate_script PROPERTIES
        PASS_REGULAR_EXPRESSION "script Mixer \\(frame 1\\): fraction 0.25")
endif()

# Bundled scenes whose images lie in subdirectories, some beside an Inline.
foreach(scene IN ITEMS skybox_pbr lion_head_garden)
    add_test(NAME x3d_cpuraster_images_${scene} COMMAND x3d_cpu_raster
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/${scene}.x3d" -w 64 -H 48
        -o "${CMAKE_CURRENT_BINARY_DIR}/images_${scene}.png")
    set_tests_properties(x3d_cpuraster_images_${scene} PROPERTIES
        FAIL_REGULAR_EXPRESSION "not loaded")
endforeach()

# Pixel models (tests/spec_models/, ADR-0027): the lighting clause's equations
# as predicted pixels, compared with the image this renderer writes, then each
# rule falsified to show the comparison can fail.
find_program(X3D_UV_EXECUTABLE uv)
if(X3D_UV_EXECUTABLE)
    set(_x3d_pixel_python "${X3D_UV_EXECUTABLE}" run --project "${CMAKE_CURRENT_SOURCE_DIR}/../.." python)
else()
    set(_x3d_pixel_python python3)
endif()
add_test(NAME x3d_cpuraster_spec_pixels
    COMMAND ${_x3d_pixel_python}
            "${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/spec_oracle.py" run
            --renderer "$<TARGET_FILE:x3d_cpu_raster>")
add_test(NAME x3d_cpuraster_spec_pixels_selfcheck
    COMMAND ${_x3d_pixel_python}
            "${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/spec_oracle.py" selfcheck
            --renderer "$<TARGET_FILE:x3d_cpu_raster>")
