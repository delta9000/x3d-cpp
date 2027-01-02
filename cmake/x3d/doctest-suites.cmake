# cmake/x3d/doctest-suites.cmake — the grouped doctest binaries (math/scene, codecs,
# parse, extract, events) and the namespace-taxonomy lock.

# Each shard is a CTest name, relative cost and doctest case filter. Derive
# the parent exclusion from those same filters, keeping any suite restriction
# on both sides. New cases still run in the parent unless they match a shard.
# doctest splits a filter at each comma, so one with a comma would match no case.
function(_x3d_doctest_shards out binary timeout)
    cmake_parse_arguments(PARSE_ARGV 3 group "" "" "FILTERS;SHARDS")
    set(_taken)
    while(group_SHARDS)
        list(POP_FRONT group_SHARDS _test _cost _cases)
        if(_cases MATCHES ",")
            message(FATAL_ERROR "${_test}: the case filter \"${_cases}\" has a comma")
        endif()
        add_test(NAME ${_test} COMMAND ${binary} ${group_FILTERS} "--test-case=${_cases}")
        set_tests_properties(${_test} PROPERTIES LABELS behavior TIMEOUT ${timeout} COST ${_cost})
        list(APPEND _taken "${_cases}")
    endwhile()
    string(JOIN "," _excluded ${_taken})
    list(APPEND group_FILTERS "--test-case-exclude=${_excluded}")
    set(${out} "${group_FILTERS}" PARENT_SCOPE)
endfunction()

