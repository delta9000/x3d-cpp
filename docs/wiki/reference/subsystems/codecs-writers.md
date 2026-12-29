---
title: Codec writers
summary: Look up the XML, ClassicVRML, VRML97, JSON and canonical XML writers.
tags: [subsystem, codecs, writers, xml, vrml, json, serialization]
updated: 2026-12-23
related:
  - ../../explanation/architecture.md
  - canonical-xml.md
  - parse-readers.md
---

# Codec writers

## Purpose

The codec writers serialize an in-memory `x3d::runtime::X3DDocument`.

| Output | Writer | Extension |
|---|---|---|
| X3D XML | `XmlWriter` | `.x3d` |
| X3D ClassicVRML | `VrmlWriter` | `.x3dv` |
| VRML97 | `Vrml97Writer` | `.wrl` |
| X3D JSON | `JsonWriter` | `.json`, `.x3dj` |
| X3D Canonical Form | `CanonicalXmlWriter` | `.x3d` |

## Behavior

- PROTO serialization preserves `IS/connect` mappings and node-valued
  interface defaults across XML, JSON, and ClassicVRML.
- ClassicVRML output supplies type-default values when
  initializeOnly/inputOutput PROTO interface or node author-field declarations
  have no stored value, as required by the encoding grammar; EXTERNPROTO
  interface declarations carry no values.
- Declaration and field `appinfo`/`documentation` are stored on
  `ProtoDeclaration`, `ExternProtoDeclaration`, and `ProtoField`, and
  preserved in XML, canonical XML, and JSON.
- ClassicVRML carries them, and the `dir`, `http-equiv`, `lang` and `scheme`
  of a `meta`, in the versioned x3d-cpp comments from
  [ADR-0062](../../explanation/decisions/0062-classic-prototype-metadata-comments.md).
- Standard-only consumers may discard those comments; this is an SDK
  round-trip convention, not an ISO metadata production.

The ClassicVRML and VRML97 writers can move a prototype declaration before a
sequence of ordinary child nodes to keep an MFNode list together. They
preserve child order and sharing. A prototype instance or declaration in
the sequence prevents this rewrite. See [PROTO expansion](proto-expand.md) for
the remaining cross-encoding ordering limits.

## VRML97 down-conversion

`Vrml97Writer::writeDocument(doc)` returns UTF-8 text beginning with
`#VRML V2.0 utf8`. The SDK and authoring headers expose the writer and
`Vrml97WriteWarning`. Read `writer.warnings()` after each call for the
diagnostics from that write.

