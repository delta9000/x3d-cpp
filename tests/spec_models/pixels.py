"""Pixel models: a clause's rendering equations as predicted pixel colours.

A pixel model draws a random scene whose geometry is known in closed form,
predicts the colour of chosen pixels from the clause equations, and the
harness compares them with the image a renderer writes. A pixel checks a rule
when falsifying that rule would change the pixel by more than the tolerance,
so every count names a prediction the rule really decided.

Format and rules: docs/wiki/reference/spec-models/index.md.
"""

from __future__ import annotations

import collections
import random
import re
import subprocess
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

from .framework import Rule, RunnerError

SIZE = 64               # images are SIZE x SIZE pixels
TOLERANCE = 1.02        # in 8-bit steps: quantisation plus single-precision rounding
SENSITIVE = 2.5         # a falsified rule must move a pixel this far to count
EXACT = TOLERANCE       # the tolerance of a renderer that computes in floating point


def set_tolerance(steps: float) -> None:
    """Compare at `steps` 8-bit steps: for a renderer with fixed-point stages.

    A renderer that filters 8-bit textures or blends in an 8-bit framebuffer
    rounds once more before the output; it cannot hold EXACT. The tolerance
    stays below SENSITIVE, so every rule that is credited is still decided.
    """
    global TOLERANCE
    if not EXACT <= steps < SENSITIVE:
        raise ValueError(f"tolerance must be at least {EXACT} and below {SENSITIVE} steps")
    TOLERANCE = steps


@dataclass(frozen=True)
class Pixel:
    """The predicted colour of one pixel, rows counted from the top."""

    x: int
    y: int
    rgb: tuple[float, float, float] | None      # None: the clause leaves it open
    reading: bool = False


class PixelModel:
    """Base of every pixel model. A subclass fills these in."""

    rules: dict[str, Rule] = {}
    covers: dict[str, tuple[str, ...]] = {}     # node -> fields the model decides
    requires: tuple[str, ...] = ()              # backends the model needs, as Model.requires

    def __init__(self, rng: random.Random):
        self.configure(rng)

    def configure(self, rng: random.Random) -> None:
        raise NotImplementedError

    def scene(self) -> str:
        raise NotImplementedError

    def files(self) -> dict[str, bytes]:
        """Resources the renderer loads beside the generated scene."""
        return {}

    def pixels(self) -> list[tuple[int, int]]:
        """The pixels this case samples."""
        raise NotImplementedError

    def colour(self, x: int, y: int, broken: str | None = None):
        """The colour of a pixel as (r, g, b) in [0, 1], or None when open.

        With `broken`, the colour a renderer that gets that rule wrong would
        show.
        """
        raise NotImplementedError

    def simpler(self) -> list["PixelModel"]:
        """Variants of this case with one feature removed, for shrinking."""
        return []


