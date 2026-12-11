"""The pixel models' rules, generators and comparison (no C++ build needed)."""

from __future__ import annotations

import math
import random
import stat
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

from scripts import scene_suite as suite
from tests import spec_models
from tests.spec_models import clip_fog

from tests.spec_models import curved_shading
from tests.spec_models import framework as fw
from tests.spec_models import lighting
from tests.spec_models import pixels as px
from tests.spec_models import texturing
from tests.spec_models.lighting import Fog, Frame, Light, LitFace
from tests.spec_models.pbr import PhysicallyLitFace, physical_light

from tests.spec_models.texture_descriptors import (
    CubeMapOrientation,
    GeneratedTextureCoordinates,
    MultiTextureStages,
    ProjectedTexture,
)
from tests.spec_models.texture_formats import PngTextureFormats, Source
from tests.spec_models.texturing import CoordinateTransform, Properties, Texture, TexturedFace
from tests.spec_models.transparency import AlphaQuad, LayeredTransparency

REPO = Path(__file__).resolve().parent.parent
UOM = REPO / "src" / "x3d_cpp_gen" / "data" / "X3dUnifiedObjectModel-4.1.xml"
MODELS = spec_models.all_pixel_models()
ORACLE = REPO / "scripts" / "spec_oracle.py"


@pytest.fixture(scope="module")
def node_fields() -> dict[str, set[str]]:
    return {node.get("name"): {f.get("name") for f in node.findall("InterfaceDefinition/field")}
            for node in ET.parse(UOM).findall(".//ConcreteNodes/ConcreteNode")}


def paint(model: px.PixelModel, broken: str | None = None) -> bytes:
    """The image a renderer that follows the model, or the model with one rule broken, writes."""
    image = bytearray(px.SIZE * px.SIZE * 3)
    for x, y in model.pixels():
        rgb = model.colour(x, y, broken=broken) or model.colour(x, y) or (0.0, 0.0, 0.0)
        i = (y * px.SIZE + x) * 3
        image[i:i + 3] = bytes(round(c) for c in px.steps(rgb))
    return bytes(image)


def approx(values, tol: float = 1e-9):
    return pytest.approx(tuple(values), abs=tol)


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


# -------------------------------------------------------------- comparison


@pytest.mark.parametrize("name", sorted(MODELS))
def test_an_image_painted_from_the_model_agrees(name: str) -> None:
    for model in px.build_cases(MODELS[name], 1, 60):
        found = px.compare(model, paint(model))
        assert found.mismatches == []
        assert found.hits[px.PIXELS] + found.hits[px.OPEN] == len(model.pixels())
        assert not found.missed, "the true image rejects every falsified rule it checks"
        checked = {rule for rule in model.rules if found.hits[rule]}
        assert found.caught == checked
        assert found.hits[px.READING] <= found.hits[px.PIXELS]


@pytest.mark.parametrize("name", sorted(MODELS))
def test_every_rule_is_reached_and_its_falsified_image_differs(name: str) -> None:
    """Each rule decides some pixel over a few seeds, and breaking it there is reported."""
    cls = MODELS[name]
    left = set(cls.rules)
    for seed in range(40):
        if not left:
            break
        for model in px.build_cases(cls, seed, 25):
            agreed = px.compare(model, paint(model))
            for rule in [r for r in left if agreed.hits[r]]:
                found = px.compare(model, paint(model, broken=rule))
                assert any(rule in m.rules for m in found.mismatches), rule
                assert any(rule in m.explained_by for m in found.mismatches), \
                    "the difference names the rule whose falsified colour the image shows"
                assert rule in found.missed, "the falsified image passes for the falsified rule"
                left.discard(rule)
    assert not left, f"{name}: no generated case reaches {sorted(left)}"


def test_a_pixel_the_clause_leaves_open_is_never_a_difference() -> None:
    model = plain(lights=[sun()], half=1.0, samples=[(17, 32), (20, 32)])
    assert model.colour(17, 32) is None, "the face's edge crosses this pixel"
    image = bytearray(paint(model))
    i = (32 * px.SIZE + 17) * 3
    image[i:i + 3] = b"\xff\x00\xff"
    found = px.compare(model, bytes(image))
    assert found.mismatches == [] and found.hits[px.OPEN] == 1 and found.hits[px.PIXELS] == 1


def test_a_difference_names_the_pixel_and_the_rules_it_checks() -> None:
    model = plain(lights=[sun()], samples=[(32, 32)])
    found = px.compare(model, bytes(px.SIZE * px.SIZE * 3))
    (miss,) = found.mismatches
    assert (miss.x, miss.y, miss.actual) == (32, 32, (0, 0, 0))
    assert {"diffuse", "light-colour", "headlight"} <= set(miss.rules)
    assert "expected" in miss.line() and "got 0 0 0" in miss.line()


def test_one_step_of_rounding_is_not_a_difference_and_two_are() -> None:
    model = plain(lights=[sun()], samples=[(32, 32)])
    exact = paint(model)
    i = (32 * px.SIZE + 32) * 3
    for delta, differs in ((1, False), (2, True)):
        image = bytearray(exact)
        image[i] = exact[i] + delta
        assert bool(px.compare(model, bytes(image)).mismatches) is differs



