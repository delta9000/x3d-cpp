"""A skipped scheduled run must not hide the failure of the run it relies on."""

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
import ci_scheduled_skip as skip

FULL = {"C++ build + ctest (gcc, PR gate)": "success"}
NIGHTLY = {**FULL, "C++ baseline matrix (clang-14)": "success"}
SKIPPED = {"C++ build + ctest (gcc, PR gate)": "skipped", "C++ baseline matrix (${{ matrix.name }})": "skipped"}


def run_main(monkeypatch, capsys, runs, nightly=False, event="schedule"):
    """`runs` is (conclusion, jobs), newest first."""
    def gh(path):
        if "/workflows/" in path:
            assert "head_sha=abc" in path
            return {"workflow_runs": [{"id": i, "conclusion": c, "html_url": f"run/{i}"}
                                      for i, (c, _) in enumerate(runs)]}
        jobs = runs[int(path.split("/runs/")[1].split("/")[0])][1]
        return {"jobs": [{"name": n, "conclusion": c} for n, c in jobs.items()]}

    monkeypatch.setattr(skip, "gh", gh)
    for name, value in {"GITHUB_REPOSITORY": "o/r", "GITHUB_SHA": "abc", "GITHUB_EVENT_NAME": event,
                        "NIGHTLY": str(nightly).lower()}.items():
        monkeypatch.setenv(name, value)
    code = skip.main()
    return code, capsys.readouterr().out.strip()


@pytest.mark.parametrize("runs, nightly, expected", [
    ([], False, (0, "skip=false")),
    ([("success", FULL)], False, (0, "skip=true")),
    ([("success", SKIPPED), ("success", FULL)], False, (0, "skip=true")),
    # Green or red, a skipping run is not evidence.
    ([("success", SKIPPED), ("failure", FULL)], False, (1, "skip=true")),
    ([("failure", SKIPPED), ("success", FULL)], False, (0, "skip=true")),
    ([("failure", SKIPPED)], False, (0, "skip=false")),
    ([("cancelled", FULL)], False, (0, "skip=false")),
    # The nightly run needs a run with the compiler matrix.
    ([("success", FULL)], True, (0, "skip=false")),
    ([("failure", FULL), ("success", NIGHTLY)], True, (0, "skip=true")),
    ([("failure", NIGHTLY)], True, (1, "skip=true")),
])
def test_scheduled_runs(monkeypatch, capsys, runs, nightly, expected):
    assert run_main(monkeypatch, capsys, runs, nightly) == expected


def test_other_events_never_skip(monkeypatch, capsys):
    assert run_main(monkeypatch, capsys, [("success", FULL)], event="workflow_dispatch") == (0, "skip=false")


def test_job_names_match_the_workflow():
    text = (Path(__file__).resolve().parent.parent / ".github/workflows/ci.yml").read_text()
    for job in (skip.ANY_JOB, skip.NIGHTLY_JOB):
        assert f"name: {job}" in text
