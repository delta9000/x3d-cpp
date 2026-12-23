from __future__ import annotations

import math
import random
import xml.etree.ElementTree as ET

import pytest

from tests._spec_test_detail import (
    ALL_LIGHT_FIELDS,
    DIFFUSE,
    NORMAL,
    ORIGIN,
    WARM,
    approx,
    plain,
    sun,
)
from tests.spec_models import curved_shading, lighting
from tests.spec_models import pixels as px
from tests.spec_models.lighting import Fog, Frame, Light
from tests.spec_models.pbr import PhysicallyLitFace, physical_light


def lamp(kind: str = "PointLight", **changes) -> Light:
    """A white point or spot light of intensity 1 at (0, 0, 2), shining down -Z."""
    fields = dict(location=(0.0, 0.0, 2.0), direction=(0.0, 0.0, -1.0), is_global=True,
                  place="sibling", given=ALL_LIGHT_FIELDS)
    return Light(kind, **{**fields, **changes})


def times(colour, *factors):
    return tuple(c * math.prod(factors) for c in colour)


def test_diffuse_is_intensity_colour_and_the_cosine_17_2_2_5() -> None:
    head_on = plain(lights=[sun()]).shade(ORIGIN, NORMAL, None)
    assert head_on == approx((0.5 * 0.8 * 1.0, 0.5 * 0.6 * 0.5, 0.5 * 0.4 * 0.25))
    oblique = plain(lights=[sun((0.0, -1.0, -1.0))]).shade(ORIGIN, NORMAL, None)
    assert oblique == approx(times(head_on, math.cos(math.pi / 4)))
    behind = plain(lights=[sun((0.0, 0.0, 1.0))]).shade(ORIGIN, NORMAL, None)
    assert behind == approx((0.0, 0.0, 0.0)), "N . L below 0 counts as 0"


def test_ambient_and_emissive_do_not_depend_on_the_direction_17_2_2_5() -> None:
    model = plain(lights=[sun((0.0, 0.0, 1.0), ambient=0.25)], emissive=(0.1, 0.2, 0.3))
    # emissive + light colour x light ambientIntensity x material ambientIntensity x diffuse
    assert model.shade(ORIGIN, NORMAL, None) == approx(
        (0.1 + 1.0 * 0.25 * 0.5 * 0.8, 0.2 + 0.5 * 0.25 * 0.5 * 0.6, 0.3 + 0.25 * 0.25 * 0.5 * 0.4))


def test_specular_is_the_half_vector_cosine_to_the_power_17_2_2_5() -> None:
    white, none = (1.0, 1.0, 1.0), (0.0, 0.0, 0.0)
    # The viewer is along the normal. A light along the normal has H = N.
    model = plain(lights=[sun()], specular=white, diffuse=none)
    assert model.shade(ORIGIN, NORMAL, None) == approx(times(WARM, 0.5))
    # A light 45 degrees off has H 22.5 degrees off; shininess 0.25 is the power 32.
    model = plain(lights=[sun((0.0, -1.0, -1.0))], specular=white, diffuse=none)
    assert model.shade(ORIGIN, NORMAL, None) == approx(
        times(WARM, 0.5, math.cos(math.pi / 8) ** 32))


def test_specular_has_no_diffuse_gate_and_power_zero_is_one_17_2_2_5() -> None:
    white, none = (1.0, 1.0, 1.0), (0.0, 0.0, 0.0)
    # L = (0, 0.8, -0.6) is behind the face; H = (0, 0.8, 0.4) / |.| has N . H = 0.4472.
    low = sun((0.0, -0.8, 0.6))
    model = plain(lights=[low], specular=white, diffuse=none, shininess=1 / 128)
    n_dot_h = 0.4 / math.hypot(0.8, 0.4)
    assert model.shade(ORIGIN, NORMAL, None) == approx(times(WARM, 0.5, n_dot_h))
    assert model.shade(ORIGIN, NORMAL, "specular-ungated") == approx(none)
    flat = plain(lights=[low], specular=white, diffuse=none, shininess=0.0)
    assert flat.shade(ORIGIN, NORMAL, None) == approx(times(WARM, 0.5)), "x to the power 0"
    assert flat.shade(ORIGIN, NORMAL, "shininess-zero") == approx(times(WARM, 0.5, n_dot_h))
    # A light straight behind gives L + V = 0: 0 to the power 0 has no value.
    assert plain(lights=[sun((0.0, 0.0, 1.0))], specular=white,
                 shininess=0.0).shade(ORIGIN, NORMAL, None) is None


