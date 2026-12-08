"""Executable readings of ISO/IEC 19775-1 node clauses, used as test oracles.

scripts/spec_oracle.py runs them. Reference: docs/wiki/reference/spec-models.md.
"""

from __future__ import annotations

from . import (
    binding,
    cad,
    cascade,
    core,
    envsensors,
    event_utilities,
    followers,
    geometry2d,
    geometry3d,
    geospatial,
    grouping,
    interpolation,
    keys,
    lighting,
    navigation,
    networking,
    nurbs,
    physics,
    picking,
    pointing,
    rendering,
    scripting,
    texturing,
    time,
    timepause,
)
from .framework import Model
from .geometry import MeshModel
from .pixels import PixelModel

MODULES = [interpolation, event_utilities, time, pointing, nurbs, keys, envsensors, binding, cascade,
           scripting, navigation, core, geospatial, grouping, physics, followers,
           timepause, picking, networking]
PIXEL_MODULES = [lighting, texturing]
GEOMETRY_MODULES = [rendering, geometry3d, geometry2d, cad]


def all_models() -> dict[str, type[Model]]:
    """Behaviour models: checked against the events and values a runner reports."""
    return {cls.__name__: cls for module in MODULES for cls in module.MODELS}


def all_pixel_models() -> dict[str, type[PixelModel]]:
    """Pixel models: checked against the image a renderer writes."""
    return {cls.__name__: cls for module in PIXEL_MODULES for cls in module.MODELS}


def all_geometry_models() -> dict[str, type[MeshModel]]:
    """Geometry models: checked against the meshes a runner dumps."""
    return {cls.__name__: cls for module in GEOMETRY_MODULES for cls in module.MODELS}


def field_coverage() -> dict[str, dict[str, list[str]]]:
    """Node type -> field or event name -> the models whose `covers` names it.

    A name is spelled as the model spells it (set_fraction, value_changed); a
    behaviour model's "Sub.field" belongs to the node type its `parts` gives.
    """
    out: dict[str, dict[str, list[str]]] = {}
    for name, cls in all_models().items():
        for fname in cls.covers:
            sub, _, bare = fname.rpartition(".")
            node = cls.parts[sub] if sub else (cls.root or cls.node)
            out.setdefault(node, {}).setdefault(bare, []).append(name)
    for name, cls in all_pixel_models().items():
        for node, fields in cls.covers.items():
            for fname in fields:
                out.setdefault(node, {}).setdefault(fname, []).append(name)
    for name, cls in all_geometry_models().items():
        for fname in cls.covers:
            out.setdefault(cls.node, {}).setdefault(fname, []).append(name)
    return out
