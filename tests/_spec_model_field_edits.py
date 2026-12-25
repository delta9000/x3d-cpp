# Hand-worked values for the models of single fields and of the nodes that events swap.
from __future__ import annotations

import math
import random

from tests.spec_models import (
    dis_network,
    geospatial_metadata,
    hanim,
    nurbs_set,
    particles,
    rendered_texture,
    scripting,
    shader_events,
    sound_graph,
    statements,
)
from tests.spec_models import framework as fw


def sent(p: fw.Prediction, name: str) -> dict[int, object]:
    """The values that a prediction expects from one output, by tick."""
    return {tick: out.want.values[0] for tick, events in p.events.items() for out in events
            if out.field == name and out.presence == fw.MUST and out.want is not fw.ANY}


def test_a_rendered_texture_numbers_its_files_18_4_7() -> None:
    model = rendered_texture.RenderedOutput(random.Random(0), fw.Clock(32, 0.0, 16))
    model.urls, model.replace, model.single = ["shot.png", "out.d/shot"], False, False
    model.limit, model.interval = 2, 3
    p = model.predict([])
    # Images at frames 0 and 3 fill the series, which is over in the frame after.
    saves = {k: checks[0].expected for k, checks in p.frames.items() if checks[0].expected == "saved"}
    assert list(saves) == [0, 3]
    assert p.frames[3][1].check({"urls": ["shot2.png", "out.d/shot2"]})
    assert not p.frames[3][1].check({"urls": ["shot.png2", "out2.d/shot"]})
    assert sent(p, "T.isActive") == {0: True, 4: False}


def test_the_patches_of_a_set_share_the_finest_division_27_4_8() -> None:
    model = nurbs_set.NurbsSetTessellation(random.Random(0), fw.Clock(8, 0.0, 12))
    model.steps, model.first, model.scale = {"A": (2, 3), "B": (5, 1), "C": (4, 4)}, ["A"], 1.0
    p = model.predict([fw.act(2, "send {name}_G.addGeometry {name}_B"),
                       fw.Send(4, "G.tessellationScale", "SFFloat", 2.0),
                       fw.act(6, "send {name}_G.removeGeometry {name}_B")])

    def corners(tick: int, patch: str) -> int:
        check = next(c for c in p.frames[tick] if c.item == "S" + patch)
        return next(n for n in range(6, 2000, 6) if check.check({"vertices": n}))

    # Two triangles a step: 3 by 3, then 5 by 5, then 10 by 10, and 3 doubled without B.
    assert [corners(t, "A") for t in (0, 2, 4, 6)] == [54, 150, 600, 216]
    assert [corners(t, "B") for t in (0, 2, 4, 6)] == [30, 150, 600, 30]
    assert corners(6, "C") == 96


def test_a_sound_plays_the_movie_in_source_16_4_17() -> None:
    model = sound_graph.MovieSound(random.Random(0), fw.Clock(125, 0.0, 12))
    model.first, model.gain = "A", {"A": 2, "B": -1}
    sends = [fw.act(6, "send {name}.source {name}_B"), fw.act(8, "send {name}.source NULL")]
    sends += [fw.Send(t, "samples", "act", "samples") for t in (5, 6, 8)]
    p = model.predict(sends)
    # 2/8, then -1 times -1/16, with half the power in either speaker.
    for tick, level in ((5, 0.25), (6, 0.0625), (8, 0.0)):
        side = [level * math.sqrt(0.5)] * 64
        assert p.frames[tick][0].check({"left": side, "right": side})


def test_a_mesh_at_a_site_moves_with_its_displacer_26_3_6() -> None:
    model = hanim.HAnimReference(random.Random(0), fw.Clock(8, 0.0, 12))
    still = hanim.Pose()
    model.humanoid, model.parent, model.child = still, hanim.Pose((1.0, 0.0, 0.0)), hanim.Pose((0.0, 2.0, 0.0))
    model.points = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)]
    model.spot = hanim.Pose((0.0, 0.0, 3.0))
    model.spot_offsets, model.spot_weight = (((1,), ((0.0, 0.0, 4.0),)),), 0.5
    checks = {(c.item, c.rule, c.expected.split(" ")[0]): c for c in model.predict([]).frames[0]}
    assert checks["Patch", "limits", "origin"].check({"origin": [1, 2, 3]})
    assert checks["Patch", "site-mesh", "boundsMax"].check({"boundsMax": [1, 1, 2]})
    assert checks["Face@2", "lists", "drawn"].check({}) and not checks["Face@2", "lists", "drawn"].check({"origin": []})


