---
title: Generator pipeline
summary: Reads the X3D Unified Object Model (UOM) XML and emits C++ bindings via a parse → model → emit pipeline.
tags: [subsystem, generator, codegen, python]
updated: 2026-12-26
related:
  - ../../explanation/architecture.md
  - generated-bindings.md
  - templates.md
  - reflection.md
---

# Generator pipeline

## Purpose

The generator pipeline is the Python-side code-generation layer. It reads the X3D Unified Object Model (UOM) XML specification, builds an in-memory IR of every node and field, resolves the full inheritance graph, and writes a set of C++ source files that are committed as the golden binding tree.

## Behavior

- Every downstream runtime capability — reflection, the node factory, the
  interface registry, range constraints, bounded enumerations — is emitted
  here from data, not from hand-written code.
- Running the pipeline again from the same UOM XML must produce byte-identical
  output (enforced by the golden gate).
- A field member starts at its UOM default. A field without one (typically an
  `outputOnly` output) starts at its type's §5.3 uninitialized default: value
  initialization for most types, and an explicit initializer from
  `FieldDescriptor.type_default_expr` for SFRotation (`0 0 1 0`; `{}` would be
  a zero axis) and SFTime (`-1`; `{}` would be the valid timestamp 0).
  `fval_extended_test.cpp` checks every node field of a default-constructed
  node against `field_defaults_4_1.gen.inc`, which `scripts/gen_field_defaults.py`
  writes from the errata-corrected 4.1 manifest.

The pipeline owns everything from the spec XML to the `.hpp`/`.cpp` files in `generated_cpp_bindings/`. The runtime (`runtime/`) consumes those files as a compiled node library but never imports from this layer.

## Key files

| File / directory | Role |
|---|---|
| `src/x3d_cpp_gen/fieldtypes.py` | `FIELD_TYPE_MAPPING`, `XS_TYPES`: X3D field type → C++ spelling tables the parser records (re-exported by `generator.py`) |
| `src/x3d_cpp_gen/generator.py` | The `write_*` functions for the shared headers, factory and interface registry, and the `generate_cpp_bindings` entry point |
| `src/x3d_cpp_gen/smoke_test.py` | `generate_test_file()` writes the smoke test; `compile_and_run_test()` compiles the generated sources in batches, one compiler process per CPU, and runs it |
| `src/x3d_cpp_gen/output.py` | `write_text()` (UTF-8, `\n` line ends) and `publish()`, which copies a finished tree into the output directory and leaves unchanged files alone |
| `src/x3d_cpp_gen/parser.py` | UOM XML parser: `X3DField`, `X3DNode` dataclasses; `parse_x3d_model`, `parse_enum_definitions`, `build_dependency_graph`, `resolve_inheritance_chain`, `get_own_fields` |
| `src/x3d_cpp_gen/backends/cpp_header.py` | `CppHeaderBackend`: per-node rendering loop; drives `build_descriptors`, resolves diamond-inheritance qualifiers, invokes clang-format, writes `<Node>.hpp` + `<Node>.cpp` |
| `src/x3d_cpp_gen/emit/descriptors.py` | `FieldDescriptor` + `build_descriptor(s)`: computes every per-field C++ decision (type, accessor names, default literal, constraint body, range-collect body, move-overload eligibility) |
| `src/x3d_cpp_gen/emit/naming.py` | `pascal()`, `sanitize_field_name()`: single naming canonicalizer shared by parser and emitter |
| `src/x3d_cpp_gen/emit/defaults.py` | `default_expr_for()`, `enum_default_expr()`, `tokenize_mfstring()`, `cpp_string_literal()`: default C++ initializer expression computation |
| `src/x3d_cpp_gen/emit/core_types.py` | `gen_types_header()` emits `X3Dtypes.hpp`: the value structs, `X3DVersion`, `SharedField` and the field type aliases |
| `src/x3d_cpp_gen/emit/enums.py` | `gen_enums_header/source()`: emits `X3Denums.hpp` and `X3Denums.cpp` |
| `src/x3d_cpp_gen/emit/reflection.py` | `gen_reflection_header()` emits `X3DReflection.hpp` with the field tags, `FieldInfo`, `RangeDiagnostic` and `NodeVisitor` definitions |
| `src/x3d_cpp_gen/emit/core_names.py` | `core_names()`, `used_core_names()`: each node header gets a `using x3d::core::Name;` for exactly the core names its code uses, instead of `using namespace x3d::core;` |
| `src/x3d_cpp_gen/emit/versions.py` | `VersionFloors`: the earliest X3D version (3.0 to 4.1) defining each node and each (node, field), read from the committed conformance manifests; feeds `introducedIn()` and `FieldInfo::since` (ADR-0077). A name no manifest defines gets the version being generated |
| `src/x3d_cpp_gen/emit/factory.py` | `gen_node_factory_header/source()`: emits `X3DNodeFactory.hpp/.cpp` |
| `src/x3d_cpp_gen/emit/registry.py` | `gen_interface_registry_header/source()`: emits `X3DInterfaceRegistry.hpp/.cpp` |
| `src/x3d_cpp_gen/model/types.py` | `X3DType` enum, `TypeRegistry`: canonical C++ type mapping, component layout, move-overload eligibility, runtime tag for every X3D field type |
| `src/x3d_cpp_gen/model/enums.py` | `EnumDef`, `EnumMember`, `parse_enum_defs()`: parse bounded `<SimpleType>` enumerations from the UOM into named C++ `enum class` definitions |
| `src/x3d_cpp_gen/model/version.py` | `SpecVersion`: auto-detect spec version from the UOM root attribute or fallback comment; threaded through parse → emit |
| `src/x3d_cpp_gen/templates/` | Jinja2 templates — `class_template.hpp.jinja`, `class_template.cpp.jinja`, `field_storage.hpp.jinja`, `test_template.cpp.jinja` — see [Templates](templates.md) |
| `src/x3d_cpp_gen/data/X3dUnifiedObjectModel-4.1.xml` | Packaged default UOM spec (ADR-0077); resolved via `importlib.resources`, never relative to CWD |
| `src/x3d_cpp_gen/data/X3dUnifiedObjectModel-4.0.xml` | The 4.0 UOM. Used by 4.0 conformance tests |
| `src/x3d_cpp_gen/cli.py` | `x3d-cpp-gen` checks the arguments, parses the UOM, applies the errata, generates into a temporary directory, runs the optional smoke test and publishes to `--out`. Options are in `README.generator.md` |