For the complete list of built-in nodes, fields, and events, see
[ISO/IEC 14772-1 clause 6](https://www.web3d.org/documents/specifications/14772/V2.0/part1/nodesRef.html).

| X3D input | VRML97 output |
|---|---|
| `PROFILE`, `COMPONENT` | Omitted. |
| `META`, `Metadata*` nodes, built-in `metadata` fields, and prototype `appinfo` / `documentation` | Omitted with one `Metadata` warning per document. |
| `UNIT` | Omitted. Numeric values keep their authored units. Each nonidentity unit emits an `UnsupportedStatement` warning. |
| `Collision.enabled`, `LOD.children`, `Switch.children` | `collide`, `level`, and `choice`, including event aliases and `IS` bindings. X3D’s integer `LOD.level_changed` is omitted. VRML97’s `level_changed` carries the child list. |
| `StaticGroup` | `Group` with its children and bounding box. |
| `ColorRGBA` | `Color` when every alpha equals 1. |
| `CoordinateDouble` | `Coordinate` when each coordinate is exactly representable as a finite single-precision value. |
| Node without a supported mapping | Omitted with an `UnsupportedNode` warning naming its type and DEF. An empty group preserves its index in a `Switch` choice list, an `LOD` level list, or an MFNode prototype default or override. |
| Field absent from its VRML97 node interface | Omitted. Nondefault values and incompatible `IS` bindings emit `UnsupportedField`, for example `Viewpoint.centerOfRotation`, `TimeSensor.pauseTime`, `Appearance.shaders`, and `ImageTexture.textureProperties`. |
| Defaults | The reader and writer use the VRML97 defaults for `CylinderSensor.diskAngle`, `NavigationInfo.type`, `SpotLight.beamWidth`, `SpotLight.cutOffAngle`, and `Viewpoint.fieldOfView`. X3D values that differ are written explicitly. |
| PROTO and EXTERNPROTO | `field`, `eventIn`, `eventOut`, and `exposedField` declarations, compatible `IS` bindings, node defaults, and instance values. Field types outside VRML97 are omitted with `UnsupportedField`. A PROTO with an unavailable primary node is omitted with `UnsupportedStatement`, and its instances emit `UnsupportedNode`. |
| Script | `url`, `directOutput`, `mustEvaluate`, and compatible author fields. Inline `sourceCode` becomes a `javascript:` URL, or keeps the `ecmascript:`, `javascript:` or `vrmlscript:` prefix it already has. VRML97 Script accepts `field`, `eventIn`, and `eventOut`. An author `inputOutput` declaration emits `UnsupportedField`. |
| ROUTE | Written when both DEFs survive and the events have compatible directions and matching VRML97 types. An incompatible or missing endpoint emits `UnsupportedRoute`. Converting `ColorRGBA.color` or `CoordinateDouble.point` changes the field type, so their ROUTEs and `IS` connections are omitted. |
| IMPORT and EXPORT | Omitted with `UnsupportedStatement`. |

Serialization raises an error for a cyclic node graph, a retained name
that is invalid as a VRML97 identifier, or a numeric literal containing
infinity or NaN.

The writer preserves local DEF/USE identity for retained nodes. It writes
resource URLs as supplied. Convert linked scenes separately for a VRML97
viewer, and use Script code and assets that the viewer supports.

## Number precision

Pass `WriterOptions` to the `XmlWriter`, `VrmlWriter`, `Vrml97Writer`, or `JsonWriter`
constructor. The type is available through `x3d/sdk.hpp` and `x3d/authoring.hpp`.

| Option | Default | Applies to | Not applied to |
|---|---|---|---|
| `significantDigits` (`x3d convert --precision N`) | Unset, shortest round-trip formatting | SF and MF forms of Float, Double, Vec2f/3f/4f, Vec2d/3d/4d, Rotation, Color, ColorRGBA, Matrix3f/4f, and Matrix3d/4d. An integer from 1 to 17 caps the significant digits in each component. Values already within the cap keep their spelling. | Time, integers, booleans, strings, enums, images, quaternions, UNIT conversion factors, and all canonical XML output. |
| `mapUrl` | Unset | Each entry of every MFString field named `url` or ending in `Url`, on nodes, in author fields, PROTO interface defaults and PROTO instances, and of EXTERNPROTO urls. An interface field with another name counts when IS leads to such a field. The function gets the entry as the document has it, and what it returns is written instead. | Fields of unknown nodes, the code of a Script, and canonical XML output. |
| `seeResourceUrls` | Unset | The same url lists, each as a whole and before `mapUrl`, except an Anchor's and those of interface fields that only reach an Anchor. | As for `mapUrl`. |

Nonfinite numbers (infinity, NaN) have no literal in the VRML97 grammar, in
JSON, or in canonical XML. `Vrml97Writer`, `JsonWriter` and `CanonicalXmlWriter`
throw `std::runtime_error` naming the field type when a value holds one.

## UNIT output after normalization

- Parsed documents retain authored UNIT declarations and values for round-trip
  serialization.
- Runtime entry (`normalizeRuntimeUnits`) converts authored dimensional fields
  in place and sets `Scene::hasNormalizedUnitValues`.
- After that, every document writer (XML, canonical XML, JSON, ClassicVRML)
  and XML scene output divides each dimensional value by the document's UNIT
  factors (`authoringValue` in `runtime/codecs/UnitSerialization.hpp`), so the
  output carries the same UNIT header and values in authoring units. The
  dimension rules are the ones normalization uses (`unit_detail::rescale`).
- Default elision compares the runtime value, because an omitted field reads
  back as the canonical default. Authored defaults under nonidentity units are
  kept (`authoredUnitDefaults`).
- Values that are not normalized are written as stored: PROTO declaration
  bodies, PROTO interface defaults and the `fieldValue`s of re-emitted
  ProtoInstances, and an Inline's expanded content (the Inline is written by
  its `url`).