def test_attenuation_divides_by_at_least_one_17_2_2_3() -> None:
    def lit(attenuation) -> float:
        return plain(lights=[lamp(attenuation=attenuation)]).shade(ORIGIN, NORMAL, None)[0] / 0.8

    assert lit((0.0, 1.0, 0.0)) == pytest.approx(1 / 2)         # c2 d = 2
    assert lit((0.0, 0.0, 1.0)) == pytest.approx(1 / 4)         # c3 d^2 = 4
    assert lit((1.0, 0.5, 0.25)) == pytest.approx(1 / 3)
    assert lit((0.0, 0.25, 0.0)) == pytest.approx(1.0)          # max(0.5, 1)
    assert lit((0.0, 0.0, 0.0)) == pytest.approx(1.0)


def test_distance_and_radius_are_in_the_lights_coordinate_system_17_2_2_3() -> None:
    def lit(**light) -> float:
        scaled = lamp(location=(0.0, 0.0, 1.0), place="outside", frame=Frame(scale=2.0), **light)
        return plain(lights=[scaled]).shade(ORIGIN, NORMAL, None)[0] / 0.8

    # Two world units away, one unit in the light's system.
    assert lit(attenuation=(0.0, 2.0, 0.0)) == pytest.approx(1 / 2)
    assert lit(attenuation=(0.0, 0.0, 3.0)) == pytest.approx(1 / 3)
    assert lit(radius=1.5) == pytest.approx(1.0), "radius 1.5 reaches 3 world units"
    assert lit(radius=0.75) == 0.0
    unscaled = plain(lights=[lamp(radius=1.5)]).shade(ORIGIN, NORMAL, None)
    assert unscaled == approx((0.0, 0.0, 0.0)), "two units away, beyond radius 1.5"


def test_spot_factor_is_linear_in_the_angle_17_4_3() -> None:
    def lit(angle: float, beam: float, cutoff: float, ambient: float = 0.0) -> float:
        point = (2 * math.tan(angle), 0.0, 0.0)
        spot = lamp("SpotLight", beam=beam, cutoff=cutoff, attenuation=(0.0, 0.0, 0.0),
                    ambient=ambient)
        return plain(lights=[spot]).shade(point, NORMAL, None)[0] / 0.8

    assert lit(0.1, 0.2, 0.6) == pytest.approx(math.cos(0.1))
    assert lit(0.4, 0.2, 0.6) == pytest.approx(math.cos(0.4) * (0.4 - 0.6) / (0.2 - 0.6))
    assert lit(0.7, 0.2, 0.6) == 0.0
    assert lit(0.5, 0.9, 0.6) == pytest.approx(math.cos(0.5)), "beamWidth above cutOffAngle"
    assert lit(0.7, 0.9, 0.6) == 0.0
    # The spot factor scales the light's ambient term with the rest (a stated reading).
    assert lit(0.4, 0.2, 0.6, ambient=1.0) == pytest.approx((math.cos(0.4) + 0.5) * 0.5)
    assert lit(0.7, 0.2, 0.6, ambient=1.0) == 0.0


@pytest.mark.parametrize("place, scoped_reaches", [
    ("root", True), ("outside", False), ("ancestor", True), ("sibling", True), ("nested", False)])
def test_scope_follows_the_parent_group_17_2_1_2(place: str, scoped_reaches: bool) -> None:
    model = plain()
    assert model.reaches(sun(place=place, is_global=True), None)
    assert model.reaches(sun(place=place, is_global=False), None) is scoped_reaches
    assert not model.reaches(sun(place=place, is_global=True, on=False), None)
    scene = ET.fromstring(plain(lights=[sun(place=place)]).scene()).find("Scene")
    parents = {child: parent for parent in scene.iter() for child in parent}
    light, shape = next(scene.iter("DirectionalLight")), next(scene.iter("Shape"))
    ancestors = []
    node = shape
    while node in parents:
        node = parents[node]
        ancestors.append(node)
    holds_shape = parents[light] in ancestors and parents[light] is not scene
    assert holds_shape is (place in ("ancestor", "sibling")), "the scene matches the model"
    assert (parents[light] is scene) is (place == "root")


def test_headlight_is_a_white_light_along_the_view_23_4_4() -> None:
    assert plain(headlight=True).shade(ORIGIN, NORMAL, None) == approx(DIFFUSE)
    turned = plain(headlight=True, view=(0.0, 1.0, 0.0, math.pi / 3))
    assert turned.shade(ORIGIN, NORMAL, None) == approx(times(DIFFUSE, math.cos(math.pi / 3)))
    assert plain().shade(ORIGIN, NORMAL, None) == approx((0.0, 0.0, 0.0))


