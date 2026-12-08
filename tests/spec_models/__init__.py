"""Executable readings of ISO/IEC 19775-1 node clauses, used as test oracles.

scripts/spec_oracle.py runs them. Reference: docs/wiki/reference/spec-models.md.
"""

from __future__ import annotations

from . import (
    binding,
    cascade,
    core,
    envsensors,
    event_utilities,
    followers,
    geospatial,
    grouping,
    interpolation,
    keys,
    lighting,
    navigation,
    nurbs,
    physics,
    picking,
    pointing,
    rendering,
    scripting,
    time,
    timepause,
)
from .framework import Model
from .geometry import MeshModel
from .pixels import PixelModel

MODULES = [interpolation, event_utilities, time, pointing, nurbs, keys, envsensors, binding, cascade,
           scripting, navigation, core, geospatial, grouping, physics, followers,
           timepause, picking]
PIXEL_MODULES = [lighting]
GEOMETRY_MODULES = [rendering]


def all_models() -> dict[str, type[Model]]:
    """Behaviour models: checked against the events and values a runner reports."""
    return {cls.__name__: cls for module in MODULES for cls in module.MODELS}


def all_pixel_models() -> dict[str, type[PixelModel]]:
    """Pixel models: checked against the image a renderer writes."""
    return {cls.__name__: cls for module in PIXEL_MODULES for cls in module.MODELS}


def all_geometry_models() -> dict[str, type[MeshModel]]:
    """Geometry models: checked against the meshes a runner dumps."""
    return {cls.__name__: cls for module in GEOMETRY_MODULES for cls in module.MODELS}
