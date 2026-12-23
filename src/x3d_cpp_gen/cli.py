"""Command-line entry point for x3d-cpp-gen.

Runs correctly from ANY working directory: all bundled resources (the X3D UOM
XML and the Jinja templates) are resolved relative to the installed package via
importlib.resources / __file__, never relative to the current working directory.
"""

import argparse
import os
import sys
import tempfile
from importlib.metadata import PackageNotFoundError, version as package_version
from importlib.resources import files
from pathlib import Path

from jinja2 import TemplateError
from lxml import etree

from x3d_cpp_gen.backends.cpp_header import TEMPLATES_DIR
from x3d_cpp_gen.conformance.errata import (apply_component_levels_model, apply_errata_model,
                                             apply_field_additions_model,
                                             apply_texture3d_inheritance_model)
from x3d_cpp_gen.conformance.node_floor import X3D_VERSIONS, version_key
from x3d_cpp_gen.emit.versions import parse_version
from x3d_cpp_gen.fieldtypes import FIELD_TYPE_MAPPING, XS_TYPES
from x3d_cpp_gen.generator import (
    write_types_header, write_enums_header,
    write_reflection_header, write_node_factory,
    generate_cpp_bindings, write_interface_registry,
)
from x3d_cpp_gen.model.enums import attach_legacy_tokens
from x3d_cpp_gen.model.version import SpecVersion, check_version
from x3d_cpp_gen.output import publish
from x3d_cpp_gen.parser import (
    parse_x3d_model, build_dependency_graph, parse_enum_definitions,
)
from x3d_cpp_gen.smoke_test import compile_and_run_test, find_compiler, generate_test_file

# Packaged default spec, resolved relative to the installed package (never CWD).
DEFAULT_SPEC = files("x3d_cpp_gen").joinpath("data", "X3dUnifiedObjectModel-4.1.xml")


class GeneratorError(Exception):
    """A failure to report as one ERROR message, with the exit code it ends in."""

    def __init__(self, message: str, code: int = 1):
        super().__init__(message)
        self.code = code


def _spec_version_argument(text: str) -> str:
    try:
        return check_version(text)
    except ValueError as e:
        raise argparse.ArgumentTypeError(str(e)) from None


def build_parser() -> argparse.ArgumentParser:
    try:
        version = package_version("x3d-cpp-gen")
    except PackageNotFoundError:  # run from a source tree that is not installed
        version = "(not installed)"
    parser = argparse.ArgumentParser(
        prog="x3d-cpp-gen",
        usage="%(prog)s [options]",
        description="Generate C++ bindings from the X3D Unified Object Model.",
        epilog="Exit status: 0 on success, 1 when generation or the smoke test "
               "fails, 2 for an unusable argument or input file.",
    )
    parser.add_argument("--version", action="version", version=f"%(prog)s {version}")
    parser.add_argument(
        "-s", "--spec", metavar="FILE", default=str(DEFAULT_SPEC),
        help="X3D UOM XML file (default: the packaged 4.1 model)",
    )
    parser.add_argument(
        "--spec-version", metavar="X.Y", type=_spec_version_argument,
        help="X3D version of the spec, such as 4.1 (default: read from the file)",
    )
    parser.add_argument(
        "-o", "--out", metavar="DIR", default="generated_cpp_bindings",
        help="output directory (default: ./generated_cpp_bindings)",
    )
    parser.add_argument(
        "--templates", metavar="DIR", default=str(TEMPLATES_DIR),
        help="Jinja templates directory (default: the packaged templates)",
    )
    parser.add_argument(
        "--clang-format", metavar="EXE",
        default=os.environ.get("CLANG_FORMAT", "clang-format"),
        help="clang-format executable (env CLANG_FORMAT, default clang-format); "
             "'' leaves the output unformatted",
    )
    parser.add_argument(
        "--compiler", metavar="CXX", default=os.environ.get("CXX", "g++"),
        help="C++ compiler command for the smoke test (env CXX, default g++)",
    )
    parser.add_argument(
        "--no-test", action="store_true",
        help="skip generating, compiling and running the smoke test",
    )
    parser.add_argument(
        "--allow-unsupported-fields", action="store_true",
        help="leave out fields whose type this generator does not support, "
             "instead of failing",
    )
    parser.add_argument(
        "-v", "--verbose", action="store_true",
        help="list every UOM correction and every changed file",
    )
    return parser


