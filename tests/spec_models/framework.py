"""Spec models: an executable reading of a node's clause, and the harness that
checks the runtime against it over generated inputs.

A model owns one node. It draws a random configuration and a random input
script, and predicts every event the node sends and every value it stores,
tick by tick, from the clause text alone. The harness puts many instances in
one scene, runs it in x3d_scene_run, and compares. A prediction names the rule
that decided it, so a run reports how many observations each rule settled.

Format and rules: docs/wiki/reference/spec-models/index.md.
"""

from __future__ import annotations

import collections
import json
import math
import os
import random
import re
import selectors
import subprocess
import tempfile
import time
from dataclasses import dataclass, field, replace
from multiprocessing.util import Finalize
from pathlib import Path
from typing import Callable

from scripts import runner_format

from . import x3dmath as xm

# ------------------------------------------------------------- field values

SF_WIDTH = {
    "SFBool": 1, "SFInt32": 1, "SFFloat": 1, "SFDouble": 1, "SFTime": 1,
    "SFVec2f": 2, "SFVec3f": 3, "SFColor": 3, "SFRotation": 4, "SFVec4f": 4,
    "SFColorRGBA": 4, "SFVec3d": 3,
}
DOUBLES = {"SFTime", "SFDouble"}
DOUBLE_VECTORS = {"SFVec3d"}


def sf_of(ftype: str) -> str:
    return "S" + ftype[1:] if ftype.startswith("MF") else ftype


def encode(ftype: str, value) -> str:
    """A value in XML attribute syntax."""
    if ftype == "MFString":
        return " ".join('"' + v.replace("\\", "\\\\").replace('"', '\\"') + '"' for v in value)
    if ftype in ("SFString", "SFNode"):
        return str(value)
    if ftype.startswith("MF"):
        return " ".join(encode(sf_of(ftype), v) for v in value)
    if ftype == "SFBool":
        return "true" if value else "false"
    if ftype == "SFInt32":
        return str(int(value))
    if ftype in DOUBLES:
        return xm.fmt64(value)
    if SF_WIDTH[ftype] == 1:
        return xm.fmt32(value)
    if ftype in DOUBLE_VECTORS:
        return " ".join(xm.fmt64(c) for c in value)
    return " ".join(xm.fmt32(c) for c in value)


def decode(ftype: str, text: str):
    """Read the runner's text for a field back into a value."""
    if ftype == "SFString":
        return text                     # the runner writes a string as it is
    if ftype == "MFString":
        return [re.sub(r"\\(.)", r"\1", quoted)
                for quoted in re.findall(r'"((?:[^"\\]|\\.)*)"', text, re.DOTALL)]
    sf = sf_of(ftype)
    tokens = text.replace(",", " ").split()
    if sf == "SFNode":
        items = tokens   # DEF names, or node type names for anonymous nodes in the trace
    elif sf == "SFBool":
        items = [t.lower() == "true" for t in tokens]
    elif sf == "SFInt32":
        items = [int(t) for t in tokens]
    else:
        numbers = [float(t) for t in tokens]
        width = SF_WIDTH[sf]
        if width == 1:
            items = numbers
        else:
            if len(numbers) % width:
                raise ValueError(f"{ftype} value has {len(numbers)} numbers: {text!r}")
            items = [tuple(numbers[i:i + width]) for i in range(0, len(numbers), width)]
    if ftype.startswith("MF"):
        return items
    if len(items) != 1:
        raise ValueError(f"{ftype} value has {len(items)} items: {text!r}")
    return items[0]


def _close(a: float, b: float, tol: float, scale: float) -> bool:
    if math.isnan(a) or math.isnan(b):
        return False
    return abs(a - b) <= tol * max(scale, abs(a), abs(b), 1e-30) + 1e-30


def _bounds(atol, n: int) -> tuple:
    return tuple(atol) if isinstance(atol, tuple) else (atol,) * n


def same(ftype: str, actual, expected, tol: float, scale: float,
         atol: float | tuple | None = None) -> bool:
    """Whether two values of a type agree within the tolerance.

    `atol`, when given, is an absolute bound that replaces tol and scale: one
    number for every component, or one per component of a vector (for times:
    8 ulp or atol, whichever is larger)."""
    if ftype.startswith("MF"):
        return len(actual) == len(expected) and all(
            same(sf_of(ftype), a, e, tol, scale, atol) for a, e in zip(actual, expected))
    if ftype in ("SFBool", "SFInt32", "SFString", "SFNode"):
        return actual == expected
    if ftype in DOUBLES:
        # Times are exact in both; allow rounding in one arithmetic step, or the
        # absolute tolerance of a time derived from single-precision values.
        return abs(actual - expected) <= max(
            8 * math.ulp(max(abs(actual), abs(expected), 1.0)),
            0.0 if atol is None else _bounds(atol, 1)[0])
    if ftype == "SFRotation":
        # Axis-angle is not unique; compare the rotations themselves.
        ma, me = xm.rotation_matrix(actual), xm.rotation_matrix(expected)
        bound = max(tol * 20, 2e-4) if atol is None else max(_bounds(atol, 1))
        return all(abs(x - y) <= bound for x, y in zip(ma, me))
    if SF_WIDTH[ftype] == 1:
        if atol is not None:
            return abs(actual - expected) <= _bounds(atol, 1)[0]
        return _close(actual, expected, tol, scale)
    if atol is not None:
        return len(actual) == len(expected) and all(
            abs(a - e) <= b for a, e, b in zip(actual, expected, _bounds(atol, len(expected))))
    for a, e in zip(actual, expected):
        if not _close(a, e, tol, scale):
            return False
    return True


