# tests/test_interface_registry.py
"""Codegen tests for the interface registry emitter."""
from importlib.resources import files
import pytest

from x3d_cpp_gen.parser import (
    parse_x3d_model, build_dependency_graph,
)
from x3d_cpp_gen.generator import FIELD_TYPE_MAPPING, XS_TYPES
from x3d_cpp_gen.emit.registry import (
    child_rules, interface_ids, interfaces_of,
    gen_interface_registry_header, gen_interface_registry_source,
)

SPEC = files("x3d_cpp_gen").joinpath("data", "X3dUnifiedObjectModel-4.1.xml")


@pytest.fixture(scope="module")
def model():
    nodes, _skipped = parse_x3d_model(str(SPEC), FIELD_TYPE_MAPPING, XS_TYPES)
    graph = build_dependency_graph(nodes)
    return nodes, graph


def test_enum_contains_core_interfaces(model):
    nodes, _ = model
    ids = interface_ids(nodes)
    for name in ("X3DTimeDependentNode", "X3DSensorNode", "X3DChildNode",
                 "X3DInterpolatorNode", "X3DGroupingNode", "X3DBoundedObject"):
        assert name in ids, f"{name} missing from InterfaceId enum"
    assert len(ids) > 60


def test_multi_interface_node(model):
    nodes, graph = model
    # TimeSensor implements both X3DTimeDependentNode and X3DSensorNode.
    ifaces = interfaces_of("TimeSensor", nodes, graph)
    assert "X3DTimeDependentNode" in ifaces
    assert "X3DSensorNode" in ifaces


def test_transitive_closure(model):
    nodes, graph = model
    # MovieTexture reaches X3DChildNode only transitively (via the sound /
    # time-dependent chain) — the closure must include it, not just direct bases.
    ifaces = interfaces_of("MovieTexture", nodes, graph)
    assert "X3DUrlObject" in ifaces
    assert "X3DTimeDependentNode" in ifaces
    assert "X3DChildNode" in ifaces


def test_header_and_source_render(model):
    nodes, graph = model
    hdr = gen_interface_registry_header(nodes)
    src = gen_interface_registry_source(nodes, graph)
    assert "enum class InterfaceId" in hdr
    assert "X3DInterfaceRegistry" in hdr
    assert "nodeImplements" in hdr
    # The TimeSensor row must list both its interfaces in the source table.
    assert "TimeSensor" in src
    assert "InterfaceId::X3DTimeDependentNode" in src
    assert "InterfaceId::X3DSensorNode" in src


def test_nodes_implementing_cache_is_thread_safe(model):
    nodes, graph = model
    src = gen_interface_registry_source(nodes, graph)
    # A mutable shared cache would race on concurrent first use.
    assert "static std::unordered_map<InterfaceId, std::vector<std::string>> cache;" not in src
    # C++11 guarantees thread-safe initialization of the const local static.
    assert ("static const std::unordered_map<InterfaceId, std::vector<std::string>>"
            " byIface = []" in src)
    assert "}();" in src
    assert "cache.emplace" not in src
    assert "static std::unordered_map" not in src


def test_child_rules_come_from_the_acceptable_node_types(model):
    nodes, _ = model
    lists, rows = child_rules(nodes)
    rules = {(node, field): lists[i] for node, field, i in rows}
    assert rules["Group", "children"] == ((), ("X3DChildNode",))
    assert rules["Shape", "geometry"] == ((), ("X3DGeometryNode",))
    # A concrete node beside an abstract type.
    assert rules["CADFace", "shape"] == (("LOD", "Shape", "Transform"), ())
    # Any node, or a statement: no rule.
    assert ("GeoMetadata", "data") not in rules
    assert ("Shape", "IS") not in rules
    assert len(lists) < 256  # the C++ rows hold the index in a byte
    assert rows == sorted(rows)
