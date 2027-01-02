#!/usr/bin/env python3
"""Scene suite: run tests/scenes/ through x3d_scene_run and check each scene's
spec-derived assertions and its recorded baseline.

  scene_suite.py lint                      static checks; needs no build
  scene_suite.py check --runner BIN        assertions + recorded baselines
  scene_suite.py check --runner BIN --record   rewrite the recorded baselines
  scene_suite.py mutate --runner BIN       do the assertions notice a broken scene?
  scene_suite.py coverage                  nodes with and without a scene

Format and rules: docs/wiki/reference/scene-suite.md.
"""

from __future__ import annotations

import argparse
import functools
import json
import math
import os
import re
import selectors
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import xml.etree.ElementTree as ET
from collections.abc import Iterator
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack, contextmanager, nullcontext, suppress
from dataclasses import dataclass, field
from pathlib import Path

import yaml

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
from scripts import runner_format  # noqa: E402
from scripts.findings_register import load_findings  # noqa: E402

SCENES = REPO / "tests" / "scenes"

TOP_KEYS = {"title", "component", "spec", "covers", "run", "inputs", "expect", "requires"}
RUN_KEYS = {"fps", "duration", "t0", "audio", "audioVoices"}
SUBJECTS = ("field", "event", "order", "feed")
COMPARATORS = ("equals", "min", "max", "length", "keys", "count", "changes")
EXPECT_KEYS = set(SUBJECTS) | set(COMPARATORS) | {
    "at", "during", "tol", "as", "why", "finding"}
INPUT_VERBS = ("viewer", "pointer", "button", "key", "send")
REQUIRES = {"script", "physics"}
EPS = 1e-6


class SceneError(Exception):
    """The scene or its expectation file is malformed."""


# ---------------------------------------------------------------- loading


@dataclass
class Case:
    scene: Path
    spec_path: Path
    doc: dict
    defs: dict[str, str] = field(default_factory=dict)  # DEF -> node type
    types: set[str] = field(default_factory=set)        # node types in the scene

    @property
    def name(self) -> str:
        return str(self.scene.relative_to(SCENES).with_suffix(""))

    @property
    def fps(self) -> float:
        return float(self.doc["run"]["fps"])

    @property
    def ticks(self) -> int:
        return round(float(self.doc["run"]["duration"]) * self.fps) + 1

    @property
    def recorded(self) -> Path:
        return self.scene.with_suffix(".recorded.json")


def discover(paths: list[str]) -> list[Path]:
    roots = [Path(p).resolve() for p in paths] or [SCENES]
    scenes: list[Path] = []
    for root in roots:
        if root.is_dir():
            # Hidden scene variants are scratch files.
            scenes += sorted(p for p in root.rglob("*.x3d") if not p.name.startswith("."))
        elif root.suffix == ".x3d":
            scenes.append(root)
        else:
            raise SceneError(f"{root}: not a directory or .x3d scene")
    return scenes


def load(scene: Path) -> Case:
    spec_path = scene.with_suffix(".yaml")
    if not spec_path.exists():
        raise SceneError("no expectation file (.yaml) beside the scene")
    doc = yaml.safe_load(spec_path.read_text())
    if not isinstance(doc, dict):
        raise SceneError("expectation file is not a mapping")
    case = Case(scene, spec_path, doc)
    try:
        root = ET.parse(scene).getroot()
    except ET.ParseError as e:
        raise SceneError(f"scene is not well-formed XML: {e}") from e
    for el in root.iter():
        case.types.add(el.tag)
        if "DEF" in el.attrib:
            if el.attrib["DEF"] in case.defs:
                raise SceneError(f"DEF '{el.attrib['DEF']}' is declared twice")
            case.defs[el.attrib["DEF"]] = el.tag
    return case


def tick_of(case: Case, t: float, what: str) -> int:
    k = t * case.fps
    if abs(k - round(k)) > 1e-6:
        raise SceneError(f"{what}: time {t} is not on a tick at {case.fps:g} fps")
    k = round(k)
    if not 0 <= k < case.ticks:
        raise SceneError(f"{what}: time {t} is outside the run")
    return k


def node_of(case: Case, ref: str, what: str) -> None:
    if not isinstance(ref, str) or ref.count(".") != 1:
        raise SceneError(f"{what}: '{ref}' is not Node.field")
    node = ref.split(".")[0]
    if node not in case.defs:
        raise SceneError(f"{what}: '{node}' is not a DEF in the scene")


