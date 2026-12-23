"""The smoke test: a program that checks the generated nodes' default values."""

import os
import shlex
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Dict, List, Optional, Sequence

from jinja2 import Environment, FileSystemLoader

from x3d_cpp_gen.backends.cpp_header import TEMPLATES_DIR
from x3d_cpp_gen.emit.descriptors import build_descriptors
from x3d_cpp_gen.output import write_text
from x3d_cpp_gen.parser import X3DNode, get_own_fields


# Hand-picked spec defaults pinned with explicit literal assertions, on top of
# the generic getter-vs-getDefault checks emitted for every node. Each `expr`
# is a C++ boolean expression evaluated against a default-constructed `inst`.
_WELL_KNOWN_PINS = [
    {"node": "Box", "desc": "Box.size default == {2,2,2}",
     "expr": "inst.getSize().x == 2 && inst.getSize().y == 2 && "
             "inst.getSize().z == 2"},
    {"node": "Box", "desc": "Box.solid default == true",
     "expr": "inst.getSolid() == true"},
    {"node": "Sphere", "desc": "Sphere.radius default == 1",
     "expr": "inst.getRadius() == 1.0f"},
    {"node": "Cone", "desc": "Cone.bottomRadius default == 1",
     "expr": "inst.getBottomRadius() == 1.0f"},
    {"node": "Cone", "desc": "Cone.height default == 2",
     "expr": "inst.getHeight() == 2.0f"},
    {"node": "Cylinder", "desc": "Cylinder.radius default == 1",
     "expr": "inst.getRadius() == 1.0f"},
    {"node": "Material", "desc": "Material.transparency default == 0",
     "expr": "inst.getTransparency() == 0.0f"},
]


def _assertable_default_fields(node, enum_defs=None):
    """Fields of ``node`` that are readable AND have a spec default value.

    For each such field a default-value assertion can be emitted: the generated
    node exposes a static ``getDefault<Name>()`` (return type identical to the
    field's getter) whenever the field has a default and is not an inputOnly
    event, so the test compares ``instance.get<Name>()`` against
    ``Node::getDefault<Name>()``. This drives the assertions off the SAME
    descriptor pipeline the headers are generated from, so they can never drift.
    """
    # Only the node's own fields get a getDefault<Name>()/get<Name>() emitted on
    # the class itself (inherited ones are reachable via base classes but the
    # static default lives on the declaring base). Asserting on own fields keeps
    # every emitted call resolvable on the concrete type.
    out = []
    for d in build_descriptors(get_own_fields(node), enum_defs):
        # getDefault<Name>() is emitted iff: has a default and is not an event.
        # We compare via the getter, so the field must also be readable.
        if d.has_default and not d.is_event and d.is_readable:
            out.append({
                "name_pascal": d.name_pascal,
                "getter_name": d.getter_name,
                "x3d_name": d.x3d_name,
            })
    return out


def generate_test_file(nodes: Dict[str, X3DNode], output_dir: str,
                       templates_dir=None, enum_defs=None) -> str:
    """Generates a value-asserting smoke test for the X3D nodes.

    For every concrete node the generated test instantiates a default-constructed
    instance and ASSERTS that each readable field with a spec default returns
    exactly that default (comparing the field's getter against the node's static
    ``getDefault<Name>()``). It additionally pins a handful of well-known nodes
    (e.g. Box: size=={2,2,2}, solid==true) with explicit literal assertions.
    """
    templates_dir = str(templates_dir) if templates_dir else str(TEMPLATES_DIR)
    env = Environment(loader=FileSystemLoader(templates_dir))
    test_template = env.get_template('test_template.cpp.jinja')

    # Only include concrete (instantiable) nodes in the test file
    concrete = [node for node in nodes.values() if not node.is_abstract]
    concrete_names = {n.name for n in concrete}

    nodes_ctx = [
        {
            "name": node.name,
            "default_fields": _assertable_default_fields(node, enum_defs),
        }
        for node in concrete
    ]

    # Explicit "well-known" literal pins. Only emitted for nodes that are
    # actually present + concrete in this spec, so the test always compiles.
    well_known = [
        wk for wk in _WELL_KNOWN_PINS if wk["node"] in concrete_names
    ]

    # Render the test file
    test_code = test_template.render(
        concrete_nodes=concrete,
        nodes_ctx=nodes_ctx,
        well_known=well_known,
    )
    test_file_path = os.path.join(output_dir, "x3d", "nodes", "test.cpp")
    write_text(test_file_path, test_code)
    return test_file_path


