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
from tests.spec_models import framework as fw
from tests.spec_models import lighting
from tests.spec_models import pixels as px
from tests.spec_models.lighting import Fog, Frame, Light, LitFace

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
    out = oracle("run", "--renderer", renderer, "--seeds", "1", "--batch", "4",
                 "--report", str(report), "--repro", str(repro))
    assert out.returncode == 1
    assert "FAIL LitFace:" in out.stdout and "of 4 cases differ" in out.stdout
    assert "pixels differ after shrinking; they check:" in out.stdout
    assert list(repro.glob("LitFace-0-*.x3d")), "a shrunk scene for the first difference"
    import json
    entry = json.loads(report.read_text())["LitFace"]
    assert entry["kind"] == "pixels" and entry["cases"] == 4 and entry["differing_cases"] >= 1
    assert entry["rules"]["diffuse"]["clause"] == "17.2.2.5"
    blind = oracle("selfcheck", "--renderer", renderer, "--seeds", "2", "--batch", "10")
    assert blind.returncode == 1 and "cannot fail" in blind.stdout
    broken = oracle("run", "--renderer", fake_renderer(tmp_path, "sys.exit(3)\n"), "--seeds", "1")
    assert broken.returncode == 1 and "FAIL LitFace seed 0: the renderer exited 3" in broken.stdout


def test_cli_gives_the_same_report_whatever_number_of_seeds_render_at_once(tmp_path: Path) -> None:
    renderer = fake_renderer(tmp_path, BLACK)
    reports = []
    for jobs in ("1", "3"):
        report = tmp_path / f"report-{jobs}.json"
        out = oracle("run", "--renderer", renderer, "--seeds", "3", "--batch", "2",
                     "--jobs", jobs, "--report", str(report))
        assert out.returncode == 1 and "of 6 cases differ" in out.stdout
        reports.append((out.stdout, report.read_text()))
    assert reports[0] == reports[1]
    # A seed whose renderer fails is named, in seed order, with the others still counted.
    flaky = fake_renderer(tmp_path, "if '-1-' in sys.argv[1]: sys.exit(3)\n" + BLACK)
    out = oracle("run", "--renderer", flaky, "--seeds", "3", "--batch", "2", "--jobs", "3")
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
