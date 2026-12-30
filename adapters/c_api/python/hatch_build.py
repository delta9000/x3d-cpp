"""Puts the C library into the wheel when X3D_C_BUNDLE names it (scripts/package_tools.py).

Without that variable the wheel holds Python only and fits every system.
"""

import os
from pathlib import Path

from hatchling.builders.hooks.plugin.interface import BuildHookInterface


class BundleHook(BuildHookInterface):
    def initialize(self, version, build_data):
        library = os.environ.get("X3D_C_BUNDLE")
        if not library or version == "editable":
            return
        include = build_data["force_include"]
        include[library] = f"x3d_c/{Path(library).name.split('.')[0]}{_suffix(library)}"
        licences = Path(os.environ["X3D_C_BUNDLE_LICENCES"])
        for file in sorted(licences.iterdir()):
            include[str(file)] = f"x3d_c/licences/{file.name}"
        build_data["pure_python"] = False
        build_data["tag"] = f"py3-none-{os.environ['X3D_C_BUNDLE_TAG']}"


def _suffix(library):
    """`libx3d_c.so.30` and `libx3d_c.30.dylib` are found without their version."""
    return next(suffix for suffix in (".so", ".dylib", ".dll") if suffix in Path(library).name)