- Writers read the scene and never mutate it.
- Node-only writer APIs lack Scene provenance and do not provide this
  document-level protection.

## Key files

| File | Role |
|---|---|
| `runtime/codecs/X3DCodecs.hpp` | Umbrella include that pulls in all codecs (writers + readers + XmlLite) |
| `runtime/codecs/XmlWriter.{hpp,cpp}` | Runtime model → X3D-XML; public entry points and ordinary renderer in `x3d::codec` |
| `runtime/codecs/VrmlWriter.hpp` | Runtime model → ClassicVRML (X3D ClassicVRML / `.x3dv`); definitions in `VrmlWriter.cpp` |
| `runtime/codecs/Vrml97Writer.{hpp,cpp}` | Runtime model → VRML97 (`.wrl`), including the built-in interfaces and write diagnostics |
| `runtime/codecs/JsonWriter.hpp` | Runtime model → X3D-JSON; definitions in `JsonWriter.cpp` |
| `runtime/codecs/CanonicalXmlWriter.{hpp,cpp}` | X3DC14N entry point, renderer, and value-formatting helpers |
| `runtime/codecs/XmlGraphBuilder.{hpp,cpp}` | Shared XML graph construction; explicit value-format/default-comparison and child/attribute-order policies |
| `runtime/FieldValue.hpp` | Declares the typed field value, its scalar views and conversions, `readFieldValue` and `sameFieldValue`. |
| `runtime/FieldValue.cpp` | The authoring runtime defines copy, move and destruction for `FieldValue`. |
| `runtime/codecs/FieldValueIO.cpp` | The authoring runtime compiles the field visitors here once for all callers, alongside the wire codec. |
| `runtime/codecs/FieldValueIO.hpp` | Bidirectional field-value IO: `formatValue` (`std::any` → wire string) and `parseValue` (wire string → `std::any`), all type-switched on `X3DFieldType`; also low-level helpers (`fmtFloat`, `parseFloat`, `tokenize`, `parseMFString`, …). Floats/doubles serialize in shortest round-trip form (`std::to_chars`): authored digits like `0.9` survive a round-trip verbatim instead of expanding to `0.899999976`, and `parse(format(v)) == v` bit-exactly, negative zero included (`-0`; pinned by `fval_extended_test`). `parseFloat`/`parseDouble` read `inf`, `nan` and out-of-range tokens as 0, the value the `value` diagnostic reports. `CanonicalXmlWriter`'s `canonFmtFloat` is deliberately separate — X3DC14N owns its own pinned formatting contract. |
| `runtime/codecs/JsonString.hpp` | Shared JSON string escaping for JsonWriter and the two metadata strings in ClassicVRML comments; control characters never create extra comment lines |
| `runtime/codecs/ProtoNameMaps.hpp` | `fieldTypeName()` and `accessTypeName()` — enum → string helpers shared by the writers; `fieldTypeFromName()` inverts `fieldTypeName()` for the XML, ClassicVRML and JSON readers; `accessTypeFromName()` accepts canonical names and VRML97 aliases |
| `runtime/codecs/FromChars.hpp` / `.cpp` | `codec::fromChars`: `std::from_chars`, with a `strtod` conversion for `float` and `double` where the C++ library has none (libc++ before LLVM 20, macOS before 26). Readers and importers call it for every floating-point number |
| `runtime/codecs/UrlLists.hpp` / `.cpp` | Which fields are url lists, applying `WriterOptions::mapUrl` to them, and `resourceUrls`: the lists a document loads something from |
| `runtime/codecs/Utf8.hpp` / `.cpp` | UTF-8 well-formedness (RFC 3629): the JSON, XML, canonical XML and glTF escapers write U+FFFD for each malformed byte, and `parseDocument` records a `value` reader warning for input that is not UTF-8 |
| `runtime/codecs/XmlLite.hpp` | Lightweight hand-written XML element tree and renderer used by `XmlWriter`, `CanonicalXmlWriter`, and `XmlReader`. `parse` can report the malformed text it read anyway (`xml::Recovery`); `XmlReader` records those as reader warnings. |
| `runtime/codecs/XmlReader.hpp` | X3D-XML → runtime model (counterpart reader; out of scope for this page — see [Codec Readers](parse-readers.md)) |
| `runtime/codecs/tests/` | Per-writer and cross-writer round-trip tests. `writer_text_test.cpp` compares the exact text of all five writers for two scenes in `data/writer_text/`: every statement kind, and a value of every field type. A change to a writer's layout changes those files |

