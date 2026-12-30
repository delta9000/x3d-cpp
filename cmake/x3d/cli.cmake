# cmake/x3d/cli.cmake — the x3d CLI binary, the QuickJS swap-test, and the CLI differential / canonicalize gates.

# `x3d run` and x3d_scene_run share the scene-suite runner.
set(_x3d_scene_run_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run_batch.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run_dis.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run_json.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run_media.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run_single.cpp")
if(TARGET x3d_quickjs)
    list(APPEND _x3d_scene_run_sources "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run_script_host.cpp")
endif()

if(_x3d_ci_batches)
    add_library(x3d_scene_runner OBJECT ${_x3d_scene_run_sources})
    set(_x3d_scene_run_sources "$<TARGET_OBJECTS:x3d_scene_runner>")
endif()

# x3d_cli, x3d_scene_run and the shared runner objects take the same optional
# backends, so an object never needs a library that its executable lacks.
# Without QuickJS, Scripts are inert (reported, not a failure). Without Jolt,
# attachPhysics is the documented no-op; X3D_HAVE_PHYSICS comes from the library.
function(_x3d_configure_scene_runner target)
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/dds"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/wav"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/dsp")
    target_link_libraries(${target} PRIVATE x3d_cpp::sdk)
    if(TARGET x3d_quickjs)
        target_link_libraries(${target} PRIVATE x3d_quickjs)
        target_compile_definitions(${target} PRIVATE X3D_SIM_HAVE_SCRIPT=1)
    endif()
    if(TARGET x3d_physics_jolt)
        target_link_libraries(${target} PRIVATE x3d_physics_jolt)
    endif()
    if(TARGET x3d_mpg123)
        target_link_libraries(${target} PRIVATE x3d_mpg123)
        target_compile_definitions(${target} PRIVATE X3D_HAVE_MPG123=1)
    endif()
    if(TARGET x3drc_script_host)
        target_link_libraries(${target} PRIVATE x3drc_script_host)
        target_compile_definitions(${target} PRIVATE X3D_SCENE_RUN_HAVE_SCRIPT_HOST=1)
    endif()
endfunction()

add_executable(x3d_cli
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/canonicalize.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/convert.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/detail.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/extract.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/import.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/loss_report.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/render.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/run.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/sim.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/unexported.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/validate.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d_cli/view.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/view.cpp"
    ${_x3d_scene_run_sources}
    ${_x3d_builtin_dsp_sources})
set_target_properties(x3d_cli PROPERTIES OUTPUT_NAME "x3d")
_x3d_configure_scene_runner(x3d_cli)
target_link_libraries(x3d_cli PRIVATE x3d_picture)
x3d_utf8_executable(x3d_cli)
install(TARGETS x3d_cli RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
# `x3d view` serves the browser viewer staged by `mise run web`. From a build
# tree it finds the checkout's build-web/site. The install holds the site as
# share/x3d_cpp/web when it is staged by the time `cmake --install` runs;
# X3D_CPP_WEB_SITE names another staged site, which must exist.
set(_x3d_checkout_site "${CMAKE_CURRENT_SOURCE_DIR}/build-web/site")
target_compile_definitions(x3d_cli PRIVATE X3D_VIEW_CHECKOUT_SITE="${_x3d_checkout_site}"
    X3D_CLI_VERSION="${PROJECT_VERSION}")
set(X3D_CPP_WEB_SITE "" CACHE PATH "Staged browser viewer to install for x3d view (empty: build-web/site when present)")
if(X3D_CPP_WEB_SITE)
    if(NOT EXISTS "${X3D_CPP_WEB_SITE}/x3d-view.html")
        message(FATAL_ERROR "X3D_CPP_WEB_SITE='${X3D_CPP_WEB_SITE}' holds no x3d-view.html; run `mise run web` first")
    endif()
    install(DIRECTORY "${X3D_CPP_WEB_SITE}/" DESTINATION "${CMAKE_INSTALL_DATADIR}/x3d_cpp/web")
else()
    install(DIRECTORY "${_x3d_checkout_site}/" DESTINATION "${CMAKE_INSTALL_DATADIR}/x3d_cpp/web" OPTIONAL)
    install(CODE "if(NOT EXISTS \"${_x3d_checkout_site}/x3d-view.html\")
  message(STATUS \"x3d-cpp: no browser viewer in ${_x3d_checkout_site}, so `x3d view` needs --site. Run `mise run web` (needs emsdk) and install again to add it.\")
endif()")
endif()
# `x3d import` reads glTF through the SDK; the optional Assimp and USD
# backends and the stb decoder (non-PNG/JPEG textures) join when built.
if(TARGET x3d_import_assimp)
    target_link_libraries(x3d_cli PRIVATE x3d_import_assimp)
    target_compile_definitions(x3d_cli PRIVATE X3D_IMPORT_HAVE_ASSIMP=1)
endif()
if(TARGET x3d_import_usd)
    target_link_libraries(x3d_cli PRIVATE x3d_import_usd)
    target_compile_definitions(x3d_cli PRIVATE X3D_IMPORT_HAVE_USD=1)
endif()
if(TARGET x3d_stb)
    target_link_libraries(x3d_cli PRIVATE x3d_stb)
    target_compile_definitions(x3d_cli PRIVATE X3D_IMPORT_HAVE_STB=1)
elseif(TARGET x3d_ktx2)
    target_link_libraries(x3d_cli PRIVATE x3d_ktx2)
    target_compile_definitions(x3d_cli PRIVATE X3D_IMPORT_HAVE_KTX2=1)
endif()
# With X3DRC and a JDK, `x3d sim --java` runs Java Scripts in the external
# host (adapters/x3drc); the jar path is the build tree's.
if(TARGET x3drc AND TARGET x3drc_java_host)
    target_link_libraries(x3d_cli PRIVATE x3drc)
    add_dependencies(x3d_cli x3drc_java_host)
    target_compile_definitions(x3d_cli PRIVATE
        X3D_SIM_HAVE_JAVA=1 X3DRC_JAVA_HOST_JAR="${X3DRC_JAVA_HOST_JAR}")
    # End to end: `x3d sim --java` and `x3drc-serve --java` run a Java Script.
    if(TARGET x3drc_java_test_classes AND Python3_FOUND)
        add_test(NAME x3drc_java_hosts
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover
                    -s "${CMAKE_CURRENT_SOURCE_DIR}/adapters/x3drc/tests/java_hosts" -v)
        set_tests_properties(x3drc_java_hosts PROPERTIES
            ENVIRONMENT "X3D_CLI=$<TARGET_FILE:x3d_cli>;X3DRC_SERVE=$<TARGET_FILE:x3drc_serve>;X3DRC_SCENE_CLASSES=${CMAKE_CURRENT_BINARY_DIR}/x3drc-java/scene;PYTHONPATH=${CMAKE_CURRENT_SOURCE_DIR}/adapters/x3drc/python"
            TIMEOUT 300 LABELS java)
    endif()
endif()

# Scene-suite runner: one scene under a timed input
# scenario, printed as events, field changes and render-feed snapshots.
# scripts/scene_suite.py drives it over tests/scenes/.
add_executable(x3d_scene_run
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_run_main.cpp"
    ${_x3d_scene_run_sources}
    ${_x3d_builtin_dsp_sources})
_x3d_configure_scene_runner(x3d_scene_run)
x3d_utf8_executable(x3d_scene_run)
if(_x3d_ci_batches)
    _x3d_configure_scene_runner(x3d_scene_runner)
endif()

# Long-session check for growing memory (glibc's mallinfo2) and for nodes that
# outlive their session. scripts/soak.sh drives it over tests/scenes/.
if(X3D_CPP_BUILD_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET x3d_quickjs)
    add_executable(x3d_scene_soak
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/scene_soak.cpp"
        ${_x3d_builtin_dsp_sources})
    _x3d_configure_scene_runner(x3d_scene_soak)
    add_test(NAME x3d_scene_soak_teardown
        COMMAND x3d_scene_soak teardown "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes")
    if(NOT X3D_CPP_SAN) # a sanitizer's allocator reports no heap size
        add_test(NAME x3d_scene_soak_smoke
            COMMAND x3d_scene_soak edit --iterations 1000 --seconds 5
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes/Geometry3D/box.x3d")
        # The same run must notice 1 KiB lost in each iteration.
        add_test(NAME x3d_scene_soak_finds_leak
            COMMAND x3d_scene_soak edit --iterations 1000 --seconds 5 --leak 1024
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes/Geometry3D/box.x3d")
        set_tests_properties(x3d_scene_soak_finds_leak PROPERTIES WILL_FAIL TRUE)
    endif()
endif()

# One long kiosk session through the C library alone: autoRefresh, Inline swaps,
# X3DRC clients, physics and sound together. scripts/soak.sh runs it for 300,000 ticks.
if(X3D_CPP_BUILD_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET x3d_quickjs
        AND TARGET x3d_c AND TARGET x3drc)
    add_executable(x3d_kiosk_soak "${CMAKE_CURRENT_SOURCE_DIR}/tools/kiosk_soak.cpp")
    target_link_libraries(x3d_kiosk_soak PRIVATE x3d_cpp::c_api)
    target_compile_features(x3d_kiosk_soak PRIVATE cxx_std_20)
    if(NOT X3D_CPP_SAN)
        add_test(NAME x3d_kiosk_soak_smoke COMMAND x3d_kiosk_soak --ticks 6000)
    endif()
endif()

if(X3D_CPP_BUILD_TESTS)
    set(_x3d_import_fixtures "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tests/fixtures")
    add_test(NAME x3d_scene_run_inline_glb COMMAND x3d_scene_run
        "${_x3d_import_fixtures}/inline_glb.x3d" "${_x3d_import_fixtures}/inline_glb.scenario")
    set_tests_properties(x3d_scene_run_inline_glb PROPERTIES
        PASS_REGULAR_EXPRESSION "\"model\": \"PHYSICAL\"")
    # Assertions and recorded baselines of every scene under tests/scenes/.
    # The script needs PyYAML: the project environment through uv, else python3.
    find_program(X3D_UV_EXECUTABLE uv)
    if(X3D_UV_EXECUTABLE)
        set(_x3d_scene_python "${X3D_UV_EXECUTABLE}" run --project "${CMAKE_CURRENT_SOURCE_DIR}" python)
    else()
        set(_x3d_scene_python python3)
    endif()
    if(DEFINED X3D_CPP_SCENE_SUITE_JOBS)
        set(_x3d_scene_jobs --jobs "${X3D_CPP_SCENE_SUITE_JOBS}")
    endif()
    add_test(NAME x3d_scene_suite
        COMMAND ${_x3d_scene_python}
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/scene_suite.py" check
                --runner "$<TARGET_FILE:x3d_scene_run>" ${_x3d_scene_jobs})
    if(NOT X3D_CPP_SAN)
        add_test(NAME x3d_scene_suite_mutation
            COMMAND ${_x3d_scene_python}
                    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/scene_suite.py" mutate
                    --runner "$<TARGET_FILE:x3d_scene_run>")
    endif()
    # Every scene rewritten in ways that cannot change its behaviour (other
    # encodings, other DEF names, a wrapping group, a later clock) and compared
    # with the original run, event by event.
    add_test(NAME x3d_scene_relations
        COMMAND ${_x3d_scene_python}
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/scene_relations.py" check
                --runner "$<TARGET_FILE:x3d_scene_run>" --x3d "$<TARGET_FILE:x3d_cli>")
    # Spec models (tests/spec_models/): generated cases checked against
    # executable readings of the clauses, then each rule falsified to show the
    # comparison can fail.
    # One batch runner per CTest slot, with independent scratch directories.
    set(_x3d_spec_model_tests)
    set(_x3d_run_shards 24)
    set(_x3d_selfcheck_shards 4)
    foreach(_mode IN ITEMS run selfcheck)
        set(_count ${_x3d_${_mode}_shards})
        foreach(_shard RANGE 1 ${_count})
            add_test(NAME x3d_spec_models_${_mode}_${_shard}
                COMMAND ${_x3d_scene_python}
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/spec_models/ctest.py"
                        ${_mode} ${_shard} ${_count} --runner "$<TARGET_FILE:x3d_scene_run>")
            list(APPEND _x3d_spec_model_tests x3d_spec_models_${_mode}_${_shard})
        endforeach()
    endforeach()
endif()

# CLI test: arg parsing, convert round-trips, help, error paths, + `sim`
# (golden traces, --watch, --json, determinism, malformed-input robustness),
# plus a gallery/smoke scene profile gate (validate exits 0 on every
# first-party showcase scene under examples/cpu_raster/assets/).
# Passes the binary path, in-repo fixture dir, and the goldens dir to the harness.
# The 4th arg signals whether x3d_cli was built with the Jolt physics backend so
# the harness runs (or skips) its §37 sim-physics assertions accordingly. The
# 5th arg is the repo root, so the harness can locate the gallery/smoke scenes.
# The 6th is x3d_scene_run, for its scenario-validation checks.
if(TARGET x3d_physics_jolt)
    set(_x3d_cli_physics 1)
else()
    set(_x3d_cli_physics 0)
endif()
add_test(NAME x3d_cli_test
    COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/tests/x3d_cli_test.sh"
            "$<TARGET_FILE:x3d_cli>"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/fixtures"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/goldens"
            "${_x3d_cli_physics}"
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "$<TARGET_FILE:x3d_scene_run>")

# sim behavioral self-oracle (C++): the runtime actually interpolating
# (translation.x ~= 5 at t~=0.5) + ProximitySensor enter/exit on a viewer path +
# determinism (two runs byte-identical). Links the full SDK; the fixtures dir is
# passed as argv[1]. Gated by X3D_CPP_BUILD_TESTS like the rest of the test
# suite, so a tests-off "production" build does not compile this test binary.
if(X3D_CPP_BUILD_TESTS)
    add_executable(x3d_sim_behavior_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/sim_behavior_test.cpp")
    target_include_directories(x3d_sim_behavior_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
    target_link_libraries(x3d_sim_behavior_test PRIVATE x3d_cpp::sdk x3d_doctest_main)
    if(TARGET x3d_quickjs)
        target_link_libraries(x3d_sim_behavior_test PRIVATE x3d_quickjs)
        target_compile_definitions(x3d_sim_behavior_test PRIVATE X3D_SIM_HAVE_SCRIPT=1)
    endif()
    add_test(NAME x3d_sim_behavior_test COMMAND x3d_sim_behavior_test)
    target_compile_definitions(x3d_sim_behavior_test PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/fixtures\"")
endif()

# Compare observable Script traces under the same tick schedule (ADR-0022).
if(TARGET x3d_quickjs AND TARGET x3d_ecmascript_backend AND X3D_CPP_BUILD_TESTS)
    add_executable(x3d_quickjs_swap
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/quickjs_swap_test.cpp")
    target_link_libraries(x3d_quickjs_swap PRIVATE
        x3d_quickjs
        x3d_ecmascript_backend x3d_doctest_main)
    add_test(NAME x3d_quickjs_swap COMMAND x3d_quickjs_swap)
    target_compile_definitions(x3d_quickjs_swap PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/data\"")
endif()

# External-corpus gates are excluded from ordinary CTest because the archive
# and X3DJSAIL goldens are not bundled.
if(X3D_CPP_BUILD_TESTS)
    add_executable(x3d_scene_equiv_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/scene_equiv_test.cpp")
    target_include_directories(x3d_scene_equiv_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
    target_link_libraries(x3d_scene_equiv_test PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_scene_equiv_test COMMAND x3d_scene_equiv_test)

    # Relative Inline/EXTERNPROTO resources must expand against the same baseUrl:
    # the reparse must use the same baseUrl as the source parse so relative
    # externals expand symmetrically. Self-contained (writes its own temp
    # fixtures), so it is a real ctest (unlike x3d_cli_gate which needs the
    # external corpus).
    add_executable(x3d_gate_baseurl_roundtrip_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/gate_baseurl_roundtrip_test.cpp")
    target_include_directories(x3d_gate_baseurl_roundtrip_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
    target_link_libraries(x3d_gate_baseurl_roundtrip_test PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_gate_baseurl_roundtrip_test
             COMMAND x3d_gate_baseurl_roundtrip_test)
endif()

add_executable(x3d_cli_gate EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/cli_gate.cpp")
target_include_directories(x3d_cli_gate PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
target_link_libraries(x3d_cli_gate PRIVATE x3d_cpp::sdk)

if(X3D_CPP_BUILD_TESTS)
    add_executable(x3d_cli_gate_fixture
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/cli_gate.cpp")
    target_include_directories(x3d_cli_gate_fixture PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
    target_link_libraries(x3d_cli_gate_fixture PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_cli_gate_test
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/tests/cli_gate_test.sh"
                "$<TARGET_FILE:x3d_cli>" "$<TARGET_FILE:x3d_cli_gate_fixture>")
endif()

if(X3D_CPP_BUILD_TESTS)
    add_executable(x3d_canonicalize_unit_test
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/canonicalize_unit_test.cpp")
    target_include_directories(x3d_canonicalize_unit_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs")
    target_link_libraries(x3d_canonicalize_unit_test PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_canonicalize_unit_test COMMAND x3d_canonicalize_unit_test)
endif()

add_executable(x3d_canon_gate EXCLUDE_FROM_ALL
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/canon_gate.cpp")
target_include_directories(x3d_canon_gate PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli")
target_link_libraries(x3d_canon_gate PRIVATE x3d_cpp::sdk)

if(X3D_CPP_BUILD_TESTS)
    add_executable(x3d_canon_gate_fixture
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/x3d-cli/canon_gate.cpp")
    target_link_libraries(x3d_canon_gate_fixture PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_canon_gate_test
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/tests/canon_gate_test.sh"
                "$<TARGET_FILE:x3d_cli>" "$<TARGET_FILE:x3d_canon_gate_fixture>")
endif()