@functools.cache
def known_nodes() -> dict[str, str]:
    """Node name -> component, from the generated bindings."""
    sys.path.insert(0, str(REPO / "scripts"))
    try:
        import conformance_view
    finally:
        sys.path.pop(0)
    return conformance_view.node_components(REPO)


def open_findings() -> set[str]:
    return {f["id"] for f in load_findings()
            if f.get("status") in ("open", "deferred")}


CLAUSES = REPO / "tests" / "scenes" / "spec-clauses.json"
CLAUSES_41 = REPO / "tests" / "scenes" / "spec-clauses-4.1.json"
CITATION = re.compile(r"(19777-\d\s+|4\.1\s+draft\s+)?§\s*(\d+(?:\.\d+)+)")


@functools.cache
def known_clauses(draft: bool = False) -> frozenset[str]:
    return frozenset(json.loads((CLAUSES_41 if draft else CLAUSES).read_text()))


def check_citations(text: str, what: str) -> None:
    """Every ISO/IEC 19775-1 clause number cited in `text` is a real heading:
    of version 4.0, or of the 4.1 draft when written `4.1 draft §n`."""
    for other, number in CITATION.findall(text):
        if other.startswith("19777"):
            continue
        draft = bool(other)
        if number not in known_clauses(draft):
            edition = "the ISO/IEC 19775-1 4.1 draft" if draft else "ISO/IEC 19775-1"
            raise SceneError(f"{what}: §{number} is not a clause of {edition}")


def lint(case: Case, nodes: dict[str, str], findings: set[str]) -> None:
    """Raise SceneError on the first rule the case breaks."""
    doc = case.doc
    unknown = set(doc) - TOP_KEYS
    if unknown:
        raise SceneError(f"unknown keys: {sorted(unknown)}")
    for key in ("title", "component", "spec", "covers", "run", "expect"):
        if key not in doc:
            raise SceneError(f"missing '{key}'")
    if doc["component"] != case.scene.parent.name:
        raise SceneError(f"component '{doc['component']}' is not the directory name")
    if doc["component"] not in set(nodes.values()):
        raise SceneError(f"'{doc['component']}' is not an X3D component")
    if not isinstance(doc["spec"], list) or not doc["spec"]:
        raise SceneError("'spec' must list at least one clause")
    for clause in doc["spec"]:
        if not isinstance(clause, str) or "§" not in clause:
            raise SceneError(f"spec entry '{clause}' names no § clause")
        check_citations(clause, "spec")
    if not isinstance(doc["covers"], list) or not doc["covers"]:
        raise SceneError("'covers' must list at least one node")
    for node in doc["covers"]:
        if node not in nodes:
            raise SceneError(f"covers: '{node}' is not a concrete X3D node")
        if node not in case.types:
            raise SceneError(f"covers: the scene has no <{node}>")
    for need in doc.get("requires", []):
        if need not in REQUIRES:
            raise SceneError(f"requires: unknown backend '{need}'")

    run = doc["run"]
    if not isinstance(run, dict) or set(run) - RUN_KEYS or not {"fps", "duration"} <= set(run):
        raise SceneError("'run' needs fps and duration (optional t0, audio and audioVoices)")
    if "audio" in run and not isinstance(run["audio"], bool):
        raise SceneError("run.audio must be a boolean")
    if "audioVoices" in run and (not run.get("audio") or type(run["audioVoices"]) is not int
                                or run["audioVoices"] < 0):
        raise SceneError("run.audioVoices needs audio enabled and a nonnegative integer")
    if not 0 < run["fps"] <= 240 or not 0 <= run["duration"] <= 30:
        raise SceneError("run: fps must be in (0, 240] and duration in [0, 30]")
    if case.ticks > 1200:
        raise SceneError("run: more than 1200 ticks")

    for i, inp in enumerate(doc.get("inputs") or []):
        what = f"inputs[{i}]"
        if not isinstance(inp, dict) or "at" not in inp:
            raise SceneError(f"{what}: needs 'at'")
        tick_of(case, inp["at"], what)
        verbs = [v for v in INPUT_VERBS if v in inp]
        if len(verbs) != 1:
            raise SceneError(f"{what}: needs exactly one of {INPUT_VERBS}")
        if verbs[0] == "send":
            node_of(case, inp["send"], what)
            if "value" not in inp:
                raise SceneError(f"{what}: send needs 'value'")
        scenario_lines(case, [inp])  # shape check

    covered = set()
    if not isinstance(doc["expect"], list) or not doc["expect"]:
        raise SceneError("'expect' must hold at least one assertion")
    for i, exp in enumerate(doc["expect"]):
        what = f"expect[{i}]"
        if not isinstance(exp, dict):
            raise SceneError(f"{what}: not a mapping")
        if set(exp) - EXPECT_KEYS:
            raise SceneError(f"{what}: unknown keys {sorted(set(exp) - EXPECT_KEYS)}")
        subjects = [s for s in SUBJECTS if s in exp]
        if len(subjects) != 1:
            raise SceneError(f"{what}: needs exactly one of {SUBJECTS}")
        subject = subjects[0]
        if "§" not in str(exp.get("why", "")):
            raise SceneError(f"{what}: 'why' must cite the § clause the value follows from")
        check_citations(exp["why"], what)
        if "at" in exp and "during" in exp:
            raise SceneError(f"{what}: 'at' and 'during' are exclusive")
        if "at" in exp:
            tick_of(case, exp["at"], what)
        if "during" in exp:
            lo, hi = exp["during"]
            if tick_of(case, lo, what) > tick_of(case, hi, what):
                raise SceneError(f"{what}: 'during' is reversed")
        comparators = [c for c in COMPARATORS if c in exp]
        if bool(comparators) == (subject == "order"):
            raise SceneError(f"{what}: order takes no comparator; the rest need one of "
                             f"{COMPARATORS}")
        if exp.get("as", "value") not in ("value", "rotation"):
            raise SceneError(f"{what}: 'as' must be value or rotation")
        if "finding" in exp and exp["finding"] not in findings:
            raise SceneError(f"{what}: finding '{exp['finding']}' is not open in the findings register")
        if subject in ("field", "event"):
            node_of(case, exp[subject], what)
            covered.add(case.defs[exp[subject].split(".")[0]])
            if "count" in exp and subject != "event":
                raise SceneError(f"{what}: 'count' counts events; use 'changes' for a field")
            if "changes" in exp and subject != "field":
                raise SceneError(f"{what}: 'changes' applies to a field")
            if subject == "field" and "changes" not in exp and not (
                    "at" in exp or "during" in exp):
                raise SceneError(f"{what}: a field value needs 'at' or 'during'")
        elif subject == "order":
            if "at" not in exp or not isinstance(exp["order"], list):
                raise SceneError(f"{what}: order needs 'at' and a list of Node.field")
            for ref in exp["order"]:
                node_of(case, ref, what)
                covered.add(case.defs[ref.split(".")[0]])
        else:
            if "at" not in exp:
                raise SceneError(f"{what}: a feed assertion needs 'at'")
            covered.add("feed")
    for node in doc["covers"]:
        if node not in covered and "feed" not in covered:
            raise SceneError(
                f"covers: no assertion reads a DEF'd {node} or the render feed")


