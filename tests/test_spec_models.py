"""The spec models' static rules, generators and comparison (no C++ build needed)."""

from __future__ import annotations

import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

from scripts import scene_suite as suite
from tests import spec_models

# Collect the themed checks here so their existing pytest node IDs still select them.
from tests._spec_model_animation import (  # noqa: F401
    test_a_reversed_time_sensor_counts_its_fraction_down_8_4_1,
    test_a_chaser_adds_overlapping_transitions_39_3_1,
    test_a_damper_follows_the_destination_received_earlier_39_2,
    test_a_damper_tests_the_end_before_each_step_39_3_2,
    test_a_paused_time_sensor_freezes_its_clock_8_2_4_4,
    test_an_hanim_site_scales_along_its_scale_orientation,
    test_color_interpolates_in_hsv_19_4_1,
    test_ease_in_ease_out_19_4_4,
    test_hanim_channels_skip_ignored_and_disabled_values,
    test_hanim_skin_normal_stays_perpendicular_under_an_uneven_scale,
    test_hanim_skin_scale_orientation_turns_the_stretch,
    test_hanim_displacers_sum_on_the_base_coordinate,
    test_hanim_motion_wraps_and_applies_named_channels,
    test_hanim_nested_pose_applies_child_then_joint_then_humanoid,
    test_hanim_placement_check_reads_its_own_shape,
    test_hanim_pose_blends_named_joints_and_leaves_the_rest,
    test_hanim_rotation_channels_compose_in_listed_order,
    test_hsv_round_trip_and_slerp_endpoints,
    test_linear_interpolation_19_2_2,
    test_normals_follow_the_arc_19_4_5,
    test_orientation_coordinate_and_texcoord_followers_39,
    test_orientation_takes_the_shortest_path_19_4_6,
    test_sequencer_selection_30_2_4,
    test_spline_with_given_velocities_is_the_hermite_cubic_19_2_4,
    test_squad_eases_through_turns_about_one_axis_19_4_13,
    test_time_sensor_fraction_8_4_1,
    test_time_sensor_reports_each_completed_cycle_8_4_1,
)
from tests._spec_model_comparison import (  # noqa: F401
    test_a_string_is_the_runner_s_text,
    test_agreement_counts_one_observation_per_rule_decision,
    test_an_absolute_bound_replaces_the_relative_tolerance,
    test_an_absolute_tolerance_replaces_the_relative_one,
    test_an_open_field_leaves_its_tick_s_other_fields_falsifiable,
    test_an_optional_event_no_case_sends_cannot_fail,
    test_an_optional_event_sent_with_another_value_differs_under_its_rule,
    test_an_optional_event_that_is_sent_is_checked_under_its_rule,
    test_each_kind_of_difference_is_reported,
    test_every_checked_rule_can_be_falsified_somewhere,
    test_falsifying_a_rule_makes_an_agreeing_run_differ,
    test_frame_checks_use_the_named_placement_and_falsify,
    test_malformed_runner_text_is_a_mismatch_not_a_crash,
    test_open_and_optional_outcomes_are_never_differences,
    test_relative_events_use_watched_values_from_the_same_tick,
    test_rotations_compare_as_rotations,
    test_times_keep_every_bit,
    test_values_survive_the_text_round_trip,
)
from tests._spec_model_events_and_networking import (  # noqa: F401
    test_a_dis_reader_follows_its_port_and_the_newest_header_28_2_3,
    test_a_string_list_reads_back_from_the_runner_s_text,
    test_anchor_fragment_stays_unbound_without_activation,
    test_cascade_fan_in_processes_both_events_4_4_8_5,
    test_cascade_loop_sends_each_event_once_4_4_8_4,
    test_cascade_redundant_route_is_ignored_4_4_8_2,
    test_dis_entities_arrive_and_leave_28_3_1,
    test_dis_geometry_by_hand_28_3_3,
    test_dis_mode_transition_flips_only_the_old_and_new_roles,
    test_dis_on_the_globe_by_hand_28_2_3,
    test_external_prototype_selects_and_initializes_its_implementation,
    test_inline_length_unit_shows_enter_and_leave,
    test_inline_routes_through_its_import_until_unloaded_9_4_2,
    test_loadsensor_reports_all_loaded_or_one_failed_9_4_3,
    test_nested_prototype_instances_take_values_and_events_4_4_4,
    test_prototype_default_nodes_are_private_and_given_ones_shared_4_4_4_2,
    test_rendered_texture_captures_on_schedule_18_4_7,
    test_script_scene_requests_19777_1,
    test_script_scene_services_follow_the_edits_19777_1,
    test_script_values_colour_and_vector_results_19777_1,
)
from tests._spec_model_field_edits import (  # noqa: F401
    test_a_mesh_at_a_site_moves_with_its_displacer_26_3_6,
    test_a_particle_steps_through_the_texture_ramp_40_4_5,
    test_a_rendered_texture_numbers_its_files_18_4_7,
    test_a_script_reload_starts_afresh_29_3_1,
    test_a_sound_plays_the_movie_in_source_16_4_17,
    test_an_anchor_passes_its_url_and_parameter_on_9_4_1,
    test_an_entity_model_is_read_on_joining_and_on_refresh_9_3_2,
    test_metadata_draws_no_shape_that_the_scene_lacks_25_3_5,
    test_the_first_shader_that_can_run_is_used_31_2_2_3,
    test_the_patches_of_a_set_share_the_finest_division_27_4_8,
)
from tests._spec_model_geometry import (  # noqa: F401
    test_box_texture_coordinates_13_3_1,
    test_nurbs_curve_point_and_tangent_27_2_3,
    test_nurbs_knot_vectors_27_2_3,
    test_nurbs_surface_point_and_ccw_normal_27_4_9,
    test_text_block_spacing_and_minor_alignment,
    test_text_length_and_maxextent_use_the_major_axis,
    test_text_vertical_alignment_uses_both_direction_flags,
    test_volume_placement_models_scaled_and_translated_bounds,
)
from tests._spec_model_media import (  # noqa: F401
    test_a_file_is_read_again_until_the_refresh_limit_9_3_2,
    test_a_group_draws_the_children_events_leave_it_10_2_1,
    test_a_movie_played_backwards_starts_at_its_end_18_4_2,
    test_a_raised_priority_takes_the_voice_of_the_lowest_16_2_2,
    test_a_sound_mixes_the_children_it_is_given_16_4_17,
    test_a_weighted_texture_corner_draws_the_coordinates_to_it_27_4_12,
)
from tests._spec_model_navigation import (  # noqa: F401
    test_geo_lod_shows_children_closer_than_range_25_3_4,
    test_a_hit_point_converts_back_to_its_geo_system_25_3_9,
    test_a_linear_motion_carried_on_from_half_way,
    test_a_navigation_model_installs_navigation,
    test_billboard_turns_local_x_with_its_z_23_4_1,
    test_binding_stack_7_2_2,
    test_collision_contact_tick_and_scaled_radius_23_4_2,
    test_fly_travel_and_type_list_23_4_4,
    test_geo_value_is_local_to_the_geo_origin_25_2_5,
    test_geodetic_conversions_25_2_4,
    test_linear_transition_from_the_bind_23_4_4,
    test_lookat_ends_facing_the_picked_box_23_4_4,
    test_switch_traverses_only_its_choice_10_4_3,
    test_viewpoint_navigation_info_follows_its_viewpoint_23_3_1,
)
from tests._spec_model_particles import (  # noqa: F401
    test_particle_acceleration_cannot_exceed_the_steady_wind_speed,
    test_particle_ramp_interpolates_hsv_and_holds_the_last_key,
    test_particle_source_support_is_tighter_than_a_bounding_box,
    test_polyline_births_are_traced_back_to_the_line_40_4_7,
)
from tests._spec_model_physics import (  # noqa: F401
    test_a_hinge_motor_reaches_its_rate_and_keeps_it_37_4_8,
    test_a_hinge_turns_back_from_its_stop_37_4_12,
    test_a_slider_bounces_back_from_its_stop_37_4_13,
    test_an_overlap_opens_no_faster_than_the_correction_speed_37_4_11,
    test_a_body_turns_about_its_centre_of_mass_37_2_3,
    test_a_motor_torque_speeds_the_body_up_37_4_9,
    test_a_nested_collidable_is_placed_from_the_inside_out_37_3_1,
    test_physics_auto_disable_waits_for_the_quiet_interval,
    test_physics_contact_friction_stays_in_its_cone,
    test_physics_contact_impulse_off_the_centre_of_mass,
    test_physics_contact_trace_retains_node_names,
    test_physics_inertia_of_solids_37_4_10,
    test_physics_motor_axes_ride_the_world_and_each_body_37_4_9,
)
from tests._spec_model_runner import (  # noqa: F401
    batch_runner,
    test_a_model_s_files_are_written_beside_its_scene,
    test_a_model_skips_a_runner_built_without_its_backend,
    test_a_model_the_runner_cannot_run_is_skipped_and_said_so,
    test_a_solo_model_runs_each_case_in_its_own_scene,
    test_batch_runner_reaps_timed_out_process_before_next_case,
    test_batch_runner_restarts_after_a_crash,
    test_batch_runner_reuses_process_after_a_case_error,
    test_files_must_be_plain_names_of_their_instance,
    test_requires_selects_the_models_that_need_a_backend,
)
from tests._spec_model_sensors import (  # noqa: F401
    test_a_geo_proximity_sensor_reports_world_positions_25_3_8,
    test_a_line_pick_reports_each_crossing_in_sensor_coordinates_38_4_1,
    test_a_line_crosses_a_tetrahedron_twice_38_4_1,
    test_a_patch_mixes_texture_coordinates_across_its_triangle_20_4_4,
    test_a_primitive_s_transform_turns_and_scales_about_its_centre_10_4_4,
    test_a_proximity_sensor_times_its_edges_along_the_motion_22_4_1,
    test_a_string_sensor_builds_deletes_and_terminates_21_4_2,
    test_a_transform_sensor_reports_its_target_in_its_own_frame_22_4_2,
    test_a_visibility_sensor_sees_ahead_and_not_behind_22_4_3,
    test_enabling_a_key_sensor_hands_the_keyboard_over_21_2,
    test_hits_on_round_primitives_have_their_surface_values_20_4_4,
    test_pick_object_type_and_geometry_38,
    test_pick_targets_are_ordered_and_filtered_38_3_2,
    test_rays_pick_the_nearest_box_20_2_3,
)
from tests._spec_model_sound import (  # noqa: F401
    test_a_loop_runs_to_its_end_and_returns_to_its_start,
    test_a_new_loop_end_turns_playback_back_16_4_5,
    test_compressor_knee_meets_the_ratio_line_16_4_11,
    test_a_processor_mixes_two_inputs_to_one_width,
    test_a_stopped_processor_and_its_tail,
    test_an_audio_node_leaves_its_pauses_out_of_elapsed_time_8_2_4,
    test_biquad_first_samples_of_an_impulse,
    test_biquad_gain_at_the_ends_of_the_spectrum,
    test_clip_cycle_uses_pitch_and_ignores_changes_while_active,
    test_compressor_gain_moves_ten_decibels_in_its_attack_and_release_times,
    test_decibels_span_the_bytes,
    test_doppler_ratio_of_approach_and_retreat,
    test_ear_delay_round_a_sphere,
    test_oscillator_series,
    test_pan_cone_and_intensity,
    test_processors_on_a_few_samples,
    test_sound_ray_from_focus_and_decibel_attenuation,
    test_spatial_sound_distance_curves_at_three_reference_distances,
    test_speaker_mixes,
    test_spectrum_of_a_constant_and_of_a_wave,
)
from tests._spec_model_views_and_groups import (  # noqa: F401
    test_a_bind_without_jump_keeps_the_view_23_3_1,
    test_a_viewpoint_group_is_usable_inside_its_box_23_4_7,
    test_child_edits_10_2_1,
    test_disabled_load_sensor_is_silent_7_3_7,
    test_geo_travel_speed_follows_the_elevation_25_3_11,
    test_inline_refresh_interval_and_limit_9_3_2,
    test_retained_offset_23_3_1,
    test_transform_matrix_10_4_4,
)
from tests._spec_test_detail import CLOCK, MODELS, instance
from tests.spec_models import framework as fw
from tests.spec_models import (
    interpolation,
)
from x3d_cpp_gen.conformance.errata import ERRATA, FIELD_ADDITIONS

