"""The runner format version, checked with a runner that knows format 1 and no more."""

from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path

import pytest

from scripts import runner_format
from scripts import scene_suite as suite
from tests.spec_models import framework as fw

REPO = Path(__file__).resolve().parent.parent

# A minimal runner: BooleanFilter only. It refuses every
# scenario line and every node it does not know, and DECLARED is what it says
# of its format.
RUNNER = '''#!/usr/bin/env python3
import json, re, shlex, sys

DECLARED = {}

def run(scene, scenario):
    nodes = dict(re.findall(r'<(\\w+) DEF="(N\\d+)"', open(scene).read()))
    if set(nodes) != {"BooleanFilter"}:
        raise ValueError("unknown node")
    fps, ticks, watched, sends = 30.0, 61, set(), []
    for line in open(scenario):
        verb, *words = line.split()
        if verb == "fps": fps = float(words[0])
        elif verb == "ticks": ticks = int(words[0])
        elif verb == "t0": float(words[0])
        elif verb == "watch": watched.add(words[0])
        elif verb == "at" and words[1] == "send": sends.append((float(words[0]), *words[2:]))
        else: raise ValueError(f"unknown line: {line.strip()}")
    trace = []
    for k in range(ticks):
        events = []
        while sends and sends[0][0] <= k / fps + 1e-9:
            _, target, value = sends.pop(0)
            name = target.split(".")[0]
            flip = "false" if value == "true" else "true"
            out = [("inputTrue" if value == "true" else "inputFalse", value), ("inputNegate", flip)]
            events += [[f"{name}.{f}", v] for f, v in out if f"{name}.{f}" in watched]
        trace.append({"tick": k, "t": k / fps, "events": events, "changes": []})
    return {"initial": {}, "ticks": trace}

for line in sys.stdin:
    try:
        reply = {"result": {**DECLARED, **run(*shlex.split(line))}}
    except ValueError as e:
        reply = {**DECLARED, "status": 1, "error": str(e)}
    print(json.dumps(reply), flush=True)
'''

posix = pytest.mark.skipif(os.name != "posix", reason="the batch protocol runs on POSIX pipes")


@pytest.fixture
def runner(tmp_path):
    def write(declared: dict) -> str:
        path = tmp_path / f"runner{len(list(tmp_path.glob('runner*')))}"
        path.write_text(RUNNER.replace("DECLARED = {}", f"DECLARED = {declared!r}"))
        path.chmod(0o755)
        return str(path)
    return write


def oracle(runner: str, *options: str) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(REPO / "scripts/spec_oracle.py"), "run", "--runner", runner,
                           "--seeds", "3", "--batch", "4", *options], capture_output=True, text=True)


def test_a_reply_without_a_format_is_in_format_1(monkeypatch) -> None:
    runner_format.check({"format": runner_format.FORMAT})
    runner_format.check({})
    monkeypatch.setattr(runner_format, "FORMAT", 2)
    runner_format.check({"format": 2})
    for old in ({}, {"format": 1}):
        with pytest.raises(SystemExit, match="speaks runner format 1 and these scripts speak 2"):
            runner_format.check(old)


@pytest.mark.parametrize("declared", ["1", 1.0, True, None, 0, runner_format.FORMAT + 1])
def test_any_other_declared_format_is_refused(declared) -> None:
    with pytest.raises(SystemExit, match="the runner speaks runner format"):
        runner_format.check({"format": declared})


@posix
@pytest.mark.parametrize("declared", [{}, {"format": 1}])
def test_a_format_1_runner_still_runs(runner, declared) -> None:
    done = oracle(runner(declared), "--models", "BooleanFilter")
    assert done.returncode == 0, done.stdout + done.stderr
    assert re.search(r"ok +BooleanFilter: [1-9]\d* predictions checked", done.stdout)
    assert "0 of 12 cases differ" in done.stdout


@posix
@pytest.mark.parametrize("jobs", ["1", "2"])
@pytest.mark.parametrize("model", ["BooleanFilter", "TimeTrigger"])
def test_the_oracle_stops_once_at_another_format(runner, model, jobs) -> None:
    # TimeTrigger is a node the runner refuses: an error reply declares the format too.
    done = oracle(runner({"format": 2}), "--models", model, "--jobs", jobs)
    assert done.returncode == 1
    assert done.stdout == ""
    assert done.stderr.startswith("error: the runner speaks runner format 2") and done.stderr.count("\n") == 1


@posix
def test_the_scene_suite_stops_at_another_format(runner, tmp_path) -> None:
    scene, scenario = tmp_path / "a.x3d", tmp_path / "a.scenario"
    scene.write_text('<BooleanFilter DEF="N0"/>')
    scenario.write_text("ticks 1\n")
    with suite.BatchRunner(runner({"format": 2})) as batch:
        with pytest.raises(SystemExit, match="speaks runner format 2"):
            batch.request(scene, str(scenario))
    with suite.BatchRunner(runner({})) as batch:
        assert len(batch.request(scene, str(scenario))["ticks"]) == 1


@posix
def test_a_runner_started_for_one_scene_declares_its_format_too(tmp_path) -> None:
    # A newline in the path selects the single launch.
    folder = tmp_path / "single\nlaunch"
    folder.mkdir()
    path = folder / "runner.sh"
    path.write_text('#!/bin/sh\necho \'{"format": 2, "initial": {}, "ticks": []}\'\n')
    path.chmod(0o755)
    with pytest.raises(SystemExit, match="speaks runner format 2"):
        fw.run_runner(str(path), "<X3D/>", "", folder, "S")
