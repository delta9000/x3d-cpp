from __future__ import annotations

import math
import random

import pytest

from tests._spec_test_detail import RED, approx
from tests.spec_models import clip_fog
from tests.spec_models.transparency import AlphaQuad, LayeredTransparency


def test_layout_units_and_placement_follow_clause_36() -> None:
    from tests.spec_models import layout as lay

    outer = lay.Layout({"sizeUnits": ("PIXEL", "FRACTION")})
    inner = lay.Layout({"sizeUnits": ("WORLD",), "offsetUnits": ("WORLD",)})
    assert lay.units(outer, "offsetUnits", 0, [], None) == "FRACTION", "outermost WORLD -> FRACTION"
    assert lay.units(inner, "sizeUnits", 0, [outer], None) == "PIXEL", "nearest enclosing PIXEL"
    assert lay.units(inner, "sizeUnits", 1, [outer], None) == "FRACTION", "nearest enclosing FRACTION"
    assert lay.units(inner, "offsetUnits", 0, [outer], None) == "FRACTION", "all WORLD -> FRACTION"

    # Outer LayoutLayer: 32 x 16 px aligned LEFT TOP, offset by (+8, -4) px, scaleMode PIXEL.
    layer_layout = lay.Layout({
        "size": (32.0, 16.0),
        "sizeUnits": ("PIXEL",),
        "align": ("LEFT", "TOP"),
        "offset": (8.0, -4.0),
        "offsetUnits": ("PIXEL",),
        "scaleMode": ("PIXEL",),
    })
    f0 = lay.place(layer_layout, lay.IMAGE, [], None)
    assert (f0.x0, f0.y0, f0.w, f0.h) == pytest.approx((8.0, 44.0, 32.0, 16.0))
    assert (f0.sx, f0.sy) == pytest.approx((1.0, 1.0))

    # Nested LayoutGroup: 0.5 x 0.25 FRACTION, scaleMode STRETCH on X and FRACTION on Y.
    group_layout = lay.Layout({
        "size": (0.5, 0.25),
        "sizeUnits": ("FRACTION",),
        "scaleMode": ("STRETCH", "FRACTION"),
    })
    f1 = lay.place(group_layout, f0, [layer_layout], None)
    assert (f1.x0, f1.y0, f1.w, f1.h) == pytest.approx((16.0, 50.0, 16.0, 4.0))
    assert (f1.sx, f1.sy) == pytest.approx((4.0, 4.0)), "STRETCH copies the other axis's scale"

    # LayoutLayer clips to f0, while LayoutGroup does not clip to f1.
    # Rectangle2D of size (6, 2) in content units (4 px/unit) spans 24 x 8 px centred on f1 (24, 52):
    # [12, 36] x [48, 56], which exceeds f1 ([16, 32] x [50, 54]) but stays inside f0 ([8, 40] x [44, 60]).
    stack = lay.Stack([layer_layout, group_layout], RED, size=(6.0, 2.0))
    assert stack.covers(14.0, 52.0, None), "outside LayoutGroup rectangle, inside LayoutLayer"
    assert not stack.covers(14.0, 52.0, "group-unclipped")
    # If Rectangle2D is widened to (10, 2) -> [4, 44] x [48, 56], f0 clips x=6 while broken='layer-clip' draws it.
    wide = lay.Stack([layer_layout, group_layout], RED, size=(10.0, 2.0))
    assert not wide.covers(6.0, 52.0, None)
    assert wide.covers(6.0, 52.0, "layer-clip")
    # ScreenGroup overrides scale to 1 px/unit regardless of inner.sx/sy.
    screen = lay.Stack([layer_layout, group_layout], RED, size=(6.0, 2.0), screen=True)
    assert screen.covers(26.5, 52.5, None)
    assert not screen.covers(28.0, 52.5, None)




# -------------------------------------------- layer compositing, worked out by hand


def test_visible_blend_layers_compose_by_depth() -> None:
    model = LayeredTransparency(random.Random(0))
    model.sky = (0.0, 0.0, 1.0)
    box = (-16, 16, -16, 16)
    far = AlphaQuad(box, -1, (1.0, 0.0, 0.0), "BLEND", transparency=0.5)
    near = AlphaQuad(box, 1, (0.0, 1.0, 0.0), "BLEND", transparency=0.5)
    model.quads = [near, far]
    # Half red over blue gives (0.5, 0, 0.5), then half green goes over that.
    assert model.colour(32, 32) == approx((0.25, 0.5, 0.25))
    assert model.colour(32, 32, "blend-depth") == approx((0.5, 0.25, 0.25))
    model.quads = [far, near]
    assert model.colour(32, 32) == approx((0.25, 0.5, 0.25))