def test_a_wider_tolerance_stays_below_what_credits_a_rule() -> None:
    model = plain(lights=[sun()], samples=[(32, 32)])
    exact = paint(model)
    i = (32 * px.SIZE + 32) * 3
    image = bytearray(exact)
    image[i] = exact[i] + 2
    for steps in (0.5, px.SENSITIVE):
        with pytest.raises(ValueError):
            px.set_tolerance(steps)
    try:
        px.set_tolerance(2.4)
        assert not px.compare(model, bytes(image)).mismatches
    finally:
        px.set_tolerance(px.EXACT)
    assert px.compare(model, bytes(image)).mismatches


# ------------------------------------------------------------- the renderer


def fake_renderer(tmp_path: Path, body: str) -> str:
    """An executable taking `scene -o image -w W -H H`, as a renderer does."""
    script = tmp_path / "renderer.py"
    script.write_text(f"#!{sys.executable}\nimport sys\nargs = sys.argv[1:]\n"
                      "out, w, h = args[args.index('-o') + 1], int(args[args.index('-w') + 1]), "
                      "int(args[args.index('-H') + 1])\n" + body)
    script.chmod(script.stat().st_mode | stat.S_IXUSR)
    return str(script)


BLACK = "open(out, 'wb').write(b'P6\\n%d %d\\n255\\n' % (w, h) + bytes(w * h * 3))\n"


def test_render_reads_the_image_a_renderer_writes(tmp_path: Path) -> None:
    image = px.render(fake_renderer(tmp_path, BLACK), "<X3D/>", tmp_path, "case")
    assert image == bytes(px.SIZE * px.SIZE * 3)
    assert (tmp_path / "case.x3d").read_text() == "<X3D/>"


def test_pixel_model_resources_are_written_beside_the_scene(tmp_path: Path) -> None:
    renderer = fake_renderer(tmp_path, "from pathlib import Path\n"
                             "assert Path(args[0]).with_name('sample.png').read_bytes().startswith(bytes((137,)) + b'PNG')\n"
                             + BLACK)
    model = PngTextureFormats(random.Random(0))
    found, _ = px.check_case(renderer, model, tmp_path, "with-image")
    assert len(found.mismatches) == 2
    assert list(tmp_path.iterdir()) == [Path(renderer)]


def test_png_key_and_palette_alpha_supply_opacity_to_both_texture_paths() -> None:
    model = PngTextureFormats(random.Random(0))
    model.sky = (0.0, 0.0, 1.0)
    for x, y in model.pixels():
        model.source = Source("gray", "key", (96, 96, 96), 0)
        assert model.colour(x, y) == approx(model.sky)
        assert model.colour(x, y, "png-key") == approx((96 / 255,) * 3)
        model.source = Source("rgb-palette", "table", (255, 0, 0), 64)
        assert model.colour(x, y) == approx((64 / 255, 0.0, 191 / 255))


@pytest.mark.parametrize("body, message", [
    ("sys.exit(3)\n", "exited 3"),
    ("pass\n", "exited 0"),                                         # no image written
    ("open(out, 'wb').write(b'not an image')\n", "not a binary PPM"),
    ("open(out, 'wb').write(b'P6\\n2 2\\n255\\n' + bytes(12))\n", "wrote 2x2"),
    ("open(out, 'wb').write(b'P6\\n%d %d\\n255\\n' % (w, h) + bytes(5))\n", "holds 5 bytes"),
])
def test_a_renderer_that_fails_is_an_error_not_a_pass(tmp_path: Path, body: str, message: str) -> None:
    with pytest.raises(fw.RunnerError, match=message):
        px.render(fake_renderer(tmp_path, body), "<X3D/>", tmp_path, "case")


def test_shrinking_keeps_a_difference_and_drops_what_it_does_not_need(tmp_path: Path) -> None:
    renderer = fake_renderer(tmp_path, BLACK)
    model = next(m for m in px.build_cases(LitFace, 0, 50)
                 if len(m.lights) >= 2 and m.fog and px.compare(m, bytes(px.SIZE ** 2 * 3)).mismatches)
    best, found, scene = px.shrink(renderer, model, tmp_path)
    assert found.mismatches and scene == best.scene()
    assert len(best.samples) == 1 and best.fog is None and len(best.lights) < len(model.lights)
    assert all(not px.compare(simpler, bytes(px.SIZE ** 2 * 3)).mismatches
               for simpler in best.simpler()), "no simpler variant still differs"


def oracle(*args: str) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(ORACLE), *args], capture_output=True, text=True)


def test_cli_lists_pixel_rules_without_a_build() -> None:
    out = oracle("rules", "--models", "LitFace")
    assert out.returncode == 0
    assert out.stdout.startswith("LitFace  (pixels: Material, ")
    assert "scope-root" in out.stdout and "(reading)" in out.stdout