## Interfaces and seams

### Exposed interface

The pipeline's public surface for callers (the CLI and tests):

```python
# Parse UOM XML -> dict of X3DNode objects
nodes: Dict[str, X3DNode] = parse_x3d_model(uom_file, FIELD_TYPE_MAPPING, XS_TYPES)

# Build inheritance adjacency graph (ordered lists for determinism)
graph: Dict[str, List[str]] = build_dependency_graph(nodes)

# Parse bounded SimpleType enumerations
enum_defs: Dict[str, EnumDef] = parse_enum_definitions(uom_file)

# Emit per-node.hpp +.cpp (delegates to CppHeaderBackend)
generate_cpp_bindings(nodes, graph, output_dir,
                      clang_format="clang-format", enum_defs=enum_defs)

# Emit shared headers
write_types_header(core_dir)       # X3Dtypes.hpp
write_enums_header(core_dir, enum_defs)  # X3Denums.hpp
write_reflection_header(core_dir)  # X3DReflection.hpp
write_node_factory(output_dir, nodes)          # X3DNodeFactory.hpp +.cpp
write_interface_registry(output_dir, nodes, graph)  # X3DInterfaceRegistry.hpp +.cpp

# Emit a self-asserting smoke-test driver
generate_test_file(nodes, output_dir, enum_defs=enum_defs)  # test.cpp
```

### Node headers and definitions

`CppHeaderBackend.emit` builds descriptors for each class's own fields.
`build_reflection_descriptors` also resolves inherited fields to the base that
declares each accessor, including fields reached through multiple bases.

`_field_storage` compares the wire name, generated type, access, default and
constraints of a redeclared field with its ancestors. Matching declarations
keep their public methods and forward them to the base that owns the value.
This keeps the two meanings of `style` separate on `FontStyle`, where a
font choice and a CSS string have different types.

Some interfaces declare the same field independently. For example,
`MovieTexture` receives `description` through four interfaces. Those
interfaces share one virtual storage base. The X3D interface registry
continues to describe the original inheritance graph.

Each node header includes its direct bases. `X3Dtypes.hpp` defines the stored
field types, `X3DVersion` and the `FieldTable` alias. It forward-declares
`X3DNode` for node references and the reflection records used by reference.
Include `x3d/core/X3DReflection.hpp` to inspect field entries, collect range
diagnostics or implement a visitor. Nodes with bounded enum fields include
`X3Denums.hpp`. Nodes with input events include `<functional>` for their callbacks.

