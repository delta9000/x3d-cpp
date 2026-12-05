"""SimpleType enumeration model: parse the UOM ``<SimpleType>`` definitions into
named C++ ``enum class`` definitions.

The UOM XML declares ~87 ``<SimpleType>`` elements. The closed (BOUNDED)
vocabularies — those whose ``appinfo`` declares "This list is bounded" — become
strongly-typed C++ ``enum class`` definitions emitted in ``X3Denums.hpp``. Open
vocabularies (no bounded marker) stay as their underlying ``std::string`` base
type and are deliberately NOT turned into enums.

A field links to an enumeration via its ``simpleType`` attribute. Only bounded
enumerations participate; a field naming an open SimpleType keeps its base type.
"""

from dataclasses import dataclass, field as dataclass_field, replace
from typing import Dict, List, Optional, Tuple

from x3d_cpp_gen.emit.naming import pascal


@dataclass(frozen=True)
class EnumMember:
    """One enumeration value: the raw spec spelling and its C++ identifier."""

    value: str          # raw spec value (may contain quotes/spaces/dashes)
    cpp_name: str       # sanitized C++ enum member identifier
    # Spellings an earlier X3D version used for this value, each with the last
    # version that used it: (token, (major, minor)). X3D 4.1 respelled some
    # tokens (SPHERE-LOCAL -> SPHERE_LOCAL, CAMERASPACENORMAL ->
    # CAMERA_SPACE_NORMAL); readers accept both and writers emit the spelling
    # of the version a document declares.
    legacy: Tuple[Tuple[str, Tuple[int, int]], ...] = ()


@dataclass
class EnumDef:
    """A bounded SimpleType rendered as a C++ ``enum class``."""

    name: str                       # raw SimpleType name (e.g. alphaModeChoices)
    cpp_name: str                   # PascalCase C++ enum class name
    base_type: str                  # underlying X3D base (SFString/MFString/...)
    members: List[EnumMember] = dataclass_field(default_factory=list)
    description: str = ""

    @property
    def is_multi(self) -> bool:
        """True when the field family is MF* (vector of enum values)."""
        return (self.base_type or "").startswith("MF")

    def member_for_value(self, raw: str) -> Optional[EnumMember]:
        """Resolve a (possibly quoted) default token to its enum member."""
        cleaned = raw.strip().strip('"')
        for m in self.members:
            if m.value.strip().strip('"') == cleaned:
                return m
        return None


def _sanitize_enum_member(value: str) -> str:
    """Turn a raw enumeration value into a valid, uppercase C++ identifier.

    Handles quotes, spaces, dashes/dots/slashes, leading digits and empty
    results. The transform is deterministic so generated output is stable.
    """
    s = (value or "").strip().strip('"')
    out = []
    for ch in s:
        if ch.isalnum():
            out.append(ch)
        else:
            out.append("_")
    ident = "".join(out).upper()
    # Collapse runs of underscores for readability, but keep it deterministic.
    while "__" in ident:
        ident = ident.replace("__", "_")
    ident = ident.strip("_")
    if not ident:
        ident = "VALUE"
    if ident[0].isdigit():
        ident = f"_{ident}"
    return ident


def _enum_cpp_name(simple_type_name: str) -> str:
    """C++ enum class name for a SimpleType name (PascalCase)."""
    return pascal(simple_type_name)


def _is_bounded(appinfo: str) -> bool:
    """A SimpleType is a closed vocabulary iff its appinfo says so.

    Matches the UOM's actual declaration phrasing ("this list is bounded")
    rather than a bare substring check for "bounded" -- the UOM marks open
    vocabularies with the word "unbounded" (itself containing "bounded" as a
    substring), so a bare substring match already special-cased that one
    known collision; a tighter phrase match reduces the surface for a FUTURE
    unrelated appinfo phrase that happens to contain "bounded" (e.g. "value
    space is bounded above but the list itself is open") to be misread as a
    closed-vocabulary declaration.

    Verified against the real UOM 4.0 spec and the 4.1 fixture: every one of
    their <SimpleType> appinfo strings uses the exact phrase "This list is
    bounded" (closed) or "This list is unbounded" (open) -- no SimpleType
    appinfo anywhere in either file contains a bare "bounded" substring
    outside that fuller phrase, so tightening the match changes nothing for
    real data (see tests/test_enums.py for the codified check).
    """
    text = (appinfo or "").lower()
    if "unbounded" in text:
        return False
    return "this list is bounded" in text or "list is bounded" in text