def test_mask_at_cutoff_occludes_and_opaque_ignores_alpha() -> None:
    model = LayeredTransparency(random.Random(0))
    model.sky = (0.0, 0.0, 1.0)
    box = (-16, 16, -16, 16)
    far = AlphaQuad(box, -1, (1.0, 0.0, 0.0), "BLEND", transparency=0.5)
    equal = AlphaQuad(box, 0, (0.0, 1.0, 0.0), "MASK", transparency=0.5, cutoff=0.5)
    below = AlphaQuad(box, 0, (0.0, 1.0, 0.0), "MASK", transparency=0.5, cutoff=0.75)
    opaque = AlphaQuad(box, 0, (0.0, 1.0, 0.0), "OPAQUE", texture_alpha=0)
    for blocker in (equal, opaque):
        model.quads = [blocker, far]
        assert model.colour(32, 32) == approx((0.0, 1.0, 0.0))
        assert model.colour(32, 32, "blend-occlusion") == approx((0.5, 0.5, 0.0))
    model.quads = [below, far]
    assert model.colour(32, 32) == approx((0.5, 0.0, 0.5))


def test_layer_vertex_alpha_replaces_material_alpha_before_texture_multiplication() -> None:
    model = LayeredTransparency(random.Random(0))
    model.sky = (0.0, 0.0, 1.0)
    model.quads = [
        AlphaQuad((-16, 16, -16, 16), 0, (1.0, 0.0, 0.0), "BLEND",
                  transparency=0.875, rgba=(0.0, 1.0, 0.0, 0.5), texture_alpha=128),
    ]
    # Half from the vertex, times 128/255 from the texture.
    assert model.colour(32, 32) == approx((0.0, 64 / 255, 191 / 255))


def test_clip_planes_intersect_in_parent_coordinates() -> None:
    model = clip_fog.ClipPlanes(random.Random(0))
    model.shift_x, model.child_x, model.plane_d = 0.375, -0.375, 0.125
    model.y_cut, model.enabled = -0.5, True

    assert model.colour(39, 40) == clip_fog.SKY  # x = 15/64 < 1/4.
    assert model.colour(40, 40) == clip_fog.FACE  # x = 17/64 > 1/4.
    assert model.colour(40, 48) == clip_fog.SKY  # y = -33/64 < -1/2.
    assert model.colour(8, 23) == clip_fog.FACE  # The upper sibling lies outside the scope.
    model.enabled = False
    assert model.colour(40, 48) == clip_fog.FACE


def test_scoped_fog_uses_nearest_enabled_volume() -> None:
    model = clip_fog.ScopedFog(random.Random(0))
    model.z, model.scale = 0.0, 2.0
    model.global_fog = clip_fog.Fog((0.0, 0.0, 1.0), 2.0)
    model.outer = clip_fog.Fog((1.0, 0.0, 0.0), 1.0)
    model.inner = clip_fog.Fog((0.0, 1.0, 0.0), 0.0)

    assert model.colour(15, 39) == (0.0, 0.0, 1.0)
    assert model.colour(47, 23) == (1.0, 0.0, 0.0)
    assert model.colour(47, 39) == clip_fog.FACE
    assert model.colour(47, 7) is None
    model.global_fog = clip_fog.Fog((0.0, 0.0, 1.0), 0.0)
    assert model.colour(47, 7) == clip_fog.SKY
    model.inner = clip_fog.Fog((0.0, 1.0, 0.0), 10.0, enabled=False)
    assert model.colour(47, 39) == (1.0, 0.0, 0.0)


def test_authored_fog_depth_interpolates_past_short_and_excess_lists() -> None:
    model = clip_fog.AuthoredFogDepth(random.Random(0))
    model.fog = clip_fog.Fog((0.0, 0.0, 0.0), 2.0, exponential=True)
    model.first, model.last = 0.0, 1.0
    # At (+1/64, -1/64) the bottom-left vertex contributes 1/4.
    expected = tuple(channel / 4 for channel in clip_fog.FACE)
    model.short = True
    assert model.colour(32, 32) == pytest.approx(expected)
    assert model.colour(32, 32, "fog-coordinate-short") != pytest.approx(expected)
    model.short = False
    assert model.colour(32, 32) == pytest.approx(expected)
    assert model.colour(32, 32, "fog-coordinate-excess") != pytest.approx(expected)


def test_volume_normal_components_select_tone_mapping_and_fallback() -> None:
    from tests.spec_models.volume_pixels import VolumeNormals

    model = VolumeNormals(random.Random(0))
    model.axis, model.light, model.sign, model.alpha, model.components = 2, 2, 1, 0, 4
    assert model.colour(32, 32) == pytest.approx((1, 0, 0), abs=1e-4)
    model.components = 1
    assert model.colour(32, 32) == (0.5, 0.0, 0.5)


