"""C++ header backend: renders the thin class template from FieldDescriptors.

This is where the per-node rendering loop and clang-format invocation live. The
template walks precomputed
:class:`~x3d_cpp_gen.emit.descriptors.FieldDescriptor` objects.
"""

import os
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Dict, List, Optional

from jinja2 import Environment, FileSystemLoader

from x3d_cpp_gen.emit.core_names import core_names, used_core_names
from x3d_cpp_gen.emit.descriptors import build_descriptors, build_reflection_descriptors
from x3d_cpp_gen.emit.naming import pascal

# The repo's committed style, resolved absolutely and passed explicitly.
# clang-format otherwise searches upward from each output file, which finds
# nothing when the golden gate regenerates into a temp dir outside the repo and
# silently falls back to the built-in default -- formatting the temp tree
# differently from the committed one and failing the gate forever.
#
# Absent from an installed wheel (only the package is shipped), in which case we
# ask for LLVM explicitly -- the style the committed golden was produced with.
_STYLE_FILE = Path(__file__).resolve().parents[3] / ".clang-format"

# Fewest files per concurrent clang-format process: below this, process startup
# outweighs the parallelism, so small batches stay a single call.
_MIN_FORMAT_BATCH = 64
from x3d_cpp_gen.parser import (
    X3DNode, get_own_fields, resolve_inheritance_chain,
)

# Packaged templates directory, resolved relative to this package (never CWD).
TEMPLATES_DIR = Path(__file__).resolve().parent.parent / "templates"