# ----------------------------------------------------------------- matching


@dataclass(frozen=True)
class Want:
    """The values a rule allows. No values means the clause leaves it open."""

    values: tuple = ()
    tol: float = 2e-5
    scale: float = 1.0
    # An absolute bound that replaces tol and scale: one number for every
    # component, or one per component of a vector, for a value whose error
    # differs between components. A time matches within the larger of the
    # bound and 8 ulp.
    atol: float | tuple | None = None

    def accepts(self, ftype: str, actual) -> bool:
        for value in self.values:
            if same(ftype, actual, value, self.tol, self.scale, self.atol):
                return True
        return not self.values

    def show(self, ftype: str) -> str:
        if not self.values:
            return "any value"
        return " or ".join(encode(ftype, v) for v in self.values)


ANY = Want()


def exact(value, *, scale: float = 1.0, tol: float = 2e-5,
          atol: float | tuple | None = None) -> Want:
    return Want((value,), tol, scale, atol)


def one_of(*values, scale: float = 1.0, tol: float = 2e-5,
           atol: float | tuple | None = None) -> Want:
    return Want(tuple(values), tol, scale, atol)


@dataclass(frozen=True)
class Relative:
    """A value constrained by observed fields at the same tick.

    Models use this when the clause leaves an input to the equation up to
    the browser, such as the metrics of a chosen font.
    """

    sources: tuple[tuple[str, str], ...]
    calculate: Callable[..., Want]
    falsified: bool = False

    def resolve(self, ftype: str, fields: dict[str, str]) -> Want | None:
        values = [_decoded(source_type, fields[name]) if name in fields else None
                  for name, source_type in self.sources]
        if any(value is None for value in values):
            return None
        want = self.calculate(*values)
        return _broken(ftype, want) if self.falsified else want

    def show(self, ftype: str) -> str:
        return "value derived from " + ", ".join(name for name, _ in self.sources)


Expectation = Want | Relative


def _resolve(want: Expectation, ftype: str, fields: dict[str, str]) -> Want | None:
    return want.resolve(ftype, fields) if isinstance(want, Relative) else want


MUST, MAY, NEVER, OPEN = "must", "may", "never", "open"


@dataclass(frozen=True)
class Out:
    """One predicted event on an output field within a tick.

    presence: must = exactly this event; may = the clause allows it or its
    absence (a present event must then have the value, and is checked under
    the rule); never = the rule says no event; open = the clause leaves the
    field's events in this tick undefined, so nothing is compared.
    """

    field: str
    want: Expectation
    rule: str
    presence: str = MUST
    also: tuple[str, ...] = ()      # other rules the value depends on


@dataclass(frozen=True)
class FrameCheck:
    """A predicate about a placement in a requested render-feed or mesh frame.

    Missing placements are represented by an empty dict. A None verdict marks
    an observation the clause leaves undecided, such as motion in a frame with
    no particles when the clause gives no minimum birth rate.
    """

    item: str
    rule: str
    expected: str
    check: Callable[[dict], bool | None]
    stream: str = "feed"
    falsified: bool = False


@dataclass
class Prediction:
    initial: dict[str, tuple[Expectation, str]] = field(default_factory=dict)
    events: dict[int, list[Out]] = field(default_factory=dict)
    stored: dict[int, dict[str, tuple[Expectation, str]]] = field(default_factory=dict)
    pending: list[str] = field(default_factory=list)
    frames: dict[int, list[FrameCheck]] = field(default_factory=dict)

    def copy_for_falsification(self) -> Prediction:
        # break_rule replaces entries in these containers. The expectations
        # and check functions they hold are shared by all the rule trials.
        return replace(self, initial=self.initial.copy(),
                       events={tick: outs.copy() for tick, outs in self.events.items()},
                       stored={tick: fields.copy() for tick, fields in self.stored.items()},
                       frames={tick: checks.copy() for tick, checks in self.frames.items()})

    def note(self, rule: str) -> None:
        """Credit a rule that shaped the next emitted value besides the one it names."""
        self.pending.append(rule)

    def emit(self, tick: int, name: str, want: Expectation, rule: str, presence: str = MUST):
        self.events.setdefault(tick, []).append(
            Out(name, want, rule, presence, tuple(self.pending)))
        self.pending.clear()

    def store(self, tick: int, name: str, want: Expectation, rule: str):
        self.stored.setdefault(tick, {})[name] = (want, rule)


@dataclass(frozen=True)
class Send:
    """An input before a tick: an event posted to a field, or, with type ACT, a
    raw runner action such as "pointer 0 0 10 0 0 -1" or "key-char a down"
    (tools/scene_run_single.cpp). An action's text may name the instance as {name}."""

    tick: int
    field: str
    type: str
    value: object


ACT = "act"


def act(tick: int, text: str) -> Send:
    """A runner action before `tick`; its field is the action's verb."""
    return Send(tick, text.split()[0], ACT, text)


