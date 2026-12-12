# Shared inputs and assertions for the spec-model checks.
from __future__ import annotations

import random

import pytest

from tests import spec_models
from tests.spec_models import framework as fw
from tests.spec_models import lighting
from tests.spec_models.lighting import Frame, Light, LitFace

MODELS = spec_models.all_models()
CLOCK = fw.Clock(16, 0.0, 40)
PIXEL_MODELS = spec_models.all_pixel_models()


def instance(cls: type[fw.Model], seed: int = 0) -> fw.Model:
    return cls(random.Random(f"{cls.__name__}:{seed}"), CLOCK)


class Probe(fw.Model):
    """A stand-in node: echoes one float, stores one integer."""

    node = "Probe"
    outputs = {"out": "SFFloat"}
    stored = {"kept": "SFInt32"}
    rules = {"echo": fw.Rule("4.4.8.3", "The value sent is the value received."),
             "quiet": fw.Rule("4.4.8.3", "FALSE sends nothing."),
             "keep": fw.Rule("4.4.2.2", "The field keeps its value."),
             "maybe": fw.Rule("4.4.8.3", "The clause allows an event or none; one sent "
                              "carries the value."),
             "either": fw.Rule("4.4.8.3", "The clause leaves the events open.", "open")}

    def configure(self, rng) -> None:
        pass

    def predict(self, sends) -> fw.Prediction:
        return probe_prediction()


def probe_prediction() -> fw.Prediction:
    p = fw.Prediction()
    p.initial["kept"] = (fw.exact(3), "keep")
    p.emit(0, "out", fw.exact(1.5), "echo")
    p.emit(1, "out", fw.ANY, "quiet", fw.NEVER)
    p.emit(2, "out", fw.exact(2.0), "maybe", fw.MAY)
    p.emit(3, "out", fw.ANY, "either", fw.OPEN)
    p.store(1, "kept", fw.exact(4), "keep")
    return p


def value(want: fw.Want):
    assert len(want.values) == 1
    return want.values[0]


def outs_at(p: fw.Prediction, tick: int, field: str) -> list[tuple]:
    return [(o.want.values, o.rule, o.presence) for o in p.events.get(tick, []) if o.field == field]


ORIGIN, NORMAL = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0)
DIFFUSE, WARM = (0.8, 0.6, 0.4), (1.0, 0.5, 0.25)
RED, GREEN, BLUE, GREY = (255, 0, 0), (0, 255, 0), (0, 0, 255), (128, 128, 128)

ALL_LIGHT_FIELDS = frozenset({
    "color", "intensity", "ambientIntensity", "on", "global", "direction", "location",
    "attenuation", "radius", "beamWidth", "cutOffAngle"})


def plain(**changes) -> LitFace:
    """A face in the z = 0 plane seen head on from (0, 0, 4), with nothing else set."""
    m = LitFace(random.Random(0))
    m.fov, m.eye, m.view = 1.0, (0.0, 0.0, 4.0), lighting.IDENTITY
    m.sky = (0.25, 0.5, 0.75)
    m.headlight, m.headlight_given = False, True
    m.group, m.half = Frame(), 40.0
    m.solid, m.ccw, m.flipped, m.explicit_normal = True, True, False, False
    m.material = "phong"
    m.diffuse, m.emissive, m.specular = DIFFUSE, (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
    m.shininess, m.ambient = 0.25, 0.5
    m.material_given = frozenset({"diffuseColor", "emissiveColor", "specularColor", "shininess",
                                  "ambientIntensity"})
    m.vertex_colour, m.lights, m.fog = None, [], None
    m.samples = [(32, 32)]
    for name, value in changes.items():
        setattr(m, name, value)
    m._edges = {}
    return m


def sun(direction=(0.0, 0.0, -1.0), **changes) -> Light:
    """A directional light of intensity 0.5 and colour WARM beside the Shape."""
    fields = dict(color=WARM, intensity=0.5, direction=direction, place="sibling",
                  given=ALL_LIGHT_FIELDS)
    return Light("DirectionalLight", **{**fields, **changes})


def approx(values, tol: float = 1e-9):
    return pytest.approx(tuple(values), abs=tol)