def read_ppm(path: Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", data)
    if not m:
        raise RunnerError(f"{path.name} is not a binary PPM")
    w, h = int(m.group(1)), int(m.group(2))
    body = data[m.end():]
    if len(body) != w * h * 3:
        raise RunnerError(f"{path.name} holds {len(body)} bytes, expected {w * h * 3}")
    return w, h, body


def render(renderer: str, scene: str, workdir: Path, stem: str) -> bytes:
    """The SIZE x SIZE image a renderer writes for a scene, as RGB bytes."""
    scene_path, image_path = workdir / f"{stem}.x3d", workdir / f"{stem}.ppm"
    scene_path.write_text(scene)
    image_path.unlink(missing_ok=True)
    try:
        proc = subprocess.run([renderer, str(scene_path), "-o", str(image_path),
                               "-w", str(SIZE), "-H", str(SIZE)],
                              capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired as e:
        raise RunnerError("the renderer did not finish within 120 s") from e
    if proc.returncode != 0 or not image_path.exists():
        raise RunnerError(f"the renderer exited {proc.returncode}: {proc.stderr.strip()[:400]}")
    w, h, body = read_ppm(image_path)
    if (w, h) != (SIZE, SIZE):
        raise RunnerError(f"the renderer wrote {w}x{h}, expected {SIZE}x{SIZE}")
    return body


def steps(rgb) -> tuple[float, float, float]:
    """A colour in 8-bit steps, saturated as a display shows it."""
    return tuple(255.0 * min(1.0, max(0.0, c)) for c in rgb)


def distance(a, b) -> float:
    """The largest channel difference of two colours in 8-bit steps."""
    return max(abs(x - y) for x, y in zip(a, b))


@dataclass
class PixelMismatch:
    x: int
    y: int
    expected: tuple[float, float, float]
    actual: tuple[int, int, int]
    rules: tuple[str, ...]          # rules this pixel checks
    explained_by: tuple[str, ...] = ()  # of those, rules whose falsified colour the image shows

    def line(self) -> str:
        want = " ".join(f"{c:.1f}" for c in self.expected)
        got = " ".join(str(c) for c in self.actual)
        return (f"pixel ({self.x}, {self.y}): expected {want}, got {got}  "
                f"[{', '.join(self.rules) or 'no rule'}]")


@dataclass
class Checked:
    mismatches: list[PixelMismatch] = field(default_factory=list)
    hits: collections.Counter = field(default_factory=collections.Counter)
    # Rules whose falsified prediction this image rejects at some pixel, and
    # rules it could not tell from the truth at a pixel that checks them.
    caught: set[str] = field(default_factory=set)
    missed: set[str] = field(default_factory=set)


READING, OPEN, PIXELS = "#reading", "#open", "#pixels"


def compare(model: PixelModel, image: bytes) -> Checked:
    """Differences between the image and the model, and what each pixel checked."""
    out = Checked()
    for x, y in model.pixels():
        want = model.colour(x, y)
        if want is None:
            out.hits[OPEN] += 1
            continue
        want = steps(want)
        i = (y * SIZE + x) * 3
        got = tuple(image[i:i + 3])
        checks, explained_by = [], []
        for rule in model.rules:
            wrong = model.colour(x, y, broken=rule)
            if wrong is None:
                continue
            wrong = steps(wrong)
            if distance(wrong, want) > SENSITIVE:
                checks.append(rule)
                if distance(wrong, got) > TOLERANCE:
                    out.caught.add(rule)
                else:
                    out.missed.add(rule)
                    explained_by.append(rule)
        out.hits[PIXELS] += 1
        if any(model.rules[rule].kind == "reading" for rule in checks):
            out.hits[READING] += 1
        for rule in checks:
            out.hits[rule] += 1
        if distance(want, got) > TOLERANCE:
            out.mismatches.append(
                PixelMismatch(x, y, want, got, tuple(checks), tuple(explained_by)))
    return out


def build_cases(model_cls: type[PixelModel], seed: int, batch: int) -> list[PixelModel]:
    return [model_cls(random.Random(f"{model_cls.__name__}:{seed}:{i}")) for i in range(batch)]


def case_files(model: PixelModel) -> dict[str, bytes]:
    files = model.files()
    for name in files:
        if not name or name in {".", ".."} or "/" in name or "\\" in name:
            raise ValueError(f"{type(model).__name__}.files: {name!r} is not a plain filename")
    return files


def check_case(renderer: str, model: PixelModel, workdir: Path, stem: str) -> tuple[Checked, str]:
    files = case_files(model)
    scene = model.scene()
    if not files:
        return compare(model, render(renderer, scene, workdir, stem)), scene
    with tempfile.TemporaryDirectory(dir=workdir, prefix=stem + "-") as directory:
        case_dir = Path(directory)
        for name, data in files.items():
            (case_dir / name).write_bytes(data)
        return compare(model, render(renderer, scene, case_dir, stem)), scene


@dataclass
class PixelCase:
    """A case whose image differs from the model."""

    model: str
    seed: int
    index: int
    checked: Checked


def run_seed(renderer: str, model_cls: type[PixelModel], seed: int, batch: int, workdir: Path
             ) -> tuple[list[PixelCase], Checked]:
    """Render every case of a seed: the differing cases, and the seed's counts."""
    differing: list[PixelCase] = []
    total = Checked()
    for i, model in enumerate(build_cases(model_cls, seed, batch)):
        found, _ = check_case(renderer, model, workdir, f"{model_cls.__name__}-{seed}-{i}")
        total.hits.update(found.hits)
        total.caught |= found.caught
        total.missed |= found.missed
        if found.mismatches:
            differing.append(PixelCase(model_cls.__name__, seed, i, found))
    return differing, total


def shrink(renderer: str, model: PixelModel, workdir: Path) -> tuple[PixelModel, Checked, str]:
    """The simplest variant of a case that still differs from the renderer."""
    best, (found, scene) = model, check_case(renderer, model, workdir, "shrink")
    progress = bool(found.mismatches)
    while progress:
        progress = False
        for candidate in best.simpler():
            try:
                trial, text = check_case(renderer, candidate, workdir, "shrink")
            except RunnerError:
                continue
            if trial.mismatches:
                best, found, scene, progress = candidate, trial, text, True
                break
    return best, found, scene
