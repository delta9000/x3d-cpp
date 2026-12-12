from __future__ import annotations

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