def _tuple_tokens(value: str) -> List[str]:
    """The tokens of a multi-token enumeration value ('"LEFT" "TOP"'), or [].

    A single quoted token ('"MIDDLE"') or a bare value is not a tuple.
    """
    parts = [p for p in value.replace('"', ' ').split() if p]
    return parts if value.count('"') >= 4 and len(parts) > 1 else []


def parse_enum_defs(root) -> Dict[str, EnumDef]:
    """Parse every BOUNDED ``<SimpleType>`` with enumerations into an EnumDef.

    Returns a dict keyed by the raw SimpleType name. Open vocabularies and
    SimpleTypes without enumeration children are skipped (they stay scalar).
    Duplicate sanitized member identifiers within one enum are de-collided with
    a numeric suffix so the emitted ``enum class`` is always well-formed.
    """
    defs: Dict[str, EnumDef] = {}
    for st in root.findall('.//SimpleType'):
        appinfo = st.get('appinfo') or ""
        enum_elems = st.findall('enumeration')
        if not enum_elems or not _is_bounded(appinfo):
            continue
        name = st.get('name')
        base_type = st.get('baseType') or "SFString"
        members: List[EnumMember] = []
        seen: Dict[str, int] = {}
        raws = [e.get('value') for e in enum_elems if e.get('value') is not None]
        # An MF vocabulary listed as tuples ('"LEFT" "BOTTOM"', the Layout
        # align/units/scaleMode choices) is a closed set of TOKENS: an MF value is
        # a token list, and the codec reads it token by token. Enumerate the
        # distinct tokens, so '"LEFT" "TOP"' parses as [LEFT, TOP].
        # A vocabulary that mixes single tokens with tuples (FontStyle justify:
        # '"MIDDLE"', '"MIDDLE" "BEGIN"', ...) is flattened the same way.
        if base_type.startswith("MF") and raws and any(_tuple_tokens(r) for r in raws):
            flat: List[str] = []
            for r in raws:
                for tok in _tuple_tokens(r) or [r.strip().strip('"')]:
                    if tok not in flat:
                        flat.append(tok)
            raws = [f'"{t}"' for t in flat]
        for raw in raws:
            ident = _sanitize_enum_member(raw)
            if ident in seen:
                seen[ident] += 1
                ident = f"{ident}_{seen[ident]}"
            else:
                seen[ident] = 0
            members.append(EnumMember(value=raw, cpp_name=ident))
        if not members:
            continue
        defs[name] = EnumDef(
            name=name,
            cpp_name=_enum_cpp_name(name),
            base_type=base_type,
            members=members,
            description=appinfo,
        )
    return defs


def _respell_key(raw: str) -> str:
    """Match key for one value across versions: hyphens, underscores and case
    are the only things a respelling changed."""
    t = (raw or "").strip().strip('"')
    return t.replace("-", "").replace("_", "").upper()


def attach_legacy_tokens(defs: Dict[str, EnumDef], older: Dict[str, EnumDef],
                         older_version: Tuple[int, int]) -> List[str]:
    """Record on each member of ``defs`` the spelling ``older`` used for it when
    that spelling differs (same SimpleType, same value up to hyphens,
    underscores and case). Returns ``"Type: OLD -> NEW"`` lines for each one.

    Call once per earlier version, oldest first, so a member keeps every older
    spelling with the last version that used it.
    """
    applied: List[str] = []
    for name, ed in defs.items():
        old = older.get(name)
        if old is None:
            continue
        by_key = {_respell_key(m.value): m.value.strip().strip('"')
                  for m in old.members}
        # A spelling the current vocabulary still lists as its own value (4.1
        # ComponentNameChoices keeps "H-Anim" beside "HAnim") is not a legacy
        # alias of another member: from_string must keep resolving it to its
        # own member.
        currents = {m.value.strip().strip('"') for m in ed.members}
        members = []
        for m in ed.members:
            current = m.value.strip().strip('"')
            prev = by_key.get(_respell_key(m.value))
            if prev is not None and prev != current and prev not in currents:
                kept = tuple(x for x in m.legacy if x[0] != prev)
                m = replace(m, legacy=kept + ((prev, older_version),))
                applied.append(f"{name}: {prev} -> {current}")
            members.append(m)
        ed.members = members
    return applied