def test_cli_needs_the_program_each_family_runs_against() -> None:
    assert "give --runner, --renderer or both" in oracle("run").stderr
    assert "LitFace needs --renderer" in oracle("run", "--models", "LitFace", "--runner", "x").stderr
    assert "TimeSensor needs --runner" in oracle(
        "selfcheck", "--models", "TimeSensor", "--renderer", "x").stderr
    assert "no such model: Nope" in oracle("run", "--models", "Nope", "--renderer", "x").stderr


def test_cli_reports_a_renderer_that_differs_and_writes_a_repro(tmp_path: Path) -> None:
    renderer = fake_renderer(tmp_path, BLACK)
    report, repro = tmp_path / "report.json", tmp_path / "repro"
    out = oracle("run", "--models", "LitFace", "--renderer", renderer, "--seeds", "1", "--batch", "4",
                 "--report", str(report), "--repro", str(repro))
    assert out.returncode == 1
    assert "FAIL LitFace:" in out.stdout and "of 4 cases differ" in out.stdout
    assert "pixels differ after shrinking; they check:" in out.stdout
    assert list(repro.glob("LitFace-0-*.x3d")), "a shrunk scene for the first difference"
    import json
    entry = json.loads(report.read_text())["LitFace"]
    assert entry["kind"] == "pixels" and entry["cases"] == 4 and entry["differing_cases"] >= 1
    assert entry["rules"]["diffuse"]["clause"] == "17.2.2.5"
    blind = oracle("selfcheck", "--models", "LitFace", "--renderer", renderer, "--seeds", "2",
                   "--batch", "10")
    assert blind.returncode == 1 and "cannot fail" in blind.stdout
    broken = oracle("run", "--renderer", fake_renderer(tmp_path, "sys.exit(3)\n"), "--seeds", "1")
    assert broken.returncode == 1 and "FAIL LitFace seed 0: the renderer exited 3" in broken.stdout


def test_cli_gives_the_same_report_whatever_number_of_seeds_render_at_once(tmp_path: Path) -> None:
    renderer = fake_renderer(tmp_path, BLACK)
    # Keep multiple models in the report comparison and multiple seeds per model.
    case_args = ("--models", "LitFace,ScopedFog", "--seeds", "3", "--batch", "2")
    reports = []
    for jobs in ("1", "3"):
        report = tmp_path / f"report-{jobs}.json"
        out = oracle("run", *case_args, "--renderer", renderer, "--jobs", jobs, "--report", str(report))
        assert out.returncode == 1 and "of 6 cases differ" in out.stdout
        reports.append((out.stdout, report.read_text()))
    assert reports[0] == reports[1]
    # A seed whose renderer fails is named, in seed order, with the others still counted.
    flaky = fake_renderer(tmp_path, "if '-1-' in sys.argv[1]: sys.exit(3)\n" + BLACK)
    out = oracle("run", *case_args, "--renderer", flaky, "--jobs", "3")
    assert "FAIL LitFace seed 1: the renderer exited 3" in out.stdout
    assert "FAIL LitFace seed 0" not in out.stdout and "FAIL LitFace seed 2" not in out.stdout


# ------------------------------------------------- values worked out by hand
# Each expectation below is computed from the clause's equation, not from a run.

ORIGIN, NORMAL = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0)
DIFFUSE, WARM = (0.8, 0.6, 0.4), (1.0, 0.5, 0.25)
ALL_LIGHT_FIELDS = frozenset({
    "color", "intensity", "ambientIntensity", "on", "global", "direction", "location",
    "attenuation", "radius", "beamWidth", "cutOffAngle"})


def plain(**changes) -> LitFace:
    """A face in the z = 0 plane seen head on from (0, 0, 4), with nothing else set."""
    m = LitFace(random.Random(0))
    m.fov, m.eye, m.view = 1.0, (0.0, 0.0, 4.0), lighting.IDENTITY
    m.sky = (0.25, 0.5, 0.75)
    m.headlight, m.headlight_given = False, True
    m.group, m.half = Frame(), 40.0
    m.solid, m.ccw, m.flipped, m.explicit_normal = True, True, False, False
    m.material = "phong"
    m.diffuse, m.emissive, m.specular = DIFFUSE, (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
    m.shininess, m.ambient = 0.25, 0.5
    m.material_given = frozenset({"diffuseColor", "emissiveColor", "specularColor", "shininess",
                                  "ambientIntensity"})
    m.vertex_colour, m.lights, m.fog = None, [], None
    m.samples = [(32, 32)]
    for name, value in changes.items():
        setattr(m, name, value)
    m._edges = {}
    return m


def sun(direction=(0.0, 0.0, -1.0), **changes) -> Light:
    """A directional light of intensity 0.5 and colour WARM beside the Shape."""
    fields = dict(color=WARM, intensity=0.5, direction=direction, place="sibling",
                  given=ALL_LIGHT_FIELDS)
    return Light("DirectionalLight", **{**fields, **changes})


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


# ------------------------------------------- textures, worked out by hand

RED, GREEN, BLUE, GREY = (255, 0, 0), (0, 255, 0), (0, 0, 255), (128, 128, 128)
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
