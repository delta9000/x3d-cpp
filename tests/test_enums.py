"""SimpleType enumeration parsing + enum-typed field descriptors."""

from dataclasses import dataclass
from typing import List, Optional

import pytest
from lxml import etree

from x3d_cpp_gen.model.enums import attach_legacy_tokens, parse_enum_defs, _sanitize_enum_member
from x3d_cpp_gen.emit.descriptors import build_descriptor, build_descriptors
from x3d_cpp_gen.emit.defaults import enum_default_expr
from x3d_cpp_gen.emit.enums import gen_enums_header


def _root(xml: str):
    return etree.fromstring(xml)


def test_parse_bounded_simpletype_becomes_enum():
    xml = """
    <SimpleTypes>
      <SimpleType name="alphaModeChoices" baseType="SFString"
                  appinfo="Permitted values. This list is bounded, no additional values are allowed.">
        <enumeration value="AUTO"/>
        <enumeration value="OPAQUE"/>
        <enumeration value="MASK"/>
        <enumeration value="BLEND"/>
      </SimpleType>
    </SimpleTypes>
    """
    defs = parse_enum_defs(_root(xml))
    assert "alphaModeChoices" in defs
    ed = defs["alphaModeChoices"]
    assert ed.cpp_name == "AlphaModeChoices"
    assert ed.base_type == "SFString"
    assert ed.is_multi is False
    assert [m.cpp_name for m in ed.members] == ["AUTO", "OPAQUE", "MASK", "BLEND"]


def test_open_vocabulary_is_not_an_enum():
    xml = """
    <SimpleTypes>
      <SimpleType name="lineTypeValues" baseType="SFInt32"
                  appinfo="linetype selects a hatch pattern, registered values may be extended.">
        <enumeration value="1"/>
        <enumeration value="2"/>
      </SimpleType>
    </SimpleTypes>
    """
    defs = parse_enum_defs(_root(xml))
    assert defs == {}


def test_unbounded_appinfo_is_not_an_enum():
    # Regression: the UOM marks open vocabularies with appinfo that contains the
    # word "unbounded" — which itself contains the substring "bounded". A naive
    # `"bounded" in appinfo` check misclassifies the open vocabulary as closed and
    # emits a value-dropping SFEnum (this dropped HAnimJoint.name on round-trip,
    # since the closed enum elided its default and rejected out-of-list names).
    xml = """
    <SimpleTypes>
      <SimpleType name="hanimJointNameValues" baseType="xs:NMTOKEN"
                  appinfo="CAESAR joint names for HAnimJoint nodes. This list is unbounded, additional enumeration values are allowed.">
        <enumeration value="humanoid_root"/>
        <enumeration value="sacroiliac"/>
      </SimpleType>
    </SimpleTypes>
    """
    defs = parse_enum_defs(_root(xml))
    assert defs == {}, "an unbounded vocabulary must not become a closed enum"


def test_sanitize_enum_members():
    assert _sanitize_enum_member('"BOUNCE"') == "BOUNCE"
    assert _sanitize_enum_member("UTF-8") == "UTF_8"
    assert _sanitize_enum_member("SPEED-1") == "SPEED_1"
    assert _sanitize_enum_member("3DFOO") == "_3DFOO"
    assert _sanitize_enum_member("") == "VALUE"


def test_duplicate_member_idents_decollide():
    xml = """
    <SimpleTypes>
      <SimpleType name="weirdChoices" baseType="SFString"
                  appinfo="This list is bounded.">
        <enumeration value="A-B"/>
        <enumeration value="A_B"/>
      </SimpleType>
    </SimpleTypes>
    """
    ed = parse_enum_defs(_root(xml))["weirdChoices"]
    names = [m.cpp_name for m in ed.members]
    assert len(names) == len(set(names))  # all unique


def test_mf_enum_is_multi():
    xml = """
    <SimpleTypes>
      <SimpleType name="justifyChoices" baseType="MFString"
                  appinfo="This list is bounded.">
        <enumeration value="BEGIN"/>
        <enumeration value="MIDDLE"/>
        <enumeration value="END"/>
      </SimpleType>
    </SimpleTypes>
    """
    ed = parse_enum_defs(_root(xml))["justifyChoices"]
    assert ed.is_multi is True



