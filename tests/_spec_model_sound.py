from __future__ import annotations

import math
import random

import pytest

from tests._spec_test_detail import outs_at
from tests.spec_models import framework as fw
from tests.spec_models import (
    sound,
)


def test_clip_cycle_uses_pitch_and_ignores_changes_while_active() -> None:
    clock = fw.Clock(8, 0.0, 36)
    model = sound.AudioClipTimeline(random.Random(0), clock)
    model.start_tick = 4
    model.kind, model.duration, model.initial_pitch = "finite", 1.0, 1.0
    model.stop_tick = model.pause_tick = None
    p = model.predict([fw.Send(1, "Clip.pitch", "SFFloat", 2.0),
                       fw.Send(5, "Clip.pitch", "SFFloat", 4.0)])
    assert outs_at(p, 0, "Clip.duration_changed") == [((1.0,), "duration", fw.MUST)]
    assert outs_at(p, 4, "Clip.isActive") == [((True,), "activate", fw.MUST)]
    assert outs_at(p, 5, "Clip.pitch") == []
    assert p.stored[5]["Clip.pitch"][0].values == (2.0,)
    assert outs_at(p, 8, "Clip.isActive") == [((False,), "cycle", fw.MUST)]


def test_sound_ray_from_focus_and_decibel_attenuation() -> None:
    assert sound.ellipsoid_radius(10, 5, 1) == pytest.approx(10)
    assert sound.ellipsoid_radius(10, 5, -1) == pytest.approx(5)
    assert sound.ellipsoid_radius(10, 5, 0) == pytest.approx(20 / 3)
    inner, outer = (2, 1), (10, 5)
    assert sound.sound_attenuation(6, 1, inner, outer) == pytest.approx(1 / math.sqrt(10))
    assert sound.sound_attenuation(3, -1, inner, outer) == pytest.approx(1 / math.sqrt(10))
    assert sound.sound_attenuation(1.5, 0, inner, outer) == pytest.approx(10 ** (-1 / 32))
    assert sound.sound_attenuation(11, 1, inner, outer) == 0


def test_spatial_sound_distance_curves_at_three_reference_distances() -> None:
    assert sound.spatial_attenuation("LINEAR", 6, 2, 10, 1) == pytest.approx(0.5)
    assert sound.spatial_attenuation("INVERSE", 6, 2, 10, 1) == pytest.approx(1 / 3)
    assert sound.spatial_attenuation("EXPONENTIAL", 6, 2, 10, 2) == pytest.approx(1 / 9)
