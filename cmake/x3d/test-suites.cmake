# Build inputs for the behavior suite, shared by ordinary and sanitizer builds.
if(X3D_CPP_BUILD_TESTS)
    set(_x3d_behavior_targets
        x3d_tiles_tests
        x3d_structural_lifetime
        x3d_hanim_skin_tests
        x3d_physics_solver_settings_test
        x3d_cli
        x3d_codec_roundtrip_audit
        x3d_xml_script_field
        x3d_xml_composed_shader
        x3d_vrml_script_field
        x3d_json_script_field
        x3d_contact_reporter
        x3d_physics_contact_wiring
        x3d_physics_joint_driver
        x3d_inertia_massprops
        x3d_contact_response
        x3d_contact_solver
        x3d_event_scene_bridge
        x3d_sai_context
        x3d_script_system
        x3d_parse_reader
        x3d_classic_vrml_reader
        x3d_proto_front_door
        x3d_proto_expand_audit
        x3d_inline_roundtrip
        x3d_inline_routes
        x3d_inline_cycle
        x3d_inflate_bomb
        x3d_path_confine
        x3d_inline_containment_cycle
        x3d_vrml97_reader
        x3d_json_reader
        x3d_sdk_facade
        x3d_sdk_node_inspection
        x3d_sdk_reference_examples
        x3d_inline_confine
        x3d_authoring_link_contract
        x3d_authoring_builder
        x3d_native_host_contract
        x3d_embed_consumer
        ${_x3d_sound_targets}
        x3d_sound_immersive
        x3d_sound_breadth
        x3d_sim_behavior_test
        x3d_scene_run
        x3d_scene_equiv_test
        x3d_gate_baseurl_roundtrip_test
        x3d_canonicalize_unit_test
        x3d_canon_gate_fixture
        x3d_cli_gate_fixture
        x3d_geometry_scene_tests
        x3d_namespace_taxonomy
        x3d_codecs_tests
        x3d_parse_tests
        x3d_extract_tests
        x3d_placement_ids
        x3d_events_tests
        x3d_fileresolver_test
        x3d_import_tests)
    foreach(_t IN ITEMS x3d_import_assimp_test x3d_import_usd_test)
        if(TARGET ${_t})
            list(APPEND _x3d_behavior_targets ${_t})
        endif()
    endforeach()
    if(TARGET x3d_cpuraster_layer_compositing_test)
        list(APPEND _x3d_behavior_targets x3d_cpuraster_layer_compositing_test)
    endif()
    if(X3D_CPP_BUILD_EXAMPLES)
        list(APPEND _x3d_behavior_targets
            ${_x3d_integration_targets}
            x3d_example_01_load_validate_convert
            x3d_example_02_extract_render_feed
            x3d_example_03_attach_behavior_tick
            x3d_cave_bench
            x3d_corpus_sweep
            x3d_corpus_audit
            x3d_corpus_audit_selftest
            x3d_runtime_tick_profile)
    endif()
    if(TARGET x3d_quickjs)
        list(APPEND _x3d_behavior_targets
            x3d_quickjs_backend_test
            x3d_script_author_runtime
            x3d_session_scripts
            x3d_browser_services
            x3d_script_corpus_e2e)
    endif()
    if(TARGET x3d_ecmascript_backend)
        list(APPEND _x3d_behavior_targets
            x3d_ecmascript_backend_test
            x3d_ecmascript_corpus_smoke_test)
    endif()
    if(TARGET x3d_scene_soak)
        list(APPEND _x3d_behavior_targets x3d_scene_soak)
    endif()
    if(TARGET x3d_kiosk_soak)
        list(APPEND _x3d_behavior_targets x3d_kiosk_soak)
    endif()
    if(TARGET x3d_quickjs_swap)
        list(APPEND _x3d_behavior_targets x3d_quickjs_swap)
    endif()
    if(TARGET x3d_embed_script)
        list(APPEND _x3d_behavior_targets x3d_embed_script)
    endif()

    if(TARGET x3d_c_api_test)
        list(APPEND _x3d_behavior_targets x3d_c_api_test x3d_c_api_doctest x3d_c_exit_leak
            x3d_c_api_threads)
    endif()
    if(TARGET x3drc_server_test)
        list(APPEND _x3d_behavior_targets x3drc_server_test x3drc_serve)
    endif()
    # ECMAScript on an external host (needs Node at configure time).
    foreach(_t IN ITEMS x3drc_ecmascript_host_test x3d_c_script_host_test)
        if(TARGET ${_t})
            list(APPEND _x3d_behavior_targets ${_t})
        endif()
    endforeach()
    foreach(_suite IN ITEMS x3d_behavior_tests x3d_sanitizer_tests)
        add_custom_target(${_suite})
        add_dependencies(${_suite} ${_x3d_behavior_targets})
    endforeach()

    add_custom_target(x3d_compile_contracts DEPENDS x3d_cpp_all_headers)
    if(X3D_CPP_PER_HEADER_CHECKS)
        add_dependencies(x3d_compile_contracts x3d_header_isolation)
    endif()

    # Keep execution selection as explicit as build selection. Some test names
    # differ from their owning targets, and shell-driven tests have no owning
    # executable, so CTest labels are assigned from the public test names.
    set(_x3d_behavior_tests
        x3d_tiles
        x3d_structural_lifetime
        x3d_codec_roundtrip_audit
        x3d_xml_script_field
        x3d_xml_composed_shader
        x3d_vrml_script_field
        x3d_json_script_field
        x3d_contact_reporter
        x3d_physics_contact_wiring
        x3d_physics_joint_driver
        x3d_physics_solver_settings
        x3d_inertia_massprops
        x3d_contact_response
        x3d_contact_solver
        x3d_event_scene_bridge
        x3d_sai_context
        x3d_script_system
        x3d_parse_reader
        x3d_classic_vrml_reader
        x3d_proto_front_door
        x3d_proto_expand_audit
        x3d_inline_roundtrip
        x3d_inline_routes
        x3d_inline_cycle
        x3d_inflate_bomb
        x3d_path_confine
        x3d_inline_containment_cycle
        x3d_vrml97_reader
        x3d_json_reader
        x3d_sdk_facade
        x3d_sdk_node_inspection
        x3d_sdk_reference_examples
        x3d_inline_confine
        x3d_authoring_link_contract
        x3d_authoring_builder
        x3d_native_host_contract
        x3d_embed_consumer
        x3d_sound_system
        x3d_sound_priority
        x3d_sound_enabled
        x3d_sound_delay
        x3d_sound_dynamics
        x3d_sound_periodicwave
        x3d_sound_waveshaper
        x3d_sound_breadth
        ${X3D_SOUND_THEME_TESTS}
        x3d_cli_test
        x3d_sim_behavior_test
        x3d_scene_suite
        x3d_scene_relations
        ${_x3d_spec_model_tests}
        x3d_scene_equiv_test
        x3d_gate_baseurl_roundtrip_test
        x3d_canonicalize_unit_test
        x3d_canon_gate_test
        x3d_cli_gate_test
        x3d_geometry_scene
        ${X3D_VIEW_DEPENDENT_THEME_TESTS}
        x3d_namespace_taxonomy
        x3d_codecs_tests
        x3d_parse_tests
        x3d_extract_tests
        x3d_placement_ids
        ${X3D_EXTRACT_THEME_TESTS}
        ${X3D_EXTRACT_CAPACITY_TESTS}
        x3d_events_tests
        x3d_hanim_skin_tests
        x3d_fileresolver_test
        x3d_import)
    foreach(_t IN ITEMS x3d_import_assimp x3d_import_usd)
        if(TEST ${_t})
            list(APPEND _x3d_behavior_tests ${_t})
        endif()
    endforeach()
    list(APPEND _x3d_behavior_tests x3d_scene_run_inline_glb)
    if(TEST x3d_cpuraster_layer_compositing_test)
        list(APPEND _x3d_behavior_tests x3d_cpuraster_layer_compositing_test)
    endif()
    if(X3D_CPP_BUILD_EXAMPLES)
        list(APPEND _x3d_behavior_tests
            ${_x3d_integration_targets}
            x3d_example_01_load_validate_convert
            x3d_example_02_extract_render_feed
            x3d_example_03_attach_behavior_tick
            x3d_cave_bench_smoke
            x3d_corpus_smoke
            x3d_corpus_audit_smoke
            x3d_corpus_audit_selftest
            x3d_corpus_tools_cli_test)
    endif()
    if(TARGET x3d_quickjs)
        list(APPEND _x3d_behavior_tests
            x3d_quickjs_backend
            x3d_script_author_runtime
            x3d_session_scripts
            x3d_browser_services
            x3d_script_corpus_e2e)
    endif()
    if(TARGET x3d_ecmascript_backend)
        list(APPEND _x3d_behavior_tests
            x3d_ecmascript_backend
            x3d_ecmascript_corpus_smoke)
    endif()
    if(TARGET x3d_scene_soak)
        list(APPEND _x3d_behavior_tests x3d_scene_soak_teardown)
        if(NOT X3D_CPP_SAN)
            list(APPEND _x3d_behavior_tests x3d_scene_soak_smoke x3d_scene_soak_finds_leak)
        endif()
    endif()
    if(TARGET x3d_kiosk_soak AND NOT X3D_CPP_SAN)
        list(APPEND _x3d_behavior_tests x3d_kiosk_soak_smoke)
    endif()
    if(TARGET x3d_quickjs_swap)
        list(APPEND _x3d_behavior_tests x3d_quickjs_swap)
    endif()
    if(TARGET x3d_embed_script)
        list(APPEND _x3d_behavior_tests x3d_embed_script)
    endif()
    if(NOT X3D_CPP_SAN)
        list(APPEND _x3d_behavior_tests x3d_scene_suite_mutation)
    endif()

    if(TARGET x3d_c_api_test)
        list(APPEND _x3d_behavior_tests x3d_c_api_test x3d_c_api_doctest x3d_c_exit_leak
            ${X3D_C_API_THEME_TESTS} ${X3D_C_API_THREAD_TESTS})
        if(TEST x3d_c_api_exports)
            list(APPEND _x3d_behavior_tests x3d_c_api_exports)
        endif()
    endif()
    if(TARGET x3drc_server_test)
        list(APPEND _x3d_behavior_tests x3drc_server_test)
        if(TEST x3drc_acceptance)
            list(APPEND _x3d_behavior_tests x3drc_acceptance)
        endif()
    endif()
    foreach(_t IN ITEMS x3drc_ecmascript_host_test x3d_c_script_host_test)
        if(TEST ${_t})
            list(APPEND _x3d_behavior_tests ${_t})
        endif()
    endforeach()
    if(X3D_CPP_SAN)
        # These suites run x3d_scene_run or x3d_cli once per generated case or
        # rewrite, exercising the same C++ paths as x3d_scene_suite; under the
        # sanitizers they cost more time than the rest of the set together.
        # The unsanitized gates still run them.
        list(REMOVE_ITEM _x3d_behavior_tests
            ${_x3d_spec_model_tests} x3d_scene_relations x3d_cli_test)
    endif()
    set_tests_properties(${_x3d_behavior_tests} PROPERTIES LABELS behavior)
    if(X3D_CPP_BUILD_EXAMPLES)
        set_property(TEST ${_x3d_integration_targets} APPEND PROPERTY LABELS integration)
        set_property(TEST ${_x3d_exploration_targets} APPEND PROPERTY LABELS exploration)
        set_property(TEST ${_x3d_extreme_targets} APPEND PROPERTY LABELS extreme)
        set_property(TEST ${_x3d_frontier_targets} APPEND PROPERTY LABELS frontier)
        set_property(TEST ${_x3d_coverage_targets} APPEND PROPERTY LABELS node-coverage)
        set_property(TEST ${_x3d_workflow_targets} APPEND PROPERTY LABELS workflow)
        set_property(TEST ${_x3d_atlas_targets} APPEND PROPERTY LABELS atlas)
    endif()
    if(X3D_CPP_SAN)
        # The cpp-san-test CI job runs this label as one shard and the rest of
        # the behavior label as the other; the scene suite alone takes about as
        # long as everything else under the sanitizers.
        set_tests_properties(x3d_scene_suite PROPERTIES LABELS "behavior;san-shard-a")
    endif()

    set(_x3d_compile_contract_tests
        x3d_cpp_all_headers
        x3d_dev_tooling_isolation
        x3d_test_selection_examples_on
        x3d_test_selection_examples_off
        x3d_no_tests_build_contract
        x3d_configure_messages
        x3d_parent_install_contract)
    if(X3D_CPP_PER_HEADER_CHECKS)
        list(APPEND _x3d_compile_contract_tests x3d_header_isolation)
    endif()

    if(TARGET x3d_c_header_test)
        add_dependencies(x3d_compile_contracts x3d_c_header_test)
        list(APPEND _x3d_compile_contract_tests x3d_c_header_test)
    endif()
    set_tests_properties(
        ${_x3d_compile_contract_tests} PROPERTIES LABELS compile-contract)

    # Tests in which threads share the library: what the tsan preset builds
    # (x3d_thread_tests) and runs (the `threads` label).
    add_custom_target(x3d_thread_tests)
    foreach(_t IN ITEMS x3d_c_api_threads x3d_c_api_doctest x3drc_server_test x3d_text_tests
            x3d_texture_tests x3d_movie_tests x3d_dis_udp_test x3d_assetresolver_backend_a_test)
        if(TARGET ${_t})
            add_dependencies(x3d_thread_tests ${_t})
        endif()
    endforeach()
    foreach(_t IN ITEMS ${X3D_C_API_THREAD_TESTS} x3d_c_api_doctest_c_api_session
            x3d_c_api_doctest_c_api_every_call x3d_c_api_doctest_c_api_work_limits
            x3d_c_api_doctest_c_api_movie x3drc_server_test x3d_text_tests x3d_texture_tests
            x3d_movie_tests x3d_dis_udp x3d_assetresolver_backend_a_test)
        if(TEST ${_t})
            set_property(TEST ${_t} APPEND PROPERTY LABELS threads)
        endif()
    endforeach()
endif()
