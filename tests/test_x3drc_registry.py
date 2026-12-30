"""The X3DRC registry, wire reference and server dispatch name the same messages.

docs/wiki/reference/x3drc-registry.yaml is the machine-readable list of methods and
notifications; docs/wiki/reference/x3drc.md is the prose contract;
adapters/x3drc/src/server.cpp is what the server answers. A method added to one and not
the others fails here.
"""

import pathlib
import re

import yaml

REPO = pathlib.Path(__file__).resolve().parents[1]
REGISTRY = REPO / "docs" / "wiki" / "reference" / "x3drc-registry.yaml"
PAGE = REPO / "docs" / "wiki" / "reference" / "x3drc.md"
SERVER = REPO / "adapters" / "x3drc" / "src" / "server.cpp"
NAME = r"(?:session|scene|update|events|view|pointer)\.[a-zA-Z]+"


def _registry():
    return yaml.safe_load(REGISTRY.read_text())


def test_dispatch_matches_registry_methods():
    dispatched = set(re.findall(r'm == "(' + NAME + r')"', SERVER.read_text()))
    assert dispatched == set(_registry()["methods"])


def test_server_names_only_registered_messages():
    reg = _registry()
    known = set(reg["methods"]) | set(reg["notifications"])
    named = set(re.findall(r'"(' + NAME + r')"', SERVER.read_text()))
    assert named == known


def test_page_documents_every_message():
    reg = _registry()
    page = PAGE.read_text()
    documented = set(re.findall(r"`(" + NAME + r")`", page))
    assert set(reg["methods"]) | set(reg["notifications"]) <= documented


def test_capabilities_are_methods():
    methods = _registry()["methods"]
    capabilities = {m["capability"] for m in methods.values()} - {None}
    for cap in capabilities:
        assert methods[cap]["capability"] == cap, cap


def test_refs_resolve():
    reg = _registry()
    refs = set(re.findall(r'#/definitions/([A-Za-z]+)', REGISTRY.read_text()))
    assert refs <= set(reg["definitions"])
