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

    # Each host checks its own results, including in builds without doctest.
    set(_x3d_exploration_hosts
        modular_housing stage_rig library_archive
        broadcast_clock crane_motion wind_farm
        pipe_shop sail_loft laser_cut
        travel_portal rail_yard design_library
        theater_lights greenhouse_sun weather_fog
        accessible_path platform_gap forklift_zone
        dance_capture sports_balance tailoring
        paint_lab woven_label weld_inspection
        planetarium airport_signs live_scoreboard
        water_fountain volcanic_cloud quarry_lidar
        district_tiles trail_lod
        ticket_kiosk elevator_dispatch
        telescope_tracking sonar_fan
        sculpture_scan road_marking
        cinema_sync print_proof
        kitchen_layout circuit_editor
        marine_chart funicular_grade
        regatta_tracking substation_alarm
        gallery_ingest mobile_delivery
        restoration_cutaway mural_projection)
    set(_x3d_exploration_targets ${_x3d_exploration_hosts})
    list(TRANSFORM _x3d_exploration_targets PREPEND "x3d_integration_")
    set(_x3d_extreme_hosts
        muon_chamber fiber_trace
        ice_core polar_day glacier_rift
        yield_curve auction_floor trade_flows
        eclipse_strip pulsar_clock lunar_crater
        braille_press palimpsest vowel_chart
        paper_fold escapement kiln_shrinkage
        cave_section seismograph karst_drain
        ship_log coin_hoard microfilm
        curling_house high_wire velodrome
        mobius_band klein_map
        pepper_ghost shadow_theatre
        ballot_transfer district_access
        chocolate_mold cheese_wheel
        prism_spectrum film_polarizer
        sundial aqueduct
        solar_sail orbital_handoff
        book_spine split_flap
        punch_tape sorting_network
        weather_balloon hail_radar
        moth_flight penguin_huddle
        cavern_echo ballast_trim)
    set(_x3d_extreme_targets ${_x3d_extreme_hosts})
    list(TRANSFORM _x3d_extreme_targets PREPEND "x3d_integration_")
    set(_x3d_frontier_hosts
        spice_blend fossil_gallery
        pottery_wheel canal_sluice planet_globe
        casting_voids glacier_tomography parcel_scanner
        turbine_service train_clearance auction_gavel
        dye_bath coffee_roaster calligraphy
        porthole candy_nozzle lantern_shade
        translation_booth canyon_delay compressor_meter
        orchard_map border_ferry coastal_atlas
        grain_chute pollen_drift waterfall
        embroidery zoning_hatch
        security_monitor wayfinding
        canyon_walk property_tour
        jewel_case sky_dome
        tram_braking camera_dolly
        stenography freight_manifest
        fruit_grader chess_reach
        radio_studio telemetry_words
        ceramic_tiles loom_shader
        festival_stalls backstage_tree
        baggage_belt bell_hinge
        puppetry ergonomics)
    if(NOT TARGET x3d_cpp::quickjs)
        list(REMOVE_ITEM _x3d_frontier_hosts spice_blend fossil_gallery)
    endif()
    set(_x3d_frontier_targets ${_x3d_frontier_hosts})
    list(TRANSFORM _x3d_frontier_targets PREPEND "x3d_integration_")
    set(_x3d_coverage_hosts
        meteor_trail instrument_rack
        prosthetic_socket printing_press jib_crane
        fresco_layers agate_slice cloud_chamber
        thread_guide mirror_polish sail_cut
        wind_tunnel solar_tracker crash_mat
        oral_history sonar_log debate_hall
        parasol tent_panels skateboard_ramp
        aquarium_ph cable_car sextant
        crop_circle constellation_card pastry_box
        vibration_table podcast_filter
        wood_grain crystal_optics
        lenticular_sign hologram_film
        confetti_drop firefly_census
        trampoline river_banks
        conveyor_print label_roll
        sewing_path radar_cursor
        cable_survey cliff_beacon
        scoreboard multilingual_menu
        flock_registry core_archive
        foil_stamp starlight_print
        shop_window sand_timer)
    set(_x3d_coverage_targets ${_x3d_coverage_hosts})
    list(TRANSFORM _x3d_coverage_targets PREPEND "x3d_integration_")
    set(_x3d_integration_targets)
    foreach(_host IN ITEMS acoustics catalog flight_deck floodplain machine_glb
                           museum robot_arm survey traffic warehouse
                           ${_x3d_exploration_hosts} ${_x3d_extreme_hosts}
                           ${_x3d_frontier_hosts} ${_x3d_coverage_hosts})
        set(_target "x3d_integration_${_host}")
        add_executable(${_target}
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/integrations/${_host}.cpp")
        target_link_libraries(${_target} PRIVATE x3d_cpp::sdk)
        if(_host STREQUAL "spice_blend" OR _host STREQUAL "fossil_gallery")
            target_link_libraries(${_target} PRIVATE x3d_cpp::quickjs)
        endif()
        add_test(NAME ${_target} COMMAND ${_target})
        list(APPEND _x3d_integration_targets ${_target})
    endforeach()
    target_sources(x3d_integration_acoustics PRIVATE ${_x3d_builtin_dsp_sources})
    add_custom_target(x3d_integrations DEPENDS ${_x3d_integration_targets})
    add_custom_target(x3d_explorations DEPENDS ${_x3d_exploration_targets})
    add_custom_target(x3d_extremes DEPENDS ${_x3d_extreme_targets})
    add_custom_target(x3d_frontiers DEPENDS ${_x3d_frontier_targets})
    add_custom_target(x3d_coverage_cases DEPENDS ${_x3d_coverage_targets})

    # Share the SDK parse without making a single-example build depend on
    # another executable. The CI batch preset already shares the CLI's PCH.
    if(NOT _x3d_ci_batches AND NOT CMAKE_DISABLE_PRECOMPILE_HEADERS)
        set(_pch_source "${CMAKE_CURRENT_BINARY_DIR}/generated/explorations.cpp")
        file(GENERATE OUTPUT "${_pch_source}" CONTENT "// SDK precompiled header owner.\n")
        add_library(x3d_exploration_headers OBJECT EXCLUDE_FROM_ALL "${_pch_source}")
        target_link_libraries(x3d_exploration_headers PRIVATE x3d_cpp::sdk)
        target_precompile_headers(x3d_exploration_headers PRIVATE <x3d/sdk.hpp>)
        foreach(_target IN LISTS _x3d_exploration_targets _x3d_extreme_targets
                                 _x3d_frontier_targets _x3d_coverage_targets)
            target_precompile_headers(${_target} REUSE_FROM x3d_exploration_headers)
        endforeach()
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
