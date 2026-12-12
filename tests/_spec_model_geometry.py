from __future__ import annotations

import math

import pytest

from tests._spec_test_detail import instance, value
from tests.spec_models import _pointing_detail as pointing
from tests.spec_models import (
    nurbs,
    text,
)
from tests.spec_models import x3dmath as xm


def test_text_length_and_maxextent_use_the_major_axis() -> None:
    natural = [(1.0, 2.0), (1.0, 4.0), (1.0, 6.0)]
    # Vertical: requested 8, the second line keeps 4, and the missing
    # third length keeps 6. maxExtent 4 halves every major dimension.
    lines = text.ExpectedLines(1, 3, (8.0, 0.0), 4.0)
    assert value(lines(natural, natural)) == [(1.0, 4.0), (1.0, 2.0), (1.0, 3.0)]


def test_text_block_spacing_and_minor_alignment() -> None:
    font = text.Font(True, True, True, 2.0, 1.5, ("", "MIDDLE"))
    block = text.ExpectedBlock(font)
    # Three horizontal lines of height 2 have baselines 3 apart.
    size = value(block([(2.0, 2.0), (3.0, 2.0), (4.0, 2.0)]))
    assert size == (4.0, 8.0)
    assert value(text.ExpectedOrigin(font)(size, (0.0, 0.0, 0.0))) == (0.0, 4.0, 0.0)


def test_text_vertical_alignment_uses_both_direction_flags() -> None:
    font = text.Font(False, False, False, 1.0, 1.0, ("END", "BEGIN"))
    # Columns advance left. The first column's right edge is 0. Characters
    # advance upwards, so END puts the top of every column at 0.
    assert value(text.ExpectedOrigin(font)((5.0, 6.0), (0.0, 0.0, 0.0))) == (-5.0, 0.0, 0.0)


def test_nurbs_curve_point_and_tangent_27_2_3() -> None:
    # A quadratic with clamped knots is the Bezier arc (1-t)^2 P0 + 2t(1-t) P1 + t^2 P2.
    pts, ones = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (1.0, 1.0, 0.0)], [1.0, 1.0, 1.0]
    U = [0.0, 0.0, 0.0, 1.0, 1.0, 1.0]
    C, dC = nurbs.curve_at(pts, ones, U, 3, 0.5)
    assert C == pytest.approx((0.75, 0.25, 0.0))
    assert xm.normalize(dC) == pytest.approx(xm.normalize((1.0, 1.0, 0.0)))   # (P1-P0) + (P2-P1)
    assert xm.normalize(nurbs.curve_at(pts, ones, U, 3, 0.0)[1]) == pytest.approx((1.0, 0.0, 0.0))
    # Homogeneous control points (finding NRB-4): the middle point is w (1, 1),
    # and the curve is the unit quarter circle.
    w = math.sqrt(0.5)
    arc = [(1.0, 0.0, 0.0), (w, w, 0.0), (0.0, 1.0, 0.0)]
    assert nurbs.curve_at(arc, [1.0, w, 1.0], U, 3, 0.5)[0] == pytest.approx((w, w, 0.0))
    # 27.4.7: the fraction is the knot parameter, so knots on [0, 2] and a
    # fraction of 1 give half of a straight segment.
    line = [(0.0, 0.0, 0.0), (4.0, 0.0, 0.0)]
    assert nurbs.curve_at(line, [1.0, 1.0], [0.0, 0.0, 2.0, 2.0], 2, 1.0)[0] == pytest.approx(
        (2.0, 0.0, 0.0))
    assert nurbs.clamp_to_domain([0.0, 0.0, 2.0, 2.0], 2, 1, 3.0) == (2.0, True)


def test_nurbs_knot_vectors_27_2_3() -> None:
    assert nurbs.knot_candidates([], 3, 3) == (
        [[0.0, 0.0, 0.0, 1.0, 1.0, 1.0], [0.0, 0.2, 0.4, 0.6, 0.8, 1.0]], True)
    assert nurbs.knot_candidates([0.0, 0.0, 1.0, 1.0], 2, 2) == ([[0.0, 0.0, 1.0, 1.0]], False)
    assert nurbs.knot_candidates([1.0, 0.0, 1.0, 1.0], 2, 2) is None            # decreasing
    assert nurbs.knot_candidates([0.0, 1.0, 1.0, 1.0, 2.0, 3.0], 3, 3) is None   # interior run of 3
    assert nurbs.snap_to_knot([0.0, 0.0, 0.8, 1.0, 1.0], 1, 3, xm.f32(0.8)) == 0.8


def test_nurbs_surface_point_and_ccw_normal_27_4_9() -> None:
    quad = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (1.0, 1.0, 0.0)]
    U = [0.0, 0.0, 1.0, 1.0]
    S, Su, Sv = nurbs.surface_at(quad, [1.0] * 4, U, U, 2, 2, 2, 2, 0.25, 0.75)
    assert S == pytest.approx((0.25, 0.75, 0.0))
    # The quad (u,v), (u-1,v), (u-1,v-1), (u,v-1) runs counter-clockwise seen
    # from +Z, so that is the normal's side.
    assert xm.normalize(nurbs.cross(Su, Sv)) == pytest.approx((0.0, 0.0, 1.0))
    w = math.sqrt(0.5)
    turns = nurbs.Turns((nurbs.rotation_onto((0.0, 0.0, 1.0), (1.0, 0.0, 0.0)),))
    assert turns.accepts("SFRotation", (0.0, 1.0, 0.0, math.pi / 2))
    assert turns.accepts("SFRotation", (w, 0.0, w, math.pi))     # another roll, same tangent
    assert not turns.accepts("SFRotation", (1.0, 0.0, 0.0, math.pi / 2))


def test_box_texture_coordinates_13_3_1() -> None:
    tc = pointing.box_texcoord
    half = (1.0, 2.0, 0.5)
    # Front (+Z), seen from +Z with +Y up: s follows +X, t follows +Y.
    assert tc((0.5, -1.0, 0.5), half, (2, 1)) == pytest.approx((0.75, 0.25))
    # Back (-Z), seen from -Z: s follows -X.
    assert tc((0.5, -1.0, -0.5), half, (2, -1)) == pytest.approx((0.25, 0.25))
    # Right (+X), seen from +X: s follows -Z.
    assert tc((1.0, 0.0, 0.25), half, (0, 1)) == pytest.approx((0.25, 0.5))
    # Left (-X), seen from -X: s follows +Z.
    assert tc((-1.0, 0.0, 0.25), half, (0, -1)) == pytest.approx((0.75, 0.5))
    # Top (+Y), seen from above with -Z up: s follows +X, t follows -Z.
    assert tc((-0.5, 2.0, -0.25), half, (1, 1)) == pytest.approx((0.25, 0.75))
    # Bottom (-Y), seen from below with +Z up: t follows +Z.
    assert tc((-0.5, -2.0, -0.25), half, (1, -1)) == pytest.approx((0.25, 0.25))


def test_volume_placement_models_scaled_and_translated_bounds() -> None:
    from tests.spec_models.volume import VolumePlacement

    model = instance(VolumePlacement)
    model.centre, model.scale, model.initial = (3, 2, -1), (2, 0.5, 1), (2, 4, 6)
    local, world = model.predict([]).frames[0]
    sample = {"boundsMin": [-1, -2, -3], "boundsMax": [1, 2, 3],
              "worldMin": [1, 1, -4], "worldMax": [5, 3, 2]}
    assert local.check(sample) and world.check(sample)
    assert model.predict(model.sends).frames[3][0].check({})
