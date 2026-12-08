"""Executable readings of ISO/IEC 19775-1 node clauses, used as test oracles.

scripts/spec_oracle.py runs them. Reference: docs/wiki/reference/spec-models.md.
"""

from __future__ import annotations

from . import event_utilities, interpolation, lighting, nurbs, pointing, time
from .framework import Model
from .pixels import PixelModel

MODULES = [interpolation, event_utilities, time, pointing, nurbs]
PIXEL_MODULES = [lighting]


def all_models() -> dict[str, type[Model]]:
    """Behaviour models: checked against the events and values a runner reports."""
    return {cls.__name__: cls for module in MODULES for cls in module.MODELS}


def all_pixel_models() -> dict[str, type[PixelModel]]:
    """Pixel models: checked against the image a renderer writes."""
    return {cls.__name__: cls for module in PIXEL_MODULES for cls in module.MODELS}