- The XML writers, Classic writer, and XML/Classic readers use
  `ProtoInstance::interfaceField()` for interface lookup.
- A local declaration takes precedence over an external declaration, even when
  the requested field is absent locally.
- JSON retains its existing external-field fallback.
- `x3d::codec::isMF` classifies multiple-value wire types for the Classic
  reader and writer; the writer also handles MFNode structurally.

## Interfaces and seams

### Exposed interface

All writers expose `writeDocument`:

```cpp
// namespace x3d::codec

class XmlWriter {
public:
    // Full document serialization (includes <?xml?> prolog, <X3D><head><Scene>).
    std::string writeDocument(const runtime::X3DDocument &doc);

    // Scene-only serialization (no <X3D> wrapper).
    std::string writeScene(const runtime::Scene &scene);

    // Single-node subtree (no Scene/X3D wrapper; DEF/USE tracking reset).
    std::string writeNode(const std::shared_ptr<X3DNode> &node,
                          const runtime::DynamicFieldStore *authorFields = nullptr,
                          LiveInstances instances = {});
    // Supply the owner for author fields; omitted owner means generated fields
    // plus Script source only. Full document/Scene writers select it automatically.
    // LiveInstances (LiveInstances.hpp) names the ProtoInstance a node of a
    // running scene is, so it is written as one; without it, its expansion is.
};

class VrmlWriter {
public:
    std::string writeDocument(const runtime::X3DDocument &doc);
    std::string writeNode(const std::shared_ptr<X3DNode> &node,   // as XmlWriter::writeNode
                          const runtime::DynamicFieldStore *authorFields = nullptr,
                          LiveInstances instances = {});
};

class Vrml97Writer {
public:
    std::string writeDocument(const runtime::X3DDocument &doc);
    const std::vector<Vrml97WriteWarning> &warnings() const;
};

class JsonWriter {
public:
    std::string writeDocument(const runtime::X3DDocument &doc);
};

class CanonicalXmlWriter {
public:
    std::string writeDocument(const runtime::X3DDocument &doc);
};
```

The field-value IO functions are free functions in `namespace x3d::codec`:

```cpp
// X3D wire string -> std::any (for a FieldInfo `set` thunk).
std::any parseValue(X3DFieldType type, const std::string &s);

// std::any -> X3D wire string (for attribute/field text).
std::string formatValue(X3DFieldType type, const std::any &v);

// Enum-quote stripping: removes double-quote chars from an enum wire value
// before matching against bare token identifiers.
std::string stripEnumQuotes(const std::string &wire);
```

### Strict text codec

`parseFieldValue(type, text)` reads attribute-form text into a `FieldValue`
(`runtime/FieldValue.hpp`) and rejects what the lenient `parseValue` repairs.
`formatFieldValue(value)` writes text that reads back to an equal value. Both are
in `FieldValueIO.hpp`; the readers keep `parseValue`.

