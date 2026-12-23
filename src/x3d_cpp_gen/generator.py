"""Write the generated headers and sources.

Each ``write_*`` function renders one shared file (or pair) with its ``emit``
module; ``generate_cpp_bindings`` writes the per-node files.
"""

from pathlib import Path
from typing import Dict

from x3d_cpp_gen.backends.cpp_header import CppHeaderBackend
from x3d_cpp_gen.emit.core_types import gen_types_header
from x3d_cpp_gen.emit.enums import gen_enums_header
from x3d_cpp_gen.emit.factory import gen_node_factory_header, gen_node_factory_source
from x3d_cpp_gen.emit.reflection import gen_reflection_header
from x3d_cpp_gen.emit.registry import (
    gen_interface_registry_header, gen_interface_registry_source,
)
from x3d_cpp_gen.fieldtypes import FIELD_TYPE_MAPPING, XS_TYPES  # noqa: F401
from x3d_cpp_gen.output import write_text
from x3d_cpp_gen.parser import X3DNode


def write_types_header(core_dir: str) -> None:
    """Write X3Dtypes.hpp."""
    write_text(Path(core_dir) / "X3Dtypes.hpp", gen_types_header())


def write_enums_header(core_dir: str, enum_defs) -> None:
    """Write X3Denums.hpp."""
    write_text(Path(core_dir) / "X3Denums.hpp", gen_enums_header(enum_defs))


def write_reflection_header(core_dir: str) -> None:
    """Write X3DReflection.hpp."""
    write_text(Path(core_dir) / "X3DReflection.hpp", gen_reflection_header())


def write_node_factory(output_dir: str, nodes: Dict[str, X3DNode]) -> None:
    """Write X3DNodeFactory.hpp (declarations) + X3DNodeFactory.cpp (registry)."""
    nodes_dir = Path(output_dir) / "x3d" / "nodes"
    write_text(nodes_dir / "X3DNodeFactory.hpp", gen_node_factory_header(nodes))
    write_text(nodes_dir / "X3DNodeFactory.cpp", gen_node_factory_source(nodes))


def write_interface_registry(output_dir: str, nodes: Dict[str, X3DNode],
                             dependency_graph) -> None:
    """Write X3DInterfaceRegistry.hpp/.cpp (the interface membership tables)."""
    nodes_dir = Path(output_dir) / "x3d" / "nodes"
    write_text(nodes_dir / "X3DInterfaceRegistry.hpp", gen_interface_registry_header(nodes))
    write_text(nodes_dir / "X3DInterfaceRegistry.cpp",
               gen_interface_registry_source(nodes, dependency_graph))


def generate_cpp_bindings(nodes: Dict[str, X3DNode], dependency_graph,
                          output_dir: str, templates_dir=None,
                          clang_format: str = "clang-format",
                          enum_defs=None, spec_version=None) -> None:
    """Write and format one .hpp/.cpp pair per node, and X3Denums.cpp."""
    backend = CppHeaderBackend(templates_dir=templates_dir,
                               clang_format=clang_format, enum_defs=enum_defs,
                               spec_version=spec_version)
    backend.emit(nodes, dependency_graph, output_dir)
