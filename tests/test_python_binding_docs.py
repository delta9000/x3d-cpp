"""The x3d_c Python package and its reference page describe the same API.

Importing the package needs no C library: only Library() loads one.
"""

import ast
import dataclasses
import inspect
import re
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "adapters/c_api/python"))
import x3d_c  # noqa: E402

PAGE = (ROOT / "docs/wiki/reference/python-api.md").read_text()
EXPORTS = {name: getattr(x3d_c, name) for name in x3d_c.__all__}
CLASSES = {name: value for name, value in EXPORTS.items() if inspect.isclass(value)}


def members(cls):
    """The public methods, properties and record members a class adds to its public base."""
    base = next((b for b in cls.__mro__[1:] if b.__name__ in CLASSES), None)
    found = {name: value for owner in cls.__mro__[:-1] for name, value in vars(owner).items()
             if inspect.isfunction(value) or isinstance(value, property)}
    if dataclasses.is_dataclass(cls):
        found.update((f.name, None) for f in dataclasses.fields(cls))
    return {name: value for name, value in found.items()
            if not name.startswith("_") and not (base and hasattr(base, name))}


def rows(name):
    """The table rows that describe a class: those of its section, or those that begin with it."""
    section = re.search(rf"^## `{name}`\n(.*?)(?=^## |\Z)", PAGE, re.S | re.M)
    if section:
        return section[1]
    return "\n".join(re.findall(rf"^\| `{name}`.*$", PAGE, re.M))


def test_every_export_is_on_the_page():
    missing = [name for name in EXPORTS if not re.search(rf"`{name}\b", PAGE)]
    assert not missing


@pytest.mark.parametrize("name", CLASSES)
def test_class_is_documented(name):
    cls = CLASSES[name]
    doc = cls.__dict__.get("__doc__") or ""
    assert doc and not doc.startswith(name + "("), "it has no docstring of its own"
    if issubclass(cls, (int, Exception)):
        return
    text = rows(name)
    for member, value in members(cls).items():
        assert value is None or inspect.getdoc(value), f"{name}.{member} has no docstring"
        # close() and handle of the tile classes are in the sentence below their table.
        if name.startswith("Tile") and member in ("close", "handle"):
            continue
        assert re.search(rf"`{member}\b", text), f"{name}.{member} is not on the page"


def signature(function):
    """The parameters as the page writes them: names, defaults and the keyword marker."""
    call = inspect.signature(function)
    keep = [p.replace(annotation=p.empty) for p in call.parameters.values() if p.name != "self"]
    text = str(call.replace(parameters=keep, return_annotation=call.empty))
    for p in keep:
        if dataclasses.is_dataclass(p.default):
            text = text.replace(repr(p.default), f"{type(p.default).__name__}()")
    return text


def test_signatures_on_the_page_match():
    for name in ("Library", "Document", "Session", "Metadata", "Listener", "Cancel",
                 "Tileset", "TileContent"):
        for member, value in members(CLASSES[name]).items():
            if inspect.isfunction(value) and not (name == "Tileset" and member == "close"):
                assert f"`{member}{signature(value)}`" in rows(name), \
                    f"{name}.{member}{signature(value)}"


def test_page_names_no_member_that_is_gone():
    for name in ("Library", "Document", "Session", "Node", "Metadata", "Listener", "Cancel"):
        for cell in re.findall(r"^\| (`[^|]+) \|", rows(name), re.M):
            for member in re.findall(r"`(\w+)", cell):
                assert hasattr(CLASSES[name], member), f"{name}.{member}"


@pytest.mark.parametrize("page", ["reference/python-api.md", "reference/subsystems/python-c-api.md",
                                  "how-to/use-x3d-cpp-from-python.md"])
def test_code_on_the_pages_parses(page):
    for block in re.findall(r"^```python\n(.*?)^```", (ROOT / "docs/wiki" / page).read_text(), re.S | re.M):
        ast.parse(block)