def test_fog_blends_by_distance_17_2_2_3() -> None:
    lit = (0.2, 0.4, 0.6)

    def fogged(kind: str, visibility: float, scale: float = 1.0):
        fog = Fog(kind=kind, color=(1.0, 1.0, 1.0), visibility=visibility, scale=scale)
        return plain(fog=fog).fogged(lit, ORIGIN, None)        # the viewer is 4 away

    def kept(keep: float):
        return tuple(1.0 + (c - 1.0) * keep for c in lit)

    assert fogged("LINEAR", 8.0) == approx(kept(0.5))
    assert fogged("EXPONENTIAL", 8.0) == approx(kept(math.exp(-1.0)))
    assert fogged("LINEAR", 3.0) == approx((1.0, 1.0, 1.0))
    assert fogged("EXPONENTIAL", 3.0) == approx((1.0, 1.0, 1.0))
    assert fogged("LINEAR", 0.0) == approx(lit), "visibilityRange 0 disables the fog"
    assert fogged("LINEAR", 4.0, scale=2.0) == approx(kept(0.5)), "a parent scale 2 doubles it"


def test_unlit_shapes_and_per_vertex_colour_17_2_2_4() -> None:
    lights = [sun(), lamp()]
    blue = (0.3, 0.6, 0.9)
    assert plain(material="unlit", emissive=blue, lights=lights).shade(ORIGIN, NORMAL, None) == blue
    assert plain(material="none", lights=lights).shade(ORIGIN, NORMAL, None) == (1.0, 1.0, 1.0)
    assert plain(material="unlit", emissive=blue,
                 vertex_colour=WARM).shade(ORIGIN, NORMAL, None) == WARM
    coloured = plain(vertex_colour=WARM, lights=[sun(color=(1.0, 1.0, 1.0))])
    assert coloured.shade(ORIGIN, NORMAL, None) == approx(times(WARM, 0.5))


def test_fields_left_out_take_their_defaults_12_4_5_and_17_4() -> None:
    bare = plain(material_given=frozenset(), emissive=(0.5, 0.5, 0.5), ambient=1.0,
                 lights=[sun(ambient=1.0)])
    # Material: diffuse 0.8 0.8 0.8, ambientIntensity 0.2, emissive 0 0 0.
    assert bare.shade(ORIGIN, NORMAL, None) == approx(times(WARM, 0.5 * 0.8 + 0.2 * 0.8))
    assert 'Material ' in bare.scene() and "diffuseColor" not in bare.scene()
    defaults = Light("SpotLight")
    assert (defaults.is_global, defaults.radius, defaults.attenuation) == (False, 100.0, (1.0, 0.0, 0.0))
    assert defaults.beam == pytest.approx(3 * math.pi / 16) and defaults.cutoff == pytest.approx(math.pi / 2)
    assert lighting.LIGHT_DEFAULTS["DirectionalLight"]["is_global"] is False
    assert lighting.LIGHT_DEFAULTS["PointLight"]["is_global"] is True


def test_projection_background_and_culling() -> None:
    small = plain(half=1.0, lights=[sun()])
    lit = times(DIFFUSE, 0.5, 1.0) and tuple(0.5 * d * w for d, w in zip(DIFFUSE, WARM))
    # The face spans tan(angle) = 1/4 of tan(0.5): 14.6 pixels either side of the centre.
    assert small.colour(20, 32) == approx(lit)
    assert small.colour(14, 32) == small.sky
    assert small.colour(17, 32) is None and small.colour(32, 46) is None, "an edge pixel"
    assert small.colour(32, 49) == small.sky
    # Seen from behind: culled when solid, lit with the inverted normal when not.
    back = dict(eye=(0.0, 0.0, -4.0), view=(0.0, 1.0, 0.0, math.pi), lights=[sun((0.0, 0.0, 1.0))])
    assert plain(**back).colour(32, 32) == plain().sky
    assert plain(solid=False, **back).colour(32, 32) == approx(lit)
    assert plain(solid=False, **back).colour(32, 32, broken="two-sided") == approx((0.0, 0.0, 0.0))
    # ccw FALSE, or the vertices listed the other way round, makes -Z the front.
    assert plain(ccw=False, lights=[sun()]).colour(32, 32) == plain().sky
    assert plain(flipped=True, lights=[sun()]).colour(32, 32) == plain().sky
    assert plain(ccw=False, flipped=True, lights=[sun()]).colour(32, 32) == approx(lit)
    assert plain(ccw=False, **back).colour(32, 32) == approx(lit)


