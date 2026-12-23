from __future__ import annotations

import math
import random

import pytest

from tests._spec_test_detail import (
    BLUE,
    DIFFUSE,
    GREEN,
    GREY,
    ORIGIN,
    RED,
    WARM,
    approx,
)
from tests.spec_models import lighting, texturing
from tests.spec_models.lighting import Frame
from tests.spec_models.multitexture import MultiTextureBlending
from tests.spec_models.projected_light import ProjectedLight
from tests.spec_models.texture_descriptors import (
    CubeMapOrientation,
    GeneratedTextureCoordinates,
    MultiTextureStages,
    ProjectedTexture,
)
from tests.spec_models.texture_mapping import CoordinateSet, MaterialTextureMapping, NamedTransform
from tests.spec_models.texture_formats import PngTextureFormats, Source
from tests.spec_models.texturing3d import VolumeTexture
from tests.spec_models.texturing import (
    CoordinateTransform,
    Properties,
    Texture,
    TexturedFace,
)


def test_png_key_and_palette_alpha_supply_opacity_to_both_texture_paths() -> None:
    model = PngTextureFormats(random.Random(0))
    model.sky = (0.0, 0.0, 1.0)
    for x, y in model.pixels():
        model.source = Source("gray", "key", (96, 96, 96), 0)
        assert model.colour(x, y) == approx(model.sky)
        assert model.colour(x, y, "png-key") == approx((96 / 255,) * 3)
        model.source = Source("rgb-palette", "table", (255, 0, 0), 64)
        assert model.colour(x, y) == approx((64 / 255, 0.0, 191 / 255))


# ------------------------------------------- textures, worked out by hand

NEAREST = Properties(magnification="NEAREST_PIXEL", minification="NEAREST_PIXEL",
                     given=frozenset({"magnificationFilter", "minificationFilter"}))


def quad(pixels=(RED, GREEN, BLUE, GREY), components: int = 3, **changes) -> Texture:
    """A 2 x 2 image, lower row first, read with the nearest pixel."""
    return Texture(2, 2, components, tuple(pixels), **{"properties": NEAREST, **changes})