class CppHeaderBackend:
    """Renders one ``<Node>.hpp`` per node using precomputed descriptors."""

    def __init__(self, templates_dir=None, clang_format: str = "clang-format",
                 enum_defs=None, spec_version: Optional[str] = None):
        from x3d_cpp_gen.conformance.node_floor import X3D_VERSIONS
        from x3d_cpp_gen.emit.versions import VersionFloors
        # Version tags (ADR-0077): earliest X3D version defining each node/field.
        self.floors = VersionFloors(spec_version or X3D_VERSIONS[-1])
        self.templates_dir = str(templates_dir) if templates_dir else str(TEMPLATES_DIR)
        self.clang_format = clang_format
        self.enum_defs = enum_defs or {}
        env = Environment(
            loader=FileSystemLoader(self.templates_dir),
            extensions=['jinja2.ext.loopcontrols'],
        )
        from x3d_cpp_gen.emit.naming import cpp_comment, cpp_str
        env.filters['pascal'] = pascal
        env.filters['cpp_str'] = cpp_str
        env.filters['cpp_comment'] = cpp_comment
        self._template = env.get_template('class_template.hpp.jinja')
        self._source_template = env.get_template('class_template.cpp.jinja')

    @staticmethod
    def _reaches_root(name: str, graph: Dict[str, List[str]], root: str) -> bool:
        """True if ``name`` transitively derives from ``root`` (the X3DNode root).

        Used to decide which nodes participate in the reflection hierarchy. The
        mixin object-types (X3DBoundedObject, X3DMetadataObject, ...) do NOT
        reach X3DNode; they are pure interface mix-ins and must not declare the
        reflection virtuals, or a concrete node mixing one alongside X3DNode
        would see two unrelated bases declaring the same virtual (ambiguous).
        """
        seen: set = set()
        stack = list(graph.get(name, []))
        while stack:
            base = stack.pop()
            if base == root:
                return True
            if base in seen:
                continue
            seen.add(base)
            stack.extend(graph.get(base, []))
        return False

    @staticmethod
    def _ancestors(name: str, graph: Dict[str, List[str]]) -> List[str]:
        """Every transitive base of ``name`` (excluding ``name`` itself)."""
        seen: List[str] = []
        stack = list(graph.get(name, []))
        while stack:
            base = stack.pop(0)
            if base in seen:
                continue
            seen.append(base)
            stack.extend(graph.get(base, []))
        return seen

    def emit(self, nodes: Dict[str, X3DNode],
             dependency_graph: Dict[str, List[str]], out_dir: str) -> None:
        # Node headers/sources land under x3d/nodes/ so the include spelling is
        # uniform in-tree and installed ("x3d/nodes/<Name>.hpp"); the core
        # vocabulary headers live alongside under x3d/core/ (written by the CLI).
        nodes_dir = os.path.join(out_dir, "x3d", "nodes")
        os.makedirs(nodes_dir, exist_ok=True)
        emitted_files: List[str] = []
        available_core = self._core_names()

        # Map each class to the set of field names it declares itself (own
        # fields). A node only emits accessors for its own fields; inherited
        # ones come via C++ inheritance. This lets a reflection thunk base-qualify
        # an inherited accessor by the exact class that defines it, which both
        # disambiguates diamonds and is robust to the UOM's inheritedFrom (whose
        # value does not always name the declaring class).
        # Key on each field's wire name (x3d_name), matching the descriptor's
        # x3d_name used by the reflection table. A sanitized field (wire "class"
        # -> ident "class_") would otherwise fail to match and be mis-detected as
        # a phantom inherited field and dropped.
        def _wire(f):
            return getattr(f, "x3d_name", None) or f.name
        own_field_names: Dict[str, set] = {
            n.name: {_wire(f) for f in get_own_fields(n)} for n in nodes.values()
        }

        own_defaults: Dict[str, Dict[str, str]] = {}

        def _own_default(cls: str, wire: str) -> Optional[str]:
            if cls not in own_defaults:
                base = nodes.get(cls)
                own_defaults[cls] = {
                    d.x3d_name: d.default_init_expr
                    for d in (build_descriptors(get_own_fields(base), self.enum_defs)
                              if base else [])
                    if d.has_default
                }
            return own_defaults[cls].get(wire)

        for node in nodes.values():
            descriptors = build_descriptors(get_own_fields(node), self.enum_defs)
            ancestors = self._ancestors(node.name, dependency_graph)
            reflection_descriptors = build_reflection_descriptors(
                node, own_field_names=own_field_names, ancestors=ancestors,
                enum_defs=self.enum_defs,
            )
            for d in reflection_descriptors:
                d.since = self.floors.field(node.name, d.x3d_name)
            # An inherited field whose default on this node differs from the
            # declaring class's (the UOM's flattened entry, or an erratum on it)
            # is reset by this node's constructor.
            default_overrides = [
                d for d in reflection_descriptors
                if d.inherited_from and d.has_member and d.has_default
                and not d.is_readonly
                and _own_default(d.inherited_from, d.x3d_name) not in (None, d.default_init_expr)
            ]
            since = self.floors.node(node.name)
            # Every base (primary + additional) is emitted 'public virtual' so a
            # base reachable via multiple paths (e.g. X3DNode in LayoutGroup)
            # collapses to a single shared subobject — no -Winaccessible-base.
            all_bases = ([node.base_type] if node.base_type else []) + \
                list(node.additional_base_types or [])
            dependencies = resolve_inheritance_chain(
                node.name, dependency_graph, set())

            # X3DNode is the single reflection root: it declares the virtual
            # reflection API. Anything transitively deriving from it overrides the
            # API. The rootless mixin object-types neither declare nor override —
            # they stay plain interfaces (emit_reflection=False) so a concrete
            # node mixing one in alongside X3DNode has exactly one declarer.
            is_root = node.name == "X3DNode"
            emit_reflection = is_root or self._reaches_root(
                node.name, dependency_graph, "X3DNode")

            header_context = dict(
                class_name=node.name,
                fields=descriptors,
                reflection_fields=reflection_descriptors,
                default_overrides=default_overrides,
                is_root=is_root,
                emit_reflection=emit_reflection,
                virtual_bases=all_bases,
                dependencies=dependencies,
                is_abstract=node.is_abstract,
                class_description=node.class_description,
                specification_url=node.specification_url,
                container_field=node.container_field,
                component=node.component,
            )
            # Render once to learn which core names the header uses, then again
            # with exactly those as using-declarations.
            core_usings = used_core_names(
                self._template.render(core_usings=[], **header_context),
                available_core, local={"X3DNode"})
            rendered_code = self._template.render(core_usings=core_usings, **header_context)

            output_file = os.path.join(nodes_dir, f"{node.name}.hpp")
            with open(output_file, 'w') as f:
                f.write(rendered_code)
            print(f"Generated {output_file}")
            emitted_files.append(output_file)

            source_code = self._source_template.render(
                class_name=node.name,
                fields=descriptors,
                reflection_fields=reflection_descriptors,
                is_root=is_root,
                emit_reflection=emit_reflection,
                is_abstract=node.is_abstract,
                fixed_zero_tail_nodes=[name for name in ("Analyser", "Gain") if name in nodes],
                since=since,
            )
            source_file = os.path.join(nodes_dir, f"{node.name}.cpp")
            with open(source_file, 'w') as f:
                f.write(source_code)
            print(f"Generated {source_file}")
            emitted_files.append(source_file)

        self._format(emitted_files, self.clang_format)

    def _core_names(self) -> set:
        """Type names the generated x3d/core headers declare."""
        from x3d_cpp_gen.emit.reflection import gen_reflection_header
        from x3d_cpp_gen.generator import gen_enums_header, gen_types_header
        return core_names([gen_types_header(), gen_enums_header(self.enum_defs),
                           gen_reflection_header()])

    @staticmethod
    def _format(output_files: List[str], clang_format: Optional[str]):
        """Run clang-format over all emitted files, if requested.

        The files are split into a few large batches that run concurrently (one
        clang-format process per batch, at most one per CPU). Formatting is the
        bulk of generation time and clang-format formats each file
        independently, so the output is byte-identical to one serial batch.

        If clang-format is unavailable, print a warning and skip formatting for
        the entire batch so generation can still complete. If it runs and
        fails, raise RuntimeError.
        """
        if not clang_format or not output_files:
            return clang_format
        style_arg = (f"--style=file:{_STYLE_FILE}" if _STYLE_FILE.exists()
                     else "--style=LLVM")
        workers = max(1, min(os.cpu_count() or 1,
                             -(-len(output_files) // _MIN_FORMAT_BATCH)))
        batches = [output_files[i::workers] for i in range(workers)]

        def run(batch):
            return subprocess.run([clang_format, style_arg, "-i", *batch],
                                  capture_output=True, text=True)

        try:
            if workers == 1:
                results = [run(batches[0])]
            else:
                with ThreadPoolExecutor(max_workers=workers) as pool:
                    results = list(pool.map(run, batches))
        except FileNotFoundError:
            print(f"WARNING: '{clang_format}' not found; skipping formatting. "
                  f"Output will not match the clang-formatted golden baseline.")
            return None  # stop retrying for remaining files
        failed = [(batch, result) for batch, result in zip(batches, results)
                  if result.returncode != 0]
        if failed:
            # A half-formatted tree must not pass for generated output.
            detail = "\n".join(f"exit {r.returncode} on {len(b)} files: {r.stderr.strip()}"
                                for b, r in failed)
            raise RuntimeError(f"{clang_format} failed; generated files are not "
                               f"formatted:\n{detail}")
        return clang_format