def test_a_particle_steps_through_the_texture_ramp_40_4_5() -> None:
    model = particles.ParticleDrawing(random.Random(0), fw.Clock(8, 0.0, 18))
    model.kind, model.keys = "LINE", [0.0, 2.5]
    model.coordinates = [[(0.0, 0.0), (0.25, 0.0)], [(0.5, 0.0), (0.75, 1.0)]]
    first, second = [0.0, 0.0, 0.25, 0.0, 0.0, 0.0, 0.0, 0.0], [0.5, 0.0, 0.75, 1.0, 0.0, 0.0, 0.0, 0.0]
    # The second key is at 2.5 / 8 = 0.3125 seconds, and nothing is blended.
    assert model.sequenced({"particles": {"ages": [0.25, 0.375], "texCoords": [first, second]}})
    assert not model.sequenced({"particles": {"ages": [0.25, 0.375], "texCoords": [first, first]}})
    assert model.sequenced({"particles": {"ages": [], "texCoords": []}}) is None


def test_metadata_draws_no_shape_that_the_scene_lacks_25_3_5() -> None:
    model = geospatial_metadata.GeoMetadataData(random.Random(0), fw.Clock(8, 0.0, 8))
    model.scene, model.data = ["A"], ["A", "B", "C"]
    p = model.predict([fw.act(3, "send {name}_Info.data {name}_B")])
    for tick in (0, 3):
        assert [c.item for c in p.frames[tick] if not c.check({})] == ["A"]


def test_a_script_reload_starts_afresh_29_3_1() -> None:
    model = scripting.ScriptReload(random.Random(0), fw.Clock(4, 0.0, 32))
    model.start, model.kept, model.every, model.limit, model.first = 5, 10, 4, 9.0, 0
    p = model.predict([fw.Send(k, "S.add", "SFInt32", k) for k in (1, 3, 5, 9, 13)])
    assert sent(p, "S.ready") == {4: 5, 8: 5}       # the reload due at 12 is past the limit
    # 1, 1 + 3, a new program's 5, another's 9, and 9 + 13.
    assert sent(p, "S.sum") == {1: 1, 3: 4, 5: 5, 9: 9, 13: 22}
    assert sent(p, "S.seen") == {1: 10, 3: 11, 5: 10, 9: 10, 13: 19}


def test_an_anchor_passes_its_url_and_parameter_on_9_4_1() -> None:
    model = statements.AnchorLink(random.Random(0), fw.Clock(8, 0.0, 24))
    model.entries = ("page.html",)
    model.start = {**model.start, "parameter": ("target=_blank",), "load": False}
    p = model.predict([fw.act(1, "pointer 0 0 10 0 0 -1"), fw.act(1, "button 1"), fw.act(2, "button 0"),
                       fw.act(5, "button 0")])
    assert sent(p, "Link.activated") == {2: ["page.html"]}
    assert sent(p, "Link.activated.parameter") == {2: ["target=_blank"]}


def test_an_entity_model_is_read_on_joining_and_on_refresh_9_3_2() -> None:
    model = dis_network.MappedModelRefresh(random.Random(0), fw.Clock(8, 0.0, 16))
    model.load, model.every, model.limit = True, 3, 6.5
    joined = [s for s in model.sends if s.value.startswith("pdu")][:1]
    assert joined
    at = joined[0].tick
    frames = model.predict(joined).frames
    assert [t - at for t in frames if frames[t][0].check({"urls": ["N0-model.x3d"]})] == [0, 3, 6]
    model.load = False
    assert all(checks[0].check({"urls": []}) for checks in model.predict(joined).frames.values())


def test_the_first_shader_that_can_run_is_used_31_2_2_3() -> None:
    model = shader_events.ShaderEvents(random.Random(0), fw.Clock(8, 0.0, 24))
    model.order, model.first = ["K", "C", "P"], 0
    model.languages = {"K": "HLSL", "C": "GLSL", "P": "GLSL"}
    source = shader_events.fragment(2)
    p = model.predict([fw.Send(3, "F.sourceCode", "SFString", source), fw.Send(5, "C.activate", "SFBool", True)])
    # The ComposedShader has no fragment source until it is linked again.
    assert sent(p, "P.isSelected") == {0: True, 5: False}
    assert sent(p, "C.isSelected") == {5: True}
    assert sent(p, "C.isValid") == {0: False, 5: True}
    assert p.frames[4][0].check({"program": {"stages": {"FRAGMENT": shader_events.fragment(1)}}})
    assert p.frames[5][0].check({"program": {"stages": {"FRAGMENT": source}}})