`X3Denums.hpp` contains the enum definitions, token lists and conversions for
choices with at most two values. The longer `to_string` and `from_string`
overloads are defined in `x3d/nodes/X3Denums.cpp`. The node library and the
standalone smoke program both compile the sources in that directory.

Getters and plain value assignments stay inline. The corresponding `.cpp`
defines the constructor, destructor, field defaults, permitted node lists,
callback dispatch, validation, writes that manage storage and the reflection
table. Scalar enum members keep their constant initializers. The inline
`NurbsSet` constructor resets the inherited `bboxDisplay` default to `true`.
`X3DNode.cpp` also defines the shared version, diagnostic and enum token helpers.

### Node factory

`X3DNodeFactory.hpp` forward-declares `X3DNode` and declares `createX3DNode`,
`X3DNodeFactory::create` and `X3DNodeFactory::registry`. Include `X3DNode.hpp`
to use the base interface or the concrete header (for example, `Box.hpp`) to
use typed accessors.

`X3DNodeFactory.cpp` registers each concrete type by name. Its creator is
defined in that node's own `.cpp`, so neither factory file includes concrete
node headers.

### Output directory

`x3d-cpp-gen` generates and formats the whole tree in a temporary directory.
After generation and the optional smoke test succeed, `output.py` copies only
the files that differ into `--out`. Unchanged files keep their timestamps.

`.x3d-cpp-gen.json` records relative paths and SHA-256 digests of the published
files. When switching versions, the generator removes obsolete headers and
sources in `x3d/core/` and `x3d/nodes/` only if they still match that record.
It warns about other C++ files and leaves them in place.

The smoke test publishes `x3d/nodes/test.cpp` alongside the bindings. A later
`--no-test` run removes this file if unchanged. The objects and program stay
in a temporary directory. Each compiler process
takes a batch of sources that share one parse of the headers, so a source that
only lacks an `#include` can still pass.

### Seam points

- UOM XML path — callers supply the spec file; the packaged default is `src/x3d_cpp_gen/data/X3dUnifiedObjectModel-4.1.xml`. A newer spec version is ingested without code changes: `SpecVersion.detect()` reads the `version` attribute from the XML root automatically.

- Jinja2 templates — `CppHeaderBackend` loads templates from `src/x3d_cpp_gen/templates/` (resolved via `TEMPLATES_DIR = Path(__file__).resolve().parent.parent / "templates"`). Test and CLI callers can override `templates_dir` to substitute custom templates.

- clang-format — `CppHeaderBackend._format()` runs `clang-format -i` over the node files in a few concurrent batches. Degrades gracefully: if the binary is absent the file is left unformatted (golden byte-equality requires clang-format). Callers pass `clang_format=""` to disable (e.g. in unit tests).

- Fixed namespace — generated node classes use `x3d::nodes`; value and
  reflection types use `x3d::core`. The Python API and CLI use the same layout.

- Respelled enum tokens — for each X3D version older than the spec being generated whose UOM is vendored in `data/` (today 4.0), `attach_legacy_tokens` (`model/enums.py`) matches each bounded enum's values ignoring hyphens, underscores and case and records the older spelling on the `EnumMember`. The generated `from_string` overloads accept both spellings. `X3Denums.hpp` defines `kEnumRespellings`, `enumTokensForVersion` and `canonicalEnumTokens`. `x3d-cpp-gen --verbose` lists each one.

- `FIELD_TYPE_MAPPING` / `XS_TYPES` — the type allowlists in `fieldtypes.py` act as a seam: adding a new UOM field type requires an entry here (and in `model/types.py`) before the parser will accept it. `parse_x3d_model` returns the fields of unknown types it left out; the CLI fails on them unless given `--allow-unsupported-fields`.

- `get_own_fields(node)` — the parser seam between the UOM's flattened field list (every inherited field present on each node) and the emitter's per-class output. Only own fields (those without `field/@inheritedFrom`) get members and accessors on the class; inherited ones are provided via C++ inheritance.

- `build_descriptors` — the IR boundary between parser dataclasses and the render layer. The Jinja template consumes `FieldDescriptor` objects only; it never branches on raw type strings.

## Related

- [Architecture](../../explanation/architecture.md)
- [Templates](templates.md)
- [Generated bindings](generated-bindings.md)
- [Reflection](reflection.md)
- [ADR-0005: Golden Files in Git](../../explanation/decisions/0005-golden-files-in-git.md)
- [ADR-0004: Virtual Mixins](../../explanation/decisions/0004-virtual-mixins.md)
