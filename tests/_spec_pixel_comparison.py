from __future__ import annotations

import pytest

from tests._spec_test_detail import PIXEL_MODELS as MODELS
from tests._spec_test_detail import plain, sun
from tests.spec_models import pixels as px


def paint(model: px.PixelModel, broken: str | None = None) -> bytes:
    """The image a renderer that follows the model, or the model with one rule broken, writes."""
    image = bytearray(px.SIZE * px.SIZE * 3)
    for x, y in model.pixels():
        rgb = model.colour(x, y, broken=broken) or model.colour(x, y) or (0.0, 0.0, 0.0)
        i = (y * px.SIZE + x) * 3
        image[i:i + 3] = bytes(round(c) for c in px.steps(rgb))
    return bytes(image)


# -------------------------------------------------------------- comparison


@pytest.mark.parametrize("name", sorted(MODELS))
def test_an_image_painted_from_the_model_agrees(name: str) -> None:
    for model in px.build_cases(MODELS[name], 1, 60):
        found = px.compare(model, paint(model))
        assert found.mismatches == []
        assert found.hits[px.PIXELS] + found.hits[px.OPEN] == len(model.pixels())
        assert not found.missed, "the true image rejects every falsified rule it checks"
        checked = {rule for rule in model.rules if found.hits[rule]}
        assert found.caught == checked
        assert found.hits[px.READING] <= found.hits[px.PIXELS]


@pytest.mark.parametrize("name", sorted(MODELS))
def test_every_rule_is_reached_and_its_falsified_image_differs(name: str) -> None:
    """Each rule decides some pixel over a few seeds, and breaking it there is reported."""
    cls = MODELS[name]
    left = set(cls.rules)
    for seed in range(40):
        if not left:
            break
        for model in px.build_cases(cls, seed, 25):
            agreed = px.compare(model, paint(model))
            for rule in [r for r in left if agreed.hits[r]]:
                found = px.compare(model, paint(model, broken=rule))
                assert any(rule in m.rules for m in found.mismatches), rule
                assert any(rule in m.explained_by for m in found.mismatches), \
                    "the difference names the rule whose falsified colour the image shows"
                assert rule in found.missed, "the falsified image passes for the falsified rule"
                left.discard(rule)
    assert not left, f"{name}: no generated case reaches {sorted(left)}"


def test_a_pixel_the_clause_leaves_open_is_never_a_difference() -> None:
    model = plain(lights=[sun()], half=1.0, samples=[(17, 32), (20, 32)])
    assert model.colour(17, 32) is None, "the face's edge crosses this pixel"
    image = bytearray(paint(model))
    i = (32 * px.SIZE + 17) * 3
    image[i:i + 3] = b"\xff\x00\xff"
    found = px.compare(model, bytes(image))
    assert found.mismatches == [] and found.hits[px.OPEN] == 1 and found.hits[px.PIXELS] == 1


def test_a_difference_names_the_pixel_and_the_rules_it_checks() -> None:
    model = plain(lights=[sun()], samples=[(32, 32)])
    found = px.compare(model, bytes(px.SIZE * px.SIZE * 3))
    (miss,) = found.mismatches
    assert (miss.x, miss.y, miss.actual) == (32, 32, (0, 0, 0))
    assert {"diffuse", "light-colour", "headlight"} <= set(miss.rules)
    assert "expected" in miss.line() and "got 0 0 0" in miss.line()


def test_one_step_of_rounding_is_not_a_difference_and_two_are() -> None:
    model = plain(lights=[sun()], samples=[(32, 32)])
    exact = paint(model)
    i = (32 * px.SIZE + 32) * 3
    for delta, differs in ((1, False), (2, True)):
        image = bytearray(exact)
        image[i] = exact[i] + delta
        assert bool(px.compare(model, bytes(image)).mismatches) is differs



def test_a_wider_tolerance_stays_below_what_credits_a_rule() -> None:
    model = plain(lights=[sun()], samples=[(32, 32)])
    exact = paint(model)
    i = (32 * px.SIZE + 32) * 3
    image = bytearray(exact)
    image[i] = exact[i] + 2
    for steps in (0.5, px.SENSITIVE):
        with pytest.raises(ValueError):
            px.set_tolerance(steps)
    try:
        px.set_tolerance(2.4)
        assert not px.compare(model, bytes(image)).mismatches
    finally:
        px.set_tolerance(px.EXACT)
    assert px.compare(model, bytes(image)).mismatches