def textured(**changes) -> TexturedFace:
    """A 4 x 4 square in the z = 0 plane seen head on from (0, 0, 4), with no material.

    Pixel (32, 32) looks just right of and below the square's middle, (31, 31)
    just left of and above it: default coordinates near (0.51, 0.49) and
    (0.49, 0.51).
    """
    m = TexturedFace(random.Random(0))
    m.fov, m.eye, m.view = 1.0, (0.0, 0.0, 4.0), lighting.IDENTITY
    m.sky = (0.25, 0.5, 0.75)
    m.group = Frame()
    m.x0, m.x1, m.y0, m.y1, m.solid = -2.0, 2.0, -2.0, 2.0, True
    m.corners, m.order, m.transform = None, None, None
    m.material = "none"
    m.diffuse, m.emissive, m.specular = DIFFUSE, (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
    m.shininess, m.ambient, m.transparency = 0.25, 0.5, 0.0
    m.light_direction, m.light_colour = (0.0, 0.0, -1.0), WARM
    m.light_intensity, m.light_ambient = 0.5, 0.0
    m.appearance_texture, m.material_texture, m.extra = quad(), None, {}
    m.occlusion_strength, m.occlusion_strength_given = 1.0, False
    m.vertex, m.alpha_mode, m.cutoff, m.cutoff_given = None, None, 0.5, False
    m.samples = [(32, 32), (31, 31), (32, 31), (31, 32)]
    for name, value in changes.items():
        setattr(m, name, value)
    m._edges = {}
    return m


def test_an_image_is_read_from_its_lower_left_pixel_5_3_6_and_18_2_3() -> None:
    model = textured()
    # (column, row) of the image under each pixel: s grows to the right, t upwards.
    assert model.colour(31, 32) == approx((1.0, 0.0, 0.0)), "lower left: the first pixel"
    assert model.colour(32, 32) == approx((0.0, 1.0, 0.0)), "lower right: the second"
    assert model.colour(31, 31) == approx((0.0, 0.0, 1.0)), "upper left: the third"
    assert model.colour(32, 31) == approx((128 / 255,) * 3), "upper right: the fourth"


def test_pixel_values_hold_intensity_then_alpha_from_the_high_byte_5_3_6() -> None:
    grey_alpha = quad(pixels=((0x80, 0x40),) * 4, components=2)
    assert textured().texel(grey_alpha, 0, 0, None) == approx((128 / 255,) * 3 + (64 / 255,))
    assert textured().texel(quad(), 1, 0, None) == approx((0.0, 1.0, 0.0, 1.0)), "no alpha: 1"
    assert Texture(2, 1, 4, ((1, 2, 3, 4), (5, 6, 7, 8))).element("texture") == (
        '<PixelTexture containerField="texture" image="2 1 4 0x01020304 0x05060708">'
        '</PixelTexture>')


def test_coordinates_outside_the_image_follow_table_18_7() -> None:
    def nearest(mode: str, c: float):
        return texturing.taps(mode, c, 4, False, None)

    assert nearest("REPEAT", 1.3) == [(1, 1.0)], "1.3 repeats as 0.3: location 1.2"
    assert nearest("REPEAT", -0.2) == [(3, 1.0)], "-0.2 repeats as 0.8: location 3.2"
    assert nearest("MIRRORED_REPEAT", 1.3) == [(2, 1.0)], "1.3 mirrors to 0.7: location 2.8"
    assert nearest("CLAMP_TO_EDGE", 1.3) == [(3, 1.0)]
    assert nearest("CLAMP", 1.3) == [(3, 1.0)], "held at 1, the last pixel (18.2.3)"
    assert nearest("FLAG", -5.0) == [(0, 1.0)], "repeat FALSE holds the coordinate at 0"
    assert nearest("CLAMP_TO_BOUNDARY", 1.3) == [(texturing.BORDER, 1.0)]
    assert nearest("CLAMP_TO_BOUNDARY", 1.05) is None, "within half a pixel of the edge: open"

    def average(mode: str, c: float):
        return texturing.taps(mode, c, 4, True, None)

    # 0.5 is location 2.0: half way between the centres of pixels 1 and 2.
    assert average("REPEAT", 0.5) == [(1, 0.5), (2, 0.5)]
    assert average("REPEAT", 0.4375) == [(1, 0.75), (2, 0.25)], "location 1.75"
    assert average("REPEAT", 0.0) == [(3, 0.5), (0, 0.5)], "wraps round to the last pixel"
    assert average("CLAMP_TO_EDGE", 2.0) == [(3, 1.0)], "held at the last pixel's centre"
    assert average("CLAMP", 2.0) == [(3, 0.5), (("reach", 3), 0.5)], "half a pixel of border"
    assert average("FLAG", 2.0) == [(3, 0.5), (("past", 3), 0.5)]
    assert average("CLAMP_TO_BOUNDARY", 2.0) == [(texturing.BORDER, 1.0)]


def test_an_average_past_a_clamped_edge_reads_the_border_or_the_edge() -> None:
    model = textured()
    border = (0.2, 0.4, 0.6, 1.0)
    clamp = Properties(mode_s="CLAMP", border=border,
                       given=frozenset({"boundaryModeS", "borderColor"}))
    green = (0.0, 1.0, 0.0, 1.0)
    # s = 2, t = 0.25: the lower right pixel and, under CLAMP, half border colour.
    assert model.fetch(quad(properties=clamp), (2.0, 0.25), True, None) == approx(
        tuple(0.5 * g + 0.5 * b for g, b in zip(green, border)))
    flagged = quad(properties=None, repeat_s=False, given=frozenset({"repeatS"}))
    assert model.fetch(flagged, (2.0, 0.25), True, None) == approx(green), "repeat FALSE: the edge"


def test_texture_transform_is_the_matrix_of_18_4_10() -> None:
    quarter = CoordinateTransform(translation=(0.1, 0.2), rotation=math.pi / 2,
                                  center=(0.5, 0.5), scale=(2.0, 3.0))
    model = textured(transform=quarter)
    # (0.25, 0.5) + T = (0.35, 0.7); + C = (0.85, 1.2); R = (-1.2, 0.85);
    # S = (-2.4, 2.55); - C = (-2.9, 2.05).
    assert model.transformed((0.25, 0.5), None) == approx((-2.9, 2.05))
    # -center - translation is the point the whole transform sends to -center.
    assert model.transformed((-0.6, -0.7), None) == approx((-0.5, -0.5))
    assert model.transformed((0.25, 0.5), "transform-scale-last") == approx((-4.1, 1.2))
    assert model.transformed((0.25, 0.5), "transform") == (0.25, 0.5)


def test_default_coordinates_follow_the_longest_side_13_3_6() -> None:
    wide = textured(x0=-4.0, x1=4.0, y0=-1.0, y1=1.0)
    assert wide.default_coordinates(1.0, 1.0, None) == approx((1.0, 0.25)), "T ends at 2 / 8"
    tall = textured(x0=-1.0, x1=1.0, y0=-4.0, y1=4.0)
    assert tall.default_coordinates(1.0, 1.0, None) == approx((1.0, 0.25)), "S runs along Y"
    assert tall.default_coordinates(1.0, 0.0, None) == approx((0.0, 0.25))
    assert textured().default_coordinates(1.0, 0.0, None) == approx((1.0, 0.0)), "a tie: X first"


def test_the_texture_multiplies_the_colour_and_the_alpha_17_2_2_3() -> None:
    # Pixel (32, 31) reads the grey pixel, 128 / 255.
    grey = 128 / 255
    unlit = textured(material="unlit", emissive=(1.0, 0.5, 0.25))
    assert unlit.colour(32, 31) == approx((grey, 0.5 * grey, 0.25 * grey))
    lit = textured(material="phong")
    # emissive 0 + light colour x intensity x diffuse x texture x N.L, head on.
    assert lit.colour(32, 31) == approx(tuple(
        light * 0.5 * diffuse * grey for light, diffuse in zip(WARM, DIFFUSE)))
    coloured = textured(material="phong", vertex=(0.5, 1.0, 0.25))
    assert coloured.colour(32, 31) == approx(tuple(
        light * 0.5 * c * grey for light, c in zip(WARM, (0.5, 1.0, 0.25)))), "Color replaces diffuse"

    half = quad(pixels=((255, 255, 255, 128),) * 4, components=4)
    see_through = textured(material="unlit", emissive=(1.0, 1.0, 1.0), transparency=0.5,
                           appearance_texture=half, alpha_mode="BLEND")
    alpha = 0.5 * 128 / 255
    assert see_through.fragment(32, 32, ORIGIN, None)[1] == pytest.approx(alpha)
    assert see_through.colour(32, 32) == approx(tuple(
        1.0 * alpha + sky * (1 - alpha) for sky in see_through.sky))
    rgba = textured(material="unlit", emissive=(1.0, 1.0, 1.0), transparency=0.5,
                    appearance_texture=None, vertex=(1.0, 1.0, 1.0, 0.25))
    assert rgba.fragment(32, 32, ORIGIN, None)[1] == pytest.approx(0.25), "ColorRGBA replaces alpha"
    rgb = textured(material="unlit", emissive=(1.0, 1.0, 1.0), transparency=0.5,
                   appearance_texture=None, vertex=(1.0, 1.0, 1.0))
    assert rgb.fragment(32, 32, ORIGIN, None)[1] == pytest.approx(0.5), "Color keeps 1 - transparency"


def test_appearance_texture_stands_in_for_the_material_s_own_12_2_5() -> None:
    blue = quad(pixels=(BLUE,) * 4)
    both = textured(material="unlit", emissive=(1.0, 1.0, 1.0), material_texture=blue)
    assert both.colour(32, 32) == approx((0.0, 0.0, 1.0)), "the material's texture wins"
    other = textured(material="phong", light_intensity=0.0, emissive=(1.0, 1.0, 1.0),
                     extra={"emissive": blue})
    assert other.mixed_texture(None) is other.appearance_texture, "another slot does not displace it"


def test_occlusion_scales_the_light_and_not_the_emissive_term_17_2_2_3() -> None:
    dark = quad(pixels=((64, 0, 0),) * 4)
    model = textured(material="phong", appearance_texture=None, emissive=(0.1, 0.2, 0.3),
                     extra={"occlusion": dark}, occlusion_strength=0.5)
    light = tuple(c * 0.5 * d for c, d in zip(WARM, DIFFUSE))
    occlusion = 1 - 0.5 + 0.5 * 64 / 255
    assert model.colour(32, 32) == approx(tuple(
        e + c * occlusion for e, c in zip((0.1, 0.2, 0.3), light)))


def test_alpha_mode_decides_what_alpha_does_12_4_2() -> None:
    def shown(mode, transparency=0.75, **changes):
        return textured(material="unlit", emissive=(1.0, 1.0, 1.0), appearance_texture=None,
                        transparency=transparency, alpha_mode=mode, **changes).colour(32, 32)

    sky = textured().sky
    blended = tuple(0.25 + s * 0.75 for s in sky)
    assert shown("OPAQUE") == approx((1.0, 1.0, 1.0))
    assert shown("BLEND") == approx(blended)
    assert shown("MASK") == approx(sky), "alpha 0.25 is below the default cutoff 0.5"
    assert shown("MASK", cutoff=0.125, cutoff_given=True) == approx((1.0, 1.0, 1.0))
    assert shown("MASK", transparency=0.5) is None, "alpha at the cutoff"
    assert shown(None) == approx(blended), "AUTO with transparency alone: the X3D 3 blend"
    assert shown(None, transparency=0.0) == approx((1.0, 1.0, 1.0))
    assert shown(None, vertex=(1.0, 1.0, 1.0, 0.5)) is None, "AUTO with other alpha: open"


def test_a_filter_the_scene_does_not_name_is_open_unless_both_agree_18_4_9() -> None:
    unnamed = quad(properties=None)
    # Next to the middle the four pixels around the sample differ.
    assert textured(appearance_texture=unnamed).colour(32, 32) is None
    same = quad(pixels=(GREEN,) * 4, properties=None)
    assert textured(appearance_texture=same).colour(32, 32) == approx((0.0, 1.0, 0.0))


# ------------------------------------------------------ texture descriptors


def test_multitexture_bakes_each_transform_on_shared_input() -> None:
    model = MultiTextureStages(random.Random(0))
    model.base = (0.25, 0.25, 0.25)
    model.uv = (0.25, 0.25)
    model.moves = ((0.5, 0.0), (0.0, 0.5))
    black = (0, 0, 0)
    model.images = ((black, (51, 102, 0), black, black),
                    (black, black, (102, 51, 255), black))
    # The first transform selects the bottom-right texel and ADD gives
    # (0.45, 0.65, 0.25). The second selects the top-left texel (0.4, 0.2, 1).
    assert model.colour(32, 32) == approx((0.18, 0.13, 0.25))


def test_generated_sphere_coordinates_follow_the_selected_frame() -> None:
    model = GeneratedTextureCoordinates(random.Random(0))
    model.roll = 1
    model.normal = (0.0, 0.8, 0.6)
    model.mode = "sphere"
    # Camera-space normal (0.8, 0, 0.6) gives UV (0.9, 0.5).
    # After the 1/8 translation and repeat this selects the upper-left texel.
    assert model.colour(32, 32) == approx((32 / 255, 64 / 255, 1))
    model.mode = "sphere-local"
    # The local normal gives (0.5, 0.9), selecting the bottom-right texel.
    assert model.colour(32, 32) == approx((64 / 255, 1, 32 / 255))


def test_parallel_projector_bounds_and_near_distance() -> None:
    model = ProjectedTexture(random.Random(0))
    model.on = model.global_ = True
    model.perspective = False
    model.location = (0, 0, 3)
    model.roll = 0
    model.near = model.far = -1
    # Near the optical axis, the asymmetric field of view gives s > 1/2
    # and t < 1/2, selecting the lower-right texel.
    assert model.colour(32, 32) == approx((64 / 255, 1, 32 / 255))
    model.near = 4
    assert model.colour(32, 32) == (0, 0, 0)


def test_cube_dominant_signed_direction_selects_face() -> None:
    model = CubeMapOrientation(random.Random(0))
    model.colors = ((255, 0, 0), (0, 255, 255), (0, 0, 255),
                    (255, 0, 255), (0, 0, 0), (255, 255, 255))
    model.coordinate = (0.125, 0.25, -0.75)
    assert model.colour(32, 32) == (1, 1, 1)  # front in the panorama reading
    model.coordinate = (-0.125, 0.75, -0.25)
    assert model.colour(32, 32) == (0, 0, 1)  # top in both readings


def blending(modes, images, **changes) -> MultiTextureBlending:
    """Stages over a grey diffuse colour of 0.5 and alpha 0.75, drawn opaque."""
    model = MultiTextureBlending(random.Random(0))
    model.diffuse, model.specular, model.transparency = (0.5,) * 3, (0.25, 0.5, 1.0), 0.25
    model.factor, model.alpha, model.blend = (0.2, 0.4, 0.6), 0.25, False
    model.modes, model.images, model.sources, model.functions = modes, images, [], []
    for name, value in changes.items():
        setattr(model, name, value)
    return model


def test_multitexture_modes_worked_out_by_hand_18_4_3() -> None:
    image = (51, 102, 153, 51)          # 0.2, 0.4, 0.6, alpha 0.2
    for mode, expected in {
        "MODULATE": (0.1, 0.2, 0.3), "MODULATE4X": (0.4, 0.8, 1.0), "ADD": (0.7, 0.9, 1.0),
        "ADDSIGNED": (0.2, 0.4, 0.6), "SUBTRACT": (0.0, 0.0, 0.1), "ADDSMOOTH": (0.6, 0.7, 0.8),
        "BLENDDIFFUSEALPHA": (0.275, 0.425, 0.575), "BLENDTEXTUREALPHA": (0.44, 0.48, 0.52),
        "BLENDFACTORALPHA": (0.425, 0.475, 0.525), "MODULATEALPHA_ADDCOLOR": (0.3, 0.5, 0.7),
        "MODULATEINVALPHA_ADDCOLOR": (0.6, 0.8, 1.0),
        "MODULATEINVCOLOR_ADDALPHA": (0.6, 0.5, 0.4), "SELECTARG2": (0.5,) * 3,
    }.items():
        assert blending([mode], [image]).colour(32, 32) == approx(expected), mode


def test_multitexture_source_leaves_the_current_colour_alone_18_4_3() -> None:
    image = (255, 0, 0, 51)
    # The previous stage's alpha is the material's 0.75, not the factor's 0.25.
    model = blending(["BLENDCURRENTALPHA"], [image], sources=["FACTOR"])
    assert model.colour(32, 32) == approx((0.8, 0.1, 0.15))
    model = blending(["OFF"], [image], sources=["FACTOR"])
    assert model.colour(32, 32) == approx((0.5,) * 3)
    # ALPHAREPLICATE copies what the alpha mode gave: 0.2 selected, not 0.2 x 0.75.
    model = blending(["MODULATE,SELECTARG1"], [image], functions=["ALPHAREPLICATE"])
    assert model.colour(32, 32) == approx((0.2,) * 3)


def test_a_mapping_name_picks_coordinates_and_transform_12_2_4() -> None:
    model = MaterialTextureMapping(random.Random(0))
    model.material, model.main, model.appearance = "UnlitMaterial", (1.0,) * 3, None
    colours = (RED, GREEN, BLUE, GREY)
    sets = [CoordinateSet(random.Random(0)) for _ in range(2)]
    for item, name, offset in zip(sets, "ab", ((0.25, 0.25), (0.75, 0.25))):
        item.name, item.generated, item.turn, item.density, item.offset = name, False, 0, 0.0, offset
    move = NamedTransform(random.Random(0))
    move.name, move.move = "b", (0.0, 0.5)
    model.sets, model.transforms, model.images = sets, [], {"emissive": colours}
    for mapping, texel in (("", RED), ("a", RED), ("b", GREEN), ("missing", RED)):
        model.mappings = {"emissive": mapping}
        assert model.colour(32, 32) == approx([c / 255 for c in texel]), mapping
    model.transforms = [move]           # one transform serves every mapping
    assert model.colour(32, 32) == approx([c / 255 for c in BLUE])


def volume(**changes) -> VolumeTexture:
    """A row of two texels in depth, red then green, read at one coordinate."""
    model = VolumeTexture(random.Random(0))
    model.node, model.nearest, model.half_height = "PixelTexture3D", True, 2.0
    model.double, model.logical, model.size, model.texels = 1, (1, 1, 2), (1, 1, 2), [RED, GREEN]
    model.properties, model.border, model.repeats = None, (0.0, 0.0, 1.0), {}
    model.coordinates, model.in_material, model.named = "3D", False, False
    model.along_x = model.along_y = (0.0,) * 3
    model.start, model.transform = (0.5, 0.5, 0.25), None
    for name, value in changes.items():
        setattr(model, name, value)
    return model


def test_volume_transform_and_boundary_worked_out_by_hand_33_4() -> None:
    red, green = ([c / 255 for c in t] for t in (RED, GREEN))
    assert volume().colour(32, 32) == approx(red)
    # The fourth row of the matrix moves r by half: 0.25 becomes 0.75.
    rows = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (0.0, 0.0, 0.5))
    moved = volume(transform="TextureTransformMatrix3D", matrix=rows)
    assert moved.colour(32, 32) == approx(green)
    # The first row says what s adds to each coordinate: r = 0.25 + 0.5 x 1.
    rows = ((1.0, 0.0, 1.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (0.0, 0.0, 0.0))
    assert volume(transform="TextureTransformMatrix3D", matrix=rows).colour(32, 32) == approx(green)
    # r = 1.4 is the first texel repeated, the second mirrored or held.
    for mode, colour in (("REPEAT", red), ("MIRRORED_REPEAT", green), ("CLAMP_TO_EDGE", green),
                         ("CLAMP_TO_BOUNDARY", (0.0, 0.0, 1.0))):
        past = volume(start=(0.5, 0.5, 1.4), properties={"boundaryModeR": mode})
        assert past.colour(32, 32) == approx(colour), mode


def test_projector_light_and_its_shadow_worked_out_by_hand_42_3_1() -> None:
    model = ProjectedLight(random.Random(0))
    model.perspective, model.location, model.half = False, (3.0, 0.0, 4.0), 1.5
    model.width = model.height = 1
    model.pixels_ = [(255, 51, 0)]
    model.color, model.intensity, model.ambient = (0.5, 1.0, 1.0), 0.5, 0.25
    model.diffuse, model.emissive, model.material_ambient = (1.0,) * 3, (0.0, 0.0, 0.125), 0.4
    model.blocker, model.shadows, model.strength = False, True, 0.75
    # Ambient 0.25 x 0.4 and diffuse 0.5 x 4/5, through a texel of (1, 0.2, 0).
    assert model.colour(31, 31) == approx((0.25, 0.1, 0.125))
    model.blocker = True
    assert model.colour(31, 31) == approx((0.0625, 0.025, 0.125))