@dataclass(frozen=True)
class Rule:
    clause: str
    text: str
    # determined: the clause text decides the outcome.
    # reading: the text is ambiguous or incomplete and the model follows the
    # stated reading; a mismatch is a difference of interpretation.
    # open: the clause leaves the outcome undefined, so nothing is compared.
    kind: str = "determined"


@dataclass(frozen=True)
class Clock:
    """The runner's clock: tick k runs at t0 + k * (1 / fps)."""

    fps: int
    t0: float
    ticks: int

    def time(self, k: int) -> float:
        return self.t0 + float(k) * (1.0 / self.fps)


class Model:
    """Base of every spec model. A subclass fills these in.

    xml(name) returns one element, of type `root`, with DEF="name". A field
    name in `outputs`, `stored` or a Send is a field of that element; a name
    "Sub.field" is a field of a node inside it DEF'd "<name>_Sub", whose type
    `parts` gives. So a model can drive and watch the nodes around the one it
    tests.
    """

    node = ""                       # the node type the model tests
    root = ""                       # type of the element xml() returns; "" = node
    parts: dict[str, str] = {}      # Sub -> node type, for "Sub.field" names
    outputs: dict[str, str] = {}    # event field -> type, compared every tick
    stored: dict[str, str] = {}     # stored field -> type, compared when predicted
    requests: tuple[str, ...] = ()  # outputs that are no field: a Script's browser requests
    rules: dict[str, Rule] = {}
    covers: tuple[str, ...] = ()    # fields whose behaviour the model decides
    requires: tuple[str, ...] = ()  # runner backends the model needs: "physics", "scriptEngine"
    ticks = 40                      # ticks per run
    feed_ticks: tuple[int, ...] = ()
    mesh_ticks: tuple[int, ...] = ()
    clocks: list[tuple[int, float]] | None = None   # (fps, t0) pairs; None = CLOCKS
    # True when the inputs act on the whole scene (pointer, viewer, keys), so
    # that each case runs in a scene of its own.
    solo = False
    # True for a further model of a node, about cases its first model leaves out.
    further = False
    # True to install the runner's SDK navigation (scenario line "navigation");
    # such a model is solo, since navigation moves the one viewer.
    navigation = False
    dis = False    # connect the DIS nodes to a network (scenario line "dis"); such a model is solo
    audio = False  # install the offline sound backend and WAV decoder
    voices = 0    # how many sounds the browser can play at once (0: all of them); needs audio and solo
    media = False  # decode DDS textures, open movies and record fetches (scenario line "media")

    def __init__(self, rng: random.Random, clock: Clock):
        self.clock = clock
        self.sends: list[Send] = []
        self.configure(rng)
        self.sends.sort(key=lambda s: s.tick)

    def configure(self, rng: random.Random) -> None:
        raise NotImplementedError

    def xml(self, name: str) -> str:
        raise NotImplementedError

    def files(self, name: str) -> dict[str, str | bytes]:
        """Files the scene loads from beside it (Inline, LoadSensor), by name.
        Names start with the instance name so cases in one scene do not clash."""
        return {}

    def predict(self, sends: list[Send]) -> Prediction:
        raise NotImplementedError


# ----------------------------------------------------------------- running


class RunnerError(Exception):
    pass


_RUNNER_TIMEOUT = 120


def _quote_batch_path(path: Path) -> bytes:
    escaped = os.fsencode(path).replace(b"\\", b"\\\\").replace(b'"', b'\\"')
    return b'"' + escaped + b'"'