REPO = Path(__file__).resolve().parent.parent
UOM = REPO / "src" / "x3d_cpp_gen" / "data" / "X3dUnifiedObjectModel-4.1.xml"


@pytest.fixture(scope="module")
def node_fields() -> dict[str, dict[str, tuple[str, str]]]:
    """node -> field -> (type, accessType), from the object model the bindings come from,
    with its wrong types corrected and the fields it omits."""
    fields = {
        node.get("name"): {f.get("name"): (f.get("type"), f.get("accessType"))
                           for f in node.findall("InterfaceDefinition/field")}
        for node in ET.parse(UOM).findall(".//ConcreteNodes/ConcreteNode")
    }
    for wrong in ERRATA:
        if wrong["attr"] == "type":
            for node in wrong["nodes"]:
                kind, access = fields[node][wrong["field"]]
                if kind == wrong["from"]:
                    fields[node][wrong["field"]] = wrong["to"], access
    for added in FIELD_ADDITIONS:
        for node in added["nodes"]:
            fields[node].setdefault(added["field"], (added["type"], added["accessType"]))
    return fields


def field_of(fields: dict[str, tuple[str, str]], name: str) -> tuple[str, str] | None:
    """A field by its name, or by the set_ / _changed form of an inputOutput field."""
    if name in fields:
        return fields[name]
    for stripped in (name.removeprefix("set_"), name.removesuffix("_changed")):
        if stripped != name and fields.get(stripped, ("", ""))[1] == "inputOutput":
            return fields[stripped]
    return None