| Input | Rejected with a message naming the component |
|---|---|
| Numbers | Incomplete or non-finite tokens; SFFloat-family values outside float range; SFInt32 outside 32 bits |
| Tuples | An SF value without exactly its arity; an MF value that is not a whole number of tuples (`"1 2"` for SFVec3f fails at component 3) |
| SFBool | Anything but `true`, `false`, `TRUE`, `FALSE` |
| MFString | An element that is not double-quoted, an unterminated quote, an escape other than `\"` and `\\` |
| SFImage, MFImage | Pixel counts other than width × height, pixels wider than `numComponents` bytes, more than 4 components. Empty text is an empty MFImage and an error for SFImage |
| SFEnum, MFEnum | An empty token, a single-quoted or half-quoted token, or not exactly one SFEnum token. Each token may be bare or wrapped in one pair of double quotes (`"LEFT" "TOP"`, the XML attribute form). Whether a token is valid is checked where the field is known (`writeField`, retained ingress) |
| SFNode, MFNode | Always: nodes have no text form |

### Serialization strategy common to all writers

| Operation | Behavior |
|---|---|
| Default elision | Writers compare reflected values with defaults for the output encoding. |
| outputOnly fields | Never written (`isBound`, `bindTime`, `isActive`, `pickedGeometry`): runtime results, not authored content. Script and PROTO outputOnly declarations are still written. |
| DEF/USE | The first occurrence of a named node carries its DEF. Later references to the same node use that name. |
| Cycles and depth | A node met again inside its own body is written as a USE when it has a DEF; with none, the writer throws (`WriteNodeGuard.hpp`), as it does past `kMaxNestingDepth` nested nodes. The VRML97 writer throws on any cycle. |
| Names | ClassicVRML writers throw when a name written bare (profile, component, unit, DEF/USE, PROTO, field, `IS`, ROUTE, IMPORT/EXPORT, unknown node type or attribute) is not one ISO/IEC 19776-2 identifier token or is a keyword, since such a name would add statements on reparse. The XML writers throw on an element or attribute name that is not an XML Name. |
| Expanded prototypes and Inlines | Writers emit the captured instance or Inline, including its authored fields. |

#### Unknown nodes

- `XmlGraphBuilder` re-emits a `runtime::UnknownNode` exactly as the XML
  reader kept it: authored attributes in order, its own `containerField`,
  character data, IS connections and children, plus any entries in
  `Scene::opaqueChildren` for the parent.
- The ClassicVRML and JSON writers convert each attribute through
  `codecs/OpaqueValue.hpp` (Classic values, JSON numbers, booleans, strings and
  arrays), write children grouped by field (`field Node` or `field [ ... ]`,
  `"-field": [ ... ]`), character data as `sourceCode` or `#sourceCode`, and
  parked opaque children under their containerField.
- XML, ClassicVRML and JSON conversions of a file with extension nodes are
  lossless and stable in any order; formatting inside a value (commas, number
  spelling in JSON) is normalized. The VRML97 writer drops unknown nodes with a
  diagnostic.
- X3D writers use the generated field types for all declared X3D versions. A document declared 4.0 is
  written with the 4.1 field types, so `streamIdentifier` (MFString since 4.1, SFString
  in the 4.0 UOM, MFString in the 4.0 ISO text) is written quoted, `streamIdentifier='"mic"'`.
  A reader that follows the 4.0 UOM keeps the quotes as part of the name.

The XML, JSON, and ClassicVRML writers emit the document's `profile` from `X3DDocument::profileToken()` (`runtime/X3DDocument.hpp`): the authored spelling when a reader preserved one, else the canonical name for the resolved `Profile`. An unknown/misspelled `profile=` token therefore round-trips unchanged instead of being silently rewritten to `Interchange` (DIAG-PROFILE-COERCE); the reader still resolves it to `Interchange` for profile-fit.

- The two XML writers use `XmlGraphBuilder` for scene traversal, Inline and
  ProtoInstance redirection, DEF/USE, node and author fields, declarations,
  and IS attachment.
