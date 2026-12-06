"""The x3d::core names a generated node header uses, as using-declarations.

Node headers live in ``x3d::nodes`` and name core vocabulary (field value types,
enums, reflection records) unqualified. Each header declares exactly the core
names it uses instead of ``using namespace x3d::core``, so a core name added by a
later spec never enters ``x3d::nodes`` unannounced.
"""

import re
from typing import Iterable, List, Set

# Namespace-scope declarations in the generated core headers. The core headers
# are emitted by this package, so their spelling is regular: one declaration
# per line, and no nested types.
_DECL = re.compile(
    r"^[ \t]*(?:template\s*<[^>\n]*>\s*)?(?:enum class|struct|class)\s+(\w+)\b(?!\s*;)"
    r"|^[ \t]*typedef\b[^;]*?\b(\w+)\s*;"
    r"|^[ \t]*using\s+(\w+)\s*=",
    re.M,
)
_LINE_COMMENT = re.compile(r"//[^\n]*")
_BLOCK_COMMENT = re.compile(r"/\*.*?\*/", re.S)
_STRING = re.compile(r'"(?:[^"\\\n]|\\.)*"')
_IDENT = re.compile(r"\b[A-Za-z_]\w*\b")


def core_names(core_header_texts: Iterable[str]) -> Set[str]:
    """Every type name declared at namespace scope in the core headers."""
    names: Set[str] = set()
    for text in core_header_texts:
        for m in _DECL.finditer(text):
            names.add(next(g for g in m.groups() if g))
    return names


def used_core_names(rendered: str, available: Set[str], local: Set[str]) -> List[str]:
    """The core names ``rendered`` uses in code, sorted.

    Comments and string literals are ignored, so a field type named only in a
    doc comment does not pull in a declaration. ``local`` lists names that
    ``x3d::nodes`` declares itself (``X3DNode``), which must not be redeclared.
    """
    code = _STRING.sub('""', _BLOCK_COMMENT.sub("", _LINE_COMMENT.sub("", rendered)))
    return sorted({n for n in _IDENT.findall(code) if n in available and n not in local})
