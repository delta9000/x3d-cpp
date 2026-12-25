# cmake/x3d/tests.cmake — behavior and compile-contract test suites (X3D_CPP_BUILD_TESTS).

if(X3D_CPP_BUILD_TESTS)
    enable_testing()

    if(TARGET x3d_c)
        set(_c_api_tests "${CMAKE_CURRENT_SOURCE_DIR}/adapters/c_api/tests")
        add_executable(x3d_c_api_test "${_c_api_tests}/c_api_test.c")
        target_compile_definitions(x3d_c_api_test PRIVATE X3D_C_TEST_MAIN)
        target_link_libraries(x3d_c_api_test PRIVATE x3d_cpp::c_api)

        set(_x3d_c_api_suites
            c_api_audio
            c_api_browser_state
            c_api_document
            c_api_every_call
            c_api_feed_external
            c_api_feed_geometry
            c_api_feed_layers
            c_api_feed_lighting
            c_api_feed_materials
            c_api_feed_pick
            c_api_feed_shaders
            c_api_feed_snapshot
            c_api_feed_text
            c_api_feed_textures
            c_api_feed_volumes
            c_api_hanim
            c_api_inline_batch
            c_api_interaction
            c_api_movie
            c_api_physics
            c_api_scene_edit
            c_api_session
            c_api_settings
            c_api_work_limits
            c_api_room
            c_api_contract)
        add_executable(x3d_c_api_doctest
            "${_c_api_tests}/c_api_resources_doctest.cpp"
            "${_c_api_tests}/c_api_test.c")
        foreach(_suite IN LISTS _x3d_c_api_suites)
            target_sources(x3d_c_api_doctest PRIVATE "${_c_api_tests}/${_suite}_test.cpp")
        endforeach()
        target_compile_definitions(x3d_c_api_doctest PRIVATE
            X3D_C_TEST_GZIP="${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/gzip/HelloWorld.x3dv.gz"
            X3D_C_TEST_GLB="${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tests/fixtures/twobox.glb"
            X3D_C_TEST_BVH="${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tests/fixtures/mixed-order.bvh"
            X3D_C_TEST_SPZ="${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tests/fixtures/splats/v4_degree4.spz")
        # One X3D_C_CALL(name) line per function the version script exports.
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/adapters/c_api/x3d_c.map" _x3d_c_calls
            REGEX "^    x3d_[a-z0-9_]+;$")
        list(TRANSFORM _x3d_c_calls REPLACE "^    (x3d_[a-z0-9_]+);$" "X3D_C_CALL(\\1)")
        list(JOIN _x3d_c_calls "\n" _x3d_c_calls)
        file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/c_api_tests/c_api_calls.inc"
            CONTENT "${_x3d_c_calls}\n")
        target_include_directories(x3d_c_api_doctest PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/c_api_tests")
        find_package(Threads REQUIRED)
        target_link_libraries(x3d_c_api_doctest PRIVATE x3d_cpp::c_api_static x3d_doctest_main Threads::Threads)
        if(WIN32)
            target_link_libraries(x3d_c_api_doctest PRIVATE ws2_32) # its WebSocket client
        endif()

        add_executable(x3d_c_header_test "${_c_api_tests}/header_test.c")
        target_include_directories(x3d_c_header_test PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/adapters/c_api/include")
        foreach(_target IN ITEMS x3d_c_api_test x3d_c_api_doctest)
            target_compile_definitions(${_target} PRIVATE
                X3D_C_TEST_FIXTURES="${_c_api_tests}/fixtures")
        endforeach()
        set_target_properties(x3d_c_api_test x3d_c_api_doctest x3d_c_header_test
            PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
        if(MSVC)
            target_compile_options(x3d_c_header_test PRIVATE /W4 /WX)
        else()
            target_compile_options(x3d_c_header_test PRIVATE -Wall -Wextra -pedantic -Werror)
        endif()
        add_test(NAME x3d_c_api_test COMMAND x3d_c_api_test)
        string(JOIN "," _x3d_c_api_theme_suites ${_x3d_c_api_suites})
        add_test(NAME x3d_c_api_doctest COMMAND x3d_c_api_doctest
            "--test-suite-exclude=${_x3d_c_api_theme_suites}")
        set(X3D_C_API_THEME_TESTS)
        foreach(_suite IN LISTS _x3d_c_api_suites)
            set(_test x3d_c_api_doctest_${_suite})
            add_test(NAME ${_test} COMMAND x3d_c_api_doctest "--test-suite=${_suite}")
            list(APPEND X3D_C_API_THEME_TESTS ${_test})
        endforeach()
        add_test(NAME x3d_c_header_test COMMAND x3d_c_header_test)
        # A host that exits with live sessions must exit cleanly. LSan would
        # report the deliberate leaks, so only ASan/UBSan errors fail it.
        add_executable(x3d_c_exit_leak "${_c_api_tests}/exit_leak.c")
        target_link_libraries(x3d_c_exit_leak PRIVATE x3d_cpp::c_api)
        set_target_properties(x3d_c_exit_leak PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
        add_test(NAME x3d_c_exit_leak COMMAND x3d_c_exit_leak)
        set_tests_properties(x3d_c_exit_leak PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
        # The threading rules. ThreadSanitizer (the tsan preset) checks them over
        # every suite scene and must notice the race mode; elsewhere a few
        # scenes check for crashes and deadlocks.
        add_executable(x3d_c_api_threads "${_c_api_tests}/c_api_threads.cpp")
        target_link_libraries(x3d_c_api_threads PRIVATE x3d_cpp::c_api Threads::Threads)
        target_compile_features(x3d_c_api_threads PRIVATE cxx_std_20)
        set(_x3d_thread_scenes "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes")
        if(NOT X3D_CPP_TSAN)
            string(APPEND _x3d_thread_scenes "/Scripting")
        endif()
        set(X3D_C_API_THREAD_TESTS)
        foreach(_mode IN ITEMS sessions results roam busy tiles)
            set(_paths "${_x3d_thread_scenes}")
            if(_mode STREQUAL "tiles")
                set(_paths "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tests/fixtures")
            endif()
            add_test(NAME x3d_c_api_threads_${_mode} COMMAND x3d_c_api_threads ${_mode} 3 "${_paths}")
            set_tests_properties(x3d_c_api_threads_${_mode} PROPERTIES PROCESSORS 3 TIMEOUT 900)
            list(APPEND X3D_C_API_THREAD_TESTS x3d_c_api_threads_${_mode})
        endforeach()
        if(X3D_CPP_TSAN)
            add_test(NAME x3d_c_api_threads_race COMMAND x3d_c_api_threads race 2)
            set_tests_properties(x3d_c_api_threads_race PROPERTIES
                PASS_REGULAR_EXPRESSION "ThreadSanitizer: data race")
            list(APPEND X3D_C_API_THREAD_TESTS x3d_c_api_threads_race)
        endif()
        # The linked library exports exactly the header's functions (ELF only).
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_NM)
            find_package(Python3 COMPONENTS Interpreter QUIET)
            if(Python3_Interpreter_FOUND)
                set(_x3d_type_info)
                if(X3D_CPP_SHARED_NODES)
                    set(_x3d_type_info --type-info)
                endif()
                add_test(NAME x3d_c_api_exports
                    COMMAND "${Python3_EXECUTABLE}"
                            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_c_exports.py"
                            --nm "${CMAKE_NM}" ${_x3d_type_info}
                            "$<TARGET_FILE:x3d_c>"
                            "${CMAKE_CURRENT_SOURCE_DIR}/adapters/c_api/include/x3d/x3d_c.h")
            endif()
        endif()
    endif()

    # These sources also register cases in the events and extraction suites.
    set(_x3d_events_misc "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/events_misc_test.cpp")
    set(_x3d_callback_retirement
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/runtime_callback_retirement_test.cpp")
    if(_x3d_ci_batches)
        foreach(_case IN ITEMS events_misc callback_retirement)
            add_library(x3d_${_case} OBJECT "${_x3d_${_case}}")
            target_link_libraries(x3d_${_case} PRIVATE x3d_cpp::sdk x3d_doctest_main)
            set(_x3d_${_case} "$<TARGET_OBJECTS:x3d_${_case}>")
        endforeach()
    endif()
    add_executable(x3d_structural_lifetime ${_x3d_events_misc} ${_x3d_callback_retirement})
    target_link_libraries(x3d_structural_lifetime PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_structural_lifetime
        COMMAND x3d_structural_lifetime
            "--test-case=structural*,Runtime retirement: context shuts down*,Runtime retirement: script shutdown*")

    add_executable(x3d_hanim_skin_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/tests/hanim_names_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/tests/hanim_skin_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/tests/hanim_ik_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim/tests/hanim_mass_test.cpp")
    target_link_libraries(x3d_hanim_skin_tests PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_hanim_skin_tests COMMAND x3d_hanim_skin_tests)

    # A recording backend checks solver settings without requiring Jolt.
    add_executable(x3d_physics_solver_settings_test
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/physics_solver_settings_test.cpp")
    target_link_libraries(x3d_physics_solver_settings_test PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_physics_solver_settings_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics")
    add_test(NAME x3d_physics_solver_settings
             COMMAND x3d_physics_solver_settings_test)

    set(X3D_CPP_HEADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/generated_cpp_bindings")

    # Collect all generated headers. CONFIGURE_DEPENDS re-globs on rebuild if
    # the set of headers changes.
    file(GLOB_RECURSE X3D_CPP_HEADERS CONFIGURE_DEPENDS
        "${X3D_CPP_HEADER_DIR}/x3d/*.hpp")

    # Hand-written runtime document-model headers (X3DDocument, Scene, Route,
    # PROTO, IMPORT/EXPORT). Compiled alongside the generated headers to prove
    # the document model stays consistent with the generated node bindings.
    set(X3D_CPP_RUNTIME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime")
    file(GLOB X3D_CPP_RUNTIME_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_RUNTIME_DIR}/*.hpp")

    # Hand-written node-agnostic codecs (XML reader/writer, JSON/VRML writers)
    # plus the bundled XmlLite. Compiled in isolation like the runtime headers.
    set(X3D_CPP_CODEC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs")
    file(GLOB X3D_CPP_CODEC_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_CODEC_DIR}/*.hpp")

    # Hand-written event-system runtime (cascade engine, field address, event
    # graph, execution context, active-node protocol, and reference behaviors).
    set(X3D_CPP_EVENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events")
    file(GLOB X3D_CPP_EVENT_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_EVENT_DIR}/*.hpp")

    # Mesh building, bounds, text layout and the render item types.
    set(X3D_CPP_GEOMETRY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/geometry")
    file(GLOB X3D_CPP_GEOMETRY_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_GEOMETRY_DIR}/*.hpp")

    # Hand-written unified parsing front-end (X3DReader interface, encoding
    # sniffing, shared NodeBuilder + VrmlTokenizer, XmlReaderAdapter, X3DParse
    # front door). Compiled in isolation like the codecs/events headers.
    set(X3D_CPP_PARSE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse")
    file(GLOB X3D_CPP_PARSE_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_PARSE_DIR}/*.hpp")

    set(X3D_CPP_HANIM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/hanim")
    file(GLOB X3D_CPP_HANIM_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_HANIM_DIR}/*.hpp")

    # §28 DIS PDU structs and the network seam (no DIS or socket dependency).
    set(X3D_CPP_DIS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/dis")
    file(GLOB X3D_CPP_DIS_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_DIS_DIR}/*.hpp")

    # Document validation (diagnostics, profile and version fit).
    set(X3D_CPP_VALIDATE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate")
    file(GLOB X3D_CPP_VALIDATE_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_VALIDATE_DIR}/*.hpp")

    # Mesh import (x3d_cpp::import): only the public top-level headers; the
    # backend subdirectories include third-party headers.
    set(X3D_CPP_IMPORT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/runtime/import")
    file(GLOB X3D_CPP_IMPORT_HEADERS CONFIGURE_DEPENDS "${X3D_CPP_IMPORT_DIR}/*.hpp")

    # (1) Aggregate target: one .cpp that #includes all generated headers plus
    #     the runtime umbrella and builds it. This proves the whole set is
    #     mutually consistent in one TU.
    set(X3D_CPP_ALL_HEADERS_CPP "${CMAKE_CURRENT_BINARY_DIR}/x3d_cpp_all_headers.cpp")
    set(_x3d_all_content "// Auto-generated by CMake. Includes every generated header.\n")
    foreach(_hdr IN LISTS X3D_CPP_HEADERS)
        file(RELATIVE_PATH _hdr_rel "${X3D_CPP_HEADER_DIR}" "${_hdr}")
        string(APPEND _x3d_all_content "#include \"${_hdr_rel}\"\n")
    endforeach()
    # Pull in the full runtime document model + the node-agnostic codecs on top
    # of the generated nodes.
    string(APPEND _x3d_all_content "#include \"X3DRuntime.hpp\"\n")
    string(APPEND _x3d_all_content "#include \"X3DCodecs.hpp\"\n")
    # Pull in the unified parsing front-end umbrella so it is proven consistent
    # with the generated nodes + codecs in the same TU.
    string(APPEND _x3d_all_content "#include \"X3DParse.hpp\"\n")
    # Pull in the event-system runtime (cascade engine, execution context,
    # reference behaviors) so it is proven consistent in the same TU too.
    foreach(_hdr IN LISTS X3D_CPP_EVENT_HEADERS)
        get_filename_component(_hdr_name "${_hdr}" NAME)
        string(APPEND _x3d_all_content "#include \"${_hdr_name}\"\n")
    endforeach()
    string(APPEND _x3d_all_content "int main() { return 0; }\n")
    file(GENERATE OUTPUT "${X3D_CPP_ALL_HEADERS_CPP}" CONTENT "${_x3d_all_content}")

    add_executable(x3d_cpp_all_headers "${X3D_CPP_ALL_HEADERS_CPP}")
    target_link_libraries(x3d_cpp_all_headers PRIVATE x3d_cpp::headers)
    add_test(NAME x3d_cpp_all_headers COMMAND x3d_cpp_all_headers)

    # (2) Header-isolation contract. Keep one generated translation unit per
    #     public header so diagnostics remain pinned to the exact include, but
    #     put all of those sources in one OBJECT library. This removes hundreds
    #     of CMake/Ninja/CTest targets without weakening header self-containment.
    if(X3D_CPP_PER_HEADER_CHECKS)
        set(X3D_CPP_HEADER_ISOLATION_SOURCES)

        # Share only the literal include prefix of the generated nodes. Recheck
        # membership on edits so deleting or reordering an include cannot be
        # hidden by a forced include. All other headers compile without a PCH.
        if(_x3d_ci_batches)
            # Most generated node declarations now start with just the type header.
            set(_x3d_node_includes [["x3d/core/X3Dtypes.hpp"]])
        else()
            set(_x3d_node_includes
                [["x3d/core/X3DReflection.hpp"]]
                [["x3d/core/X3Denums.hpp"]]
                [["x3d/core/X3Dtypes.hpp"]]
                <algorithm> <any> <functional> <stdexcept>)
        endif()
        set(_x3d_node_prefix "#pragma once\n\n")
        foreach(_include IN LISTS _x3d_node_includes)
            string(APPEND _x3d_node_prefix "#include ${_include}\n")
        endforeach()
        string(LENGTH "${_x3d_node_prefix}" _x3d_prefix_length)

        function(_x3d_add_header_isolation_source group include_root header)
            file(RELATIVE_PATH _header_include "${include_root}" "${header}")
            string(REGEX REPLACE
                "[^A-Za-z0-9_]" "_" _source_name "${_header_include}")
            set(_source_dir
                "${CMAKE_CURRENT_BINARY_DIR}/header_isolation/${group}")
            file(MAKE_DIRECTORY "${_source_dir}")
            set(_source "${_source_dir}/${_source_name}.cpp")
            file(GENERATE OUTPUT "${_source}"
                CONTENT "#include \"${_header_include}\"\n")
            set(_prefix "")
            if(group STREQUAL "generated")
                file(READ "${header}" _prefix LIMIT ${_x3d_prefix_length})
            endif()
            if(NOT _prefix STREQUAL _x3d_node_prefix)
                set_source_files_properties("${_source}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
            endif()
            set(X3D_CPP_HEADER_ISOLATION_SOURCES
                ${X3D_CPP_HEADER_ISOLATION_SOURCES} "${_source}"
                PARENT_SCOPE)
        endfunction()

        foreach(_hdr IN LISTS X3D_CPP_HEADERS)
            _x3d_add_header_isolation_source(
                generated "${X3D_CPP_HEADER_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_RUNTIME_HEADERS)
            _x3d_add_header_isolation_source(
                runtime "${X3D_CPP_RUNTIME_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_CODEC_HEADERS)
            _x3d_add_header_isolation_source(
                codecs "${X3D_CPP_CODEC_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_EVENT_HEADERS)
            _x3d_add_header_isolation_source(
                events "${X3D_CPP_EVENT_DIR}" "${_hdr}")
        endforeach()
        _x3d_add_header_isolation_source(
            events "${X3D_CPP_EVENT_DIR}"
            "${X3D_CPP_EVENT_DIR}/execution_context/X3DExecutionContextDetail.hpp")
        foreach(_hdr IN LISTS X3D_CPP_GEOMETRY_HEADERS)
            _x3d_add_header_isolation_source(
                geometry "${X3D_CPP_GEOMETRY_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_PARSE_HEADERS)
            _x3d_add_header_isolation_source(
                parse "${X3D_CPP_PARSE_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_HANIM_HEADERS)
            _x3d_add_header_isolation_source(
                hanim "${X3D_CPP_HANIM_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_IMPORT_HEADERS)
            _x3d_add_header_isolation_source(
                import "${X3D_CPP_IMPORT_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_DIS_HEADERS)
            _x3d_add_header_isolation_source(
                dis "${X3D_CPP_DIS_DIR}" "${_hdr}")
        endforeach()
        foreach(_hdr IN LISTS X3D_CPP_VALIDATE_HEADERS)
            _x3d_add_header_isolation_source(
                validate "${X3D_CPP_VALIDATE_DIR}" "${_hdr}")
        endforeach()

        add_library(x3d_header_isolation OBJECT EXCLUDE_FROM_ALL
            ${X3D_CPP_HEADER_ISOLATION_SOURCES})
        target_link_libraries(x3d_header_isolation PRIVATE x3d_cpp::headers)
        set_target_properties(x3d_header_isolation PROPERTIES UNITY_BUILD OFF)
        if(CMAKE_GENERATOR MATCHES "Ninja" AND NOT CMAKE_SUPPRESS_REGENERATION
           AND NOT CMAKE_DISABLE_PRECOMPILE_HEADERS)
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${X3D_CPP_HEADERS})
            target_precompile_headers(x3d_header_isolation PRIVATE ${_x3d_node_includes})
        endif()
        add_test(NAME x3d_header_isolation
            COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}"
                    --target x3d_header_isolation --config "$<CONFIG>")
    endif()

    add_executable(x3d_codec_roundtrip_audit
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/codec_roundtrip_audit_test.cpp")
    target_link_libraries(x3d_codec_roundtrip_audit PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_compile_definitions(x3d_codec_roundtrip_audit PRIVATE
        X3D_PARSE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data")
    add_test(NAME x3d_codec_roundtrip_audit COMMAND x3d_codec_roundtrip_audit)

    # Script / shader author-field capture, one test per reader. The
    # end-to-end runtime test links the EcmaScript backend and is registered with it, below.
    #   A. XML capture
    add_executable(x3d_xml_script_field
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/xml_script_field_test.cpp")
    target_link_libraries(x3d_xml_script_field PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_xml_script_field COMMAND x3d_xml_script_field)
    #   A'. XML ComposedShader capture (author <field>s + ShaderPart source)
    add_executable(x3d_xml_composed_shader
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/xml_composed_shader_test.cpp")
    target_link_libraries(x3d_xml_composed_shader PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_xml_composed_shader COMMAND x3d_xml_composed_shader)
    #   B. ClassicVRML / VRML97 capture
    add_executable(x3d_vrml_script_field
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/vrml_script_field_test.cpp")
    target_link_libraries(x3d_vrml_script_field PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_vrml_script_field COMMAND x3d_vrml_script_field)
    #   C. JSON capture
    add_executable(x3d_json_script_field
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/json_script_field_test.cpp")
    target_link_libraries(x3d_json_script_field PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_json_script_field COMMAND x3d_json_script_field)

    # §37 contact reporting: ContactReporter translates resolved collisions into
    # CollisionSensor.contacts/intersections/isActive events. Ungated —
    # the reporter is engine-free; only the Jolt drain path needs the physics flag.
    add_executable(x3d_contact_reporter
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/contact_reporter_test.cpp")
    target_link_libraries(x3d_contact_reporter PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_contact_reporter PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics")
    add_test(NAME x3d_contact_reporter COMMAND x3d_contact_reporter)

    # PhysicsSystem contact wiring: drain -> resolve handles -> ContactReporter.
    # Ungated (a fake backend scripts a contact); proves the engine-free wiring.
    add_executable(x3d_physics_contact_wiring
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/physics_contact_wiring_test.cpp")
    target_link_libraries(x3d_physics_contact_wiring PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_physics_contact_wiring PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics")
    add_test(NAME x3d_physics_contact_wiring COMMAND x3d_physics_contact_wiring)

    # §37 joints: constraint descriptors, run-time changes, sliderForce and
    # MotorJoint torques, and joint outputs. Ungated (a scripted backend).
    add_executable(x3d_physics_joint_driver
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/joint_driver_test.cpp")
    target_link_libraries(x3d_physics_joint_driver PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_physics_joint_driver PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics")
    add_test(NAME x3d_physics_joint_driver COMMAND x3d_physics_joint_driver)

    # §37 inertia/centerOfMass: MassProperties seam + PhysicsSystem detection.
    # Ungated — the detection is engine-free; only the Jolt mapping needs the flag.
    add_executable(x3d_inertia_massprops
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/inertia_massprops_test.cpp")
    target_link_libraries(x3d_inertia_massprops PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_inertia_massprops PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics")
    add_test(NAME x3d_inertia_massprops COMMAND x3d_inertia_massprops)

    # §37 contact-response params: PhysicsSystem reads CollisionCollection
    # frictionCoefficients/bounce and forwards them to setContactResponse with
    # non-default detection. Ungated — engine-free; uses a recording fake backend.
    add_executable(x3d_contact_response
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/contact_response_test.cpp")
    target_link_libraries(x3d_contact_response PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_contact_response PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics")
    add_test(NAME x3d_contact_response COMMAND x3d_contact_response)

    # §37.4.11 set_contacts: Contact appliedParameters, the impulse solve and
    # PhysicsSystem's wiring. Ungated — a scripted backend reports the bodies.
    add_executable(x3d_contact_solver
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics/tests/contact_solver_test.cpp")
    target_link_libraries(x3d_contact_solver PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_contact_solver PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/physics")
    add_test(NAME x3d_contact_solver COMMAND x3d_contact_solver)

    # Pass the fixture directory so the test runs from any working directory.
    add_executable(x3d_event_scene_bridge
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/scene_bridge_test.cpp")
    target_link_libraries(x3d_event_scene_bridge PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_event_scene_bridge COMMAND x3d_event_scene_bridge)
    target_compile_definitions(x3d_event_scene_bridge PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/x3dv\"")

    add_executable(x3d_sai_context
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/sai_context_test.cpp")
    target_link_libraries(x3d_sai_context PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_sai_context COMMAND x3d_sai_context)

    # §29.2 Script lifecycle and event ordering, exercised with a mock engine.
    add_executable(x3d_script_system
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/script_system_test.cpp")
    target_link_libraries(x3d_script_system PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_script_system COMMAND x3d_script_system)

    # Duktape-specific tests, built when the opt-in Duktape backend is.
    if(TARGET x3d_ecmascript_backend)
        add_executable(x3d_ecmascript_backend_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/ecmascript_backend_test.cpp")
        target_link_libraries(x3d_ecmascript_backend_test PRIVATE
            x3d_ecmascript_backend x3d_duktape x3d_doctest_main)
        add_test(NAME x3d_ecmascript_backend COMMAND x3d_ecmascript_backend_test)

        add_executable(x3d_ecmascript_corpus_smoke_test
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/ecmascript_corpus_smoke_test.cpp")
        target_link_libraries(x3d_ecmascript_corpus_smoke_test PRIVATE
            x3d_ecmascript_backend x3d_doctest_main)
        add_test(NAME x3d_ecmascript_corpus_smoke
            COMMAND x3d_ecmascript_corpus_smoke_test)
    endif()

    # Script runtime tests on the default engine (QuickJS).
    if(TARGET x3d_quickjs)
        add_executable(x3d_script_author_runtime
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/script_author_runtime_test.cpp")
        target_link_libraries(x3d_script_author_runtime PRIVATE
            x3d_quickjs x3d_doctest_main)
        add_test(NAME x3d_script_author_runtime COMMAND x3d_script_author_runtime)

        add_executable(x3d_session_scripts
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/session_scripts_test.cpp")
        target_link_libraries(x3d_session_scripts PRIVATE
            x3d_quickjs x3d_doctest_main)
        add_test(NAME x3d_session_scripts COMMAND x3d_session_scripts)

        # Runs on every built engine: QuickJS, and Duktape when it is on.
        add_executable(x3d_browser_services
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/browser_services_test.cpp")
        target_link_libraries(x3d_browser_services PRIVATE
            x3d_quickjs x3d_doctest_main)
        if(TARGET x3d_ecmascript_backend)
            target_link_libraries(x3d_browser_services PRIVATE x3d_ecmascript_backend)
            target_compile_definitions(x3d_browser_services PRIVATE X3D_TEST_HAVE_DUKTAPE=1)
        endif()
        add_test(NAME x3d_browser_services COMMAND x3d_browser_services)

        # The data argument locates the ClassicVRML fixture; XML uses a corpus path.
        add_executable(x3d_script_corpus_e2e
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/script_corpus_e2e_test.cpp")
        target_link_libraries(x3d_script_corpus_e2e PRIVATE
            x3d_quickjs x3d_doctest_main)
        add_test(NAME x3d_script_corpus_e2e COMMAND x3d_script_corpus_e2e)
        target_compile_definitions(x3d_script_corpus_e2e PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/script/tests/data\"")
    endif()

    # The data directory locates committed gzip fixtures and their plain siblings.
    add_executable(x3d_parse_reader
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/reader_test.cpp")
    target_link_libraries(x3d_parse_reader PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_parse_reader COMMAND x3d_parse_reader)
    target_compile_definitions(x3d_parse_reader PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data\"")

    add_executable(x3d_classic_vrml_reader
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/classic_vrml_reader_test.cpp")
    target_link_libraries(x3d_classic_vrml_reader PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_classic_vrml_reader COMMAND x3d_classic_vrml_reader)
    target_compile_definitions(x3d_classic_vrml_reader PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/x3dv\"")

    add_executable(x3d_proto_front_door
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/proto_front_door_test.cpp")
    target_link_libraries(x3d_proto_front_door PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_proto_front_door COMMAND x3d_proto_front_door)
    target_compile_definitions(x3d_proto_front_door PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/proto\"")

    add_executable(x3d_proto_expand_audit
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/proto_expand_audit_test.cpp")
    target_link_libraries(x3d_proto_expand_audit PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_compile_definitions(x3d_proto_expand_audit PRIVATE
        X3D_PARSE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data")
    add_test(NAME x3d_proto_expand_audit COMMAND x3d_proto_expand_audit)

    # Re-emit <Inline url=.../>
    # via expandedInlines and do not serialize the synthetic Group's child content.
    add_executable(x3d_inline_roundtrip
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inline_roundtrip_test.cpp")
    target_link_libraries(x3d_inline_roundtrip PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_inline_roundtrip COMMAND x3d_inline_roundtrip)
    target_compile_definitions(x3d_inline_roundtrip PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/inline\"")

    # resolvedInlineRoutes is populated by
    # expandInlines and registered on the execution context by the scene-bridge,
    # so self-animating inlined assets tick.
    add_executable(x3d_inline_routes
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inline_routes_test.cpp")
    target_link_libraries(x3d_inline_routes PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_inline_routes COMMAND x3d_inline_routes)
    target_compile_definitions(x3d_inline_routes PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/inline\"")

    add_executable(x3d_inline_cycle
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inline_cycle_test.cpp")
    target_link_libraries(x3d_inline_cycle PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_inline_cycle COMMAND x3d_inline_cycle)
    target_compile_definitions(x3d_inline_cycle PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/inline\"")

    # inflateGzip bounds decompressed output to prevent decompression-bomb DoS.
    add_executable(x3d_inflate_bomb
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inflate_bomb_test.cpp")
    target_link_libraries(x3d_inflate_bomb PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_inflate_bomb COMMAND x3d_inflate_bomb)

    # Reject traversal and absolute paths; canonicalize cycle keys (ADR-0038).
    add_executable(x3d_path_confine
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/path_confine_test.cpp")
    target_link_libraries(x3d_path_confine PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_path_confine COMMAND x3d_path_confine)

    # SEC-3 regression at the default resolver call sites: localFileInlineResolver
    # must confine Inline urls exactly like localFileProtoResolver (../ escapes
    # and absolute urls are not read), must not over-block in-root siblings, and
    # the a->b->a cycle must still terminate on the canonical keys.
    add_executable(x3d_inline_confine
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inline_confine_test.cpp")
    target_link_libraries(x3d_inline_confine PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_inline_confine COMMAND x3d_inline_confine)

    # Regression: expandInlines walk must not stack-overflow on containment cycles
    # (USE-shared or self-referential nodes).
    add_executable(x3d_inline_containment_cycle
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inline_containment_cycle_test.cpp")
    target_link_libraries(x3d_inline_containment_cycle PRIVATE x3d_cpp::sdk x3d_doctest_main)
    add_test(NAME x3d_inline_containment_cycle COMMAND x3d_inline_containment_cycle)
    target_compile_definitions(x3d_inline_containment_cycle PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/inline\"")

    add_executable(x3d_vrml97_reader
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/vrml97_reader_test.cpp")
    target_link_libraries(x3d_vrml97_reader PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_vrml97_reader COMMAND x3d_vrml97_reader)
    target_compile_definitions(x3d_vrml97_reader PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/wrl\"")

    add_executable(x3d_json_reader
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/json_reader_test.cpp")
    target_link_libraries(x3d_json_reader PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    add_test(NAME x3d_json_reader COMMAND x3d_json_reader)
    target_compile_definitions(x3d_json_reader PRIVATE "X3D_TEST_DATA_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/json\"")

    # Link only the SDK façade to check its self-contained public surface.
    add_executable(x3d_sdk_facade
        "${CMAKE_CURRENT_SOURCE_DIR}/include/x3d/tests/sdk_facade_test.cpp")
    target_link_libraries(x3d_sdk_facade PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_sdk_facade COMMAND x3d_sdk_facade)
    add_executable(x3d_sdk_node_inspection
        "${CMAKE_CURRENT_SOURCE_DIR}/include/x3d/tests/sdk_node_inspection_test.cpp")
    target_link_libraries(x3d_sdk_node_inspection PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_sdk_node_inspection COMMAND x3d_sdk_node_inspection)
    # The examples that docs/wiki/reference pages include.
    add_executable(x3d_sdk_reference_examples
        "${CMAKE_CURRENT_SOURCE_DIR}/include/x3d/tests/sdk_reference_examples_test.cpp")
    target_link_libraries(x3d_sdk_reference_examples PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_sdk_reference_examples COMMAND x3d_sdk_reference_examples)
    add_executable(x3d_authoring_link_contract
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/embed_minimal/authoring.cpp")
    target_link_libraries(x3d_authoring_link_contract PRIVATE
        x3d_cpp::authoring)
    add_test(NAME x3d_authoring_link_contract
        COMMAND x3d_authoring_link_contract)
    add_executable(x3d_authoring_builder
        "${CMAKE_CURRENT_SOURCE_DIR}/include/x3d/tests/authoring_builder_test.cpp")
    target_link_libraries(x3d_authoring_builder PRIVATE x3d_cpp::authoring)
    add_test(NAME x3d_authoring_builder COMMAND x3d_authoring_builder)
    add_executable(x3d_native_host_contract
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/embed_minimal/native_host.cpp")
    target_link_libraries(x3d_native_host_contract PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_native_host_contract COMMAND x3d_native_host_contract)
    # The rest of examples/embed_minimal, built as a C++ host builds them: the
    # consumer reads back the hello.x3d the authoring example writes, and the
    # Script example runs QuickJS.
    set_tests_properties(x3d_authoring_link_contract PROPERTIES FIXTURES_SETUP x3d_hello_x3d)
    add_executable(x3d_embed_consumer
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/embed_minimal/main.cpp")
    target_link_libraries(x3d_embed_consumer PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_embed_consumer
        COMMAND x3d_embed_consumer "${CMAKE_CURRENT_BINARY_DIR}/hello.x3d")
    set_tests_properties(x3d_embed_consumer PROPERTIES FIXTURES_REQUIRED x3d_hello_x3d)
    if(TARGET x3d_quickjs)
        add_executable(x3d_embed_script
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/embed_minimal/script.cpp")
        target_link_libraries(x3d_embed_script PRIVATE x3d_cpp::sdk x3d_cpp::quickjs)
        add_test(NAME x3d_embed_script COMMAND x3d_embed_script)
    endif()

    # Contract: adding x3d_cpp with add_subdirectory() must not mutate cache or
    # global state that reaches the consumer. Configure-only.
    #
    # -G is required: without it the nested configure picks CMake's default
    # (often Unix Makefiles), where the JOB_POOLS property is ignored -- the
    # fixture would then never exercise the global-pool bug and would pass for
    # the wrong reason.
    #
    # -DCCACHE_PROGRAM makes the launcher half hermetic: x3d_cpp guards its cache
    # write behind find_program(CCACHE_PROGRAM ccache), so on a machine without
    # ccache the block is a no-op and the test again passes for the wrong reason.
    # Pre-seeding the find_program cache variable with a known-present executable
    # forces the write to happen. It is never executed (configure-only), so any
    # real path works; /bin/echo is used because it exists everywhere we build.
    add_test(NAME x3d_dev_tooling_isolation
        COMMAND "${CMAKE_COMMAND}"
                -S "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/dev_tooling"
                -B "${CMAKE_CURRENT_BINARY_DIR}/dev_tooling_fixture"
                -G "${CMAKE_GENERATOR}"
                "-DCCACHE_PROGRAM=/bin/echo"
                "-DX3D_CPP_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}")

    # Configure-only regression: CI suite labels and build prerequisites must
    # agree, with or without the optional examples/corpus tools.
    foreach(_examples IN ITEMS on off)
        add_test(NAME x3d_test_selection_examples_${_examples}
            COMMAND "${CMAKE_COMMAND}"
                    "-DX3D_CPP_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                    "-DFIXTURE_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_selection_${_examples}"
                    "-DFIXTURE_GENERATOR=${CMAKE_GENERATOR}"
                    "-DX3D_CPP_BUILD_EXAMPLES=${_examples}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/test_selection/check.cmake")
    endforeach()

    set_tests_properties(x3d_test_selection_examples_on x3d_test_selection_examples_off
        PROPERTIES COST 4)

    # Configure-only regression: the documented install build (tests off,
    # examples on) must not reference the test-only doctest main.
    add_test(NAME x3d_no_tests_build_contract
        COMMAND "${CMAKE_COMMAND}"
                "-DX3D_CPP_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DFIXTURE_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/no_tests_build"
                "-DFIXTURE_GENERATOR=${CMAKE_GENERATOR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/no_tests_build/check.cmake")

    # Configure-only: a missing git or system package stops configure with a
    # message that names the option and the package.
    add_test(NAME x3d_configure_messages
        COMMAND "${CMAKE_COMMAND}"
                "-DX3D_CPP_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DFIXTURE_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/configure_messages"
                "-DFIXTURE_GENERATOR=${CMAKE_GENERATOR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/configure_messages/check.cmake")

    # Configure-only: a parent project that adds x3d-cpp without
    # EXCLUDE_FROM_ALL, as FetchContent does, installs only its own files.
    add_test(NAME x3d_parent_install_contract
        COMMAND "${CMAKE_COMMAND}"
                "-DX3D_CPP_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DFIXTURE_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/parent_install"
                "-DFIXTURE_GENERATOR=${CMAKE_GENERATOR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/parent_install/check.cmake")

    # Tests and command-line tools use the same DSP implementation. The C
    # adapter has already taken its own sources with hidden visibility and PIC.
    if(_x3d_ci_batches)
        add_library(x3d_builtin_dsp OBJECT ${_x3d_builtin_dsp_sources})
        target_link_libraries(x3d_builtin_dsp PRIVATE x3d_cpp::x3d_cpp)
        set(_x3d_builtin_dsp_sources "$<TARGET_OBJECTS:x3d_builtin_dsp>")
    endif()

    # Keep a separate CTest invocation per source, including when the PR
    # gate links these single-file suites into one executable.
    set(_x3d_sound_targets)
    function(_x3d_sound_test name source)
        set(_target ${name})
        set(_filter)
        if(_x3d_ci_batches)
            set(_target x3d_sound_tests)
            set(_filter "--source-file=*/${source}")
        endif()
        if(NOT TARGET ${_target})
            add_executable(${_target} ${_x3d_builtin_dsp_sources})
            target_link_libraries(${_target} PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
            set(_x3d_sound_targets ${_x3d_sound_targets} ${_target} PARENT_SCOPE)
        endif()
        target_sources(${_target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/tests/${source}")
        add_test(NAME ${name} COMMAND ${_target} ${_filter})
    endfunction()

    # §16 sound graph wiring and DSP samples run without an external backend.
    _x3d_sound_test(x3d_sound_system sound_system_test.cpp)

    # Delay (§16.4.6): the ring-buffer delay node on the built-in backend.
    _x3d_sound_test(x3d_sound_delay sound_delay_test.cpp)

    # WaveShaper (§16.4.21): the transfer-curve node on the built-in backend.
    _x3d_sound_test(x3d_sound_waveshaper sound_waveshaper_test.cpp)

    # Immersive Sound (ADR-0050): Sound ellipsoid + AudioClip Buffer on the
    # built-in backend, the WAV decoder, and a Sound{AudioClip} scene.
    add_executable(x3d_sound_immersive ${_x3d_builtin_dsp_sources})
    target_link_libraries(x3d_sound_immersive PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_sound_immersive PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/wav")

    # §16.2.2 voice selection: priority, startTime and listener level rank
    # Sound and SpatialSound voices; setMaxVoices silences the rest.
    _x3d_sound_test(x3d_sound_priority sound_priority_test.cpp)

    # §16.3 enabled on Sound, SpatialSound, channel nodes and PeriodicWave;
    # §18.4.2 MovieTexture gain and pitch on its sound track.
    _x3d_sound_test(x3d_sound_enabled sound_enabled_test.cpp)

    # §16.4.9 DynamicsCompressor: SoundSystem graph wiring (recording
    # tier) + feed-forward compressor DSP on the built-in backend (DSP tier).
    _x3d_sound_test(x3d_sound_dynamics sound_dynamics_compressor_test.cpp)
    # PeriodicWave custom oscillator waveform (§16.4.18) — backend
    # synthesis, SoundSystem registration, and the 4.0 parse-path evidence.
    _x3d_sound_test(x3d_sound_periodicwave sound_periodicwave_test.cpp)

    add_executable(x3d_sound_breadth
        ${_x3d_builtin_dsp_sources}
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/tests/sound_depth_test.cpp")
    target_link_libraries(x3d_sound_breadth PRIVATE x3d_cpp::x3d_cpp x3d_doctest_main)

    set(_x3d_sound_immersive_suites
        sound_audio_clip
        sound_buffer_audio_source
        sound_classic
        sound_movie_texture
        sound_wav_decoder)
    set(_x3d_sound_breadth_suites
        sound_analyser
        sound_channel_routing
        sound_convolver
        sound_listener_capture
        sound_live_input
        sound_processing
        sound_spatial
        sound_stream_output)
    set(X3D_SOUND_THEME_TESTS)
    foreach(_group IN ITEMS immersive breadth)
        set(_target x3d_sound_${_group})
        foreach(_suite IN LISTS _x3d_sound_${_group}_suites)
            target_sources(${_target} PRIVATE
                "${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/tests/${_suite}_test.cpp")
            string(REGEX REPLACE "^sound_" "" _theme "${_suite}")
            set(_test ${_target}_${_theme})
            add_test(NAME ${_test} COMMAND ${_target} "--test-suite=${_suite}")
            list(APPEND X3D_SOUND_THEME_TESTS ${_test})
        endforeach()
    endforeach()
    string(JOIN "," _x3d_sound_breadth_theme_suites ${_x3d_sound_breadth_suites})
    add_test(NAME x3d_sound_breadth COMMAND x3d_sound_breadth
        "--test-suite-exclude=${_x3d_sound_breadth_theme_suites}")

    if(X3D_CPP_BUILD_POC)
        add_test(NAME x3d_poc_layer_compositing_gl
            COMMAND python3
                    "${CMAKE_CURRENT_SOURCE_DIR}/examples/poc_renderer/tests/layer_compositing_gl_test.py"
                    $<TARGET_FILE:x3d_poc_renderer>
                    "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/tests/assets/layer_compositing.x3d")
    endif()

endif()
