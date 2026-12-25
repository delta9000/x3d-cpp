# Hand-worked values for the url, sound graph, child list and NURBS texture models.
from __future__ import annotations

import math
import random

import pytest

from tests.spec_models import child_edits, sound_graph, url_media
from tests.spec_models import framework as fw
from tests.spec_models.nurbs_surfaces import NurbsPatchSurface

AUDIO_CLOCK = fw.Clock(125, 0.0, 12)


def constant_block(level: float) -> dict:
    return {"left": [level] * 64, "right": [level] * 64}


def test_a_file_is_read_again_until_the_refresh_limit_9_3_2() -> None:
    model = url_media.ImageTextureRefresh(random.Random(0), fw.Clock(8, 0.0, 28))
    model.every, model.limit, model.load, model.missing = 3, 6.5, True, False
    frames = {tick: checks[0] for tick, checks in model.predict([]).frames.items()}
    read, idle = {"urls": ["N0-a.dds"]}, {"urls": []}
    # Read at once and after 3 and 6 ticks. The read due at 9 is past the limit.
    assert [t for t in range(12) if frames[t].check(read)] == [0, 3, 6]
    assert [t for t in range(12) if frames[t].check(idle)] == [1, 2, 4, 5, 7, 8, 9, 10, 11]
    assert frames[9].rule == "limit"


def test_a_movie_played_backwards_starts_at_its_end_18_4_2() -> None:
    model = url_media.MoviePicture(random.Random(0), fw.Clock(8, 0.0, 40))
    model.length, model.start, model.stop, model.speed, model.loop = 6, 3, None, -1.0, False
    model.loaded, model.enabled, model.off, model.seconds = True, True, None, 0.75
    p = model.predict([])
    # Two ticks after its start it is a quarter of a second before its end.
    assert p.frames[5][0].check({"time": 0.5})
    assert not p.frames[5][0].check({"time": 0.25})
    assert [o.want.values for o in p.events[3]] == [(True,)]
    assert [(o.want.values, o.rule) for o in p.events[9]] == [((False,), "cycle")]


def test_a_sound_mixes_the_children_it_is_given_16_4_17() -> None:
    model = sound_graph.SoundChildren(random.Random(0), AUDIO_CLOCK)
    model.first = ("A", "C")
    sends = [fw.act(5, "send {name}.children {name}_B")]
    sends += [fw.Send(t, "samples", "act", "samples") for t in (4, 5)]
    p = model.predict(sends)
    # 1/8 + 1/2, then 1/4, each with half its power in either speaker.
    assert p.frames[4][0].check(constant_block(0.625 * math.sqrt(0.5)))
    assert p.frames[5][0].check(constant_block(0.25 * math.sqrt(0.5)))
    assert not p.frames[5][0].check(constant_block(0.625 * math.sqrt(0.5)))


def test_a_raised_priority_takes_the_voice_of_the_lowest_16_2_2() -> None:
    model = sound_graph.VoiceLimit(random.Random(0), AUDIO_CLOCK)
    model.priority = {"A": 0.5, "B": 0.375, "C": 0.25, "D": 0.0}
    model.starts = dict.fromkeys("ABCD", 0)
    sends = [fw.Send(3, "D.priority", "SFFloat", 0.4)]
    sends += [fw.Send(t, "samples", "act", "samples") for t in (2, 3)]
    p = model.predict(sends)
    assert [c.rule for c in p.frames[2]] == ["heard", "heard", "dropped", "dropped"]
    assert [c.rule for c in p.frames[3]] == ["heard", "dropped", "dropped", "heard"]


def test_a_group_draws_the_children_events_leave_it_10_2_1() -> None:
    model = child_edits.CADLayerEdits(random.Random(0), fw.Clock(8, 0.0, 12))
    model.first = ["A", "B"]
    p = model.predict([fw.act(2, "send {name}_G.addChildren {name}_B {name}_C"),
                       fw.act(4, "send {name}_G.removeChildren {name}_A {name}_D"),
                       fw.act(6, "send {name}_G.children {name}_D")])

    def drawn(tick: int) -> str:
        return "".join(c.item[-1] for c in p.frames[tick] if c.check({"item": 1}))

    assert [drawn(t) for t in (1, 2, 4, 6)] == ["AB", "ABC", "BC", "D"]


def test_a_weighted_texture_corner_draws_the_coordinates_to_it_27_4_12() -> None:
    model = NurbsPatchSurface(random.Random(0))
    model.corners = ((0.0, 0.0), (3.0, 3.0), (0.0, 6.0), (3.0, 9.0))
    model.corner_weights = (1.0, 2.0, 1.0, 2.0)
    assert model.mapped(0.5, 0.0) == pytest.approx((2.0, 2.0))
    # (0 + 6 + 0 + 6) / 6 and (0 + 6 + 6 + 18) / 6.
    assert model.mapped(0.5, 0.5) == pytest.approx((2.0, 5.0))