def test_volume_disabled_style_contributes_no_colour() -> None:
    from tests.spec_models.volume_pixels import SKY, VolumeOpacity

    model = VolumeOpacity(random.Random(0))
    model.mode = "disabled"
    assert model.colour(32, 32) == SKY
    assert model.colour(32, 32, "style-off") != SKY


def test_cartoon_bands_take_the_midpoint_colour_41_4_3() -> None:
    from tests.spec_models.volume_pixels import SKY, CartoonBands

    model = CartoonBands(random.Random(0))
    # White to black in four bands: white, 0.625, 0.375 and black, as the clause's example.
    model.hsv, model.steps = [(0.0, 0.0, 1.0), (0.0, 0.0, 0.0)], 4
    for degrees, grey in ((10, 1.0), (30, 0.625), (60, 0.375), (80, 0.0)):
        model.facing = math.cos(math.radians(degrees))
        assert model.colour(32, 32) == pytest.approx((grey,) * 3)
    model.facing = -0.5
    assert model.colour(32, 32) == SKY
    # Red to blue goes by magenta, the shorter way.
    model.hsv, model.steps, model.facing = [(0.0, 1.0, 1.0), (2 / 3, 1.0, 1.0)], 3, math.cos(0.8)
    assert model.colour(32, 32) == pytest.approx((1.0, 0.0, 1.0))


def test_edge_blend_and_projection_styles_41_4() -> None:
    from tests.spec_models.volume_pixels import (
        BlendedVolumes,
        EdgeAndSilhouette,
        ProjectedIntensity,
    )

    edge = EdgeAndSilhouette(random.Random(0))
    edge.mode, edge.voxel, edge.edge, edge.facing = "edge", (255, 0, 0), (0, 0, 255), -0.25
    edge.threshold = 0.4
    assert edge.colour(32, 32) == pytest.approx((0.25, 0.0, 0.75))
    edge.threshold = 1.5
    assert edge.colour(32, 32) == (1.0, 0.0, 0.0)

    blend = BlendedVolumes(random.Random(0))
    blend.first, blend.second = (255, 0, 51, 255), (0, 255, 102, 0)
    blend.functions, blend.constants = ("ONE_MINUS_ALPHA2", "CONSTANT"), (0.0, 0.5)
    assert blend.colour(32, 32) == pytest.approx((1.0, 0.5, 0.4))

    ray = ProjectedIntensity(random.Random(0))
    ray.slabs, ray.type, ray.threshold = [255, 51, 153, 102], "MAX", 0.3    # 102 is nearest
    assert ray.colour(32, 32) == pytest.approx((0.6,) * 3)
    ray.threshold = 0.0
    assert ray.colour(32, 32) == (1.0, 1.0, 1.0)
    ray.type = "AVERAGE"
    assert ray.colour(32, 32) == pytest.approx((0.55,) * 3)


def test_layers_are_clipped_and_ordered_35() -> None:
    from tests.spec_models import layering

    red, green = (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)
    model = layering.LayerViewports(random.Random(0))
    # Red fills the left half; green the lower half of the right quarter of the image.
    model.layers = [layering.LayerCase(red, (0.0, 0.5, 0.0, 1.0)),
                    layering.LayerCase(green, (0.5, 1.0, 0.0, 1.0), [(0.5, 1.0, 0.0, 0.5)])]
    model.order = [2, 3]
    assert model.colour(10, 10) == red
    assert model.colour(40, 60) == layering.BACKGROUND
    assert model.colour(60, 60) == green and model.colour(60, 10) == layering.BACKGROUND
    model.layers[1].viewport, model.layers[1].inner = None, []
    assert model.colour(10, 10) == green
    model.order = [3, 2]
    assert model.colour(10, 10) == red
    model.order = [3]
    assert model.colour(10, 10) == green


def test_background_rings_faces_and_turned_ancestors_24_2_1() -> None:
    from tests.spec_models.background import BackgroundPanorama

    model = BackgroundPanorama(random.Random(0))
    model.node, model.eye, model.half = "Background", (0.0, 1.0, 0.0, 0.0), 1.0
    model.fog, model.below, model.transparency, model.faces, model.ground = None, None, 0.0, {}, None
    model.frames = []
    # Black at the zenith to white at the horizon and below.
    model.sky = ([math.pi / 2], [(0.0, 0.0, 0.0), (1.0, 1.0, 1.0)])
    assert model.colour(32, 40) == pytest.approx((1.0, 1.0, 1.0))
    x, y = 1 / 64, 1 - 2 * 8.5 / 64
    up = math.acos(y / math.sqrt(1 + x * x + y * y))
    assert model.colour(32, 8) == pytest.approx((up / (math.pi / 2),) * 3)
    # A quarter turn about X inside a stretched parent puts the zenith ahead of the viewer.
    model.frames = [((0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), (4.0, 1.0, 1.0)),
                    ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0, -math.pi / 2), (1.0, 1.0, 1.0))]
    ahead = math.atan(math.hypot(1 / 64, 1 / 64))
    assert model.colour(32, 32) == pytest.approx((ahead / (math.pi / 2),) * 3, abs=1e-3)


