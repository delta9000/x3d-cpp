"""The pixel models' rules, generators and comparison (no C++ build needed)."""

from __future__ import annotations

import math
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

from scripts import scene_suite as suite
from tests import spec_models

# Collect the themed checks here so their existing pytest node IDs still select them.
from tests._spec_pixel_comparison import (  # noqa: F401
    test_a_difference_names_the_pixel_and_the_rules_it_checks,
    test_a_pixel_the_clause_leaves_open_is_never_a_difference,
    test_a_wider_tolerance_stays_below_what_credits_a_rule,
    test_an_image_painted_from_the_model_agrees,
    test_every_rule_is_reached_and_its_falsified_image_differs,
    test_one_step_of_rounding_is_not_a_difference_and_two_are,
)
from tests._spec_pixel_compositing import (  # noqa: F401
    test_a_layout_under_a_viewport_is_measured_against_it_36_4_2,
    test_authored_fog_depth_interpolates_past_short_and_excess_lists,
    test_background_rings_faces_and_turned_ancestors_24_2_1,
    test_cartoon_bands_take_the_midpoint_colour_41_4_3,
    test_clip_planes_intersect_in_parent_coordinates,
    test_edge_blend_and_projection_styles_41_4,
    test_layer_vertex_alpha_replaces_material_alpha_before_texture_multiplication,
    test_layers_are_clipped_and_ordered_35,
    test_layout_units_and_placement_follow_clause_36,
    test_mask_at_cutoff_occludes_and_opaque_ignores_alpha,
    test_scoped_fog_uses_nearest_enabled_volume,
    test_splat_harmonics_along_the_axes,
    test_visible_blend_layers_compose_by_depth,
    test_volume_disabled_style_contributes_no_colour,
    test_volume_fog_shadow_and_disabled_styles_41_4,
    test_volume_normal_components_select_tone_mapping_and_fallback,
)
from tests._spec_pixel_lighting import (  # noqa: F401
    test_a_colour_above_one_is_shown_as_one,
    test_ambient_and_emissive_do_not_depend_on_the_direction_17_2_2_5,
    test_attenuation_divides_by_at_least_one_17_2_2_3,
    test_crease_threshold_changes_fragment_lighting,
    test_curved_primitives_outward_normals_and_texture_coordinates,
    test_diffuse_is_intensity_colour_and_the_cosine_17_2_2_5,
    test_distance_and_radius_are_in_the_lights_coordinate_system_17_2_2_3,
    test_environment_coefficients_are_of_irradiance_17_4_2,
    test_environment_map_of_one_colour_gives_that_colour_17_4_2,
    test_fields_left_out_take_their_defaults_12_4_5_and_17_4,
    test_fog_blends_by_distance_17_2_2_3,
    test_headlight_is_a_white_light_along_the_view_23_4_4,
    test_physical_mask_tests_base_alpha_and_keeps_emissive_rgb,
    test_physical_mixed_metal_at_normal_incidence,
    test_physical_opaque_and_blend_share_display_colour,
    test_projection_background_and_culling,
    test_scope_follows_the_parent_group_17_2_1_2,
    test_shadowed_face_at_the_origin_and_the_foot_of_the_light,
    test_specular_has_no_diffuse_gate_and_power_zero_is_one_17_2_2_5,
    test_specular_is_the_half_vector_cosine_to_the_power_17_2_2_5,
    test_spot_factor_is_linear_in_the_angle_17_4_3,
    test_unlit_shapes_and_per_vertex_colour_17_2_2_4,
)
from tests._spec_pixel_renderer import (  # noqa: F401
    test_a_renderer_that_fails_is_an_error_not_a_pass,
    test_cli_gives_the_same_report_whatever_number_of_seeds_render_at_once,
    test_cli_lists_pixel_rules_without_a_build,
    test_cli_needs_the_program_each_family_runs_against,
    test_cli_reports_a_renderer_that_differs_and_writes_a_repro,
    test_pixel_model_resources_are_written_beside_the_scene,
    test_render_reads_the_image_a_renderer_writes,
    test_shrinking_keeps_a_difference_and_drops_what_it_does_not_need,
)
from tests._spec_pixel_textures import (  # noqa: F401
    test_a_filter_the_scene_does_not_name_is_open_unless_both_agree_18_4_9,
    test_a_mapping_name_picks_coordinates_and_transform_12_2_4,
    test_alpha_mode_decides_what_alpha_does_12_4_2,
    test_an_average_past_a_clamped_edge_reads_the_border_or_the_edge,
    test_an_image_is_read_from_its_lower_left_pixel_5_3_6_and_18_2_3,
    test_appearance_texture_stands_in_for_the_material_s_own_12_2_5,
    test_coordinates_outside_the_image_follow_table_18_7,
    test_cube_dominant_signed_direction_selects_face,
    test_default_coordinates_follow_the_longest_side_13_3_6,
    test_generated_sphere_coordinates_follow_the_selected_frame,
    test_multitexture_bakes_each_transform_on_shared_input,
    test_multitexture_modes_worked_out_by_hand_18_4_3,
    test_multitexture_source_leaves_the_current_colour_alone_18_4_3,
    test_occlusion_scales_the_light_and_not_the_emissive_term_17_2_2_3,
    test_parallel_projector_bounds_and_near_distance,
    test_pixel_values_hold_intensity_then_alpha_from_the_high_byte_5_3_6,
    test_png_key_and_palette_alpha_supply_opacity_to_both_texture_paths,
    test_projector_light_and_its_shadow_worked_out_by_hand_42_3_1,
    test_texture_transform_is_the_matrix_of_18_4_10,
    test_the_texture_multiplies_the_colour_and_the_alpha_17_2_2_3,
    test_volume_transform_and_boundary_worked_out_by_hand_33_4,
)
from tests._spec_test_detail import PIXEL_MODELS as MODELS
from tests.spec_models import pixels as px
from x3d_cpp_gen.conformance.errata import FIELD_ADDITIONS