def _load_model(spec: Path, spec_version: str, allow_unsupported_fields: bool):
    """Parse the UOM and apply the errata.

    Returns ``(nodes, enum_defs, corrections)``; ``corrections`` has one line
    per difference from the UOM.
    """
    nodes, skipped_fields = parse_x3d_model(str(spec), FIELD_TYPE_MAPPING, XS_TYPES)
    if skipped_fields:
        listing = "".join(f"\n  {node}.{field}: type {raw_type!r}"
                          for node, field, raw_type in skipped_fields)
        if not allow_unsupported_fields:
            raise GeneratorError(
                f"{len(skipped_fields)} field(s) have a type this generator does "
                f"not support:{listing}\n"
                "Pass --allow-unsupported-fields to generate the nodes without them.")
        print(f"WARNING: left out {len(skipped_fields)} field(s) of an unsupported "
              f"type:{listing}", file=sys.stderr)
    if not nodes:
        raise GeneratorError(f"{spec} defines no nodes")

    # Cited fields the standard defines but this UOM revision omits (errata.py).
    # Applied to the parsed model only: the vendored XML and the committed
    # conformance manifests stay byte-faithful to the UOM.
    corrections = [
        f"added {a['node']}.{a['field']} ({a['type']}) per {a['source']}"
        for a in apply_field_additions_model(spec_version, nodes)]
    corrections += [
        f"{a['node']}.{a['field']} {a['attr']} {a['from']} -> {a['to']}"
        for a in apply_errata_model(spec_version, nodes)]
    corrections += [
        f"{a['node']} {a['component']} level {a['from']} -> {a['to']} per {a['source']}"
        for a in apply_component_levels_model(spec_version, nodes)]
    if apply_texture3d_inheritance_model(spec_version, nodes):
        corrections.append("X3DTexture3DNode inherits X3DSingleTextureNode per §33.3.1")

    enum_defs = parse_enum_definitions(str(spec))
    # Tokens an earlier vendored UOM spells differently stay readable and are
    # written in the spelling of the version a document declares.
    for older in X3D_VERSIONS:
        if version_key(older) >= version_key(spec_version):
            break
        older_spec = files("x3d_cpp_gen").joinpath(
            "data", f"X3dUnifiedObjectModel-{older}.xml")
        if not older_spec.is_file():
            continue
        corrections += [
            f"{older} spelling: {line}"
            for line in attach_legacy_tokens(enum_defs,
                                             parse_enum_definitions(str(older_spec)),
                                             parse_version(older))]
    return nodes, enum_defs, corrections


def _generate(args) -> int:
    """Run the generator and return the exit status."""
    spec = Path(args.spec)
    out_dir = Path(args.out).resolve()
    templates_dir = Path(args.templates)

    # Everything the arguments can get wrong is reported before any work.
    if not spec.is_file():
        raise GeneratorError(f"spec file not found: {spec}", 2)
    if not templates_dir.is_dir():
        raise GeneratorError(f"templates directory not found: {templates_dir}", 2)
    if out_dir.exists() and not out_dir.is_dir():
        raise GeneratorError(f"output path is not a directory: {out_dir}", 2)
    if not args.no_test and find_compiler(args.compiler) is None:
        raise GeneratorError(
            f"compiler {args.compiler!r} not found, so the smoke test cannot run. "
            "Name one with --compiler or CXX, or pass --no-test to skip the test "
            "deliberately.", 2)

    try:
        spec_version = args.spec_version or SpecVersion.detect(spec).version
        nodes, enum_defs, corrections = _load_model(
            spec, spec_version, args.allow_unsupported_fields)
    except (etree.ParseError, OSError) as e:
        raise GeneratorError(f"cannot read the UOM spec {spec}: {e}", 2) from e
    except ValueError as e:
        raise GeneratorError(str(e), 2) from e
    print(f"X3D {spec_version}: {len(nodes)} node types from {spec.name}, "
          f"{len(corrections)} corrections to the UOM"
          + (":" if args.verbose and corrections else "."))
    if args.verbose:
        for line in corrections:
            print(f"  {line}")

    # Generate elsewhere first, so a failure leaves the existing output alone.
    with tempfile.TemporaryDirectory(prefix="x3d-cpp-gen-") as staging:
        core_dir = str(Path(staging) / "x3d" / "core")
        dependency_graph = build_dependency_graph(nodes)
        write_types_header(core_dir)
        write_enums_header(core_dir, enum_defs)
        write_reflection_header(core_dir)
        try:
            generate_cpp_bindings(nodes, dependency_graph, staging,
                                  templates_dir=templates_dir,
                                  clang_format=args.clang_format,
                                  enum_defs=enum_defs,
                                  spec_version=spec_version)
            if not args.no_test:
                generate_test_file(nodes, staging, templates_dir=templates_dir,
                                   enum_defs=enum_defs)
        except TemplateError as e:
            raise GeneratorError(
                f"template error in {templates_dir}: {type(e).__name__}: {e}") from e
        except RuntimeError as e:  # clang-format ran and failed
            raise GeneratorError(str(e)) from e
        write_node_factory(staging, nodes)
        write_interface_registry(staging, nodes, dependency_graph)
        try:
            published = publish(Path(staging), out_dir)
        except OSError as e:
            raise GeneratorError(f"cannot write to {out_dir}: {e}", 2) from e

    print(f"Generated {len(published.written)} files in {out_dir} "
          f"({len(published.changed)} new or changed).")
    if args.verbose:
        for name in published.changed:
            print(f"  {name}")
    if published.leftover:
        print(f"WARNING: {out_dir} also holds {len(published.leftover)} C++ file(s) this "
              "run did not generate, perhaps from another UOM version. Delete them "
              "if you compile the whole directory:"
              + "".join(f"\n  {name}" for name in published.leftover), file=sys.stderr)

    if not args.no_test and not compile_and_run_test(
            str(out_dir), args.compiler,
            [name for name in published.written if name.endswith(".cpp")]):
        return 1
    return 0


def main(argv=None) -> int:
    args = build_parser().parse_args(argv)
    try:
        return _generate(args)
    except GeneratorError as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return e.code


if __name__ == "__main__":
    raise SystemExit(main())