# ---------------------------------------------------------------- running


@contextmanager
def scratch_scene_dirs(cases: list[Case]) -> Iterator[dict[Path, Path]]:
    """Stage fixture directories so rewritten scenes can resolve relative URLs."""
    parents = dict.fromkeys(case.scene.parent for case in cases)
    with tempfile.TemporaryDirectory(prefix="x3d-scenes-") as directory:
        scratch = {}
        for index, parent in enumerate(parents):
            staged = Path(directory) / str(index) / parent.name
            shutil.copytree(parent, staged, symlinks=True)
            # The copy may inherit a read-only mode from its source directory.
            staged.chmod(0o700)
            scratch[parent] = staged
        yield scratch


@contextmanager
def scratch_scene_path(directory: Path, stem: str, suffix: str = ".x3d") -> Iterator[Path]:
    with tempfile.NamedTemporaryFile(dir=directory, prefix=f".{stem}.", suffix=suffix,
                                     delete=False) as f:
        path = Path(f.name)
    try:
        yield path
    finally:
        path.unlink(missing_ok=True)


def scenario_lines(case: Case, inputs: list[dict]) -> list[str]:
    def nums(value, count, what):
        if not isinstance(value, list) or len(value) != count:
            raise SceneError(f"{what} needs {count} numbers")
        return " ".join(f"{float(v):g}" for v in value)

    def state(value):
        if value in ("down", True):
            return "down"
        if value in ("up", False):
            return "up"
        raise SceneError(f"expected down or up, got {value!r}")

    lines = []
    for inp in inputs:
        at = f"at {float(inp['at']):.9g}"
        if "viewer" in inp:
            v = inp["viewer"]
            pos = nums(v.get("position", [0, 0, 0]), 3, "viewer.position")
            ori = nums(v.get("orientation", [0, 0, 1, 0]), 4, "viewer.orientation")
            lines.append(f"{at} viewer {pos} {ori}")
        elif "pointer" in inp:
            p = inp["pointer"]
            if p == "away":
                lines.append(f"{at} pointer-away")
            else:
                lines.append(f"{at} pointer {nums(p['origin'], 3, 'pointer.origin')} "
                             f"{nums(p['direction'], 3, 'pointer.direction')}")
        elif "button" in inp:
            lines.append(f"{at} button {state(inp['button'])}")
        elif "key" in inp:
            k = inp["key"]
            if k in ("enter", "delete"):
                lines.append(f"{at} key-{k}")
            elif "char" in k:
                char = "SPACE" if k["char"] == " " else str(k["char"])
                if len(char) != 1 and char != "SPACE":
                    raise SceneError("key.char must be one character")
                lines.append(f"{at} key-char {char} {state(k['state'])}")
            elif "action" in k:
                lines.append(f"{at} key-action {int(k['action'])} {state(k['state'])}")
            elif "modifier" in k:
                lines.append(f"{at} key-modifier {int(k['modifier'])} {state(k['state'])}")
            else:
                raise SceneError("key needs char, action, modifier, enter or delete")
        elif "send" in inp:
            value = inp["value"]
            if isinstance(value, bool):
                value = "true" if value else "false"
            elif value is None:
                value = "NULL"            # YAML null: no node
            lines.append(f"{at} send {inp['send']} {value}")
    return lines