class _BatchRunner:
    """One runner in the calling worker, with one request in flight."""

    def __init__(self, path: str):
        self.path = path
        self.cwd = Path.cwd()
        self.pid = os.getpid()
        self.process = None
        # Process pool workers run multiprocessing finalizers even after fork.
        self.finalizer = Finalize(None, self.close, exitpriority=0)

    def close(self) -> None:
        proc, self.process = self.process, None
        if proc is None:
            return
        proc.stdin.close()
        try:
            if self.pid == os.getpid():
                try:
                    proc.wait(timeout=1)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
        finally:
            proc.stdout.close()
            self.stderr.close()

    def request(self, scene: Path, scenario: Path) -> dict:
        if self.process is None:
            self.stderr = tempfile.TemporaryFile()
            try:
                self.process = subprocess.Popen(
                    [self.path, "--batch"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                    stderr=self.stderr, bufsize=0)
            except OSError:
                self.stderr.close()
                raise
            os.set_blocking(self.process.stdin.fileno(), False)
        proc = self.process
        error_start = self.stderr.tell()
        request = memoryview(_quote_batch_path(scene) + b" " + _quote_batch_path(scenario) + b"\n")
        response = bytearray()
        deadline = time.monotonic() + _RUNNER_TIMEOUT

        try:
            with selectors.DefaultSelector() as ready:
                ready.register(proc.stdin, selectors.EVENT_WRITE)
                while request:
                    self._wait_ready(ready, deadline)
                    request = request[os.write(proc.stdin.fileno(), request):]
                ready.unregister(proc.stdin)
                ready.register(proc.stdout, selectors.EVENT_READ)
                while not response.endswith(b"\n"):
                    self._wait_ready(ready, deadline)
                    chunk = os.read(proc.stdout.fileno(), 65536)
                    if not chunk:
                        raise BrokenPipeError
                    response.extend(chunk)
        except BrokenPipeError:
            # Read diagnostics without changing the file offset the child shares.
            detail = os.pread(self.stderr.fileno(), 4096, error_start).decode(errors="replace")
            self.close()
            raise RunnerError(f"the runner exited {proc.returncode}: "
                              f"{detail.strip()[:400] or 'missing batch result'}") from None
        except subprocess.TimeoutExpired as e:
            # The protocol cannot cancel a request. No other case is in flight.
            proc.kill()
            self.close()
            raise RunnerError(f"the runner did not finish within {_RUNNER_TIMEOUT} s"
                              " and will restart for the next case") from e

        try:
            reply = json.loads(response)
        except ValueError:
            reply = None
        if isinstance(reply, dict):
            outcome = reply.get("result", reply)
            if isinstance(outcome, dict):
                runner_format.check(outcome)
            if isinstance(reply.get("status"), int) and isinstance(reply.get("error"), str):
                raise RunnerError(f"the runner exited {reply['status']}: {reply['error'].strip()[:400]}")
            if isinstance(reply.get("result"), dict):
                return reply["result"]
        self.close()
        raise RunnerError("the runner returned an invalid batch reply")

    def _wait_ready(self, ready: selectors.BaseSelector, deadline: float) -> None:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not ready.select(remaining):
            raise subprocess.TimeoutExpired(self.process.args, _RUNNER_TIMEOUT)


_batch_runner: _BatchRunner | None = None


def _worker_runner(path: str) -> _BatchRunner:
    global _batch_runner
    if (_batch_runner is not None
            and (_batch_runner.path != path or _batch_runner.cwd != Path.cwd()
                 or _batch_runner.pid != os.getpid())):
        # A forked worker closes its copies of the pipes without stopping the parent's runner.
        _batch_runner.close()
        _batch_runner.finalizer.cancel()
        _batch_runner = None
    if _batch_runner is None:
        _batch_runner = _BatchRunner(path)
    return _batch_runner


class Skipped(Exception):
    """The runner lacks a backend the model needs (Model.requires)."""


def address(name: str, fname: str) -> str:
    """The runner's Node.field for a model field: "Sub.field" is node <name>_Sub."""
    node, _, field_name = fname.rpartition(".")
    return f"{name}_{node}.{field_name}" if node else f"{name}.{fname}"


def scene_text(cases: list[tuple[str, Model]]) -> str:
    body = "\n".join("    " + model.xml(name) for name, model in cases)
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<X3D profile="Full" version="4.0">\n  <Scene>\n'
            f"{body}\n  </Scene>\n</X3D>\n")


def scenario_text(clock: Clock, cases: list[tuple[str, Model, list[Send]]]) -> str:
    lines = [f"fps {clock.fps}", f"ticks {clock.ticks}", f"t0 {xm.fmt64(clock.t0)}"]
    if any(model.navigation for _, model, _ in cases):
        lines.append("navigation")
    if any(model.audio for _, model, _ in cases):
        lines.append(f"audio {cases[0][1].voices}" if cases[0][1].voices else "audio")
    if any(model.media for _, model, _ in cases):
        lines.append("media")
    if any(model.dis for _, model, _ in cases):
        lines.append("dis")
    for name, model, _ in cases:
        for fname in sorted(set(model.outputs) | set(model.stored)):
            lines.append(f"watch {address(name, fname)}")
    actions = []
    for stream in ("feed", "mesh"):
        ticks = {tick for _, model, _ in cases for tick in getattr(model, stream + "_ticks")}
        actions.extend((tick, 0, f"at {xm.fmt64(tick / clock.fps)} {stream}")
                       for tick in sorted(ticks))
    for name, _, sends in cases:
        for order, s in enumerate(sends):
            if s.type == ACT:
                what = str(s.value).replace("{name}", name)
            else:
                what = f"send {address(name, s.field)} {encode(s.type, s.value)}"
            actions.append((s.tick, order, f"at {xm.fmt64(s.tick / clock.fps)} {what}"))
    lines += [text for _, _, text in sorted(actions, key=lambda a: (a[0], a[1]))]
    return "\n".join(lines) + "\n"


def case_files(name: str, model: "Model") -> dict[str, str | bytes]:
    """The files one instance loads from beside the scene, checked: a plain name
    that starts with the instance name, so that cases sharing a scene folder never
    write the same file and no name reaches outside the folder."""
    files = model.files(name)
    for fname in files:
        if (not fname.startswith(f"{name}-") or "/" in fname or "\\" in fname
                or ".." in fname or Path(fname).is_absolute()):
            raise ValueError(f"{type(model).__name__}.files: {fname!r} is not a plain "
                             f"file name starting with {name}-")
    return files


def scene_files(cases) -> dict[str, str | bytes]:
    """The files beside the scene that the cases (name, model, ...) load."""
    out: dict[str, str | bytes] = {}
    for name, model, *_ in cases:
        out.update(case_files(name, model))
    return out


def write_fixture(path: Path, content: str | bytes) -> None:
    if isinstance(content, bytes):
        path.write_bytes(content)
    else:
        path.write_text(content, newline="\n")