# Most generated sources to give one compiler process. Much of a node source's
# compile time is headers it shares with the others, so compiling the sources one
# by one takes about three times the CPU time of batches this size.
_SOURCES_PER_BATCH = 48


def find_compiler(compiler: str) -> Optional[List[str]]:
    """The command for ``compiler`` (a CXX value such as ``ccache g++``), or None."""
    if shutil.which(compiler):
        return [compiler]
    try:
        command = shlex.split(compiler)
    except ValueError:  # an unclosed quote
        return None
    return command if command and shutil.which(command[0]) else None


def compile_and_run_test(output_dir: str, compiler: str = "g++",
                         sources: Optional[Sequence[str]] = None) -> bool:
    """Compile and run the generated smoke test. Fail closed.

    ``sources`` are the paths, relative to ``output_dir``, of the generated .cpp
    files (default: every one under x3d/nodes/). All of them are linked: each
    node's vtable is defined in its own source.

    Returns True only after successful compilation and execution.
    Use --no-test to skip verification explicitly.
    """
    command = find_compiler(compiler)
    if command is None:
        print(f"ERROR: compiler {compiler!r} not found, so the smoke test cannot "
              "run. Pass --no-test to skip it deliberately.", file=sys.stderr)
        return False

    root = Path(output_dir).resolve()
    test_main = "x3d/nodes/test.cpp"
    if not (root / test_main).exists():
        # Not environmental: generate_test_file() ran just before this, so the
        # main should exist. Its absence means the generator dropped it -- a
        # codegen regression, and never a reason to report success.
        print(f"ERROR: generated smoke-test main not found: {root / test_main}\n"
              "The generator was asked to produce it and did not; this is a "
              "codegen regression, not a missing tool.", file=sys.stderr)
        return False
    if sources is None:
        sources = [p.relative_to(root).as_posix()
                   for p in (root / "x3d" / "nodes").glob("*.cpp")]
    nodes = sorted(set(sources) - {test_main})

    workers = os.cpu_count() or 1
    count = min(len(nodes), max(workers, -(-len(nodes) // _SOURCES_PER_BATCH)))
    batches = [[test_main]] + [nodes[i::count] for i in range(count)]
    with tempfile.TemporaryDirectory(prefix="x3d-cpp-gen-") as build:
        objects = []
        for i, batch in enumerate(batches):
            unit = Path(build) / f"batch{i}.cpp"
            write_text(unit, "".join(f'#include "{source}"\n' for source in batch))
            objects.append((unit, unit.with_suffix(".o")))

        def run(*args) -> subprocess.CompletedProcess:
            return subprocess.run([str(a) for a in args], capture_output=True,
                                  text=True, errors="replace")

        print(f"Compiling the smoke test ({len(nodes) + 1} sources)...", flush=True)
        with ThreadPoolExecutor(max_workers=workers) as pool:
            results = list(pool.map(
                lambda unit: run(*command, "-std=c++20", "-I", root,
                                 "-c", unit[0], "-o", unit[1]), objects))
        failed = [r for r in results if r.returncode != 0]
        binary = Path(build) / "smoke_test"
        if not failed:
            link = run(*command, *(obj for _, obj in objects), "-o", binary)
            failed = [link] if link.returncode != 0 else []
        if failed:
            print("ERROR: the smoke test does not compile. First failure of "
                  f"{len(failed)}:\n{failed[0].stdout}{failed[0].stderr}", file=sys.stderr)
            return False

        result = run(binary)
    if result.returncode != 0:
        print(f"ERROR: the smoke test failed (exit {result.returncode}):\n"
              f"{result.stdout}{result.stderr}", file=sys.stderr)
        return False
    print(result.stdout.strip())
    return True
