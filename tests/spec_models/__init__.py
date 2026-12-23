"""Executable readings of ISO/IEC 19775-1 node clauses, used as test oracles.

scripts/spec_oracle.py runs them. Reference: docs/wiki/reference/spec-models/index.md.
"""

from __future__ import annotations

import importlib
import pkgutil

from .framework import Model
from .geometry import MeshModel
from .pixels import PixelModel

# Keep split model modules in their original CTest shard order.
_MODULE_GROUPS = {
    "geometry3d": (
        "geometry3d_indexed_faces", "geometry3d_elevation_grid",
        "geometry3d_extrusion", "geometry3d_primitives",
    ),
    "physics": ("physics_motion", "physics_joints", "physics_motors", "physics_collisions", "physics_sleep",
                "physics_drives"),
    "pointing": ("pointing_touch", "pointing_drag"),
}
_MODULE_ORDER = {name: (group, i) for group, names in _MODULE_GROUPS.items()
                 for i, name in enumerate(names)}

# Discover modules that define MODELS, ordered by name apart from the split groups.
_LOADED = [importlib.import_module(f"{__name__}.{info.name}")
           for info in sorted(pkgutil.iter_modules(__path__),
                              key=lambda i: _MODULE_ORDER.get(i.name, (i.name, 0)))]
_WITH_MODELS = [m for m in _LOADED if getattr(m, "MODELS", None)]


def _modules_of(base: type) -> list:
    return [m for m in _WITH_MODELS if all(issubclass(cls, base) for cls in m.MODELS)]


PIXEL_MODULES = _modules_of(PixelModel)
GEOMETRY_MODULES = _modules_of(MeshModel)
MODULES = _modules_of(Model)
_MIXED = [m.__name__ for m in _WITH_MODELS
          if m not in PIXEL_MODULES + GEOMETRY_MODULES + MODULES]
if _MIXED:
    raise TypeError(f"a spec model module mixes model kinds or lists a non-model: {_MIXED}")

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
        for node, fields in cls.also_covers.items():
            for fname in fields:
                out.setdefault(node, {}).setdefault(fname, []).append(name)
    return out
