---
title: Canonical XML writer
summary: X3D canonical-XML writer (X3DC14N) for byte-stable, deterministic output used by the canonicalize gate.
tags: [subsystem, canonical, xml, x3dc14n, canonicalize]
updated: 2026-12-12
related:
  - ../../explanation/architecture.md
  - codecs-writers.md
  - ../../explanation/decisions/0008-canonicalize-source-provenance.md
---

# Canonical XML writer

The Canonical XML Writer serializes the runtime document model to X3D Canonical Form (X3DC14N): a deterministic, byte-stable XML dialect whose rules are derived from X3DJSAIL's `-canonical` mode. Its purpose is to give the toolchain a fixed-point output that can be compared byte-for-byte across runs, tools, and versions — the foundation of the `x3d canonicalize` command and the canon-gate regression suite.

- `CanonicalXmlWriter` and `XmlWriter` use one semantic graph builder,
  `XmlGraphBuilder`, with explicit policies for value formatting, default
  comparison, child-field order, and attribute ordering.
- Their renderers remain separate, preserving each format's quoting, escaping,
  and document headers.
- [ADR-0008](../../explanation/decisions/0008-canonicalize-source-provenance.md)
  records this boundary in its November 5, 2026 amendment.

## Purpose

X3D files produced by different authoring tools vary arbitrarily in attribute order, number precision, whitespace, and quote style. Downstream diff-based gates need a deterministic normal form.

## Behavior

`CanonicalXmlWriter` enforces eight X3DC14N rules:

1. XML prolog: `<?xml version="1.0" encoding="UTF-8"?>`
2. Version-appropriate X3D DOCTYPE line (covers 3.x and 4.x).
3. Attributes sorted alphabetically by name within each element.
4. Single-quote attribute delimiters.
5. X3DC14N escaping in attribute values: `&amp;`, `&lt;`, `&gt;`, `&apos;` (not `&quot;` — the delimiter is a single quote).
6. 2-space-per-level indentation; one element per line.
7. Minimal number formatting: shortest round-trip `float`/`double` via `std::to_chars`; integers emit without a decimal point (`0`, not `0.0`); doubles always include a decimal point (`0.0`, not `0`) to avoid type-mismatch on re-parse.
8. Structural fidelity: DEF/USE sharing, ProtoDeclare/ProtoBody/IS connections, ROUTE, IMPORT/EXPORT, `<head>` meta, `xmlns:xsd`, and `xsd:noNamespaceSchemaLocation` are all preserved.

The output is idempotent: `canonicalize(canonicalize(x)) == canonicalize(x)` byte-for-byte. This property is the hard (100%-required) gate in the canon-gate test suite.

- `ProtoDeclare` and `ExternProtoDeclare` retain `appinfo` and `documentation`
  on both the declaration and each interface field.
- Scalar defaults, node defaults, and event fields use the same attribute
  writer.
- The regression in
  `runtime/codecs/tests/proto_appinfo_json_roundtrip_test.cpp` checks metadata
  through XML/JSON/canonical XML hops and canonical idempotence.
- The ClassicVRML hop uses an [SDK comment
  convention](../../explanation/decisions/0062-classic-prototype-metadata-comments.md)
  because that encoding has no standard metadata slot.

## Key files

| File | Role |
|---|---|
| `runtime/codecs/CanonicalXmlWriter.{hpp,cpp}` | Public writer, canonical renderer, and canonical value-formatting helpers in `x3d::codec` |
| `runtime/codecs/XmlGraphBuilder.{hpp,cpp}` | Shared semantic traversal with explicit formatting and ordering policies |
| `runtime/codecs/X3DCodecs.hpp` | Umbrella codec header — `#include`s `CanonicalXmlWriter.hpp` alongside the other writers |
| `include/x3d/sdk.hpp` | Re-exports `x3d::codec::CanonicalXmlWriter` as `x3d::sdk::CanonicalXmlWriter` |
| `tools/x3d_cli/canonicalize.cpp` | `cmdCanonicalize` uses `sdk::CanonicalXmlWriter` and writes to stdout or the file named by `-o` |
| `tools/x3d-cli/canonicalize_unit_test.cpp` | 13 focused unit tests (T1–T13); the ctest target `x3d_canonicalize_unit_test` |
| `tools/x3d-cli/canon_gate.cpp` | Three-tier differential gate vs X3DJSAIL golden fixtures; run via `mise run canon-gate` |

## Interfaces and seams

