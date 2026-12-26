# cmake/x3d/sdk-examples.cmake — the x3d::sdk facade examples, built and run as ctests.

# Examples compile and run through the public SDK façade.
if(X3D_CPP_BUILD_EXAMPLES)
    foreach(_ex
        01_load_validate_convert
        02_extract_render_feed
        03_attach_behavior_tick)
        add_executable("x3d_example_${_ex}"
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/${_ex}.cpp")
        target_link_libraries("x3d_example_${_ex}" PRIVATE x3d_cpp::sdk)
        add_test(NAME "x3d_example_${_ex}" COMMAND "x3d_example_${_ex}")
    endforeach()

    # Hosts for one job each. They check their own results, so they also run
    # in builds without doctest.
    set(_x3d_integration_targets)
    function(x3d_integration_examples library)
        foreach(_host IN LISTS ARGN)
            set(_target "x3d_integration_${_host}")
            add_executable(${_target}
                "${CMAKE_CURRENT_SOURCE_DIR}/examples/integrations/${_host}.cpp")
            target_link_libraries(${_target} PRIVATE ${library})
            target_compile_features(${_target} PRIVATE cxx_std_17) # the C API asks for no C++ version
            add_test(NAME ${_target} COMMAND ${_target})
            list(APPEND _x3d_integration_targets ${_target})
        endforeach()
        set(_x3d_integration_targets ${_x3d_integration_targets} PARENT_SCOPE)
    endfunction()
    x3d_integration_examples(x3d_cpp::sdk
        design_library gallery_ingest hangar_bay live_scoreboard machine_glb
        museum robot_arm security_monitor skylight_undo ticket_kiosk)
    if(TARGET x3d_cpp::quickjs)
        x3d_integration_examples(x3d_cpp::quickjs js_lost_property)
        target_link_libraries(x3d_integration_js_lost_property PRIVATE x3d_cpp::sdk)
    endif()
    if(TARGET x3d_cpp::c_api)
        x3d_integration_examples(x3d_cpp::c_api cabi_camp_cache cabi_pinsetter)
    endif()

    # Corpus smoke — drive the full pipeline over a whole archive of real
    # scenes (parse->context->extract->tick) and report categorized stats.
    # The binary takes a dir + flags; on-demand full sweep via `mise run corpus`.
    # The ctest runs a bounded, deterministic subset and skips (exit 0) if the
    # corpus dir is absent, so it stays portable.
    add_executable(x3d_runtime_tick_profile
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/runtime_tick_profile.cpp")
    target_link_libraries(x3d_runtime_tick_profile PRIVATE x3d_cpp::sdk)
    add_executable(x3d_cave_bench "${CMAKE_CURRENT_SOURCE_DIR}/tools/cave_bench.cpp")
    target_link_libraries(x3d_cave_bench PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_cave_bench_smoke COMMAND x3d_cave_bench
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes/Geometry3D/box.x3d" --cave --frames 3)
    set_tests_properties(x3d_cave_bench_smoke PROPERTIES PASS_REGULAR_EXPRESSION "\"views\":12.*\"picks\":3")
    add_executable(x3d_corpus_sweep
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/corpus_sweep.cpp")
    target_link_libraries(x3d_corpus_sweep PRIVATE x3d_cpp::sdk)

    # Root of the X3D conformance archive for the corpus smoke. The archive is
    # not bundled (size + per-file Web3D attribution); point this at a local
    # checkout via -DX3D_CPP_CORPUS_DIR=... or the X3D_CORPUS_DIR env var. When
    # unset/absent the corpus_sweep exits 0 + "SKIPPED", so the test stays green.
    set(X3D_CPP_CORPUS_DIR "$ENV{X3D_CORPUS_DIR}"
        CACHE PATH "Root of the X3D conformance archive for the corpus smoke")
    set(_x3d_corpus_dir "${X3D_CPP_CORPUS_DIR}")
    if(NOT _x3d_corpus_dir)
        set(_x3d_corpus_dir "X3D_CORPUS_DIR-is-not-set")
    endif()
    add_test(NAME x3d_corpus_smoke
        COMMAND x3d_corpus_sweep "${_x3d_corpus_dir}"
                --limit 250 --min-success-ratio 0.85 --quiet)

    # Corpus invariants and round-trip checks share tools/corpus_audit.hpp.
    # CTest runs a bounded subset and exits successfully if the corpus is absent.
    add_executable(x3d_corpus_audit
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/corpus_audit.cpp")
    target_include_directories(x3d_corpus_audit
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tools")
    target_link_libraries(x3d_corpus_audit PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_corpus_audit_smoke
        COMMAND x3d_corpus_audit "${_x3d_corpus_dir}"
                --limit 250 --roundtrip-limit 250 --quiet
                --out "${CMAKE_CURRENT_BINARY_DIR}/corpus_audit_findings.jsonl")

    # Audit selftest: a clean scene yields zero findings
    # across all 3 encodings; a deliberately mismatched / unparseable case is
    # detected. Links the full node set so it can build a real scene graph.
    # It is a doctest suite, so it needs the tests (x3d_doctest_main): the
    # documented install build turns tests off and keeps the examples on.
    if(X3D_CPP_BUILD_TESTS)
        add_executable(x3d_corpus_audit_selftest
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/tests/corpus_audit_selftest.cpp")
        target_include_directories(x3d_corpus_audit_selftest
            PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tools")
        target_link_libraries(x3d_corpus_audit_selftest PRIVATE x3d_cpp::sdk x3d_doctest_main)
        add_test(NAME x3d_corpus_audit_selftest COMMAND x3d_corpus_audit_selftest)
    endif()

    # CLI-level regression test for the corpus tools and the benchmark tools
    # (arg-parsing edge cases, empty dirs, exit-code consistency, usage completeness).
    add_test(NAME x3d_corpus_tools_cli_test
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/tests/corpus_tools_cli_test.sh"
                "$<TARGET_FILE:x3d_corpus_sweep>"
                "$<TARGET_FILE:x3d_corpus_audit>"
                "$<TARGET_FILE:x3d_runtime_tick_profile>"
                "$<TARGET_FILE:x3d_cave_bench>")
endif()