def run_runner(runner: str, scene: str, scenario: str, workdir: Path, stem: str,
               files: dict[str, str | bytes] | None = None) -> dict:
    if files:
        # A folder of its own, so the files of runs side by side do not clash.
        workdir = workdir / stem
        workdir.mkdir(exist_ok=True)
        for fname, content in files.items():
            write_fixture(workdir / fname, content)
    scene_path, scenario_path = workdir / f"{stem}.x3d", workdir / f"{stem}.scenario"
    scene_path.write_text(scene)
    scenario_path.write_text(scenario)
    # Windows selectors cannot wait on subprocess pipes, and a newline
    # cannot be escaped within a line of the batch protocol.
    if os.name == "posix" and "\n" not in str(scene_path):
        return _worker_runner(runner).request(scene_path, scenario_path)
    try:
        proc = subprocess.run([runner, str(scene_path), str(scenario_path)],
                              capture_output=True, text=True, timeout=_RUNNER_TIMEOUT)
    except subprocess.TimeoutExpired as e:
        raise RunnerError(f"the runner did not finish within {_RUNNER_TIMEOUT} s") from e
    if proc.returncode != 0:
        raise RunnerError(f"the runner exited {proc.returncode}: {proc.stderr.strip()[:400]}")
    result = json.loads(proc.stdout)
    runner_format.check(result)
    return result


@dataclass
class Observed:
    initial: dict[str, str]
    events: dict[int, dict[str, list[str]]]
    stored: dict[int, dict[str, str]]     # the value each watched field holds after a tick
    frames: dict[tuple[str, int], dict] = field(default_factory=dict)


def _own(name: str, key: str) -> str | None:
    """The model field a runner Node.field names, if it belongs to instance `name`."""
    if key.startswith(name + "."):
        return key[len(name) + 1:]
    if key.startswith(name + "_"):
        return key[len(name) + 1:]      # "<name>_Sub.field" -> "Sub.field"
    return None


def observe(result: dict, name: str, watched: set[str]) -> Observed:
    return observe_cases(result, {name: watched})[name]


def observe_cases(result: dict, watched: dict[str, set[str]]) -> dict[str, Observed]:
    """Read a shared scene's trace once for all its cases."""
    observed = {name: Observed({}, {}, {}) for name in watched}
    current: dict[str, dict[str, str]] = {name: {} for name in watched}
    addresses: dict[str, tuple[str, str | None]] = {}
    single = next(iter(watched)) if len(watched) == 1 else None

    def field_address(key: str) -> tuple[str, str | None]:
        if key not in addresses:
            # A shared scene names its cases N0, N1, ... and parts N0_Sub, ...
            name = single if single is not None else key.partition(".")[0].partition("_")[0]
            addresses[key] = name, _own(name, key)
        return addresses[key]

    for key, value in result["initial"].items():
        name, fname = field_address(key)
        if name in observed and fname is not None:
            observed[name].initial[fname] = value
            if fname in watched[name]:
                current[name][fname] = value
    for tick in result["ticks"]:
        k = tick["tick"]
        for key, value in tick["events"]:
            name, fname = field_address(key)
            if name in observed and fname is not None:
                observed[name].events.setdefault(k, {}).setdefault(fname, []).append(value)
        for key, value in tick["changes"]:
            name, fname = field_address(key)
            if fname is not None and name in watched and fname in watched[name]:
                current[name][fname] = value
        for name, case in observed.items():
            case.stored[k] = current[name].copy()
            if "pdus" in tick:
                case.frames["pdus", k] = {"": {"sent": tick["pdus"]}}
            if "fetched" in tick:
                case.frames["fetched", k] = {"": {"urls": [u for u in tick["fetched"] if u.startswith(name + "-")]}}
    for stream in ("feed", "renderedTextures", "boundingBoxes", "disPduVisuals", "movies", "viewpoints",
                   "environmentLights", "mesh"):
        for entry in result.get("meshes" if stream == "mesh" else "feeds", ()):
            if stream == "renderedTextures" and stream not in entry["feed"]:
                continue
            items = (entry["items"] if stream == "mesh"
                     else entry["feed"].get("items" if stream == "feed" else stream, {}))
            frame = stream, entry["tick"]
            for case in observed.values():
                case.frames[frame] = {}
            for key, value in items.items():
                name = single if single is not None else key.partition("_")[0]
                if name in observed and (key == name or key.startswith(name + "_")):
                    observed[name].frames[frame][key.removeprefix(name).removeprefix("_")] = value
    for entry in result.get("feeds", ()):
        for case in observed.values():
            case.frames["camera", entry["tick"]] = {"": entry["feed"].get("camera", {})}
    return observed


def observe_scenes(cases: list[tuple[str, Model, list[Send]]], results: list[dict]
                   ) -> list[Observed]:
    watched = {name: set(model.outputs) | set(model.stored) for name, model, _ in cases}
    if results and all(result is results[0] for result in results):
        return list(observe_cases(results[0], watched).values())
    return [observe(result, name, watched[name]) for name, result in zip(watched, results)]


# --------------------------------------------------------------- comparing


@dataclass
class Mismatch:
    rule: str
    tick: int | None
    field: str
    expected: str
    actual: str
    what: str      # event | stored | initial

    def line(self) -> str:
        when = "before tick 0" if self.tick is None else f"tick {self.tick}"
        return (f"{self.field} {self.what} at {when}: expected {self.expected}, "
                f"got {self.actual}  [{self.rule}]")