### Exposed interface

```cpp
// namespace x3d::codec (also re-exported as x3d::sdk::CanonicalXmlWriter)
class CanonicalXmlWriter {
public:
    /// Serialize a full document to its X3D Canonical Form string.
    std::string writeDocument(const runtime::X3DDocument &doc);
};
```

`writeDocument` is the single public entry point. It accepts the parsed runtime
document model and returns the complete canonical XML string including prolog
and DOCTYPE. Each call creates a local `XmlGraphBuilder`; its DEF/USE tracking and
default-value cache last for that serialization. PROTO interface defaults and
body nodes share a fresh declaration-local builder with the same policy.

### Formatting helpers

| Function | Role |
|---|---|
| `canonEscape(s)` | Single-quote-context XML escaping (`&amp;`, `&lt;`, `&gt;`, `&apos;`) |
| `canonFmtFloat(v)` | Shortest round-trip `float` string; integer fast-path emits `"0"` not `"0.0"` |
| `canonFmtDouble(v)` | Shortest round-trip `double` string; always includes a decimal point |
| `canonFormatValue(type, v)` | Dispatches over all `X3DFieldType` values; uses `canonFmtFloat`/`canonFmtDouble` for numeric types |
| `x3dDoctype(version)` | Returns the DOCTYPE line for a given version string |
| `x3dSchemaLocation(version)` | Returns the XSD schema URL for the `xsd:noNamespaceSchemaLocation` attribute |

### Seam points

- Runtime document model — `writeDocument` takes `const runtime::X3DDocument &`. The document is produced by any of the parse readers (XML, VRML, JSON); the writer is agnostic to which reader was used.
- Reflection / `FieldTable` — field enumeration, default comparison, and enum-string formatting are driven by the generated reflection `FieldTable` (same path as `XmlWriter`). The canonical writer calls `node->fields()`, `f.get()`, `f.getEnumString`, and `X3DNodeFactory::create` for default-value comparison; it does not contain any per-node code.
- `DynamicFieldStore` / `effectiveFields()` — Script author fields (declared via `<field>` elements) are serialized through `runtime::effectiveFields(script, store)`, using the current Scene/declaration owner, the same explicit seam used by the event cascade and routes layer. Author fields beyond the static field count are emitted as child `<field>` elements with `accessType`/`name`/`type` and optional `value`.
- `ProtoInstance::expanded` flag — un-expanded proto instances are round-tripped via `scene_->expandedSources` and `scene_->protoInstances`; expanded instances are written as their expanded node with a back-pointer to the proto instance element.
- Inline round-trip — expanded `Inline` nodes are looked up in `scene_->expandedInlines` and serialized as their original Inline element, not the expanded subtree.
- Shared graph construction — `XmlGraphBuilder` handles scene traversal,
  Inline/ProtoInstance redirection, DEF/USE, author fields, declarations, and IS
  attachment. Canonical XML selects `canonFormatValue` for both emission and
  factory-default comparison, declaration-order node fields outside PROTO bodies,
  and alphabetical attribute sorting. Ordinary XML selects `formatValue`,
  authored child-field order, and attribute insertion order. PROTO body statement
  order is shared. `renderCanonical` writes the prepared tree with single quotes;
  `XmlWriter::render` keeps double quotes. Test T11 checks that using the canonical
  writer does not alter subsequent ordinary XML output.

### What it depends on

| Dependency | Why |
|---|---|
| `DynamicFieldStore.hpp` | `effectiveFields()` for Script author fields |
| `FieldValueIO.hpp` | `fmtBool`, `fmtMFString`, `fmtMatrixF/D`, `fmtImage` for non-numeric field types |
| `ProtoNameMaps.hpp` | `accessTypeName`, `fieldTypeName` for field/IS serialization |
| `Script.hpp` | `Script` dynamic-cast for CDATA source code + author field serialization |
| `X3DNodeFactory.hpp` | `X3DNodeFactory::create` — instantiates a default node per type for default-suppression |
| `X3DRuntime.hpp` | `runtime::X3DDocument`, `runtime::Scene`, `runtime::ProtoInstance`, etc. |
| `XmlLite.hpp` | `xml::Element` tree used internally for two-phase build-then-render |

## Related

- [Architecture](../../explanation/architecture.md)
- [Codec writers](codecs-writers.md)
- [ADR-0008: Canonicalize Source-Provenance Handling](../../explanation/decisions/0008-canonicalize-source-provenance.md)