def test_mf_tuple_vocabulary_enumerates_tokens():
    # The UOM lists Layout.align as tuples; an MF value is read token by token,
    # so the enum holds the distinct tokens and the default resolves to them.
    xml = """
    <SimpleTypes>
      <SimpleType name="layoutAlignChoices" baseType="MFString"
                  appinfo="This list is bounded, no additional values are allowed.">
        <enumeration value='"LEFT" "BOTTOM"'/>
        <enumeration value='"LEFT" "CENTER"'/>
        <enumeration value='"CENTER" "TOP"'/>
        <enumeration value='"RIGHT" "TOP"'/>
      </SimpleType>
      <SimpleType name="justifyChoices" baseType="MFString"
                  appinfo="This list is bounded.">
        <enumeration value='"MIDDLE"'/>
        <enumeration value='"MIDDLE" "BEGIN"'/>
      </SimpleType>
    </SimpleTypes>
    """
    defs = parse_enum_defs(_root(xml))
    ed = defs["layoutAlignChoices"]
    assert [m.cpp_name for m in ed.members] == ["LEFT", "BOTTOM", "CENTER", "TOP", "RIGHT"]
    assert enum_default_expr(ed, '"CENTER" "CENTER"') == (
        "std::vector<LayoutAlignChoices>{LayoutAlignChoices::CENTER, "
        "LayoutAlignChoices::CENTER}")
    # A vocabulary mixing single tokens and tuples (FontStyle justify) holds
    # tokens too, so a reflected MFEnum value round-trips token by token.
    assert [m.cpp_name for m in defs["justifyChoices"].members] == ["MIDDLE", "BEGIN"]
    assert all('"' not in m.value.strip('"') for m in defs["justifyChoices"].members)


@dataclass
class FakeField:
    name: str
    type: str
    accessType: str = "inputOutput"
    default: Optional[str] = None
    description: Optional[str] = ""
    min_inclusive: Optional[str] = None
    max_inclusive: Optional[str] = None
    acceptable_node_types: Optional[List[str]] = None
    simple_type: Optional[str] = None


def _alpha_defs():
    xml = """
    <SimpleTypes>
      <SimpleType name="alphaModeChoices" baseType="SFString"
                  appinfo="This list is bounded.">
        <enumeration value="AUTO"/>
        <enumeration value="OPAQUE"/>
      </SimpleType>
      <SimpleType name="justifyChoices" baseType="MFString"
                  appinfo="This list is bounded.">
        <enumeration value="BEGIN"/>
        <enumeration value="END"/>
      </SimpleType>
    </SimpleTypes>
    """
    return parse_enum_defs(_root(xml))


def test_sf_enum_field_descriptor_typed_as_enum():
    defs = _alpha_defs()
    f = FakeField(name="alphaMode", type="SFString", default="AUTO",
                  simple_type="alphaModeChoices")
    d = build_descriptor(f, defs)
    assert d.is_enum is True
    assert d.enum_cpp_name == "AlphaModeChoices"
    assert d.cpp_type == "AlphaModeChoices"
    assert d.default_init_expr == "AlphaModeChoices::AUTO"
    assert d.is_readable and d.is_settable
    assert d.constraint_checks is None
    assert d.needs_move_overload is False  # small enum scalar, no move


def test_mf_enum_field_descriptor_is_vector():
    defs = _alpha_defs()
    f = FakeField(name="justify", type="MFString", default='"BEGIN" "END"',
                  simple_type="justifyChoices")
    d = build_descriptor(f, defs)
    assert d.is_enum is True
    assert d.cpp_type == "std::vector<JustifyChoices>"
    assert d.default_init_expr == "std::vector<JustifyChoices>{JustifyChoices::BEGIN, JustifyChoices::END}"
    assert d.needs_move_overload is True  # vector -> move overload


def test_open_vocab_field_stays_string():
    # simple_type names something not in defs -> ordinary std::string field.
    f = FakeField(name="hatchStyle", type="SFString", default="foo",
                  simple_type="lineTypeValues")
    d = build_descriptor(f, {})
    assert d.is_enum is False
    assert d.cpp_type == "SFString"


def test_enum_default_expr_raises_on_unmatched_sf_token():
    from x3d_cpp_gen.emit.defaults import enum_default_expr
    from x3d_cpp_gen.model.enums import EnumDef, EnumMember

    enum_def = EnumDef(
        name="alphaModeChoices", cpp_name="AlphaModeChoices",
        base_type="SFString",
        members=[EnumMember(value="OPAQUE", cpp_name="OPAQUE"),
                 EnumMember(value="MASK", cpp_name="MASK")],
    )
    with pytest.raises(ValueError, match="alphaModeChoices"):
        enum_default_expr(enum_def, "NOT_A_REAL_TOKEN")