def test_volume_fog_shadow_and_disabled_styles_41_4() -> None:
    from tests.spec_models.volume_styles import SKY, IsoContours, ShadedVoxel, WeightTables

    shaded = ShadedVoxel(random.Random(0))
    shaded.voxel, shaded.normal, shaded.material = (0, 0, 255), (128, 128, 255), None
    shaded.lighting, shaded.shadows = True, False
    shaded.lights = [{"color": (1.0, 1.0, 1.0), "intensity": 1.0, "ambientIntensity": 1.0,
                      "direction": (0.0, 0.0, -1.0), "reach": "on"}]
    # The face stands at 3.5 of a range of 14: a quarter of the fog's colour.
    shaded.fog = ((1.0, 0.0, 0.0), 14.0)
    assert shaded.colour(32, 32) == pytest.approx((0.25, 0.0, 0.75), abs=1e-3)
    shaded.shadows, shaded.fog = True, None
    shaded.lights[0]["direction"], shaded.normal = (0.6, 0.0, 0.8), (128, 128, 0)
    assert shaded.colour(32, 32) == (0.0, 0.0, 0.0)

    iso = IsoContours(random.Random(0))
    iso.contours, iso.values, iso.gradients = False, [0.25, 0.75], "none"
    iso.styles, iso.enabled = [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0)], [True, False]
    assert iso.colour(32, 32) == (1.0, 0.0, 0.0)
    iso.enabled = [False, False]
    assert iso.colour(32, 32) == SKY

    blend = WeightTables(random.Random(0))
    blend.first, blend.styled, blend.enabled, blend.opaque = (255, 0, 0), (0.0, 1.0, 0.0), False, False
    blend.which, blend.null, blend.constant = 0, True, 1.0
    assert blend.colour(32, 32) == pytest.approx((1.0, 0.0, 0.0))


def test_a_layout_under_a_viewport_is_measured_against_it_36_4_2() -> None:
    from tests.spec_models import layout as lay

    whole = {"size": (1.0, 1.0), "sizeUnits": ("FRACTION",), "scaleMode": ("FRACTION",)}
    left = {**whole, "size": (0.5, 1.0), "align": ("LEFT", "CENTER")}
    stack = lay.Stack([lay.Layout(whole), lay.Layout(left)], RED, size=(4.0, 4.0))
    stack.viewports = {0: (0.5, 1.0, 0.0, 1.0), 1: (0.0, 0.5, 0.0, 0.5)}
    # The layer keeps x from 32 to 64 of 64, and the group the lower left quarter of that.
    region = stack.regions(None)[1]
    assert (region.x0, region.y0, region.w, region.h) == (32.0, 0.0, 16.0, 32.0)
    # Its layout takes the left half of that quarter, but only the viewports clip.
    inner = stack.frames(None)[1]
    assert (inner.x0, inner.y0, inner.w, inner.h) == (32.0, 0.0, 8.0, 32.0)
    assert stack.covers(47.0, 31.0, None) and not stack.covers(49.0, 31.0, None)
    assert not stack.covers(47.0, 33.0, None) and not stack.covers(31.0, 31.0, None)


def test_splat_harmonics_along_the_axes() -> None:
    from tests.spec_models import splats

    # The degree 1 values are 0.4886 times -y, z and -x, and 3z^2 - 1 leaves -1 or 2.
    third = math.sqrt(3 / (4 * math.pi))
    x, y, z = (splats.basis(axis) for axis in ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)))
    assert x[1:4] == approx((0.0, 0.0, -third))
    assert y[1:4] == approx((-third, 0.0, 0.0))
    assert z[1:4] == approx((0.0, third, 0.0))
    assert (x[6], z[6]) == approx((-math.sqrt(5 / (16 * math.pi)), 2 * math.sqrt(5 / (16 * math.pi))))
    assert z[12] == pytest.approx(math.sqrt(7 / (4 * math.pi)))
    # Each degree has the same power in every direction: (2l + 1) / 4 pi.
    slanted = splats.basis((0.6, 0.0, 0.8))
    for degree in range(4):
        values = slanted[degree ** 2:(degree + 1) ** 2]
        assert sum(v * v for v in values) == pytest.approx((2 * degree + 1) / (4 * math.pi))