SILENT = "silent"
SILENT_RULE = Rule("4.4.8.3", "A node sends an output event only when its clause gives a cause.")


def _decoded(ftype: str, text: str):
    try:
        return decode(ftype, text)
    except ValueError:
        return None


READING = "#reading"


def compare(model: Model, prediction: Prediction, seen: Observed, ticks: int
            ) -> tuple[list[Mismatch], collections.Counter]:
    """Mismatches, and the number of observations each rule settled.

    Counter keys: a rule id counts the observations that rule decided;
    "also:<rule>" those it shaped beside the deciding rule; "open:<rule>" those
    the clause leaves open; READING those that rest on a rule of kind reading.
    """
    out: list[Mismatch] = []
    hits: collections.Counter = collections.Counter()
    readings = {r for r, spec in model.rules.items() if spec.kind == "reading"}

    def settled(rule: str, also: tuple[str, ...] = ()) -> None:
        hits[rule] += 1
        for extra in also:
            hits["also:" + extra] += 1
        if rule in readings or not readings.isdisjoint(also):
            hits[READING] += 1

    for name, (want, rule) in prediction.initial.items():
        settled(rule)
        text = seen.initial.get(name)
        value = None if text is None else _decoded(model.stored.get(name) or model.outputs[name], text)
        ftype = model.stored.get(name) or model.outputs[name]
        resolved = _resolve(want, ftype, seen.initial)
        if value is None or resolved is None or not resolved.accepts(ftype, value):
            out.append(Mismatch(rule, None, name, (resolved or want).show(ftype),
                                repr(text), "initial"))

    for k in range(ticks):
        expected = prediction.events.get(k, ())
        actual = seen.events.get(k, {})
        fields = seen.stored.get(k, {})
        for name, ftype in model.outputs.items():
            outs = [o for o in expected if o.field == name] if expected else ()
            got = actual.get(name, ())
            if not outs and not got:
                hits[SILENT] += 1
                continue
            if any(o.presence == OPEN for o in outs):
                for o in outs:
                    hits["open:" + o.rule] += 1
                continue
            pos = 0
            never_rule = None
            for j, o in enumerate(outs):
                if o.presence == NEVER:
                    never_rule = o.rule
                    settled(o.rule)
                    continue
                value = _decoded(ftype, got[pos]) if pos < len(got) else None
                want = _resolve(o.want, ftype, fields)
                ok = value is not None and want is not None and want.accepts(ftype, value)
                if o.presence == MAY:
                    # Absent, or the event a later prediction names: nothing
                    # to check. Present: its value is checked under the rule.
                    later = value is not None and any(
                        resolved.accepts(ftype, value)
                        for n in outs[j + 1:] if n.presence in (MUST, MAY)
                        if (resolved := _resolve(n.want, ftype, fields)) is not None)
                    if pos >= len(got) or (not ok and later):
                        hits["open:" + o.rule] += 1
                        continue
                    settled(o.rule, o.also)
                    if not ok:
                        out.append(Mismatch(o.rule, k, name, (want or o.want).show(ftype) + " or no event",
                                            got[pos], "event"))
                    pos += 1
                    continue
                settled(o.rule, o.also)
                if ok:
                    pos += 1
                else:
                    shown = got[pos] if pos < len(got) else "no event"
                    out.append(Mismatch(o.rule, k, name, (want or o.want).show(ftype), shown, "event"))
                    pos += pos < len(got)
            if pos < len(got):
                rule = never_rule or SILENT
                out.append(Mismatch(rule, k, name, "no event" if not outs else "no further event",
                                    " | ".join(got[pos:]), "event"))
        for name, (want, rule) in prediction.stored.get(k, {}).items():
            ftype = model.stored[name]
            settled(rule)
            text = fields.get(name)
            value = None if text is None else _decoded(ftype, text)
            resolved = _resolve(want, ftype, fields)
            if value is None or resolved is None or not resolved.accepts(ftype, value):
                out.append(Mismatch(rule, k, name, (resolved or want).show(ftype),
                                    repr(text), "stored"))
        for check in prediction.frames.get(k, ()):
            frame = seen.frames.get((check.stream, k))
            item = frame.get(check.item, {}) if frame is not None else {}
            verdict = check.check(item) if frame is not None else False
            if verdict is None:
                hits["open:" + check.rule] += 1
                continue
            settled(check.rule)
            if verdict == check.falsified:
                expected = "violation of " + check.expected if check.falsified else check.expected
                actual = repr(item)[:200] if frame is not None else "no captured frame"
                out.append(Mismatch(check.rule, k, check.item, expected, actual, check.stream))
    return out, hits


# ------------------------------------------------------------ self-check
# A rule the harness cannot fail checks nothing. break_rule() falsifies every
# prediction a rule decides; the run must then report that rule.


def _zero(sf: str):
    if sf == "SFNode":
        return "NULL"
    if sf == "SFString":
        return ""
    if sf == "SFBool":
        return False
    if sf == "SFInt32":
        return 0
    width = SF_WIDTH[sf]
    return 0.0 if width == 1 else tuple(0.0 for _ in range(width))