def test_enum_default_expr_sf_matches_correctly():
    from x3d_cpp_gen.emit.defaults import enum_default_expr
    from x3d_cpp_gen.model.enums import EnumDef, EnumMember

    enum_def = EnumDef(
        name="alphaModeChoices", cpp_name="AlphaModeChoices",
        base_type="SFString",
        members=[EnumMember(value="OPAQUE", cpp_name="OPAQUE"),
                 EnumMember(value="MASK", cpp_name="MASK")],
    )
    assert enum_default_expr(enum_def, "MASK") == "AlphaModeChoices::MASK"


def test_enum_default_expr_mf_drops_unmatched_tokens_with_warning(capsys):
    from x3d_cpp_gen.emit.defaults import enum_default_expr
    from x3d_cpp_gen.model.enums import EnumDef, EnumMember

    enum_def = EnumDef(
        name="fooChoices", cpp_name="FooChoices",
        base_type="MFString",
        members=[EnumMember(value="A", cpp_name="A"),
                 EnumMember(value="B", cpp_name="B")],
    )
    result = enum_default_expr(enum_def, '"A" "NOT_REAL" "B"')
    assert result == "std::vector<FooChoices>{FooChoices::A, FooChoices::B}"
    captured = capsys.readouterr()
    assert "fooChoices" in captured.out
    assert "NOT_REAL" in captured.out


def test_gen_enums_header_emits_enum_class():
    defs = _alpha_defs()
    hdr = gen_enums_header(defs)
    assert "enum class AlphaModeChoices {" in hdr
    assert "AUTO," in hdr
    assert "enum class JustifyChoices {" in hdr
    assert "#pragma once" in hdr
    assert "namespace x3d::core {" in hdr


# Respelled tokens between versions (X3D 4.1: SPHERE-LOCAL -> SPHERE_LOCAL).

def _defs(*values):
    xml = ('<r><SimpleType name="modeChoices" baseType="SFString" '
           'appinfo="This list is bounded, no additional values are allowed.">'
           + "".join(f'<enumeration value="{v}"/>' for v in values)
           + '</SimpleType></r>')
    return parse_enum_defs(etree.fromstring(xml))


def test_attach_legacy_tokens_matches_on_hyphens_underscores_and_case():
    new = _defs("SPHERE", "SPHERE_LOCAL", "CAMERA_SPACE_NORMAL")
    applied = attach_legacy_tokens(new, _defs("SPHERE", "SPHERE-LOCAL", "CAMERASPACENORMAL"), (4, 0))
    assert applied == ["modeChoices: SPHERE-LOCAL -> SPHERE_LOCAL",
                       "modeChoices: CAMERASPACENORMAL -> CAMERA_SPACE_NORMAL"]
    legacy = {m.value: m.legacy for m in new["modeChoices"].members}
    assert legacy == {"SPHERE": (), "SPHERE_LOCAL": (("SPHERE-LOCAL", (4, 0)),),
                      "CAMERA_SPACE_NORMAL": (("CAMERASPACENORMAL", (4, 0)),)}
    # An older version spelling it the same way keeps the latest version only once.
    assert attach_legacy_tokens(new, _defs("SPHERE-LOCAL"), (4, 0)) == [
        "modeChoices: SPHERE-LOCAL -> SPHERE_LOCAL"]
    assert new["modeChoices"].members[1].legacy == (("SPHERE-LOCAL", (4, 0)),)


def test_attach_legacy_tokens_skips_spellings_still_in_the_vocabulary():
    # 4.1 ComponentNameChoices lists both "HAnim" and "H-Anim"; the 4.0 "H-Anim"
    # is its own member, not a legacy alias of HAnim.
    new = _defs("HAnim", "H-Anim")
    assert attach_legacy_tokens(new, _defs("H-Anim"), (4, 0)) == []
    assert all(m.legacy == () for m in new["modeChoices"].members)
    header = gen_enums_header(new)
    assert header.count('if (token == "H-Anim")') == 1


def test_enums_header_reads_both_spellings_and_writes_by_version():
    new = _defs("SPHERE", "SPHERE_LOCAL")
    attach_legacy_tokens(new, _defs("SPHERE", "SPHERE-LOCAL"), (4, 0))
    header = gen_enums_header(new)
    assert 'if (token == "SPHERE-LOCAL") { out = ModeChoices::SPHERE_LOCAL; return true; }' in header
    assert '{"SPHERE_LOCAL", "SPHERE-LOCAL", 4, 0},' in header
    assert "inline std::string enumTokensForVersion(" in header
    assert "inline std::string canonicalEnumTokens(" in header