def watched(case: Case) -> list[str]:
    out = []
    for exp in case.doc["expect"]:
        if "field" in exp and exp["field"] not in out:
            out.append(exp["field"])
    return out


class BatchRunner:
    """Send requests to one runner, with at most one request in flight."""

    def __init__(self, path: str):
        self.path = path
        self.resources = ExitStack()
        self.process = None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self) -> None:
        if self.process is None:
            return
        try:
            with suppress(BrokenPipeError):
                self.process.stdin.close()
            try:
                self.process.wait(timeout=1)
            except subprocess.TimeoutExpired:
                self.process.kill()
        finally:
            self.resources.close()
            self.process = None

    def request(self, scene: Path, scenario: str) -> dict:
        def quote(path):
            escaped = os.fsencode(path).replace(b"\\", b"\\\\").replace(b'"', b'\\"')
            return b'"' + escaped + b'"'

        if self.process is None:
            self.stderr = self.resources.enter_context(tempfile.TemporaryFile())
            try:
                self.process = self.resources.enter_context(subprocess.Popen(
                    [self.path, "--batch"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                    stderr=self.stderr))
            except OSError:
                self.resources.close()
                raise
        proc = self.process
        # The child shares this file's offset. Read diagnostics without moving it.
        error_start = self.stderr.tell()
        timeout = 120
        deadline = time.monotonic() + timeout
        response = bytearray()
        try:
            proc.stdin.write(quote(scene) + b" " + quote(scenario) + b"\n")
            proc.stdin.flush()
            with selectors.DefaultSelector() as ready:
                ready.register(proc.stdout, selectors.EVENT_READ)
                while not response.endswith(b"\n"):
                    remaining = deadline - time.monotonic()
                    if remaining <= 0 or not ready.select(remaining):
                        raise subprocess.TimeoutExpired(proc.args, timeout)
                    chunk = os.read(proc.stdout.fileno(), 65536)
                    if not chunk:
                        raise BrokenPipeError
                    response.extend(chunk)
        except BrokenPipeError:
            status = proc.wait(timeout=timeout)
            detail = os.pread(self.stderr.fileno(), self.stderr.tell() - error_start,
                              error_start).decode(errors="replace").strip()
            self.close()
            raise SceneError(f"runner exit {status}: {detail or 'missing batch result'}") from None
        except subprocess.TimeoutExpired:
            proc.kill()
            self.close()
            raise
        reply = json.loads(response)
        runner_format.check(reply.get("result", reply))
        if "status" in reply:
            raise SceneError(f"runner exit {reply['status']}: {reply['error'].strip()}")
        return reply["result"]


def run(case: Case, runner: str | BatchRunner, *, watch: list[str] | None, scene: Path | None = None,
        inputs: bool = True, frozen: bool = False) -> dict:
    lines = [f"fps {case.fps:g}", f"ticks {case.ticks}",
             f"t0 {float(case.doc['run'].get('t0', 0)):.9g}"]
    if frozen:
        lines.append("frozen")
    if case.doc["run"].get("audio", False):
        voices = case.doc["run"].get("audioVoices")
        lines.append("audio" if voices is None else f"audio {voices}")
    lines += [f"watch {w}" for w in (watch or [])]
    if inputs:
        lines += scenario_lines(case, case.doc.get("inputs") or [])
    for exp in case.doc["expect"]:
        if "feed" in exp:
            lines.append(f"at {float(exp['at']):.9g} feed")
    with tempfile.NamedTemporaryFile("w", suffix=".scenario", delete=False) as f:
        f.write("\n".join(lines) + "\n")
    try:
        path = scene or case.scene
        if isinstance(runner, BatchRunner):
            # Windows selectors cannot wait on subprocess pipes.
            if os.name == "posix" and "\n" not in str(path) and "\n" not in f.name:
                return runner.request(path, f.name)
            runner = runner.path
        proc = subprocess.run([runner, str(path), f.name],
                              capture_output=True, text=True, timeout=120)
    finally:
        Path(f.name).unlink()
    if proc.returncode != 0:
        raise SceneError(f"runner exit {proc.returncode}: {proc.stderr.strip()}")
    result = json.loads(proc.stdout)
    runner_format.check(result)
    return result


# ---------------------------------------------------------------- comparing


def tokens(value) -> list:
    """An X3D value, YAML scalar or list as a flat list of floats and strings."""
    if value is None:
        return ["NULL"]           # YAML null is an empty SFNode
    if isinstance(value, bool):
        return ["true" if value else "false"]
    if isinstance(value, (int, float)):
        return [float(value)]
    if isinstance(value, (list, tuple)):
        return [t for v in value for t in tokens(v)]
    out = []
    for tok in re.findall(r'"(?:[^"\\]|\\.)*"|[^\s,]+', str(value)):
        if len(tok) >= 2 and tok[0] == tok[-1] == '"':
            out.append(tok[1:-1].replace('\\"', '"'))  # a quoted string is its content
            continue
        try:
            out.append(float(int(tok, 16)) if tok.lower().startswith("0x") else float(tok))
        except ValueError:
            out.append(tok.lower() if tok.lower() in ("true", "false") else tok)
    return out


def close(a, b, tol: float) -> bool:
    if isinstance(a, float) and isinstance(b, float):
        return abs(a - b) <= tol * max(1.0, abs(a), abs(b))
    return a == b


def rotation_matrix(r):
    x, y, z, angle = r
    n = math.sqrt(x * x + y * y + z * z)
    if n == 0:
        return [1, 0, 0, 0, 1, 0, 0, 0, 1]
    x, y, z = x / n, y / n, z / n
    c, s = math.cos(angle), math.sin(angle)
    t = 1 - c
    return [t * x * x + c, t * x * y - s * z, t * x * z + s * y,
            t * x * y + s * z, t * y * y + c, t * y * z - s * x,
            t * x * z - s * y, t * y * z + s * x, t * z * z + c]


def same(actual, expected, tol: float, kind: str = "value") -> bool:
    a, e = tokens(actual), tokens(expected)
    if e == ["NULL"] and a == []:
        return True               # an empty MFNode, written NULL or null
    if (isinstance(expected, list) and expected and all(isinstance(v, str) for v in expected)
            and isinstance(actual, str) and '"' in actual):
        return a == expected      # an MFString against a YAML list of whole strings
    if kind == "rotation":
        if len(a) != 4 or len(e) != 4 or not all(isinstance(v, float) for v in a + e):
            return False
        return all(abs(p - q) <= max(tol, 1e-5)
                   for p, q in zip(rotation_matrix(a), rotation_matrix(e)))
    return len(a) == len(e) and all(close(p, q, tol) for p, q in zip(a, e))


def compare(actual, exp: dict) -> str | None:
    """None when `actual` satisfies the assertion's comparators, else why not."""
    tol = float(exp.get("tol", 1e-5))
    if "equals" in exp and not same(actual, exp["equals"], tol, exp.get("as", "value")):
        return f"is {actual!r}, expected {exp['equals']!r}"
    if "keys" in exp:
        have = sorted(actual) if isinstance(actual, dict) else None
        if have != sorted(exp["keys"]):
            return f"has keys {have}, expected {sorted(exp['keys'])}"
    if "length" in exp and len(tokens(actual)) != exp["length"]:
        return f"has {len(tokens(actual))} values ({actual!r}), expected {exp['length']}"
    for key, ok in (("min", lambda a, b: a >= b - tol), ("max", lambda a, b: a <= b + tol)):
        if key in exp:
            a, e = tokens(actual), tokens(exp[key])
            if len(a) != len(e) or not all(
                    isinstance(p, float) and isinstance(q, float) and ok(p, q)
                    for p, q in zip(a, e)):
                return f"is {actual!r}, expected {key} {exp[key]!r}"
    return None


def feed_value(feed: dict, path: str):
    cur = feed
    for part in path.split("."):
        if isinstance(cur, list):
            cur = cur[int(part)]
        elif part in cur:
            cur = cur[part]
        else:
            raise KeyError(f"feed has no '{part}' in '{path}' (has {sorted(cur)[:12]})")
    return cur


def evaluate(case: Case, result: dict) -> list[str | None]:
    """One entry per assertion: None when it holds, else the failure text."""
    ticks = result["ticks"]
    state = dict(result["initial"])
    history: list[dict] = []
    for tick in ticks:
        for ref, value in tick["changes"]:
            state[ref] = value
        history.append(dict(state))
    feeds = {f["tick"]: f["feed"] for f in result["feeds"]}

    def span(exp) -> range:
        if "at" in exp:
            k = tick_of(case, exp["at"], "at")
            return range(k, k + 1)
        if "during" in exp:
            return range(tick_of(case, exp["during"][0], "during"),
                         tick_of(case, exp["during"][1], "during") + 1)
        return range(len(ticks))

    seen_events = {r for tick in ticks for r, _ in tick["events"]}

    def event_ref(ref: str) -> str:
        """An inputOutput field's events are logged under the field name."""
        node, name = ref.split(".")
        if ref in seen_events or ref in result["initial"]:
            return ref
        for bare in (name.removeprefix("set_"), name.removesuffix("_changed")):
            if bare != name and (f"{node}.{bare}" in seen_events
                                 or f"{node}.{bare}" in result["initial"]):
                return f"{node}.{bare}"
        return ref

    out: list[str | None] = []
    for exp in case.doc["expect"]:
        failure = None
        try:
            if "field" in exp:
                ref = exp["field"]
                if ref not in result["initial"]:
                    failure = f"{ref}: the node has no such readable field"
                elif "changes" in exp:
                    n = sum(1 for k in span(exp)
                            if any(r == ref for r, _ in ticks[k]["changes"]))
                    if n != exp["changes"]:
                        failure = f"{ref} changed on {n} ticks, expected {exp['changes']}"
                else:
                    for k in span(exp):
                        why = compare(history[k][ref], exp)
                        if why:
                            failure = f"{ref} at t={ticks[k]['t']:g} {why}"
                            break
            elif "event" in exp:
                ref = event_ref(exp["event"])
                hits = [(k, v) for k in span(exp) for r, v in ticks[k]["events"] if r == ref]
                if "count" in exp:
                    if len(hits) != exp["count"]:
                        failure = (f"{ref} received {len(hits)} events, "
                                   f"expected {exp['count']}")
                elif not hits:
                    failure = f"{ref} received no event"
                if failure is None:
                    for k, value in hits:
                        why = compare(value, exp)
                        if why:
                            failure = f"event {ref} at t={ticks[k]['t']:g} {why}"
                            break
            elif "order" in exp:
                k = tick_of(case, exp["at"], "at")
                seen = [r for r, _ in ticks[k]["events"]]
                pos = -1
                for ref in map(event_ref, exp["order"]):
                    try:
                        pos = seen.index(ref, pos + 1)
                    except ValueError:
                        failure = (f"no {ref} after the earlier events at "
                                   f"t={ticks[k]['t']:g} (saw {seen})")
                        break
            else:
                k = tick_of(case, exp["at"], "at")
                why = compare(feed_value(feeds[k], exp["feed"]), exp)
                if why:
                    failure = f"feed {exp['feed']} at t={ticks[k]['t']:g} {why}"
        except (KeyError, IndexError, ValueError) as e:
            failure = str(e)
        out.append(failure)
    return out


# ---------------------------------------------------------------- recorded


def baseline(result: dict) -> dict:
    """The part of a full-trace run kept as the recorded baseline."""
    return {
        "routes": result["routes"],
        "ticks": [{"t": t["t"], "changes": t["changes"], "delta": t["delta"]}
                  for t in result["ticks"] if t["changes"] or any(t["delta"])],
        "feeds": result["feeds"],
    }


def dump_baseline(data: dict) -> str:
    lines = ["{", f'  "routes": {json.dumps(data["routes"])},', '  "ticks": [']
    lines += [f"    {json.dumps(t)}{',' if i + 1 < len(data['ticks']) else ''}"
              for i, t in enumerate(data["ticks"])]
    lines += ["  ],", '  "feeds": ' + json.dumps(data["feeds"], indent=2).replace("\n", "\n  "),
              "}"]
    return "\n".join(lines) + "\n"


def differs(a, b, path: str = "") -> str | None:
    """The first place two baselines disagree beyond float noise."""
    if isinstance(a, dict) and isinstance(b, dict):
        for key in sorted(set(a) | set(b)):
            if key not in a or key not in b:
                return f"{path}.{key}: only in {'recorded' if key in a else 'this run'}"
            d = differs(a[key], b[key], f"{path}.{key}")
            if d:
                return d
        return None
    if isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            return f"{path}: {len(a)} entries recorded, {len(b)} now"
        for i, (x, y) in enumerate(zip(a, b)):
            d = differs(x, y, f"{path}[{i}]")
            if d:
                return d
        return None
    if isinstance(a, bool) or isinstance(b, bool) or a is None or b is None:
        return None if a == b else f"{path}: recorded {a!r}, now {b!r}"
    return None if same(a, b, 1e-4) else f"{path}: recorded {a!r}, now {b!r}"


# ---------------------------------------------------------------- commands


def load_all(paths: list[str]) -> tuple[list[Case], int]:
    nodes, findings = known_nodes(), open_findings()
    cases, bad = [], 0
    for scene in discover(paths):
        try:
            case = load(scene)
            lint(case, nodes, findings)
            cases.append(case)
        except SceneError as e:
            bad += 1
            print(f"LINT  {scene.relative_to(REPO)}: {e}")
    return cases, bad


def cmd_lint(args) -> int:
    cases, bad = load_all(args.paths)
    print(f"{len(cases)} scenes lint clean, {bad} rejected")
    return 1 if bad else 0


@dataclass
class CheckResult:
    missing: list[str] = field(default_factory=list)
    problems: list[str] = field(default_factory=list)
    assertions: int = 0
    xfail: int = 0
    recorded: dict | None = None


def check_case(case: Case, runner: str, record: bool) -> CheckResult:
    check = CheckResult()
    try:
        result = run(case, runner, watch=watched(case))
        check.missing = [n for n in case.doc.get("requires", [])
                         if not result[{"script": "scriptEngine", "physics": "physics"}[n]]]
        if check.missing:
            return check
        if result["routes"]["rejected"]:
            check.problems.append(f"{result['routes']['rejected']} ROUTEs were rejected")
        for exp, failure in zip(case.doc["expect"], evaluate(case, result)):
            check.assertions += 1
            if "finding" in exp:
                if failure is None:
                    check.problems.append(f"{exp['finding']} no longer reproduces; "
                                          f"drop the 'finding' key ({exp['why']})")
                else:
                    check.xfail += 1
            elif failure:
                check.problems.append(f"{failure}\n        why: {exp['why']}")

        full = baseline(run(case, runner, watch=None))
        if record:
            check.recorded = full
        elif not case.recorded.exists():
            check.problems.append("no recorded baseline; run with --record")
        else:
            d = differs(json.loads(case.recorded.read_text()), full)
            if d:
                check.problems.append(f"behaviour moved from the recorded baseline at {d}")
    except SceneError as e:
        check.problems = [str(e)]
    return check


def cmd_check(args) -> int:
    cases, bad = load_all(args.paths)
    failed = bad
    xfail = skipped = assertions = 0
    check = functools.partial(check_case, runner=args.runner, record=args.record)
    workers = ExitStack()
    if args.jobs > 1:
        # A BatchRunner serves one request at a time: give each worker its own.
        path = args.runner.path if isinstance(args.runner, BatchRunner) else args.runner
        local = threading.local()

        def check(case: Case) -> CheckResult:
            if not hasattr(local, "runner"):
                local.runner = workers.enter_context(BatchRunner(path))
            return check_case(case, local.runner, args.record)
    with workers, ThreadPoolExecutor(max_workers=args.jobs) if args.jobs > 1 else nullcontext() as pool:
        results = pool.map(check, cases) if pool else map(check, cases)
        # Report and write baselines in discovery order, even for repeated paths.
        for case, result in zip(cases, results):
            assertions += result.assertions
            xfail += result.xfail
            if result.missing:
                skipped += 1
                print(f"SKIP  {case.name}: the runner was built without {', '.join(result.missing)}")
                continue
            if result.recorded is not None:
                case.recorded.write_text(dump_baseline(result.recorded))
            if result.problems:
                failed += 1
                print(f"FAIL  {case.name}")
                for p in result.problems:
                    print(f"      {p}")
            elif args.verbose:
                print(f"ok    {case.name}")
    print(f"{len(cases)} scenes, {assertions} assertions: {failed} failed, "
          f"{xfail} assertions held open by a finding, {skipped} skipped")
    return 1 if failed else 0


def default_fields(text: str) -> str:
    """The scene with every authored field value under <Scene> removed."""
    head, sep, body = text.partition("<Scene")
    keep = {"DEF", "USE", "containerField", "name", "type", "accessType"}

    def strip(m: re.Match) -> str:
        attrs = re.findall(r"""\s+([\w:]+)\s*=\s*("[^"]*"|'[^']*')""", m.group(2))
        kept = "".join(f" {k}={v}" for k, v in attrs if k in keep)
        return f"<{m.group(1)}{kept}{m.group(3)}"

    body = re.sub(r"""<([A-Za-z]\w*)((?:\s+[\w:]+\s*=\s*(?:"[^"]*"|'[^']*'))*)\s*(/?>)""", strip, body)
    return head + sep + body


def cmd_mutate(args) -> int:
    """Break each scene three ways; an assertion no break can fail is weak."""
    cases, bad = load_all(args.paths)
    insensitive = 0
    with scratch_scene_dirs(cases) as scratch:
        for case in cases:
            try:
                directory = scratch[case.scene.parent]
                runs = {}
                text = case.scene.read_text()
                stripped = re.sub(r"<ROUTE\b[^>]*/>", "", text)
                if stripped != text:
                    with scratch_scene_path(directory, f"{case.scene.stem}.noroutes") as tmp:
                        tmp.write_text(stripped)
                        runs["no ROUTEs"] = run(case, args.runner, watch=watched(case), scene=tmp)
                if case.doc.get("inputs"):
                    runs["no inputs"] = run(case, args.runner, watch=watched(case), inputs=False)
                runs["frozen clock"] = run(case, args.runner, watch=watched(case), frozen=True)
                if len(runs) == 1:
                    # A static scene: no ROUTE and no input to take away. Its
                    # assertions must depend on what the author wrote in the fields.
                    with scratch_scene_path(directory, f"{case.scene.stem}.defaults") as tmp:
                        tmp.write_text(default_fields(text))
                        runs["default fields"] = run(case, args.runner, watch=watched(case), scene=tmp)
                killed = [False] * len(case.doc["expect"])
                for result in runs.values():
                    for i, failure in enumerate(evaluate(case, result)):
                        killed[i] = killed[i] or failure is not None
            except SceneError as e:
                print(f"ERROR {case.name}: {e}")
                bad += 1
                continue
            weak = [i for i, k in enumerate(killed) if not k]
            if len(weak) == len(killed):
                insensitive += 1
                print(f"INERT {case.name}: every assertion holds with the scene broken "
                      f"({', '.join(runs)})")
            elif weak and args.verbose:
                print(f"weak  {case.name}: expect{weak} hold under every mutation")
    print(f"{len(cases)} scenes mutated, {insensitive} inert")
    return 1 if insensitive or bad else 0


def cmd_coverage(args) -> int:
    nodes = known_nodes()
    cases, bad = load_all([])
    covered: dict[str, list[str]] = {}
    for case in cases:
        for node in case.doc["covers"]:
            covered.setdefault(node, []).append(case.name)
    by_component: dict[str, list[str]] = {}
    for node, component in sorted(nodes.items()):
        by_component.setdefault(component, []).append(node)
    print(f"{len(covered)} of {len(nodes)} nodes have a scene "
          f"({len(cases)} scenes)\n")
    for component, members in sorted(by_component.items()):
        have = [n for n in members if n in covered]
        print(f"{component}: {len(have)}/{len(members)}")
        if args.verbose:
            for n in members:
                print(f"  {'x' if n in covered else ' '} {n}"
                      + (f"  ({', '.join(covered[n])})" if n in covered else ""))
    return 1 if bad else 0


def positive_int(value: str) -> int:
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name, fn in (("lint", cmd_lint), ("check", cmd_check), ("mutate", cmd_mutate),
                     ("coverage", cmd_coverage)):
        p = sub.add_parser(name)
        p.set_defaults(fn=fn)
        p.add_argument("-v", "--verbose", action="store_true")
        if name != "coverage":
            p.add_argument("paths", nargs="*", help="scenes or directories (default: all)")
        if name in ("check", "mutate"):
            p.add_argument("--runner", required=True, help="path to x3d_scene_run")
        if name == "check":
            p.add_argument("--jobs", type=positive_int, default=1,
                           help="number of scenes to check concurrently (default: 1)")
            p.add_argument("--record", action="store_true",
                           help="rewrite the recorded baselines")
    args = ap.parse_args()
    try:
        if args.cmd in ("check", "mutate"):
            with BatchRunner(args.runner) as runner:
                args.runner = runner
                return args.fn(args)
        return args.fn(args)
    except SceneError as e:
        print(f"error: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
