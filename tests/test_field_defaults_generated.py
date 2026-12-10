"""Drift guard for the field-default oracle table.

`runtime/codecs/tests/field_defaults_4_1.gen.inc` lists every readable,
non-node field default from the errata-corrected X3D 4.1 manifest; the codec
test compares default-constructed nodes against it. Regenerate to a temp dir
and require the committed copy to match.
"""

import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
GEN = REPO_ROOT / "scripts" / "gen_field_defaults.py"
COMMITTED = REPO_ROOT / "runtime" / "codecs" / "tests" / "field_defaults_4_1.gen.inc"


def test_field_default_table_matches_committed(tmp_path):
    result = subprocess.run([sys.executable, str(GEN), str(tmp_path)], cwd=str(REPO_ROOT),
                            capture_output=True, text=True)
    assert result.returncode == 0, f"generator failed:\n{result.stdout}\n{result.stderr}"
    assert (tmp_path / COMMITTED.name).read_text() == COMMITTED.read_text(), (
        "field_defaults_4_1.gen.inc is stale vs the manifest — run `mise run gen` and commit it")
