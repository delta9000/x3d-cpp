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
    set(_x3d_workflow_hosts
        # Spatial streaming and cartography
        hilltop_gauge marsh_plugs ice_road_posts
        dateline_buoys sherd_register fog_octants
        coral_wall levee_settlement aurora_bands
        radio_masts
        # Asset conversion and interchange
        seat_blocks drum_accents swatch_budget
        display_filter weir_crest juggling_arc
        peacock_feather lookbook_zoom decal_atlas
        ski_flex
        # Design revisions and scene identity
        scooter_trial archery_inlay apiary_notes
        soup_service mask_registration skylight_undo
        rain_barrel bouldering_reset herb_towers
        marble_run
        # Resource loading and recovery
        lobster_creels tea_withering organ_pipe_bank
        hangar_bay nest_cams drip_hose
        tree_quadrat wafer_retest hostel_bunks
        bank_putt
        # Acoustic processing and routing
        aviary_streams bat_replay cricket_loop
        dark_ride_fade harbor_horn mill_headsets
        pinball_mixer rink_intercom shutter_delay
        zipline_doppler
        # Clocks and event ordering
        olive_pitter badger_hide night_kites
        mineral_carousel wax_dipper prism_sweep
        kayak_slalom ice_revue squid_watch
        fleece_scale
        # Camera controls and navigation
        harmonica_reeds drydock_cradle dressage_replay
        lanternfish_transect glass_furnace salt_pan_walk
        tessera_loupe parade_float snowflake_stereo
        mangrove_canopy
        # Geometry queries and selection
        costume_pull float_shell seal_census
        fm_tuner sweeper_step rain_sail
        stamp_album seedling_bench drum_head
        wall_locator
        # Document fidelity and profiles
        record_turntable market_coupons bollard_gaps
        lecture_overlays laundry_shift poetry_zine
        stereo_reels leaf_scanner bmx_rollers
        race_bibs
        # Typesetting and human input
        crossword_drafts dictation_drill rowing_splits
        hebrew_tiles scroll_mount aquifer_log
        sorbet_display parking_tariffs weather_vane
        photo_booth
        # Motion, dynamics and force reporting
        croquet_exchange satin_feed plate_exposure
        samara_brake orbital_wheels orchard_caster
        torsion_balance keg_sleeve wave_piston
        archival_foam
        # Shader parameters and materials
        contact_plating moth_wing_mask teleprompter_glare
        algae_drum picket_aliasing vortex_tank
        hob_thermogram balloon_haze snell_window
        drought_overlay
        # Terrain and environmental effects
        bust_catalogue caldera_uplift cleanroom_wipe
        compost_bays equatorial_albedo photodiode_raster
        pool_lane_reader reef_narrator slate_roof
        tram_billboard
        # Articulated movement and ergonomics
        tactile_glove visor_glint lip_closure
        stereo_mannequin rope_skipping semaphore_blade
        dial_stops shop_mannequin seal_press
        wing_crate
        # Procedural surfaces and tolerances
        cider_headspace louver_twist foil_heater
        mist_runway spectrum_slit yoyo_rims
        miniature_tracks otter_corridor taco_truck
        castle_turret
        # Particles and volume inspection
        cloud_ceilometer estuary_isohalines snow_mosaic
        plywood_moisture anaglyph_fusion tube_gate
        latency_icons arcade_glow scrap_separator
        shuttle_photometer
        # Render updates and cache lifetime
        irrigation_bladder campsite_pitch pressroom_baffles
        otter_collars squash_replay ravioli_press
        onion_skin tapestry_exposure mudflat_watch
        neon_marquee)
    if(TARGET x3d_cpp::c_api)
        list(APPEND _x3d_workflow_hosts
            # C adapter and application boundaries
            cabi_camp_cache cabi_conference_badge cabi_freeze_frame
            cabi_herbarium cabi_panorama_join cabi_piano_case
            cabi_pinsetter cabi_postmark cabi_seed_trays
            cabi_submersibles)
    endif()
    if(X3D_CPP_BUILD_EXT)
        list(APPEND _x3d_workflow_hosts
            # Room tracking and external geometry
            ext_shell_calipers ext_moon_buggy ext_periscope
            ext_map_ruler ext_caption_rail ext_sand_table
            ext_film_gate ext_canopy_light ext_roof_membrane
            ext_medallion_die)
    endif()
    if(TARGET x3d_cpp::quickjs)
        list(APPEND _x3d_workflow_hosts
            # Interactive scripting
            js_bead_preview js_bike_docks js_bottle_deposit
            js_darkroom js_follow_spots js_heron_hide
            js_lost_property js_putting_mat js_skate_hire
            js_snowman)
    endif()
    set(_x3d_workflow_targets ${_x3d_workflow_hosts})
    list(TRANSFORM _x3d_workflow_targets PREPEND "x3d_integration_")
    set(_x3d_atlas_hosts
        # Broadcasts and receiver logs
        caption_splice festival_dial ferry_arrow
        rainfall_section lending_radios parade_van
        relay_archive drive_in_rows exhibit_preset
        beacon_rollover
        # Signal processing and acoustic measurements
        turnstile_clicks pneumatic_post impeller_blades
        flume_beads wax_rumble thunder_sheet
        stylus_lift popcorn_counter domino_hall
        teleprinter_clatter
        # Assemblies and manufacturing
        wall_bed rack_heat foil_capacitor
        iris_scan futsal_goal silo_tag
        trundle_wheel maquette_export cork_underlay
        varnish_tins
        # Offline motion and telemetry
        snow_tube bellows_stroke swan_boat_loop
        salt_flat_profile bumper_cars bakery_placards
        scroll_wings monorail_cut orchard_relay
        tram_figures
        # Capture, routing and sound output
        story_pods whisper_dome loom_knocks
        polishing_pass foley_slate skittle_lane
        pebble_sorter press_balance lockside_postcard
        luge_markers
        # Triangle meshes and surface attributes
        laminate_strain wreck_mosaic strata_dip
        pennant_sheen web_pinholes radial_registration
        vent_backflow canoe_shuttle steam_room_panel
        rust_bounds
        # Playback, scheduling and loading
        winch_encoder cream_separator photometer_chopper
        clue_trail inkjet_dose lighthouse_battery
        spelling_bee mars_thermogram sign_dictionary
        billiard_sync
        # Materials and texture mappings
        domino_bank courtyard_bounce bowling_lane
        tower_curtain marquetry_cut carton_flute
        ribbed_skylight dune_aspect freezer_curtain
        silver_assay
        # Layers, viewports and navigation
        wheel_truing shuffleboard_call grille_sampling
        comic_pan vinyl_weeding sudoku_candidates
        chandelier_handles firewood_stack barbershop_queue
        cyclorama_blend
        # Geographic reference frames
        snow_water rally_pacenotes picnic_vacancy
        trench_permit chalk_labyrinth marina_frontage
        long_jump capstone_imaging atlas_credits
        string_art
        # Mechanical limits and constraints
        caravan_hitch zoetrope_phase abacus_carry
        ferry_tray motion_pod letter_flap
        levitation_cue resin_trophy sand_yacht
        rain_chain
        # Collision material and contact response
        pasture_fences key_rebound penny_jar
        eraser_creep snow_globe_fill cuckoo_cam
        rug_sweeps icehouse_sawdust grate_rainfall
        glass_bubbles
        # Volume styles and sampling
        flux_stripe origami_keyline direction_beads
        dust_lane duotone_marble arcade_lux
        cork_pallet charging_tariff cube_maze
        balcony_sales
        # Lighting, shadows and projections
        ring_toss train_harvest paver_whitening
        postcard_mosaic photo_finish_strip foam_inserts
        maze_beacons pan_dent dart_quadrants
        toast_pattern
        # Shaders and script interfaces
        diving_judges scratch_foil coaster_speed
        turn_rations chalkboard_cache fan_banner
        piano_roll_gauge dowel_orders washer_spin
        rope_verdict
        # Engineering drawing and point clouds
        glyph_kerning boardwalk_studs pedway_interchange
        comet_plates tangram_flip cash_buffer
        tumbling_review parking_guides fondant_dots
        grout_budget
        # Gestures, motion curves and controls
        causeway_clock grip_spring cookie_stamp
        bond_wire dome_slit thumb_shifter
        mug_handle roof_shadow hideout_bonus
        hex_socket
        # Splats and image-based lighting
        pinwheel_bead wool_pilling bifacial_yield
        submarine_set bridge_inlay beacon_sweep
        vellum_balance observatory_aperture velvet_seam
        beanbag_tiles
        # Asset refresh and resource policies
        gem_girdle lathe_runout bowling_blacklight
        banquet_leaf springboard_camera wallpaper_repeat
        nesting_dolls tart_counter cadastral_levy
        times_table
        # Curved surfaces, forces and emitters
        glaze_curtain chaff_duct air_table_puck
        relief_glazing tidal_gate stipple_cam
        tunnel_spoil sand_sculpture clepsydra_marks
        mobile_balance)
    set(_x3d_atlas_targets ${_x3d_atlas_hosts})
    list(TRANSFORM _x3d_atlas_targets PREPEND "x3d_integration_")
    set(_x3d_integration_targets)
    foreach(_host IN ITEMS acoustics catalog flight_deck floodplain machine_glb
                           museum robot_arm survey traffic warehouse
                           ${_x3d_exploration_hosts} ${_x3d_extreme_hosts}
                           ${_x3d_frontier_hosts} ${_x3d_coverage_hosts}
                           ${_x3d_workflow_hosts} ${_x3d_atlas_hosts})
        set(_target "x3d_integration_${_host}")
        add_executable(${_target}
            "${CMAKE_CURRENT_SOURCE_DIR}/examples/integrations/${_host}.cpp")
        target_link_libraries(${_target} PRIVATE x3d_cpp::sdk)
        if(_host STREQUAL "spice_blend" OR _host STREQUAL "fossil_gallery" OR _host MATCHES "^js_")
            target_link_libraries(${_target} PRIVATE x3d_cpp::quickjs)
        elseif(_host MATCHES "^ext_")
            target_link_libraries(${_target} PRIVATE x3d_cpp::ext)
        elseif(_host MATCHES "^cabi_")
            target_link_libraries(${_target} PRIVATE x3d_cpp::c_api)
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
    add_custom_target(x3d_workflows DEPENDS ${_x3d_workflow_targets})
    add_custom_target(x3d_atlas DEPENDS ${_x3d_atlas_targets})

    # Share the SDK parse without making a single-example build depend on
    # another executable. The CI batch preset already shares the CLI's PCH.
    if(NOT _x3d_ci_batches AND NOT CMAKE_DISABLE_PRECOMPILE_HEADERS)
        set(_pch_source "${CMAKE_CURRENT_BINARY_DIR}/generated/explorations.cpp")
        file(GENERATE OUTPUT "${_pch_source}" CONTENT "// SDK precompiled header owner.\n")
        add_library(x3d_exploration_headers OBJECT EXCLUDE_FROM_ALL "${_pch_source}")
        target_link_libraries(x3d_exploration_headers PRIVATE x3d_cpp::sdk)
        target_precompile_headers(x3d_exploration_headers PRIVATE <x3d/sdk.hpp>)
        foreach(_target IN LISTS _x3d_exploration_targets _x3d_extreme_targets
                                 _x3d_frontier_targets _x3d_coverage_targets
                                 _x3d_workflow_targets _x3d_atlas_targets)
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
