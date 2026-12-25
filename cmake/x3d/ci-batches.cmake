# Compile the GCC PR gate in batches. Header isolation retains one TU per header.
if(X3D_CPP_TEST_PCH AND NOT CMAKE_DISABLE_PRECOMPILE_HEADERS)
    # Both shared objects have no fixture definitions and no link step.
    # Keep the larger session header out of the smaller suites.
    set(_x3d_doctest_headers
        <doctest/doctest.h> <X3DExecutionContext.hpp> <X3DParse.hpp>)
    target_precompile_headers(x3d_events_misc PRIVATE ${_x3d_doctest_headers})
    target_precompile_headers(x3d_callback_retirement PRIVATE
        ${_x3d_doctest_headers} <RuntimeSession.hpp>)
    set(_x3d_session_suites
        x3d_extract_tests x3d_codecs_tests x3d_import_tests
        x3d_inline_roundtrip x3d_inline_routes x3d_inline_cycle x3d_inline_containment_cycle
        x3d_session_scripts x3d_browser_services x3d_text_tests x3d_dis_udp_test
        x3d_sim_behavior_test x3d_scene_equiv_test x3d_gate_baseurl_roundtrip_test
        x3drc_script_host_test)

    # Discover the doctest suites after all optional backends are registered.
    get_property(_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    list(REMOVE_ITEM _targets x3d_events_misc x3d_callback_retirement)
    foreach(_target IN LISTS _targets)
        get_target_property(_links ${_target} LINK_LIBRARIES)
        if(_target IN_LIST _x3d_session_suites)
            target_precompile_headers(${_target} REUSE_FROM x3d_callback_retirement)
        elseif(_target STREQUAL "x3d_c_api_doctest")
            # The C API suite includes a C driver and has no C++ runtime includes.
            target_precompile_headers(${_target} PRIVATE
                "$<$<COMPILE_LANGUAGE:CXX>:<doctest/doctest.h$<ANGLE-R>>")
        elseif(x3d_doctest_main IN_LIST _links)
            target_precompile_headers(${_target} REUSE_FROM x3d_events_misc)
        endif()
    endforeach()
endif()

if(NOT CMAKE_DISABLE_PRECOMPILE_HEADERS)
    # The canonicalizer has no feature definitions that would invalidate
    # its PCH for another tool. Keep SDK contract checks independent.
    target_precompile_headers(x3d_canonicalize_unit_test PRIVATE <x3d/sdk.hpp>)
    foreach(_target IN ITEMS x3d_cli x3d_scene_runner x3d_cli_gate_fixture x3drc_serve
            x3d_corpus_sweep x3d_runtime_tick_profile x3d_example_01_load_validate_convert
            x3d_example_02_extract_render_feed x3d_example_03_attach_behavior_tick
            ${_x3d_integration_targets})
        if(TARGET ${_target})
            target_precompile_headers(${_target} REUSE_FROM x3d_canonicalize_unit_test)
        endif()
    endforeach()

    target_precompile_headers(x3d_cpp_runtime PRIVATE <X3DExecutionContext.hpp> <GeometryBounds.hpp>)
endif()

set_target_properties(x3d_cpp_nodes PROPERTIES UNITY_BUILD_BATCH_SIZE 32)
set_target_properties(x3d_cpp_import PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 5)
# Tileset::Impl uses file-local types and must stay in its own translation unit.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/runtime/import/tiles/Tileset.cpp"
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
set_target_properties(x3d_cpp_runtime x3d_cpp_authoring_runtime
    x3d_scene_runner x3d_builtin_dsp x3d_cli x3d_import_tests
    x3d_hanim_skin_tests x3d_sound_immersive x3d_sound_breadth
    PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 6)
if(TARGET x3drc)
    # Server and WebSocketListener also have file-local implementation types.
    set_target_properties(x3drc_script_host x3drc_server_test PROPERTIES UNITY_BUILD ON)
endif()
# This source defines its own SoundScene alongside the shared test helper.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/runtime/sound/tests/sound_depth_test.cpp"
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
if(TARGET x3d_c_objects)
    set_target_properties(x3d_c_objects x3d_c_api_doctest PROPERTIES
        UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 8)
endif()

# Names that a test file declares at column 0 (helpers, types and constants),
# and names that it takes from a shared header with a using-declaration.
function(_x3d_file_local_names file out_own out_shared)
    file(READ "${file}" _text)
    string(REGEX MATCHALL "\n[A-Za-z_][^]\n(={;[]*" _declarations "${_text}")
    set(_own)
    set(_shared)
    foreach(_declaration IN LISTS _declarations)
        if(_declaration MATCHES "^\n(TEST_|SUBCASE|namespace|using namespace|return)")
            continue()
        elseif(_declaration MATCHES "^\nusing .*::([A-Za-z_0-9]+)$")
            list(APPEND _shared "${CMAKE_MATCH_1}")
        elseif(_declaration MATCHES "^\n(struct|class|union|enum class|enum) +([A-Za-z_0-9]+)")
            list(APPEND _own "${CMAKE_MATCH_2}")
        elseif(_declaration MATCHES "([A-Za-z_0-9]+) *$")
            list(APPEND _own "${CMAKE_MATCH_1}")
        endif()
    endforeach()
    set(${out_own} "${_own}" PARENT_SCOPE)
    set(${out_shared} "${_shared}" PARENT_SCOPE)
endfunction()

# Tests often define identically named local helpers, which collide in one
# translation unit. Give each source the next batch without such a collision;
# a source that fits no batch compiles by itself.
function(_x3d_test_batches target count)
    set_target_properties(${target} PROPERTIES UNITY_BUILD ON UNITY_BUILD_MODE GROUP)
    get_target_property(_sources ${target} SOURCES)
    set(_next 0)
    foreach(_source IN LISTS _sources)
        if(NOT IS_ABSOLUTE "${_source}")
            continue()
        endif()
        get_filename_component(_file "${_source}" NAME_WE)
        if(_file IN_LIST ARGN)
            continue()
        endif()
        _x3d_file_local_names("${_source}" _own _shared)
        foreach(_try RANGE 1 ${count})
            set(_batch ${_next})
            math(EXPR _next "(${_next} + 1) % ${count}")
            set(_free TRUE)
            foreach(_name IN LISTS _own)
                if(_name IN_LIST _own_${_batch} OR _name IN_LIST _shared_${_batch})
                    set(_free FALSE)
                endif()
            endforeach()
            foreach(_name IN LISTS _shared)
                if(_name IN_LIST _own_${_batch})
                    set(_free FALSE)
                endif()
            endforeach()
            if(_free)
                list(APPEND _own_${_batch} ${_own})
                list(APPEND _shared_${_batch} ${_shared})
                set_source_files_properties("${_source}" PROPERTIES UNITY_GROUP "batch_${_batch}")
                break()
            endif()
        endforeach()
    endforeach()
endfunction()
_x3d_test_batches(x3d_extract_tests 21)
_x3d_test_batches(x3d_events_tests 12)
_x3d_test_batches(x3d_geometry_scene_tests 6)
_x3d_test_batches(x3d_codecs_tests 5)
# These two collide with their neighbours in ways that column 0 does not show.
_x3d_test_batches(x3d_parse_tests 5 asset_loader_policy_test range_validate_audit_test)