# ------------------------------------------------------------ declarations


def model_field(cls: type[fw.Model], node_fields, fname: str) -> tuple[str, str] | None:
    """A model's field name, "field" on its root element or "Sub.field" on a part."""
    sub, _, bare = fname.rpartition(".")
    node = cls.parts[sub] if sub else (cls.root or cls.node)
    declared = getattr(cls, "script_fields", {}).get(sub, {})   # a Script's author fields
    return field_of({**node_fields[node], **declared}, bare)


# A model of the event model itself tests a statement, not a node.
STATEMENTS = {"ROUTE", "ProtoDeclare", "ProtoInstance", "ExternProtoDeclare"}


@pytest.mark.parametrize("name", sorted(MODELS))
def test_model_names_real_fields_and_clauses(name: str, node_fields) -> None:
    cls = MODELS[name]
    for node in {cls.node, cls.root or cls.node, *cls.parts.values()} - STATEMENTS:
        assert node in node_fields, f"{name}: no node {node}"
    assert cls.root or cls.node not in STATEMENTS, f"{name}: a statement model needs a root node"
    fields = {f: t for f, t in {**cls.outputs, **cls.stored}.items() if f not in cls.requests}
    for fname, ftype in fields.items():
        found = model_field(cls, node_fields, fname)
        assert found, f"{name}: no field {fname}"
        assert found[0] == ftype, f"{name}: {fname} is {found[0]}, the model says {ftype}"
    for fname in fields.keys() & cls.outputs.keys():
        assert model_field(cls, node_fields, fname)[1] in ("outputOnly", "inputOutput"), fname
    for fname in cls.covers:
        assert model_field(cls, node_fields, fname), f"{name}: covers unknown field {fname}"
    assert cls.rules, name
    for rid, rule in cls.rules.items():
        assert rule.clause in suite.known_clauses(), f"{name}.{rid}: no clause {rule.clause}"
        assert rule.kind in ("determined", "reading", "open"), f"{name}.{rid}"
        assert rule.text.endswith("."), f"{name}.{rid}: state the rule as a sentence"
        assert rid != fw.SILENT, f"{name}: '{fw.SILENT}' is the harness's own rule"


