"""The cache store keeps one entry of each kind, and only main writes to it."""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import ci_prune_caches as prune  # noqa: E402

WORKFLOW = (ROOT / ".github/workflows/ci.yml").read_text()


def test_only_the_newest_entry_of_a_kind_stays():
    a, b = "a" * 40, "b" * 40
    keys = [f"ccache-san-{b}", f"ccache-examples-{b}", f"ccache-san-{a}", "fuzz-corpus-20", "fuzz-corpus-19",
            "emsdk-7.0.4", "emsdk-7.0.3", f"ccache-xplat-macOS-{a}"]
    old = prune.superseded([{"key": key} for key in keys])
    assert [cache["key"] for cache in old] == [f"ccache-san-{a}", "fuzz-corpus-19"]


def test_every_saved_cache_is_from_main_and_prunable():
    assert "uses: actions/cache@" not in WORKFLOW, "actions/cache saves on every ref; use restore and save"
    steps = re.findall(r"      - name: [^\n]*\n(?:        [^\n]*\n)+", WORKFLOW)
    saves = [step for step in steps if "actions/cache/save@" in step]
    assert saves
    for step in saves:
        assert "github.ref == 'refs/heads/main'" in step, step
        key = re.search(r"key: (.*)", step)[1]
        filled = key.replace("${{ github.sha }}", "a" * 40).replace("${{ github.run_id }}", "1")
        # Keyed by content rather than by commit: saved once, never superseded.
        assert prune.KEY.fullmatch(filled) or key.startswith(("emsdk-", "x3d-corpus-", "cargo-wgpu-", "cargo-browser-")), key


def test_the_prune_job_waits_for_every_job_that_saves():
    jobs = dict(re.findall(r"\n  ([a-z-]+):\n    name: (.*?)(?=\n  [a-z-]+:\n    name: |\Z)", WORKFLOW, re.S))
    needs = set(re.findall(r"      - ([a-z-]+)\n", jobs["prune-caches"].split("    if:")[0]))
    assert {name for name, body in jobs.items() if "actions/cache/save@" in body} <= needs