def _perturbed(ftype: str, value, want: Want):
    """A value of the same type that the rule's tolerance must reject."""
    if ftype.startswith("MF"):
        sf = sf_of(ftype)
        if not value:
            return [_zero(sf)]
        return [_perturbed(sf, value[0], want), *value[1:]]
    if ftype == "SFBool":
        return not value
    if ftype in ("SFString", "SFNode"):
        return value + "?"
    if ftype == "SFInt32":
        return value + 1
    if want.atol is not None and ftype != "SFRotation":
        # Each component moves by at least 20 times its bound.
        bounds = _bounds(want.atol, SF_WIDTH[ftype])
        if SF_WIDTH[ftype] == 1:
            return value + max(1e-3 if ftype in DOUBLES else 1e-6, 20 * bounds[0])
        return tuple(c + 20 * b + 1e-6 for c, b in zip(value, bounds))
    if ftype in DOUBLES:
        return value + max(1e-3, 20 * (want.atol or 0.0))
    if ftype == "SFRotation":
        return (*value[:3], value[3] + 0.02) if any(value[:3]) else (0.0, 0.0, 1.0, 0.02)
    if SF_WIDTH[ftype] == 1:
        return value + _step(want, value)
    return (value[0] + _step(want, value[0]), *value[1:])


def _step(want: Want, x: float) -> float:
    """How far to move one component so that the want's tolerance rejects it."""
    if want.atol is not None:
        return 20 * want.atol + 1e-6
    return 20 * want.tol * max(want.scale, abs(x)) + 1e-6


def _broken(ftype: str, want: Want) -> Want:
    values = tuple(_perturbed(ftype, v, want) for v in want.values)
    # A perturbed alternative must not land on another allowed value.
    values = tuple(v for v in values
                   if not any(same(ftype, v, w, want.tol, want.scale, want.atol)
                              for w in want.values))
    return Want(values, want.tol, want.scale, want.atol)


def _falsify(ftype: str, want: Expectation) -> Expectation | None:
    if isinstance(want, Relative):
        return replace(want, falsified=True)
    broken = _broken(ftype, want)
    return broken if broken.values else None


def break_rule(model: Model, p: Prediction, rule: str) -> int:
    """Falsify what `rule` predicts, in place. Returns how many predictions changed."""
    changed = 0
    for name, (want, r) in list(p.initial.items()):
        if r == rule:
            broken = _falsify(model.stored.get(name) or model.outputs[name], want)
            if broken is not None:
                p.initial[name] = (broken, r)
                changed += 1
    for outs in p.events.values():
        # An open field is not compared in its tick; the tick's other fields are.
        opened = {o.field for o in outs if o.presence == OPEN}
        for i, o in enumerate(outs):
            if o.field in opened or (o.rule != rule and rule not in o.also):
                continue
            if o.presence == NEVER and o.rule == rule:
                # Demand an event the rule forbids.
                outs[i] = Out(o.field, ANY, o.rule, MUST, o.also)
                changed += 1
            elif o.presence in (MUST, MAY):
                broken = _falsify(model.outputs[o.field], o.want)
                if broken is not None:
                    outs[i] = Out(o.field, broken, o.rule, o.presence, o.also)
                    changed += 1
    for fields in p.stored.values():
        for name, (want, r) in list(fields.items()):
            if r == rule:
                broken = _falsify(model.stored[name], want)
                if broken is not None:
                    fields[name] = (broken, r)
                    changed += 1
    for checks in p.frames.values():
        for i, check in enumerate(checks):
            if check.rule == rule:
                checks[i] = replace(check, falsified=True)
                changed += 1
    return changed


def _may_only(p: Prediction, rule: str) -> bool:
    """Whether every prediction `rule` decides is an event the clause allows (MAY)."""
    if any(r == rule for _, r in p.initial.values()):
        return False
    if any(r == rule for fields in p.stored.values() for _, r in fields.values()):
        return False
    if any(check.rule == rule for checks in p.frames.values() for check in checks):
        return False
    return all(o.presence == MAY for outs in p.events.values() for o in outs
               if o.rule == rule or rule in o.also)


def selfcheck_seed(runner: str, model_cls: type[Model], seed: int, batch: int, workdir: Path
                   ) -> tuple[set[str], set[str], set[str]]:
    """Rules whose falsified predictions the run reported; those it did not;
    and, among those, rules that only allow events (MAY) no case sent, which
    nothing can falsify."""
    clock, models = build_cases(model_cls, seed, batch)
    cases = [(f"N{i}", m, m.sends) for i, m in enumerate(models)]
    results = run_scenes(runner, clock, cases, model_cls, workdir, f"{model_cls.__name__}-self-{seed}")
    observed = observe_scenes(cases, results)
    decided, plain = collections.Counter(), []
    for (_, model, sends), seen in zip(cases, observed):
        prediction = model.predict(sends)
        _, hits = compare(model, prediction, seen, clock.ticks)
        decided.update(hits)
        plain.append(prediction)
    caught: set[str] = set()
    tried: set[str] = set()
    for rule in model_cls.rules:
        for (_, model, _), seen, original in zip(cases, observed, plain):
            prediction = original.copy_for_falsification()
            if not break_rule(model, prediction, rule):
                continue
            tried.add(rule)
            mismatches, _ = compare(model, prediction, seen, clock.ticks)
            if any(m.rule == rule or rule in _also_of(prediction, m) for m in mismatches):
                caught.add(rule)
                break
    missed = tried - caught
    unsent = {r for r in missed
              if not (decided[r] or decided["also:" + r]) and all(_may_only(p, r) for p in plain)}
    return caught, missed, unsent