def test_every_model_is_registered_once() -> None:
    listed = [cls.__name__ for module in spec_models.MODULES for cls in module.MODELS]
    assert len(listed) == len(set(listed)) == len(MODELS)
    # A solo model drives the one viewer or pointer of its scene and tests how its
    # parts behave together, so it may share its node with another model.
    nodes = [cls.node for cls in MODELS.values() if not cls.solo and not cls.further]
    assert len(nodes) == len(set(nodes)), "two models for one node"


# -------------------------------------------------------------- generation


@pytest.mark.parametrize("name", sorted(MODELS))
def test_generation_is_deterministic(name: str) -> None:
    def text(seed: int) -> tuple[str, str]:
        clock, models = fw.build_cases(MODELS[name], seed, 6)
        cases = [(f"N{i}", m, m.sends) for i, m in enumerate(models)]
        return fw.scene_text([(n, m) for n, m, _ in cases]), fw.scenario_text(clock, cases)

    assert text(3) == text(3)
    assert text(3) != text(4)


@pytest.mark.parametrize("name", sorted(MODELS))
def test_predictions_use_declared_rules_fields_and_ticks(name: str) -> None:
    cls = MODELS[name]
    for seed in range(3):
        clock, models = fw.build_cases(cls, seed, 8)
        for model in models:
            assert all(0 <= s.tick < clock.ticks for s in model.sends)
            assert model.sends == sorted(model.sends, key=lambda s: s.tick)
            p = model.predict(model.sends)
            again = model.predict(model.sends)
            assert (p.initial, p.events, p.stored) == (again.initial, again.events, again.stored), \
                "predict() must not change the model"
            for fname, (_, rule) in p.initial.items():
                assert fname in cls.stored or fname in cls.outputs
                assert rule in cls.rules
            for tick, outs in p.events.items():
                assert 0 <= tick < clock.ticks
                for o in outs:
                    assert o.field in cls.outputs, o
                    assert o.rule in cls.rules, o
                    assert all(r in cls.rules for r in o.also), o
                    assert o.presence in (fw.MUST, fw.MAY, fw.NEVER, fw.OPEN)
                    if cls.rules[o.rule].kind == "open":
                        assert o.presence in (fw.MAY, fw.OPEN), \
                            f"{name}: open rule {o.rule} decides a value"
            for tick, stored in p.stored.items():
                assert 0 <= tick < clock.ticks
                for fname, (_, rule) in stored.items():
                    assert fname in cls.stored and rule in cls.rules


