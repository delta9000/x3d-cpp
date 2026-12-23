"""mkdocs hooks for the wiki build.

on_pre_build renders the generated conformance pages (the node reference under
reference/nodes/, reference/conformance-status.md, reference/errata.md and
reference/spec-models/rules.md) plus docs/conformance/model.json from their sources before mkdocs collects files. They are not committed, so
`mise run docs`, `mise run docs-build` and CI's strict build each render them.
"""
from __future__ import annotations

import pathlib
import sys

from mkdocs.exceptions import PluginError

REPO = pathlib.Path(__file__).resolve().parents[1]


def on_pre_build(config, **kwargs) -> None:
    sys.path.insert(0, str(REPO / "scripts"))
    try:
        import conformance_view
    finally:
        sys.path.pop(0)
    if conformance_view.cmd_generate(REPO) != 0:
        raise PluginError("conformance_view.py generate failed; fix docs/conformance/findings.yaml")
