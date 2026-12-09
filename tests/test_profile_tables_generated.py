"""Drift guard for the generated profile-fit tables.

`x3d validate`'s profile tables (runtime/validate/*.gen.inc) combine UOM node levels
(with the COMPONENT_LEVELS overlay) and the annex profile tables in
docs/conformance/profiles.yaml. This test regenerates them to a temp dir and asserts
the committed copies match, while pinning key facts from the published tables.
"""

import json
import re
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
GEN = REPO_ROOT / "scripts" / "gen_profile_tables.py"
COMMITTED = REPO_ROOT / "runtime" / "validate"
FRAGMENTS = ["node_component_table.gen.inc", "profile_defs.gen.inc", "profile_full_4_0.gen.inc",
             "profile_full_nodes_4_0.gen.inc",
             "component_prerequisites_4_0.gen.inc"]


def _regenerate(out_dir: Path) -> None:
    result = subprocess.run(
        [sys.executable, str(GEN), str(out_dir)],
        cwd=str(REPO_ROOT), capture_output=True, text=True,
    )
    assert result.returncode == 0, f"generator failed:\n{result.stdout}\n{result.stderr}"


def test_generated_profile_tables_match_committed(tmp_path):
    _regenerate(tmp_path)
    for frag in FRAGMENTS:
        regen = (tmp_path / frag).read_text()
        committed = (COMMITTED / frag).read_text()
        assert regen == committed, (
            f"{frag} is stale vs the UOM — run `mise run gen` and commit "
            f"runtime/validate/{frag}"
        )


def test_interchange_includes_interpolation_and_environmental_effects(tmp_path):
    """Pin the specific spec facts whose omission was the original validate bug."""
    _regenerate(tmp_path)
    defs = (tmp_path / "profile_defs.gen.inc").read_text()
    interchange = next(l for l in defs.splitlines()
                       if l.startswith('{Profile::Interchange,'))
    # The X3D Interchange profile supports keyframe animation + environmental effects.
    assert '"Interpolation"' in interchange, "Interchange must include Interpolation"
    assert '"EnvironmentalEffects"' in interchange, \
        "Interchange must include EnvironmentalEffects (Background)"


def test_primary_profile_tables_use_published_component_levels(tmp_path):
    _regenerate(tmp_path)
    defs = (tmp_path / "profile_defs.gen.inc").read_text()
    rows = {
        name: next(line for line in defs.splitlines()
                   if line.startswith(f"{{Profile::{name},"))
        for name in ("Interchange", "Interactive", "Immersive")
    }
    assert '"Networking", 1' in rows["Interchange"]
    assert '"Texturing", 2' in rows["Interchange"]
    assert '"MultiTexture"' in rows["Interchange"]
    assert '"EnvironmentalSensor", 1' in rows["Interactive"]
    assert '"Navigation", 1' in rows["Interactive"]
    assert '"EnvironmentalEffects", 1' in rows["Interactive"]
    assert '"Lighting", 2' in rows["Immersive"]
    assert '"EnvironmentalEffects", 2' in rows["Immersive"]
    assert '"CubeMapTexturing"' not in rows["Immersive"]


def _rows(tmp_path):
    _regenerate(tmp_path)
    defs = (tmp_path / "profile_defs.gen.inc").read_text()
    return {line.split(",")[0][len("{Profile::"):]: line
            for line in defs.splitlines() if line.startswith("{Profile::")}


def test_full_profile_is_annex_f_table_2(tmp_path):
    full = _rows(tmp_path)["Full"]
    # Table F.2 rows the UOM maximum got wrong, and the 4.1 additions.
    for pair in ('"Shape", 4', '"HAnim", 3', '"Lighting", 3', '"ParticleSystems", 3',
                 '"Sound", 3', '"Time", 2', '"VolumeRendering", 4', '"Text", 2',
                 '"GaussianSplats", 1'):
        assert pair in full, pair


def test_secondary_profiles_use_annex_tables(tmp_path):
    rows = _rows(tmp_path)
    assert '{{"Core", 1}}' in rows["Core"]
    assert '"Rendering", 4' in rows["CADInterchange"]
    assert '"Navigation", 3' in rows["CADInterchange"]
    assert '"PointProperties"' in rows["CADInterchange"]
    assert '"VolumeRendering", 4' in rows["MedicalInterchange"]
    assert '"StringSensor"' in rows["Interactive"]
    assert '"MovieTexture"' in rows["Immersive"]


def test_node_levels_follow_the_support_tables(tmp_path):
    _regenerate(tmp_path)
    table = (tmp_path / "node_component_table.gen.inc").read_text()
    for row in ('{"AcousticProperties", {"Shape", 4}}', '{"EnvironmentLight", {"Lighting", 3}}',
                '{"MovieTexture", {"Texturing", 4}}', '{"ParticleSystem", {"ParticleSystems", 1}}',
                '{"TwoSidedMaterial", {"Shape", 3}}'):
        assert row in table, row


def test_profile_tables_match_published_levels(tmp_path):
    rows = _rows(tmp_path)
    source = REPO_ROOT / "docs/conformance/requirements-sources.json"
    profiles = json.loads(source.read_text())["profiles"]
    assert rows.keys() == profiles.keys()
    for name, row in rows.items():
        levels = {key: int(level) for key, level in re.findall(r'\{"(\w+)", (\d+)\}', row)}
        expected = profiles[name]
        if name == "Full":
            # The shared runtime table adds the two 4.1 extensions.
            expected = expected | {"Text": 2, "GaussianSplats": 1}
        assert levels == expected, name
    assert rows["MPEG4Interactive"].endswith('{"ElevationGrid"}},')
    full40 = (tmp_path / "profile_full_4_0.gen.inc").read_text()
    assert {key: int(level) for key, level in re.findall(r'\{"(\w+)", (\d+)\}', full40)} == profiles["Full"]
