from __future__ import annotations

import os

import pytest

from tests._spec_test_detail import MODELS, Probe, instance
from tests.spec_models import framework as fw
from tests.spec_models import (
    interpolation,
    networking,
)


def test_a_solo_model_runs_each_case_in_its_own_scene(monkeypatch, tmp_path) -> None:
    class Alone(interpolation.ScalarInterpolator):
        solo = True

    runs: list[tuple[str, str, str]] = []

    def fake(runner, scene, scenario, workdir, stem, files=None):
        runs.append((stem, scene, scenario))
        return {"initial": {}, "ticks": []}

    monkeypatch.setattr(fw, "run_runner", fake)
    clock, models = fw.build_cases(Alone, 5, 3)
    cases = [(f"N{i}", m, m.sends) for i, m in enumerate(models)]
    assert len(fw.run_scenes("bin", clock, cases, Alone, tmp_path, "Alone-5")) == 3
    assert [stem for stem, _, _ in runs] == ["Alone-5-0", "Alone-5-1", "Alone-5-2"]
    for i, (_, scene, scenario) in enumerate(runs):
        assert scene.count('DEF="') == 1 and f'DEF="N{i}"' in scene
        assert all(f"N{i}." in line for line in scenario.splitlines() if "N" in line)
    runs.clear()
    fw.run_scenes("bin", clock, cases, interpolation.ScalarInterpolator, tmp_path, "S-5")
    assert [stem for stem, _, _ in runs] == ["S-5"]


# ------------------------------------------------- a runner without a backend


def oracle_args(**given):
    import argparse
    values = dict(cmd="run", runner="runner", renderer=None, models=None, requires=None,
                  seeds=2, first=0, batch=3, jobs=1, report=None, repro=None)
    return argparse.Namespace(**{**values, **given})


def test_a_model_the_runner_cannot_run_is_skipped_and_said_so(monkeypatch, capsys) -> None:
    from scripts import spec_oracle as oracle

    def no_backend(*_args, **_kwargs):
        raise fw.Skipped("the runner has no physics backend")

    monkeypatch.setattr(fw, "run_seed", no_backend)
    monkeypatch.setattr(fw, "selfcheck_seed", no_backend)
    models = {"IntegerTrigger": MODELS["IntegerTrigger"]}
    report: dict[str, dict] = {}
    assert oracle.run_behaviour(oracle_args(), models, report, None) == 0
    out = capsys.readouterr().out
    assert "skip IntegerTrigger: the runner has no physics backend" in out
    assert "0 models, 0 cases" in out and "(1 models skipped)" in out
    assert report["IntegerTrigger"]["skipped"] == "the runner has no physics backend"
    # Asked for by --requires, a model that cannot run fails the run.
    assert oracle.run_behaviour(oracle_args(requires="physics"), models, {}, None) == 1
    assert "FAIL IntegerTrigger: the runner has no physics backend" in capsys.readouterr().out


def test_requires_selects_the_models_that_need_a_backend(monkeypatch) -> None:
    from scripts import spec_oracle as oracle

    assert MODELS["TimeSensor"].requires == ()
    with pytest.raises(SystemExit, match="no selected model requires scriptEngine"):
        oracle.families(oracle_args(requires="scriptEngine"))
    monkeypatch.setattr(MODELS["TimeSensor"], "requires", ("scriptEngine",))
    behaviour, pixel, geometry = oracle.families(oracle_args(requires="scriptEngine"))
    assert list(behaviour) == ["TimeSensor"] and pixel == {} and geometry == {}
    behaviour, _, _ = oracle.families(oracle_args(requires="physics"))
    assert behaviour and all("physics" in cls.requires for cls in behaviour.values())
    behaviour, _, geometry = oracle.families(oracle_args())
    assert geometry, "without --requires the geometry models run with the runner"
    assert len(behaviour) == len(MODELS), "without --requires every model is selected"


def test_a_model_skips_a_runner_built_without_its_backend() -> None:
    class NeedsPhysics(Probe):
        requires = ("physics",)

    fw.check_backends(NeedsPhysics, {"physics": True})
    fw.check_backends(Probe, {})
    with pytest.raises(fw.Skipped, match="without physics"):
        fw.check_backends(NeedsPhysics, {"physics": False})
    with pytest.raises(fw.Skipped, match="without physics"):
        fw.check_backends(NeedsPhysics, {})