def _also_of(p: Prediction, m: Mismatch) -> tuple[str, ...]:
    if m.tick is None:
        return ()
    return tuple(r for o in p.events.get(m.tick, []) if o.field == m.field for r in o.also)


# ------------------------------------------------------------------ driving

CLOCKS = [(8, 0.0), (16, 0.0), (32, 0.0), (64, 0.0), (16, 3.0), (32, 1024.0),
          (8, 86400.0), (64, 1.0e9), (16, 1.5e9)]


def pick_clock(rng: random.Random, ticks: int = 40,
               clocks: list[tuple[int, float]] | None = None) -> Clock:
    fps, t0 = rng.choice(clocks or CLOCKS)
    return Clock(fps, t0, ticks)


@dataclass
class CaseResult:
    model: str
    seed: int
    index: int
    mismatches: list[Mismatch]
    scene: str = ""
    scenario: str = ""


def build_cases(model_cls: type[Model], seed: int, batch: int) -> tuple[Clock, list[Model]]:
    clock = pick_clock(random.Random(f"{model_cls.__name__}:{seed}:clock"),
                       model_cls.ticks, model_cls.clocks)
    return clock, [model_cls(random.Random(f"{model_cls.__name__}:{seed}:{i}"), clock)
                   for i in range(batch)]


def check_one(runner: str, model: Model, sends: list[Send], workdir: Path, stem: str
              ) -> tuple[list[Mismatch], collections.Counter, str, str]:
    """Run one instance alone on a send list."""
    scene = scene_text([("N", model)])
    scenario = scenario_text(model.clock, [("N", model, sends)])
    result = run_runner(runner, scene, scenario, workdir, stem, case_files("N", model))
    seen = observe(result, "N", set(model.outputs) | set(model.stored))
    mismatches, hits = compare(model, model.predict(sends), seen, model.clock.ticks)
    return mismatches, hits, scene, scenario


def shrink(runner: str, model: Model, rule: str, workdir: Path) -> tuple[list[Send], list[Mismatch], str, str]:
    """The fewest sends that still break `rule` for this instance, alone."""
    sends = list(model.sends)
    mismatches, _, scene, scenario = check_one(runner, model, sends, workdir, "shrink")
    if not any(m.rule == rule for m in mismatches):
        return sends, mismatches, scene, scenario   # only fails beside its neighbours
    i = len(sends) - 1
    while i >= 0:
        trial = sends[:i] + sends[i + 1:]
        try:
            found, _, s, sc = check_one(runner, model, trial, workdir, "shrink")
        except RunnerError:
            found = []
        if any(m.rule == rule for m in found):
            sends, mismatches, scene, scenario = trial, found, s, sc
        i -= 1
    return sends, mismatches, scene, scenario


def run_scenes(runner: str, clock: Clock, cases: list[tuple[str, Model, list[Send]]],
               model_cls: type[Model], workdir: Path, stem: str) -> list[dict]:
    """The runner's result for each case: one scene for the seed, or, for a solo
    model, one scene per case named <stem>-<index>."""
    if not model_cls.solo:
        scene = scene_text([(n, m) for n, m, _ in cases])
        result = run_runner(runner, scene, scenario_text(clock, cases), workdir, stem,
                            scene_files(cases))
        check_backends(model_cls, result)
        return [result] * len(cases)
    results = [
        run_runner(runner, scene_text([(name, model)]),
                   scenario_text(clock, [(name, model, sends)]), workdir, f"{stem}-{i}",
                   case_files(name, model))
        for i, (name, model, sends) in enumerate(cases)
    ]
    for result in results:
        check_backends(model_cls, result)
    return results


def check_backends(model_cls: type[Model], result: dict) -> None:
    """Raise Skipped when the runner reports it was built without a backend
    the model requires (its result names each: "physics", "scriptEngine")."""
    missing = [b for b in model_cls.requires if not result.get(b, False)]
    if missing:
        raise Skipped(f"the runner was built without {' or '.join(missing)}")


def run_seed(runner: str, model_cls: type[Model], seed: int, batch: int, workdir: Path
             ) -> tuple[list[CaseResult], collections.Counter]:
    clock, models = build_cases(model_cls, seed, batch)
    cases = [(f"N{i}", m, m.sends) for i, m in enumerate(models)]
    scenes = run_scenes(runner, clock, cases, model_cls, workdir, f"{model_cls.__name__}-{seed}")
    results: list[CaseResult] = []
    hits: collections.Counter = collections.Counter()
    observed = observe_scenes(cases, scenes)
    for i, ((_, model, sends), seen) in enumerate(zip(cases, observed)):
        mismatches, case_hits = compare(model, model.predict(sends), seen, clock.ticks)
        hits.update(case_hits)
        if mismatches:
            results.append(CaseResult(model_cls.__name__, seed, i, mismatches))
    return results, hits


def scratch() -> tempfile.TemporaryDirectory:
    return tempfile.TemporaryDirectory(prefix="spec-models-")