# Math and scene doctest suite.
if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    add_executable(x3d_geometry_scene_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/math/tests/mat4_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/math/tests/aabb_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/math/tests/mat4_inverse_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/math/tests/vec_math_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/math/tests/intersect_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/math/tests/geo_projection_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/geo_projection_ownership_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tinygeoid/tests/tinygeoid_geoid_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/geometry_bounds_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/getfield_typecheck_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/dirty_tracker_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/node_list_diff_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/billboard_basis_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/viewer_world_pose_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/transform_system_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/transform_system_hanim_cadpart_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/bounds_system_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/bounds_shared_subgraph_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/bounds_cycle_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/cycle_breaker_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/walker_cycle_guard_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/walker_budget_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/deep_chain_teardown_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_system_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_index_equivalence_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_index_perf_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_surface_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/displaced_pick_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/box_tree_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/collision_index_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/interface_registry_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/scene_extractor_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/poc_triangle_asset_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/binding_stack_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/binding_system_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/bind_time_conformance_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/binding_stack_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_turning_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_thin_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_layout_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/pick_cut_test.cpp")
    set(_x3d_view_dependent_suites
        view_dependent_billboard_lod
        view_dependent_proximity_sensor
        view_dependent_sensor_paths
        view_dependent_transform_sensor
        view_dependent_visibility)
    foreach(_suite IN LISTS _x3d_view_dependent_suites)
        target_sources(x3d_geometry_scene_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/${_suite}_test.cpp")
    endforeach()
    target_sources(x3d_geometry_scene_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/convex_overlap_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/scene/tests/view_placement_test.cpp")
    find_package(Threads REQUIRED)
    target_link_libraries(x3d_geometry_scene_tests PRIVATE
        x3d_cpp::sdk x3d_doctest_main Threads::Threads)
    target_include_directories(x3d_geometry_scene_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/io/tinygeoid")
    # poc_triangle_asset_test needs its fixture path.
    target_compile_definitions(x3d_geometry_scene_tests PRIVATE
        "X3D_POC_TRIANGLE_ASSET=\"${CMAKE_CURRENT_SOURCE_DIR}/examples/poc_renderer/assets/triangle.x3d\"")
    string(JOIN "," _x3d_view_dependent_theme_suites ${_x3d_view_dependent_suites})
    _x3d_doctest_shards(_scene_filters x3d_geometry_scene_tests 120
        FILTERS "--test-suite-exclude=${_x3d_view_dependent_theme_suites}"
        SHARDS
            x3d_geometry_scene_deep_session 5 "deep chain: a running session*"
            x3d_geometry_scene_collision_index_a 7 "collision index matches a walk*first worlds"
            x3d_geometry_scene_collision_index_b 7 "collision index matches a walk*other worlds"
            x3d_geometry_scene_turned_picks 8 "turned and simulated placements pick*"
            x3d_geometry_scene_layout_frames 5 "kept layout frames follow every write*"
            x3d_geometry_scene_layout_styles 5 "*screen font style can be set and taken away")
    add_test(NAME x3d_geometry_scene COMMAND x3d_geometry_scene_tests ${_scene_filters})
    set_tests_properties(x3d_geometry_scene PROPERTIES TIMEOUT 300)
    set(X3D_VIEW_DEPENDENT_THEME_TESTS)
    foreach(_suite IN LISTS _x3d_view_dependent_suites)
        set(_test x3d_geometry_scene_${_suite})
        add_test(NAME ${_test} COMMAND x3d_geometry_scene_tests "--test-suite=${_suite}")
        set_tests_properties(${_test} PROPERTIES TIMEOUT 120)
        list(APPEND X3D_VIEW_DEPENDENT_THEME_TESTS ${_test})
    endforeach()
endif()

# Namespace taxonomy lock (ADR-0039): pin x3d::core / x3d::nodes placement
if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    add_executable(x3d_namespace_taxonomy
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/tests/namespace_taxonomy_test.cpp")
    target_link_libraries(x3d_namespace_taxonomy PRIVATE x3d_cpp::sdk)
    target_include_directories(x3d_namespace_taxonomy PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
    add_test(NAME x3d_namespace_taxonomy COMMAND x3d_namespace_taxonomy)
endif()

# doctest grouped binary: codecs tests
if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    add_executable(x3d_codecs_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/vrml_mf_bracket_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/vrml97_writer_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_instance_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_body_defscope_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/enum_quote_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/xml_proto_capture_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_import_runtime_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_decl_body_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_deep_is_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_is_json_vrml_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_writer_parity_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_appinfo_json_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_sfnode_default_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_author_field_is_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_extern_url_json_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/proto_nested_instance_placement_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/nested_protoinstance_roundtrip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/initializeonly_read_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/codec_conformance_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/from_chars_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/fval_extended_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/sfimage_overflow_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/xml_depth_guard_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/script_cdata_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/uom_type_pin_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/hanim_container_order_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/metadata_container_default_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/codec_string_hardening_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/encoding_interop_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/version_header_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/writer_text_test.cpp")
    target_link_libraries(x3d_codecs_tests PRIVATE
        x3d_cpp::sdk x3d_doctest_main)
    target_include_directories(x3d_codecs_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
    target_compile_definitions(x3d_codecs_tests PRIVATE
        "X3D_WRITER_TEXT_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/codecs/tests/data/writer_text\"")
    add_test(NAME x3d_codecs_tests COMMAND x3d_codecs_tests)
    set_tests_properties(x3d_codecs_tests PROPERTIES TIMEOUT 180)
endif()

# doctest grouped binary: parse tests
if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    add_executable(x3d_parse_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/proto_clone_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/field_view_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/proto_expand_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/proto_nested_body_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/json_proto_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/vrml97_proto_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inline_carriers_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/inline_expand_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/lenient_read_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/encoding_lex_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/json_surrogate_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/strict_scalar_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/range_warnings_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/value_syntax_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/string_scene_factory_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/unknown_node_passthrough_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/cyclic_use_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/forward_use_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/range_validate_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/version_floor_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/version_fit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/reader_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/parser_depth_guard_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/input_budget_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/parse_budget_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/asset_proto_resolver_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/asset_loader_policy_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/message_lines_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/core_diagnostics_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/reader_text_test.cpp")
    target_link_libraries(x3d_parse_tests PRIVATE
        x3d_cpp::sdk x3d_doctest_main)
    target_include_directories(x3d_parse_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
    target_compile_definitions(x3d_parse_tests PRIVATE
        "X3D_READER_TEXT_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/runtime/parse/tests/data/reader_text\"")
    _x3d_doctest_shards(_parse_filters x3d_parse_tests 180 SHARDS
        x3d_parse_tests_wide 2 "readers attach many children to one parent in order"
        x3d_parse_tests_dom 2 "JsonLite DOM stays within a fixed multiple of its input")
    add_test(NAME x3d_parse_tests COMMAND x3d_parse_tests ${_parse_filters})
    set_tests_properties(x3d_parse_tests PROPERTIES TIMEOUT 180)
endif()

# doctest grouped binary: extract tests
if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    add_executable(x3d_extract_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/render_item_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/render_budget_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_delta_perf_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_instancing_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_delta_contract_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_view_delta_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_selection_delta_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_scoped_selection_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_scoped_light_fog_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_state_delta_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_visibility_delta_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/inline_diagnostics_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/control_primitives_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/field_value_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/default_viewer_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/resolver_base_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/interactive_profile_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/pointing_without_navigation_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/navigation_session_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/viewpoint_transition_session_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/shader_selection_test.cpp"
        ${_x3d_callback_retirement}
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/runtime_diagnostic_counters_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_diagnostic_counter_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/material_system_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/render_hints_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/texture_mapping_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/texture_outputs_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/url_refresh_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/inline_sharing_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/environment_light_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/texture_orm_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_composed_geometry_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_attributes_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_primitives_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_geospatial_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_elevationgrid_winding_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_grid_attributes_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_fog_coordinate_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_extrusion_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_extrusion_scp_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_topology_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_crease_normals_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_default_texcoords_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_grid_texcoords_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_extrusion_texcoords_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_primitive_texcoords_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_texture_seams_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/texture_extract_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/text_layout_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/text_extract_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/asset_resolver_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_snapshot_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_fog_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/camera_feed_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_clip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/background_desc_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/generated_cube_map_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/rendered_texture_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/inline_geometry_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/gaussian_splats_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/volume_render_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/particles_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/texture_projector_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_incremental_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_skipped_geometry_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_layers_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/layer_bindings_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/layout_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_collision_proxy_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_cad_face_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_hanim_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/light_system_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_light_scope_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_moving_objects_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/render_feed_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/packed_mesh_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/packed_mesh_view_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/render_item_geometry_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/external_geom_seam_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_normals_triangulation_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_triangle_sets_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/shader_binding_plan_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/shader_translate_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/shader_uniform_data_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/castshadow_extract_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/nurbs_eval_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/constrained_triangulation_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_nurbs_trim_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_nurbs_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_nurbs_swept_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_geom2d_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scheme_router_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/extract_untrusted_input_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/runtime_session_edits_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/wide_group_edit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_edge_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/structural_edit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/splat_lod_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/navigation_view_session_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/geo_lod_tiles_test.cpp")
    set(_x3d_gltf_writer_suites
        gltf_writer_animation
        gltf_writer_container
        gltf_writer_environment
        gltf_writer_geometry
        gltf_writer_hanim
        gltf_writer_materials
        gltf_writer_morph_targets)
    foreach(_suite IN LISTS _x3d_gltf_writer_suites)
        target_sources(x3d_extract_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/${_suite}_test.cpp")
    endforeach()
    set(_x3d_validate_suites
        validate_appearance
        validate_document
        validate_environment
        validate_field_limits
        validate_geometry
        validate_hanim
        validate_hints
        validate_motion
        validate_profiles
        validate_sound)
    set(_x3d_runtime_session_suites
        runtime_session_geometry_capacity
        runtime_session_inline
        runtime_session_lifecycle
        runtime_session_physics
        runtime_session_profiles
        runtime_session_prototypes
        runtime_session_rendering
        runtime_session_units)
    foreach(_suite IN LISTS _x3d_validate_suites)
        target_sources(x3d_extract_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/validate/tests/${_suite}_test.cpp")
    endforeach()
    set(_x3d_runtime_session_test_sources)
    foreach(_suite IN LISTS _x3d_runtime_session_suites)
        list(APPEND _x3d_runtime_session_test_sources
            "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/${_suite}_test.cpp")
    endforeach()
    target_sources(x3d_extract_tests PRIVATE ${_x3d_runtime_session_test_sources})
    # Last, so that the CI batches of the other sources stay as they are.
    target_sources(x3d_extract_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_extractor_shared_content_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/mesh_builder_degenerate_input_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/field_edit_feed_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/scene_reading_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/extract/tests/session_view_test.cpp")
    find_package(Threads REQUIRED)
    target_link_libraries(x3d_extract_tests PRIVATE
        x3d_cpp::sdk x3d_doctest_main Threads::Threads)
    target_include_directories(x3d_extract_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
    target_compile_definitions(x3d_extract_tests PRIVATE
        "X3D_SCENE_SUITE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/scenes\""
        "X3D_LAYERING_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/layering\""
        "X3D_NURBS_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/nurbs\"")
    # The largest profile-capacity cases run in separate CTest entries so
    # `ctest -j` can run them alongside the main extraction suite.
    set(_x3d_extract_capacity_authored
        "RuntimeSession: extracts line and triangle runs at authored profile capacities")
    set(_x3d_extract_capacity_cad_prefix "RuntimeSession: CADInterchange geometry limits: ")
    set(_x3d_extract_capacity_cad_properties
        "CADInterchange accepts the geometric property limits and extracts the last indexed tuple")
    set(_profile_nurbs "Full profile extracts NURBS geometry and texture coordinates at order 30")
    string(JOIN "," _profile_validation
        "validate checks profile-specific geometric property array limits"
        "Annex profile arrays count typed tuples and times across encodings")
    string(JOIN "," _profile_mesh
        "RuntimeSession: PointSet reaches the authored capacity of each profile"
        "RuntimeSession: mesh extraction reaches the last geometric property at profile capacity")
    string(JOIN "," _profile_fixtures
        "Annex grouping limits count authored placements and keep 500 shared shapes"
        "Full profile extracts the last of 16000 authored grid heights")
    set(_profile_groups fixtures nurbs validation mesh)
    set(_profile_cases)
    foreach(_group IN LISTS _profile_groups)
        list(APPEND _profile_cases "${_profile_${_group}}")
    endforeach()
    string(JOIN "," _x3d_extract_capacity_cases
        "${_x3d_extract_capacity_authored}"
        "${_x3d_extract_capacity_cad_prefix}*"
        "${_x3d_extract_capacity_cad_properties}"
        ${_profile_cases})
    string(JOIN "," _x3d_extract_theme_suites
        ${_x3d_validate_suites} ${_x3d_runtime_session_suites} ${_x3d_gltf_writer_suites})
    _x3d_doctest_shards(_extract_filters x3d_extract_tests 180
        FILTERS "--test-suite-exclude=${_x3d_extract_theme_suites}"
        SHARDS
            x3d_extract_tests_spine 2 "untrusted input: a long coincident spine is checked in one pass"
            x3d_extract_tests_selection 3 "*selection refresh matches a full snapshot*"
            x3d_extract_tests_structural_edits 23 "indexes and the feed after random edits*"
            x3d_extract_tests_field_edits 10 "the feed after random field writes*"
            x3d_extract_tests_callback_edits 24 "random edits from the callbacks*"
            x3d_extract_tests_geographic_edits 24 "GeoOrigin and geographic writes*"
            x3d_extract_tests_geolod_edits 24 "GeoLOD tiles that load*"
            x3d_extract_tests_edit_batches 23 "batches of edits are taken whole*"
            x3d_extract_tests_root_edits 23 "root nodes and PROTO instances that come and go*"
            x3d_extract_tests_particle_bounces 12 "Particles: many bounces leak nothing*"
            x3d_extract_tests_cube_map_edits 6 "generatedCubeMaps equals a scan*")
    add_executable(x3d_placement_ids runtime/extract/tests/placement_ids.cpp)
    target_link_libraries(x3d_placement_ids PRIVATE x3d_cpp::sdk)
    add_test(NAME x3d_placement_ids COMMAND "${CMAKE_COMMAND}"
        "-DPROBE=$<TARGET_FILE:x3d_placement_ids>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/placement_ids.cmake")

    add_test(NAME x3d_extract_tests COMMAND x3d_extract_tests ${_extract_filters})
    set_tests_properties(x3d_extract_tests PROPERTIES TIMEOUT 300)
    set(X3D_EXTRACT_THEME_TESTS)
    foreach(_suite IN LISTS _x3d_validate_suites _x3d_runtime_session_suites _x3d_gltf_writer_suites)
        set(_test x3d_extract_tests_${_suite})
        add_test(NAME ${_test} COMMAND x3d_extract_tests
            "--test-suite=${_suite}"
            "--test-case-exclude=${_x3d_extract_capacity_cases}")
        set_tests_properties(${_test} PROPERTIES TIMEOUT 180)
        list(APPEND X3D_EXTRACT_THEME_TESTS ${_test})
    endforeach()
    set(X3D_EXTRACT_CAPACITY_TESTS x3d_extract_capacity_authored)
    add_test(NAME x3d_extract_capacity_authored COMMAND x3d_extract_tests
        "--test-case=${_x3d_extract_capacity_authored}")
    foreach(_part IN ITEMS lines indexed_sets coordinate_sets indexed_faces strip_quad_faces)
        list(APPEND X3D_EXTRACT_CAPACITY_TESTS x3d_extract_capacity_${_part})
    endforeach()
    add_test(NAME x3d_extract_capacity_lines COMMAND x3d_extract_tests
        "--test-case=${_x3d_extract_capacity_cad_prefix}lines")
    add_test(NAME x3d_extract_capacity_indexed_sets COMMAND x3d_extract_tests
        "--test-case=${_x3d_extract_capacity_cad_prefix}indexed triangle and quad sets")
    add_test(NAME x3d_extract_capacity_coordinate_sets COMMAND x3d_extract_tests
        "--test-case=${_x3d_extract_capacity_cad_prefix}coordinate-only triangle sets")
    add_test(NAME x3d_extract_capacity_indexed_faces COMMAND x3d_extract_tests
        "--test-case=${_x3d_extract_capacity_cad_prefix}indexed triangle faces beyond the index limit")
    add_test(NAME x3d_extract_capacity_strip_quad_faces COMMAND x3d_extract_tests
        "--test-case=${_x3d_extract_capacity_cad_prefix}strip and quad faces beyond the index limit")
    set_tests_properties(${X3D_EXTRACT_CAPACITY_TESTS} PROPERTIES TIMEOUT 300)
    add_test(NAME x3d_extract_capacity_cad_properties COMMAND x3d_extract_tests
        "--test-case=${_x3d_extract_capacity_cad_properties}")
    set_tests_properties(x3d_extract_capacity_cad_properties PROPERTIES TIMEOUT 180)
    list(APPEND X3D_EXTRACT_CAPACITY_TESTS x3d_extract_capacity_cad_properties)
    if(X3D_CPP_SAN)
        string(JOIN "," _profile_fixtures ${_profile_cases})
        set(_profile_groups fixtures)
    endif()
    foreach(_group IN LISTS _profile_groups)
        set(_test x3d_extract_capacity_profile_${_group})
        add_test(NAME ${_test} COMMAND x3d_extract_tests "--test-case=${_profile_${_group}}")
        set_tests_properties(${_test} PROPERTIES TIMEOUT 180)
        list(APPEND X3D_EXTRACT_CAPACITY_TESTS ${_test})
    endforeach()
endif()

if(X3D_CPP_BUILD_TESTS AND X3D_CPP_BUILD_CPURASTER)
    add_executable(x3d_cpuraster_layer_compositing_test
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/tests/layer_compositing_test.cpp")
    target_link_libraries(x3d_cpuraster_layer_compositing_test PRIVATE
        x3d_cpp::x3d_cpp x3d_doctest_main)
    target_include_directories(x3d_cpuraster_layer_compositing_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster")
    target_compile_definitions(x3d_cpuraster_layer_compositing_test PRIVATE
        "X3D_CPURASTER_TEST_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/tests\"")
    add_dependencies(x3d_cpuraster_tests x3d_cpuraster_layer_compositing_test)
    add_test(NAME x3d_cpuraster_layer_compositing_test
        COMMAND x3d_cpuraster_layer_compositing_test)
endif()

# The pictures behind `x3d render`.
if(X3D_CPP_BUILD_TESTS)
    add_executable(x3d_picture_test
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/cpu_raster/tests/picture_test.cpp")
    target_link_libraries(x3d_picture_test PRIVATE x3d_picture x3d_doctest_main)
    add_test(NAME x3d_picture_test COMMAND x3d_picture_test)
endif()

# doctest grouped binary: events tests
if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    add_executable(x3d_events_tests
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/dynamic_field_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/scene_author_field_ownership_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/mem_safety_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/cascade_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/cascade_observer_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/cascade_conformance_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/cascade_alias_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/transform_dirty_tick_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/bounds_tick_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/bindable_tick_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/write_field_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pick_view_tick_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/tick_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pointer_state_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pointing_sensor_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pointing_sensor_skip_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pointer_arbitration_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/standard_runtime_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/hanim_motion_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/hanim_pose_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/dis_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/nav_arbitration_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/interactive_wiring_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/drag_math_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/key_state_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/navigation_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/navigation_gestures_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/collision_test.cpp"
        ${_x3d_events_misc}
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/media_time_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/nav_pointer_screen_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/viewpoint_offset_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/viewpoint_bind_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/animation_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/interpolator_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/output_admission_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/interpolator_output_admission_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/follower_conformance_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/interpolator_conformance_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/event_utility_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/event_utility_output_admission_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/key_device_sensor_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pick_sensor_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pick_sensor_component_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/node_lifecycle_audit_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/timesensor_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/timesensor_rtc_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/cascade_dynamic_route_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/cascade_author_field_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/proto_interface_state_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/loadsensor_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/slerp_normal_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/pick_sensor_surface_test.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/events/tests/navigation_limits_test.cpp")
    target_link_libraries(x3d_events_tests PRIVATE
        x3d_cpp::sdk x3d_doctest_main)
    if(MSVC)
        target_compile_options(x3d_events_tests PRIVATE /bigobj)
    endif()
    target_include_directories(x3d_events_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/runtime/test_support")
    _x3d_doctest_shards(_event_filters x3d_events_tests 180 SHARDS
        x3d_events_tests_chaser 1 "CoordinateChaser ends older transitions early*")
    add_test(NAME x3d_events_tests COMMAND x3d_events_tests ${_event_filters})
    set_tests_properties(x3d_events_tests PROPERTIES TIMEOUT 180)
endif()

if(X3D_CPP_BUILD_TESTS AND TARGET x3d_cpp_nodes)
    option(X3D_CPP_TEST_PCH
        "Precompile stable STL, doctest, and core headers for grouped doctest binaries"
        ON)
    if(X3D_CPP_TEST_PCH AND NOT _x3d_ci_batches)
        foreach(_suite_target IN ITEMS
                x3d_geometry_scene_tests
                x3d_codecs_tests
                x3d_parse_tests
                x3d_extract_tests
                x3d_events_tests)
            if(TARGET ${_suite_target})
                target_precompile_headers(${_suite_target} PRIVATE
                    <doctest/doctest.h>
                    <x3d/core/X3Dtypes.hpp>
                    <x3d/core/X3Denums.hpp>
                    <x3d/core/X3DReflection.hpp>
                    <algorithm>
                    <any>
                    <array>
                    <cmath>
                    <cstdint>
                    <functional>
                    <map>
                    <memory>
                    <optional>
                    <set>
                    <sstream>
                    <stdexcept>
                    <string>
                    <string_view>
                    <unordered_map>
                    <unordered_set>
                    <utility>
                    <variant>
                    <vector>)
            endif()
        endforeach()
    endif()

    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES
       AND NOT X3D_CPP_SAN AND NOT X3D_CPP_FUZZ AND NOT X3D_CPP_WERROR
       AND NOT MSVC)
        set_source_files_properties(
            ${_x3d_runtime_session_test_sources}
            PROPERTIES
                COMPILE_OPTIONS "-O2"
                SKIP_PRECOMPILE_HEADERS ON)
    endif()
endif()

# Fresh CI builds have no CTest timing history. Give the long scene runs
# and large mesh cases a head start, leaving short tests to fill free slots.
if(X3D_CPP_BUILD_TESTS AND NOT X3D_CPP_SAN)
    foreach(_test IN LISTS _x3d_spec_model_tests)
        if(_test MATCHES "_run_(3|6|7)$")
            set_tests_properties(${_test} PROPERTIES COST 85)
        elseif(_test MATCHES "_run_")
            set_tests_properties(${_test} PROPERTIES COST 60)
        else()
            set_tests_properties(${_test} PROPERTIES COST 10)
        endif()
    endforeach()
    set_tests_properties(x3d_scene_relations x3d_scene_suite x3d_scene_suite_mutation
        PROPERTIES COST 25)
    set_tests_properties(x3d_cli_test x3d_extract_capacity_strip_quad_faces
        x3d_extract_capacity_coordinate_sets x3d_extract_capacity_indexed_sets
        PROPERTIES COST 15)
    set_tests_properties(x3d_extract_capacity_cad_properties x3d_extract_capacity_indexed_faces
        x3d_extract_capacity_lines PROPERTIES COST 8)
    set_tests_properties(x3d_geometry_scene x3d_parse_tests x3d_extract_tests x3d_events_tests
        x3d_extract_capacity_profile_nurbs x3d_extract_capacity_profile_mesh
        x3d_extract_capacity_profile_validation x3d_extract_capacity_profile_fixtures
        x3d_extract_tests_validate_field_limits x3d_extract_tests_validate_geometry
        PROPERTIES COST 3)
endif()