def test_a_model_s_files_are_written_beside_its_scene(tmp_path) -> None:
    # A newline in the path exercises the single-launch fallback on POSIX.
    if os.name == "posix":
        tmp_path = tmp_path / "single\nlaunch"
        tmp_path.mkdir()
    runner = tmp_path / "runner.sh"
    # A runner that reports the files it finds beside the scene as its initial values.
    runner.write_text('#!/bin/sh\nd=$(dirname "$1")\nprintf \'{"initial": {"files": "%s"}, '
                      '"ticks": []}\' "$(cd "$d" && ls | tr \'\\n\' \' \')"\n')
    runner.chmod(0o755)
    out = fw.run_runner(str(runner), "<X3D/>", "", tmp_path, "S-1", {"N0-child.x3d": "<X3D/>"})
    assert out["initial"]["files"].split() == ["N0-child.x3d", "S-1.scenario", "S-1.x3d"]
    assert (tmp_path / "S-1" / "N0-child.x3d").read_text() == "<X3D/>"


@pytest.fixture
def batch_runner(tmp_path):
    if os.name != "posix":
        pytest.skip("batch runner uses POSIX pipes")
    runner = tmp_path / "runner"
    runner.write_text('''#!/usr/bin/env python3
import json
import os
from pathlib import Path
import shlex
import sys
import time

assert sys.argv[1:] == ["--batch"]
for line in sys.stdin:
    scene, scenario = map(Path, shlex.split(line))
    mode = scenario.read_text()
    if mode == "error":
        reply = {"status": 7, "error": "invalid scenario"}
    elif mode == "crash":
        sys.exit("runner crashed")
    elif mode == "timeout":
        print('{"result":', end="", flush=True)
        time.sleep(60)
    else:
        reply = {"result": {"pid": os.getpid(), "scene": scene.read_text()}}
    print(json.dumps(reply), flush=True)
''')
    runner.chmod(0o755)

    def run(scenario: str = "", scene: str = "<X3D/>") -> dict:
        return fw.run_runner(str(runner), scene, scenario, tmp_path, 'space " and \\')

    yield run
    fw._worker_runner(str(runner)).close()


def test_batch_runner_reuses_process_after_a_case_error(batch_runner) -> None:
    first = batch_runner()
    with pytest.raises(fw.RunnerError, match="exited 7: invalid scenario"):
        batch_runner("error")
    scene = "<X3D>" + " " * 150_000 + "</X3D>"
    assert batch_runner(scene=scene) == {"pid": first["pid"], "scene": scene}


def test_batch_runner_restarts_after_a_crash(batch_runner) -> None:
    first = batch_runner()
    with pytest.raises(fw.RunnerError, match="exited 1: runner crashed"):
        batch_runner("crash")
    assert batch_runner()["pid"] != first["pid"]


def test_batch_runner_reaps_timed_out_process_before_next_case(batch_runner, monkeypatch) -> None:
    first = batch_runner()
    with monkeypatch.context() as patch:
        patch.setattr(fw, "_RUNNER_TIMEOUT", 0.1)
        with pytest.raises(fw.RunnerError, match="within 0.1 s and will restart"):
            batch_runner("timeout")
    with pytest.raises(ChildProcessError):
        os.waitpid(first["pid"], os.WNOHANG)
    assert batch_runner()["pid"] != first["pid"]


def test_files_must_be_plain_names_of_their_instance() -> None:
    class Leaky(fw.Model):
        def files(self, name):
            return {f"../{name}-x.x3d": ""}

    class Clashing(fw.Model):
        def files(self, name):
            return {"shared.x3d": ""}

    for cls in (Leaky, Clashing):
        with pytest.raises(ValueError):
            fw.case_files("N3", object.__new__(cls))
    m = instance(networking.InlineLoad)
    assert sorted(fw.case_files("N3", m)) == ["N3-a.x3d", "N3-b.x3d"]