def test_a_colour_above_one_is_shown_as_one() -> None:
    bright = plain(lights=[sun(intensity=1.0, color=(1.0, 1.0, 1.0))] * 3)
    assert bright.colour(32, 32) == approx(times(DIFFUSE, 3.0))
    assert px.steps(bright.colour(32, 32)) == (255.0, 255.0, 255.0)
    assert px.distance((255.0, 10.0, 0.0), (250.0, 12.5, 0.0)) == 5.0


# --------------------------------------------------------- physical material


def test_physical_mixed_metal_at_normal_incidence() -> None:
    # With N = L = V and roughness 1, GGX D = 1/pi and visibility = 1/4.
    # At metallic 0.5 and base 0.8, c_diff = 0.8 * 0.5 * 0.96 = 0.384
    # and F_0 = (0.04 + 0.8) / 2 = 0.42, giving (0.384 + 0.42/4) / pi.
    forward = (0.0, 0.0, 1.0)
    assert physical_light((0.8, 0.8, 0.8), 0.5, 1.0, forward, forward, forward) == approx(
        [0.489 / math.pi] * 3)


def test_physical_mask_tests_base_alpha_and_keeps_emissive_rgb() -> None:
    model = PhysicallyLitFace(random.Random(0))
    model.light = None
    model.background = (0.125, 0.125, 0.125)
    model.emissive = (0.5, 0.5, 0.5)
    model.emissive_texture = (255, 255, 255, 0)
    model.base_texture = (255, 255, 255, 255)
    model.transparency = 0.5
    model.mode = "MASK"
    model.cutoff = 0.5
    # Material opacity and base texture alpha multiply to exactly the cutoff.
    assert model.colour(32, 32) == approx([0.7353569830524495] * 3)
    model.base_texture = (255, 255, 255, 254)
    assert model.colour(32, 32) == model.background


def test_physical_opaque_and_blend_share_display_colour() -> None:
    model = PhysicallyLitFace(random.Random(0))
    model.light = None
    model.background = (0.125, 0.25, 0.375)
    model.emissive = (1.0, 1.0, 1.0)
    model.emissive_texture = None
    model.base_texture = (255, 255, 255, 255)
    model.transparency = 0.5
    model.mode = "OPAQUE"
    assert model.colour(32, 32) == approx([1.0, 1.0, 1.0])
    model.mode = "BLEND"
    assert model.colour(32, 32) == approx([0.5625, 0.625, 0.6875])


def test_curved_primitives_outward_normals_and_texture_coordinates():
    sphere = curved_shading.SpherePixels(random.Random(0))
    sphere.radius = 1
    hit = sphere.intersect((0, 0.6, 2), (0, 0, -1))
    assert hit is not None
    assert hit.point == approx((0, 0.6, 0.8))
    assert hit.normal == approx((0, 0.6, 0.8))
    assert sphere.coordinates(hit) == approx((0.5, 0.5 + math.asin(0.6) / math.pi))

    for x, expected_s in ((0.6, 1 - math.asin(0.6) / math.tau), (-0.6, math.asin(0.6) / math.tau)):
        back = sphere.intersect((x, 0, -2), (0, 0, 1))
        assert back is not None
        assert sphere.coordinates(back) == approx((expected_s, 0.5))

    cone = curved_shading.ConePixels(random.Random(0))
    cone.radius, cone.height, cone.enabled = 1, 2, {"side", "bottom"}
    hit = cone.intersect((0, 0, 2), (0, 0, -1))
    assert hit is not None
    assert hit.point == approx((0, 0, 0.5))
    assert hit.normal == approx((0, 1 / math.sqrt(5), 2 / math.sqrt(5)))
    assert cone.coordinates(hit) == approx((0.5, 0.5))

    cylinder = curved_shading.CylinderPixels(random.Random(0))
    cylinder.radius, cylinder.height, cylinder.enabled = 1, 2, {"side", "top", "bottom"}
    for part, sign, t in (("top", 1, 0.25), ("bottom", -1, 0.75)):
        ray = ((0.25, 2 * sign, 0.5), (0, -sign, 0))
        cap = cylinder.intersect(*ray)
        assert cap is not None and cap.part == part
        assert cap.point == approx((0.25, sign, 0.5))
        assert cap.normal == approx((0, sign, 0))
        assert cylinder.coordinates(cap) == approx((0.625, t))
        cylinder.enabled.remove(part)
        assert cylinder.intersect(*ray) is None