- `XmlGraphPolicy` selects the formatter used for both retained values and
  factory-default comparison, authored versus declaration child-field order,
  and insertion versus alphabetical attribute order.
- Each serialization owns its builder state and default cache.
- Document headers and renderers remain separate; canonical XML retains
  `profileName()`, while ordinary XML uses `profileToken()`. Both write
  `headerVersion()`.

### Encoding-specific behaviors

XmlWriter:

- Value fields become XML attributes; `SFNode`/`MFNode` fields become child elements under the child's `containerField` name.
- Enum fields use the `FieldInfo::getEnumString` thunk, respelled for the declared version by `enumTokensForDocVersion` (`VersionHeader.hpp`): a document declaring 4.0 or earlier gets `SPHERE-LOCAL`, 4.1 gets `SPHERE_LOCAL`. The JSON and ClassicVRML writers do the same; a bare `writeScene`/`writeNode` uses the 4.1 spelling. X3D has no enumeration type, so the values are strings: a list has each value in quotes (`justify='"MIDDLE" "MIDDLE"'`), and ClassicVRML quotes single values too (`fogType "EXPONENTIAL"`).
- The inline source of a `Script`, `ShaderPart` or `ShaderProgram` (`codecs/InlineSource.hpp`) is emitted as a `<![CDATA[...]]>` text body rather than an attribute; author `<field>` declarations from the `DynamicFieldStore` are emitted as `<field>` child elements. A literal `]]>` in the source is split across consecutive CDATA sections (`xml::cdataEscape`; the reader concatenates them back — ENC-CDATA-SCRIPT). A CR in it goes between two sections as `&#xD;`.
- ProtoBody re-emit uses a fresh `XmlGraphBuilder` with the same policy and isolated DEF/USE bookkeeping; `IS` connections are threaded via `bodyIsc_` so `<IS><connect>` blocks appear at any nesting depth inside the body.
- Un-expanded `ProtoInstance`s that were not resolved (no graph node) are re-emitted from `scene.protoInstances` so they survive a round-trip. A `fieldValue` read without a declaration keeps its attribute text, which the XML and JSON writers write back; with a declaration, that text is parsed as the interface field's type (`typedFieldValue`).
- C0 control characters other than tab, LF and CR, which XML 1.0 cannot carry even as character references, are written as U+FFFD in attribute values and CDATA (`xml::escape`, `xml::cdataEscape`, and the canonical writer's escaper).

VrmlWriter:

- Emits `#X3D V<version> utf8` header; sub-3.0 version tokens are floored to `3.0` (VP-2 conformance) by the shared `codec::headerVersion` (`VersionHeader.hpp`), which the XML, canonical XML and JSON writers also use for their `version` attribute, schema location and DOCTYPE. It keeps only the version's leading digits and dots, since the token is read verbatim from the input.
- MF values are always bracketed with `[... ]` to satisfy the ClassicVRML grammar (ISO/IEC 19776-2 `mfValue ::= '['... ']'` — bare runs truncate on reparse).
- `SFBool`/`MFBool` tokens are uppercased to `TRUE`/`FALSE` (VRML convention, not XML/JSON).
- `SFString` values are double-quoted with `\"` / `\\` escaping; `MFString` self-quotes via `fmtMFString`.
- Author Script field declarations (from the `DynamicFieldStore`) are re-emitted as `accessType FieldType name [default]` interface lines inside the node body.
- A node placed directly inside a Script or shader, which X3D does not allow, is written as `field [ ... ]`. Our reader takes `field` before a `[` as that node list and not as a declaration.
- Inline source goes in front of the other `url` entries, because ClassicVRML has no field for it (ISO/IEC 19776-2). A `Script` gets an `ecmascript:` entry, or keeps the scheme its text starts with; a `ShaderPart` or `ShaderProgram` gets a percent-encoded `data:text/plain,` entry. Read back, the program is in `url`, not in `sourceCode`.
- An instance of an undeclared prototype keeps its field values as numbers, booleans, strings or lists (`codecs/OpaqueValue.hpp`).
- `IS` connections are emitted as `nodeField IS protoField` lines inside the body node's braces.
- Nested prototype instances occupy their parent’s SFNode or MFNode field.

JsonWriter:

- Follows the [Web3D X3D JSON schema](https://www.web3d.org/specifications/x3d-4.0-JSONSchema.json): value attributes are prefixed `@`; node-child slots are prefixed `-`. An SFNode slot holds one object and an MFNode slot an array. The `X3D` object has an `encoding` member.
- SF structured types (vectors, colors, rotations) are serialized as JSON number arrays; scalars use native JSON types (numbers, booleans, strings).
- MFString is a JSON string array.
- ROUTE, IMPORT and EXPORT statements are entries of the `-children` array of the `"Scene"` or `ProtoBody` object, after its nodes.
- `IS` connections are emitted as an `"IS": { "connect": [...] }` member.
- Inline source of a `Script`, `ShaderPart` or `ShaderProgram` is emitted as `"#sourceCode": [...]` (one element per line); author fields as a `"field": [...]` array member.

CanonicalXmlWriter (X3DC14N):

- Shares semantic graph construction with `XmlWriter`; keeps a separate renderer and explicit canonical policies, as amended in [ADR-0008](../../explanation/decisions/0008-canonicalize-source-provenance.md).
- Attributes sorted alphabetically within each element; single-quote attribute delimiters.
- Canonical escaping: `&amp;`, `&lt;`, `&gt;`, `&apos;` (not `&quot;` — single-quoted context).
- Adds DOCTYPE line (`<!DOCTYPE X3D PUBLIC "ISO//Web3D//DTD X3D <ver>//EN"...>`) and `xmlns:xsd` / `xsd:noNamespaceSchemaLocation` on `<X3D>`.
- Number formatting via `canonFmtFloat` / `canonFmtDouble`: shortest round-trip representation (`std::to_chars` with `chars_format::general`). Integers emit without a decimal point for floats; doubles always retain a decimal point (e.g. `0.0` not `0`) per X3DJSAIL behavior.
- See [Canonical XML writer](canonical-xml.md) for the full X3DC14N page.

### Seam points

- `runtime::X3DDocument` / `runtime::Scene` — the root input type; writers read `rootNodes`, `protoDeclarations`, `externProtoDeclarations`, `protoInstances`, `expandedSources`, `expandedInlines`, `routes`, `imports`, `exports`, `head`.
- `X3DNode::fields()` → `FieldTable` — the reflection table that drives field iteration; writers call `FieldInfo::get`, `FieldInfo::isNode()`, `FieldInfo::isEnum()`, `FieldInfo::getEnumString`, `FieldInfo::isReadable()`.
- `X3DNodeFactory::create(typeName)` — instantiates a fresh default node for default-elision comparison; cached in `defaults_`; for the XML writers, the cache belongs to the per-serialization graph builder.
- `DynamicFieldStore::authorFields(node)` — the author `<field>` declarations of a Script, shader or unknown node, which every writer emits after the built-in fields.
- Scene/declaration author owner — the VRML and JSON writers retrieve declarations from the current `Scene::authorFields` or `ProtoDeclaration::authorFields` store. Writers use the declaration owner for prototype bodies. Bare-node XML writing accepts an optional explicit store; without one it emits generated fields and Script source only. See [ADR-0057](../../explanation/decisions/0057-scene-owned-author-fields.md).
- `codec::inlineSource(node)` (`codecs/InlineSource.hpp`) — the inline source of a `Script`, `ShaderPart` or `ShaderProgram`; every writer uses it.
- `formatFieldValue` / `parseFieldValue` (`FieldValueIO.hpp`) — the single text↔value bridge; both readers and writers call this; it is the only place where `X3DFieldType` → wire-format logic lives.

## Related

- [Canonical XML writer](canonical-xml.md)
- [Codec Readers](parse-readers.md)
- [Architecture](../../explanation/architecture.md)
