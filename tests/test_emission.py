"""Render real-spec nodes without formatting to make text assertions deterministic."""

from importlib.resources import files

import pytest

from x3d_cpp_gen.parser import (
    parse_x3d_model, build_dependency_graph, parse_enum_definitions,
)
from x3d_cpp_gen.backends.cpp_header import CppHeaderBackend
from x3d_cpp_gen.generator import (
    FIELD_TYPE_MAPPING, XS_TYPES, write_types_header, write_enums_header,
)


SPEC = files("x3d_cpp_gen").joinpath("data", "X3dUnifiedObjectModel-4.1.xml")


@pytest.fixture(scope="module")
def rendered(tmp_path_factory):
    nodes, _skipped = parse_x3d_model(str(SPEC), FIELD_TYPE_MAPPING, XS_TYPES)
    graph = build_dependency_graph(nodes)
    enum_defs = parse_enum_definitions(str(SPEC))
    out = tmp_path_factory.mktemp("out")
    core_dir = out / "x3d" / "core"
    core_dir.mkdir(parents=True, exist_ok=True)
    write_types_header(str(core_dir))
    write_enums_header(str(core_dir), enum_defs)
    backend = CppHeaderBackend(clang_format="", enum_defs=enum_defs)
    backend.emit(nodes, graph, str(out))
    return out


# Headers that live under x3d/core/ (all others go to x3d/nodes/).
_CORE_HEADERS = {"X3Dtypes.hpp", "X3Denums.hpp", "X3DReflection.hpp"}


def _read(rendered, name):
    # Collapse runs of whitespace so assertions are robust to clang-format /
    # Jinja indentation differences.
    if name in _CORE_HEADERS:
        path = rendered / "x3d" / "core" / name
    else:
        path = rendered / "x3d" / "nodes" / name
    raw = path.read_text()
    return raw, " ".join(raw.split())


def test_appearance_alpha_mode_is_enum(rendered):
    raw, src = _read(rendered, "Appearance.hpp")
    assert "const AlphaModeChoices& getAlphaMode()" in src
    assert "AlphaModeChoices _alphaMode{ AlphaModeChoices::AUTO }" in src
    assert "std::string _alphaMode" not in src


def test_appearance_acceptable_node_types(rendered):
    raw, src = _read(rendered, "Appearance.hpp")
    assert "acceptableMaterialNodeTypes()" in src
    assert '"X3DMaterialNode"' in src


def test_material_container_field_and_component(rendered):
    raw, src = _read(rendered, "Material.hpp")
    assert 'getDefaultContainerField() { return "material"; }' in src
    assert 'componentName() { return "Shape"; }' in src
    assert "componentLevel() { return 1; }" in src


def test_no_inaccessible_base_inheritance_all_virtual(rendered):
    # The diamond fix: every base is emitted 'public virtual'.
    raw, src = _read(rendered, "LayoutGroup.hpp")
    assert "class LayoutGroup : public virtual X3DNode, public virtual X3DGroupingNode" in src
    # No non-virtual 'public X3D...' base should remain on the class line.
    class_line = next(l for l in raw.splitlines() if l.startswith("class LayoutGroup"))
    assert "public X3D" not in class_line  # only 'public virtual X3D...'


def test_getters_return_const_ref(rendered):
    # Every getter hands out a reference to the member instead of copying it
    # (whole MF vectors, strings, node refcounts) on each read (ADR-0049).
    raw, src = _read(rendered, "X3DGroupingNode.hpp")
    assert "const MFNode& getChildren() const" in src
    raw, src = _read(rendered, "Appearance.hpp")
    assert "const MFNode& getShaders() const" in src
    raw, src = _read(rendered, "Transform.hpp")
    assert "const SFVec3f& getTranslation() const" in src
    raw, src = _read(rendered, "Coordinate.hpp")
    assert "const MFVec3f& getPoint() const" in src


def test_reflection_view_thunk(rendered):
    # Readable fields carry a zero-copy view thunk typed by the member's C++
    # type; write-only (inputOnly) fields have none.
    raw, src = _read(rendered, "Coordinate.cpp")
    assert "-> FieldView" in src
    assert "&typeid(MFVec3f)" in src
    from x3d_cpp_gen.emit.reflection import gen_reflection_header
    header = gen_reflection_header()
    assert "struct FieldView" in header
    assert "FieldView (*view)(const X3DNode&) = nullptr;" in header