def test_generated_scene_is_well_formed_xml() -> None:
    for name, cls in MODELS.items():
        _, models = fw.build_cases(cls, 0, 4)
        root = ET.fromstring(fw.scene_text([(f"N{i}", m) for i, m in enumerate(models)]))
        named = {n.get("DEF"): n.tag for n in root.iter() if n.get("DEF")}
        for i in range(4):
            assert named.get(f"N{i}") == (cls.root or cls.node), name
            for sub, tag in cls.parts.items():
                assert named.get(f"N{i}_{sub}") == tag, f"{name}: no {tag} N{i}_{sub}"
        others = set(named) - {f"N{i}" for i in range(4)}
        assert all(d.split("_")[0] in {f"N{i}" for i in range(4)} for d in others), \
            f"{name}: a helper node's DEF must start with its instance's name: {others}"


def test_a_part_field_is_addressed_on_its_own_node() -> None:
    assert fw.address("N3", "fraction_changed") == "N3.fraction_changed"
    assert fw.address("N3", "Body.position") == "N3_Body.position"
    result = {
        "initial": {"N1.enabled": "true", "N1_Body.position": "0 0 0", "N10_Body.position": "9 9 9"},
        "ticks": [{"tick": 0, "events": [["N1_Body.position", "0 1 0"], ["N10.enabled", "false"]],
                   "changes": [["N1_Body.position", "0 1 0"]]}],
    }
    seen = fw.observe(result, "N1", {"enabled", "Body.position"})
    assert seen.initial == {"enabled": "true", "Body.position": "0 0 0"}
    assert seen.events == {0: {"Body.position": ["0 1 0"]}}
    assert seen.stored[0] == {"enabled": "true", "Body.position": "0 1 0"}
    result["ticks"].append({"tick": 1, "events": [], "changes": []})
    batch = fw.observe_cases(result, {"N1": {"enabled", "Body.position"},
                                      "N10": {"Body.position"}})
    assert batch["N1"].events == seen.events
    assert batch["N1"].stored == {0: seen.stored[0], 1: seen.stored[0]}
    assert batch["N10"].events == {0: {"enabled": ["false"]}}
    assert batch["N10"].stored == {0: {"Body.position": "9 9 9"},
                                   1: {"Body.position": "9 9 9"}}
    model = instance(interpolation.ScalarInterpolator)
    lines = fw.scenario_text(CLOCK, [("N2", model, [fw.Send(1, "Body.set_position", "SFVec3f",
                                                            (1.0, 2.0, 3.0))])]).splitlines()
    assert lines[-1] == "at 0.0625 send N2_Body.set_position 1 2 3"


def test_actions_are_written_as_runner_lines() -> None:
    model = instance(interpolation.ScalarInterpolator)
    sends = [fw.Send(2, "set_fraction", "SFFloat", 0.5), fw.act(2, "pointer 0 0 10 0 0 -1"),
             fw.act(3, "send {name}.set_fraction 0.25"), fw.act(4, "button 1")]
    lines = fw.scenario_text(CLOCK, [("N7", model, sends)]).splitlines()
    assert lines[-4:] == ["at 0.125 send N7.set_fraction 0.5", "at 0.125 pointer 0 0 10 0 0 -1",
                          "at 0.1875 send N7.set_fraction 0.25", "at 0.25 button 1"]
    assert fw.act(1, "key-char a down").field == "key-char"


def test_field_coverage_names_each_models_node_and_fields() -> None:
    from tests import spec_models
    covered = spec_models.field_coverage()
    assert covered["IntegerTrigger"]["set_boolean"] == ["IntegerTrigger"]
    assert covered["PointLight"]["attenuation"] == ["LitFace"]
    for name, cls in MODELS.items():
        for fname in cls.covers:
            sub, _, bare = fname.rpartition(".")
            node = cls.parts[sub] if sub else (cls.root or cls.node)
            assert name in covered[node][bare], (name, fname)
