from __future__ import annotations

import random
import stat
import subprocess
import sys
from pathlib import Path

import pytest

from tests.spec_models import framework as fw
from tests.spec_models import pixels as px
from tests.spec_models.lighting import LitFace
from tests.spec_models.texture_formats import PngTextureFormats

REPO = Path(__file__).resolve().parent.parent
ORACLE = REPO / "scripts" / "spec_oracle.py"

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