def test_crease_threshold_changes_fragment_lighting():
    light_x, _, light_z = curved_shading.LIGHT
    model = curved_shading.CreasePixels(random.Random(0))
    model.rise = 0.75
    model.crease = 0
    # At x=24 the left face's unit normal is (-0.6, 0, 0.8).
    sharp = -0.6 * light_x + 0.8 * light_z
    assert model.colour(24, 25) == approx((sharp,) * 3)
    model.crease = 2
    # This fragment is 15/32 of the face width from the shared edge.
    nx, nz = -(15 / 32) * 0.6, (15 / 32) * 0.8 + 17 / 32
    smooth = (nx * light_x + nz * light_z) / math.hypot(nx, nz)
    assert model.colour(24, 25) == approx((smooth,) * 3)


@pytest.mark.parametrize("kind", ["DirectionalLight", "PointLight", "SpotLight"])
def test_shadowed_face_at_the_origin_and_the_foot_of_the_light(kind) -> None:
    from tests.spec_models.shadows import ShadowedFace

    face = ShadowedFace(random.Random(0))
    face.kind, face.x, face.y, face.z = kind, 3, 0, 4
    centre, foot = face.pixels()
    assert (centre, foot) == ((31, 31), (43, 31))
    # At the origin N.L = 4/5. The white receiver reflects (4/5, 2/5, 1/5).
    face.case = "full"
    assert face.colour(*centre) == (0, 0, 0)
    assert face.colour(*foot) == ((0.8, 0.4, 0.2) if kind == "DirectionalLight" else (1, 0.5, 0.25))
    face.case = "half"
    assert face.colour(*centre) == (0.4, 0.2, 0.1)
    face.case = "independent"
    assert face.colour(*centre) == (0, 0.125, 0.25)
    if kind != "DirectionalLight":
        face.case = "outside"
        assert face.colour(*centre) == (0.8, 0.4, 0.2)


def environment(**changes):
    from tests.spec_models.environment_light import Environment

    fields = dict(place="root", frame=Frame(), rotation=(0.0, 0.0, 1.0, 0.0), color=(1.0, 1.0, 1.0),
                  intensity=1.0, ambient=0.0, on=True, is_global=True, coefficients=None, cube=None,
                  specular=None)
    return Environment(**{**fields, **changes})


def test_environment_coefficients_are_of_irradiance_17_4_2() -> None:
    # Radiance 1 from everywhere is the irradiance pi: its only coefficient is pi / Y00.
    none = (0.0, 0.0, 0.0)
    uniform = environment(coefficients=((math.pi / 0.282095,) * 3, *[none] * 8))
    assert uniform.irradiance((0.6, 0.0, 0.8), None) == approx((1.0, 1.0, 1.0))
    # The third triple is l = 1, m = 0: it grows with z, and adds nothing below zero.
    upright = environment(coefficients=(none, none, (math.pi / 0.488603,) * 3, *[none] * 6))
    assert upright.irradiance((0.0, 0.6, 0.8), None) == approx((0.8, 0.8, 0.8))
    assert upright.irradiance((0.0, 0.6, -0.8), None) == approx(none)
    turned = environment(coefficients=upright.coefficients, rotation=(0.0, 1.0, 0.0, math.pi / 2))
    assert turned.irradiance((1.0, 0.0, 0.0), None) == approx((1.0, 1.0, 1.0)), "z turned to x"


def test_environment_map_of_one_colour_gives_that_colour_17_4_2() -> None:
    for size in (1, 2, 3):
        white = environment(cube=(((255, 255, 255),) * size ** 2,) * 6)
        assert white.irradiance((0.0, 1.0, 0.0), None) == pytest.approx((1.0,) * 3, abs=2e-3)
    # Only the top face lit. Its form factor from the centre is 0.5541 (a 2 x 2 square seen
    # from a distance of 1), and the l = 1 term is half of that at the pole.
    black, lit = ((0, 0, 0),), ((255, 255, 255),)
    top = environment(cube=(black, black, black, black, lit, black))
    up, side, down = (top.irradiance(n, None)[0] for n in ((0, 1, 0), (1, 0, 0), (0, -1, 0)))
    assert (up - down) / 2 == pytest.approx(0.5541 / 2, abs=1e-3)
    assert up > side > down