def test_enums_header_generated(rendered):
    raw, src = _read(rendered, "X3Denums.hpp")
    assert "enum class AlphaModeChoices {" in src
    assert "enum class FogTypeChoices {" in src


def test_reflection_header_defines_range_diagnostic():
    from x3d_cpp_gen.emit.reflection import gen_reflection_header
    src = gen_reflection_header()
    assert "struct RangeDiagnostic" in src
    for field in ("nodeType", "defName", "fieldName", "detail"):
        assert field in src
    assert "std::string message() const" in src


def test_node_emits_checkranges_and_validateranges(rendered):
    # Material has several constrained fields (e.g. specularColor clamped [0,1]).
    # The header declares checkRanges*/validateRanges; the
    # out-of-line bodies live in Material.cpp.
    raw, src = _read(rendered, "Material.hpp")
    raw_c, src_c = _read(rendered, "Material.cpp")
    assert "checkRangesSpecularColor" in src
    assert "out.push_back(RangeDiagnostic{" in raw_c
    assert "void validateRanges(std::vector<RangeDiagnostic>& out) const override" in src

    # validateRanges passes nodeTypeName() as the concrete type argument.
    assert "nodeTypeName(), getDEF(), out" in src_c
    # The checker accepts the concrete node type as a parameter.
    assert 'const std::string nodeType = "Material"' not in src_c
    assert "const std::string& nodeType" in src

    # X3DNode must emit the virtual base no-op.
    _, src_root = _read(rendered, "X3DNode.hpp")
    assert "virtual void validateRanges(std::vector<RangeDiagnostic>&" in src_root


def test_validateranges_covers_inherited_mixin_fields(rendered):
    # Fog inherits constrained fields from the X3DFogObject mixin (color [0,1],
    # visibilityRange numeric min). validateRanges must check those via the
    # base-qualified checker static + the inherited getter, even though they are
    # not Fog's own fields.
    raw, src = _read(rendered, "Fog.hpp")
    raw_c, src_c = _read(rendered, "Fog.cpp")
    # The override is declared in the header; its body
    # (the base-qualified checker calls) lives in Fog.cpp.
    assert "void validateRanges(std::vector<RangeDiagnostic>& out) const override" in src
    assert ("X3DFogObject::checkRangesColor" in src_c
            or "X3DFogObject::checkRangesVisibilityRange" in src_c)
    # Fog itself has no own constrained fields, so no bare protected: on Fog.
    # The protected: lives on X3DFogObject (where the statics are defined).
    # Fog's validateRanges passes nodeTypeName() and getDEF() so diagnostics
    # name the node type and its DEF.
    assert "nodeTypeName(), getDEF(), out" in src_c


def test_unconstrained_node_has_no_bare_protected(rendered):
    # nodes with no own constrained fields must not emit a bare protected:.
    raw, src = _read(rendered, "Box.hpp")
    assert "protected:" not in raw
    raw2, _ = _read(rendered, "Group.hpp")
    assert "protected:" not in raw2


def test_redeclarations_forward_but_keep_child_restrictions(rendered):
    _, header = _read(rendered, "CADPart.hpp")
    _, source = _read(rendered, "CADPart.cpp")
    assert "return X3DGroupingNode::getChildren();" in header
    assert "X3DGroupingNode::setChildren(std::move(value));" in source
    assert 'types = { "CADFace" }' in source
    # The CSS string and the bounded font-style choice have different types.
    _, font = _read(rendered, "FontStyle.hpp")
    assert "const FontStyleChoices& getStyle() const { return _style; }" in font


def test_sibling_storage_only_where_interfaces_meet(rendered):
    for owner in ("X3DSoundNode", "X3DTimeDependentNode", "X3DUrlObject", "X3DTextureNode"):
        _, header = _read(rendered, owner + ".hpp")
        assert "protected virtual core::field_storage::DescriptionStorage" in header
    _, header = _read(rendered, "X3DViewpointNode.hpp")
    assert "SFString _description;" in header
    assert "DescriptionStorage" not in header
