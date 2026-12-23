from __future__ import annotations

import pytest

from tests._spec_test_detail import instance
from tests.spec_models import (
    particles,
)


def test_particle_ramp_interpolates_hsv_and_holds_the_last_key() -> None:
    assert particles.ramp(0.0, 0.5) == (1.0, 0.0, 0.0, 1.0)
    assert particles.ramp(0.25, 0.5) == (1.0, 1.0, 0.0, 1.0)
    assert particles.ramp(0.75, 0.5) == (0.0, 1.0, 0.0, 1.0)


def test_particle_source_support_is_tighter_than_a_bounding_box() -> None:
    assert particles.Particles.simplex({"particles": {"positions": [0.2, 0.3, 0.0]}}, True)
    assert not particles.Particles.simplex({"particles": {"positions": [0.6, 0.6, 0.0]}}, True)
    assert particles.Particles.simplex({"particles": {"positions": [0.2, 0.3, 0.4]}})
    assert not particles.Particles.simplex({"particles": {"positions": [0.2, 0.3, 0.6]}})


def test_particle_acceleration_cannot_exceed_the_steady_wind_speed() -> None:
    # With acceleration 2, age 0.25 reaches 0.5 and age 0.75 reaches the cap 1.
    snapshot = {"particles": {"ages": [0.25, 0.75], "velocities": [0.5, 0, 0, 1, 0, 0]}}
    assert particles.Particles.accelerates(snapshot, 2.0, 1.0)
    assert not particles.Particles.accelerates(snapshot, 2.0)
    assert particles.Particles.accelerates({}, 2.0) is None


def test_polyline_births_are_traced_back_to_the_line_40_4_7() -> None:
    assert particles.off_segment((1.0, 2.0, 0.0), (0.0, 0.0, 0.0), (4.0, 0.0, 0.0)) == 2.0
    assert particles.off_segment((7.0, 4.0, 0.0), (0.0, 0.0, 0.0), (4.0, 0.0, 0.0)) == 5.0
    m = instance(particles.PolylineParticles)
    m.segments = [((0.0, 0.0, 0.0), (2.0, 0.0, 0.0)), ((4.0, 0.0, 0.0), (6.0, 0.0, 0.0))]
    m.velocity = (0.0, 2.0, 0.0)
    # Half a second at 2 m/s: a particle at height 1 left the line below it.
    born = {"particles": {"ages": [0.5], "positions": [1.0, 1.0, 0.0]}}
    assert m.starts(born) == [pytest.approx((1.0, 0.0, 0.0))]
    assert m.on_line(born)
    gap = {"particles": {"ages": [0.0], "positions": [3.0, 0.0, 0.0]}}
    assert not m.on_line(gap)           # between two polylines there is no line
    assert m.on_line({}) is None
