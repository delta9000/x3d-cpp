"""Executable readings of ISO/IEC 19775-1 node clauses, used as test oracles.

scripts/spec_oracle.py runs them. Reference: docs/wiki/reference/spec-models.md.
"""

from __future__ import annotations

from . import event_utilities, interpolation, nurbs, pointing, time
from .framework import Model

MODULES = [interpolation, event_utilities, time, pointing, nurbs]


def all_models() -> dict[str, type[Model]]:
    return {cls.__name__: cls for module in MODULES for cls in module.MODELS}