REPO = Path(__file__).resolve().parent.parent
UOM = REPO / "src" / "x3d_cpp_gen" / "data" / "X3dUnifiedObjectModel-4.1.xml"


@pytest.fixture(scope="module")
def node_fields() -> dict[str, set[str]]:
    fields = {node.get("name"): {f.get("name") for f in node.findall("InterfaceDefinition/field")}
              for node in ET.parse(UOM).findall(".//ConcreteNodes/ConcreteNode")}
    for added in FIELD_ADDITIONS:
        for node in added["nodes"]:
            fields[node].add(added["field"])
    return fields


# ------------------------------------------------------------ declarations


@pytest.mark.parametrize("name", sorted(MODELS))
def test_model_names_real_fields_and_clauses(name: str, node_fields) -> None:
    cls = MODELS[name]
    assert cls.covers and cls.rules, name
    for node, fields in cls.covers.items():
        assert node in node_fields, f"{name}: no node {node}"
        for fname in fields:
            assert fname in node_fields[node], f"{name}: {node} has no field {fname}"
    for rid, rule in cls.rules.items():
        assert rule.clause in suite.known_clauses(), f"{name}.{rid}: no clause {rule.clause}"
        assert rule.kind in ("determined", "reading"), \
            f"{name}.{rid}: a pixel the clause leaves open has no colour, not an open rule"
        assert rule.text.endswith("."), f"{name}.{rid}: state the rule as a sentence"


def test_every_model_is_registered_once() -> None:
    listed = [cls.__name__ for module in spec_models.PIXEL_MODULES for cls in module.MODELS]
    assert len(listed) == len(set(listed)) == len(MODELS)
    assert not set(listed) & set(spec_models.all_models()), "a name in both families"


# -------------------------------------------------------------- generation


@pytest.mark.parametrize("name", sorted(MODELS))
def test_generation_is_deterministic_and_well_formed(name: str, node_fields) -> None:
    cls = MODELS[name]
    first = [m.scene() for m in px.build_cases(cls, 3, 12)]
    assert first == [m.scene() for m in px.build_cases(cls, 3, 12)]
    assert first != [m.scene() for m in px.build_cases(cls, 4, 12)]
    for scene in first:
        for element in ET.fromstring(scene).iter():
            if element.tag in cls.covers:
                written = set(element.keys()) - {"DEF", "containerField"}
                known = node_fields[element.tag]
                assert written <= known, f"{element.tag} given unknown {written - known}"


@pytest.mark.parametrize("name", sorted(MODELS))
def test_predictions_are_colours_inside_the_image(name: str) -> None:
    for model in px.build_cases(MODELS[name], 0, 40):
        assert model.pixels(), "a case samples at least one pixel"
        for x, y in model.pixels():
            assert 0 <= x < px.SIZE and 0 <= y < px.SIZE
            rgb = model.colour(x, y)
            assert rgb == model.colour(x, y), "colour() must not change the model"
            assert rgb is None or (len(rgb) == 3 and all(math.isfinite(c) and c >= 0 for c in rgb))
        for simpler in model.simpler():
            ET.fromstring(simpler.scene())
