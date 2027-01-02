---
title: Parse readers
summary: Parse frontend — XML, VRML97, Classic VRML, and JSON readers; node builder; encoding sniffing; version-inference ladder.
tags: [subsystem, parse, readers, xml, vrml, json, version-inference]
updated: 2027-01-02
related:
  - ../../explanation/architecture.md
  - proto-expand.md
  - inline-expand.md
  - codecs-writers.md
  - scene-graph.md
  - ../../explanation/decisions/0007-version-inference-ladder.md
  - ../../explanation/decisions/0014-dynamic-field-foundation.md
---

# Parse readers

## Purpose

The parse frontend turns raw X3D bytes — in any of four encodings (XML, Classic VRML, VRML97, JSON) and optionally gzip-compressed — into the runtime document model (`x3d::runtime::X3DDocument`). It owns encoding detection, version inference, node and field population via the reflection layer, DEF/USE identity, ROUTE capture, PROTO/EXTERNPROTO structural capture, IMPORT/EXPORT, and Script author-field capture (the S1 seam).

## Behavior

- After the document is built it triggers PROTO/Inline expansion through
  injectable resolver seams.
- Unknown node types and unknown field names are skipped gracefully
  (lenient-read policy); only unrecoverable malformation throws.
- The XML reader throws on an element or attribute name that is not an XML 1.0
  Name (`xml::isName` in `codecs/XmlLite.hpp`), such as `<">`.
- An XML, JSON or ClassicVRML syntax error that stops the read ends its message
  with `at line L, column C` (1-based; columns count bytes). A mismatched XML
  end tag also names the line of the start tag, and an unterminated ClassicVRML
  string names its opening quote. An unterminated
  attribute value names its opening quote, and an element left open at the end
  of input names its start tag. Resource-limit and cancellation errors keep
  their own type and message.
- A reader sets `X3DDocument::rootMissing` when the source has no X3D root element,
  root object or file header. The content found is still kept. Inline loaders use
  the flag to [pass over a file that is not X3D](inline-expand.md#behavior).
- `NULL` in a ClassicVRML or VRML97 node list is skipped with a `Syntax` warning,
  since ISO/IEC 19776-2 allows only nodes there. As the value of an SFNode field it
  is legal and gives no warning.
- ClassicVRML content without a `#` header line is read from its first line;
  a header version with no leading integer (`#X3D Vbeta`) leaves the version
  undeclared, and an enum field with no value before `}` is skipped.
- A JSON member that holds an array of objects (`-children`, `ROUTE`, `field`,
  `component`, ...) may also hold one bare object.
- JSON numbers are read with `std::from_chars` (independent of `LC_NUMERIC`); a
  magnitude past `double` overflows to infinity and one below it to zero. The
  magnitude is the decimal order of the first non-zero digit plus the exponent,
  so `1000…0e-1` with 400 zeros overflows.
- The ClassicVRML, VRML97 and JSON readers decode a well-formed numeric value
  (`Int32`, `Float`, `Double`, `Time`, `Vec*`, `Color*` and `Rotation` types)
  straight from the source text (`readNumbers`, `parse/NumberRun.hpp`). A value
  with a leading `+`, a hexadecimal or out-of-range number, a partial tuple or
  another token goes through `FieldValueIO`, which repairs and reports it.
- An XML attribute value with an inner same-kind quote (`content='it's'`) is
  recovered with a `Syntax` warning: the value runs to the next same-kind quote that is
  followed by whitespace, `>`, `/` or the end of input, so a following
  attribute is still read as its own. An element that repeats an attribute is
  read with a `Syntax` warning.

### Input-hardening (DoS guards)

- The recursive-descent readers descend attacker-controlled structure, so each
  caps nesting depth against a shared ceiling (`runtime/RecursionLimits.hpp`,
  `x3d::kMaxNestingDepth` = 1000): the XML tokenizer
  (`parseElement`↔`parseContent`), JSON (`parseValue`↔`parseArray`/
  `parseObject`), and ClassicVRML/VRML97 (`parseNode`↔`parseNodeBody`, and PROTO bodies through
  `parseProto`↔`parseSceneBody`, which share the node count) throw
  `std::runtime_error` past the cap instead of overrunning the native stack
  (SEC-1).
- Independently, `SFImage`/`PixelTexture` pixel parsing clamps `numComponents`
  to the spec range `[0,4]` before unpacking, so a hostile token cannot
  trigger a signed-shift overflow or a multi-GB allocation (SEC-2).
- Legitimate documents nest far below the cap and are unaffected.
- The file front door is hardened against the same adversary.
- Gzip input is inflated with a decompressed-size ceiling
  (`kMaxDecompressedBytes`, default 256 MiB) clamping both the initial
  reservation and the grow loop, so a decompression bomb or a forged ISIZE
  footer cannot drive an OOM (SEC-5, `Inflate.hpp`). A multi-member stream
  (`cat a.gz b.gz`, RFC 1952 §2.2) decodes member by member, each checked
  against its own CRC32/ISIZE, with the ceiling on the total; trailing zero
  padding is ignored and other trailing bytes are an error.
- The default `Inline`/`EXTERNPROTO` resolvers canonicalize a file-like `url`
  and confine it to a configurable root — `parseFile()`/ `parseDocument()`
  default it to the source file's own directory (a secure default for
  untrusted input: absolute urls and `../` cross-directory reads like
  `url='/etc/passwd'` are rejected, SEC-3), while a tool parsing a trusted
  tree passes a wider `confineRoot` so legitimate `../` references within it
  resolve (the conformance CLI gate does this with the corpus root).
- A relative url that names no file is percent-decoded and tried again
  (`my%20box.x3d` names `my box.x3d`), inside the same root.
- Either way the canonical path keys the cross-file cycle guard, so spelling
  aliases (`./a.x3d` vs `a.x3d`) cannot defeat it (SEC-4).
- See `runtime/parse/PathConfine.hpp` and
  [ADR-0038](../../explanation/decisions/0038-local-resolver-path-confinement.md).
- Embedders needing remote/non-filesystem access supply their own resolver.
- The front doors also share a synchronous per-thread parse session across
  nested resolver calls.
- `ParseLimits` bounds one top-level parse, nested documents and PROTO
  expansion included (ADR-0099):

  | Limit | Default | Counts |
  |---|---|---|
  | `maxDocumentDepth` | 64 | include depth, the top-level document included |
  | `maxInputBytes` | 256 MiB | cumulative input bytes, every use of a cached file included |
  | `maxNodes` | 10,000,000 | built-in nodes created by readers, PROTO clones and Inline groups |
  | `maxProtoInstances` | 1,000,000 | PROTO instances expanded, nested ones per outer expansion |
  | `maxInlineLoads` | 10,000 | Inline and InlineGeometry loads attempted |
  | `maxFieldElements` | 64 Mi | tokens of one field value, or characters of a string value |
  | `maxClonedFieldBytes` | 512 MiB | MF element and string bytes of the fields PROTO expansion copies, summed over every instance. Values that instances share count in full, because later work can need each one |
  | `budget` | none | caller cancel flag and deadline (`x3d::Budget`, `runtime/ResourceBudget.hpp`) |

- A `LoadLimitsScope` (`runtime/parse/ParseLimits.hpp`) sets the limits that a
  thread's resolver-driven loads use outside a parse. `RuntimeSession` opens one
  from [`SessionOptions::parseLimits`](../runtime-session.md#resource-resolution)
  around its construction and each tick.
- A set cancel flag or a passed deadline throws `x3d::OperationCancelled` (a
  `ParseResourceLimitError`) at the next node, instance or Inline charge;
  `loadFile`/`loadDocument` report it as `LoadResult::Status::Cancelled`.
- One top-level parse reads each file once: the default Inline and
  EXTERNPROTO resolvers reuse its bytes for every later use and parse each
  use afresh, so every load gets its own nodes.
- `X3DDocument::parseStats` holds the counts (`nodes`, `protoInstances`,
  `inlineLoads`, `fileReads`, `clonedFieldBytes`).
- File reads are checked before growing the buffer; gzip consumes both
  compressed and decoded bytes.
- Failed URL candidates still consume their input allowance.
- Exceeding a budget throws `x3d::ParseResourceLimitError` through
  Inline/EXTERNPROTO fallback and PROTO expansion; ordinary missing or
  malformed URL candidates remain lenient.
- Independent top-level calls start fresh, including after exceptions.
- These limits bound parser input, not expanded scene heap size or bytes
  fetched internally by custom asset backends.
- Nested calls inherit the outer limits rather than widening them;
  asynchronous custom resolvers must enforce their own budgets.

The subsystem boundary is everything under `runtime/parse/`. The entry point for consumers is `parseFile()` / `parseDocument()` in `runtime/parse/X3DParse.hpp`. Reader declarations are in headers; their implementations are compiled from `runtime/parse/*.cpp` in `namespace x3d::codec`.

- Readers record successfully assigned scalar field names in
  `Scene::authoredScalarFields`, keyed by weak node identity.
- This keeps an explicit value distinct from an absent field even when the
  value equals the generated default; DEF/USE shares one identity.
- PROTO readers transfer the declaration-local scene's interface and body
  marks to `ProtoDeclaration::authoredScalarFields`, so an externally resolved
  declaration keeps its marks after its source document is destroyed.
- Unknown and read-only fields are not recorded.

### Reader rules

The VRML97 reader accepts the `#VRML V2.0 utf8` header and uses the VRML97
built-in defaults. It maps field assignments, `IS` connections, and ROUTE
endpoints into their X3D spellings. A ClassicVRML header selects X3D defaults
and names. VRML 1.0 input raises an exception. Strict mode also raises an
exception for a reader warning. See the
[VRML97 mapping table](codecs-writers.md#vrml97-down-conversion).

JSON document reads require exactly one JSON value. Trailing whitespace is
accepted; trailing garbage or another JSON value throws. The regression case
`json_document_rejects_trailing_content` exercises JsonLite, JsonReader, and
`parseDocument()`.

- Node factory — all readers instantiate nodes via `X3DNodeFactory::create(typeName)`, which is the same factory used everywhere else in the runtime.
    - Unknown type names return null, and the reader records a `ReaderWarning{Kind::UnknownNode}` in `X3DDocument.readerWarnings` so `x3d validate` reports it (DIAG-UNKNOWN-NODE).
    - Every reader then keeps the node as an opaque `runtime::UnknownNode` (`runtime/X3DProto.hpp`): type name, DEF, authored values as XML attribute text in source order, character data, and child nodes, which are read normally so their DEFs resolve.
    - ClassicVRML and JSON values have no field type to go by, so `codecs/OpaqueValue.hpp` reads each as numbers and booleans or strings, single or a list, and stores the XML text (a Classic `TRUE` becomes `true`, a bracketed string list becomes `"a" "b"`). A Classic or JSON child node keeps the field it was written in.
    - Character data travels as a `sourceCode` string in ClassicVRML and as `#sourceCode` lines in JSON.
    - Unknown means a vendor extension, a misspelling, or a node from a spec newer than the bindings (4.1). Every 4.1 node is typed (ADR-0077).
    - It sits in the parent's named slot or `children` field; when the parent has neither (an extension element under an `IndexedFaceSet`) it is parked in `Scene::opaqueChildren`. `build::attachChild` applies the same rule for ClassicVRML and JSON, and a ClassicVRML field the parent does not have keeps only unknown-type nodes.
    - An `UnknownNode` has an empty field table, so the runtime and the extractor ignore it. Author `<field>` declarations on it go to the author-field store, as on Script. PROTO cloning copies it and its author fields, an IS connection on it writes the interface value as its attribute text (or children for a node value), and a ProtoInstance child expands in place.
    - In a PROTO body, parked children are kept on `ProtoDeclaration::opaqueChildren` and follow their owner's clone on expansion.
    - Discarded with a warning (`preserved` false): a ProtoInstance or PROTO declaration under an unknown node inside a PROTO body, which the body has no statement slot for. Outside a PROTO body a declaration under one is read into the scene and written at scene scope.
    - A Classic unknown type with no `{` body (an EXTERNPROTO name declared later) is still skipped.
    - `ROUTE`, `IMPORT` and `EXPORT` stand wherever a field may (§4.4.8.2, §9.2.5, §9.2.6). Nested among a node's XML children or in a ClassicVRML node body, they are added to the enclosing scene's (or PROTO body's) routes, imports and exports. An `EXPORT` in a PROTO body is discarded with a `Syntax` warning (§9.2.6). A nested `<IS>` is skipped there because the IS pass reads it.
    - `IMPORT` and `EXPORT` keep the optional X3D 4.1 `description` (`Import::description`, `Export::description`): an XML attribute, `@description` in JSON, and `DESCRIPTION "text"` after the names in ClassicVRML. An XML `IMPORT` may name the node in the Inline with `exportedDEF`, the name in ISO/IEC 19776-1 §4.3.12; the writers use `importedDEF`, as the X3D schema does.
- Child placement — a child element goes to the parent field whose containerField matches its `containerField` attribute, else the field of that name; with no attribute, the child type's default containerField is the slot.
    - A metadata node's default is `value`, which names a slot only on a MetadataSet; under any other parent it fills `metadata` (containerFieldChoicesMetadata). `SceneBuilder::attach` and PROTO primary splicing apply the same rule.
    - When no field matches, the child goes to `children`, else the first storage node field (writable, readable if MFNode, not `IS` or `metadata`): a Shape under CADFace fills `shape`. The reader notes a preserved `UnknownField` warning, since other browsers drop such a child.
    - A child named into a field that cannot hold it (an input-only MFNode such as `addChildren`, an output-only field) or under a parent with no node field is dropped with an `UnknownField` warning.
    - All three readers place children through `build::childField` and `build::attachChild` (`parse/NodeBuilder.hpp`).
    - MFNode children are collected while the parent's body is read and written to each field once (`build::ChildBatch`, `parse/NodeBuilder.hpp`), so a parent with n children reads in O(n). A child attached outside the parent's body, or to a field without a getter, is appended at once.

- Reader-recovery diagnostics — `X3DDocument.readerWarnings` (`runtime/X3DProto.hpp`) is the structured channel for lenient-read recoveries that are not legal X3D: an unknown/misspelled node element (`UnknownNode`), an unknown/misspelled field name whose value is discarded, or a child placed or dropped because its containerField or JSON key names no field that can hold it (`UnknownField`; XML skips namespaced attributes such as `xmlns:*`), a syntax recovery (`Syntax`, listed below), and an unknown `profile=` token coerced to `Interchange` (`ProfileCoerced`, DIAG-PROFILE-COERCE).
    - Every reader (`XmlReader`, `ClassicVrmlReader`/`Vrml97Reader`, `JsonReader`) fills it; `validate` (and so `x3d validate` and the cli-gate verdict) surfaces each as a `node`/`field`/`syntax`/`profile`/`value`/`use`/`version` diagnostic. Each warning holds the line it is about in `line`, and its message ends with `(line N)` ([message format](validation.md#message-format)). `parse/SourceLines.hpp` turns reader offsets into lines.
    - `preserved` is true when nothing was discarded (an opaque unknown node, a recovered missing `}`, an assumed header). `x3d convert` refuses a document with a discarded node, field or syntax recovery unless `--allow-lossy` is given.
    - `Syntax` covers these cases:

    | Encoding | Recovery |
    |---|---|
    | All | A USE of a name no earlier node has, or in a 4.1 document no node of its scope, dropped; a node replaced by a later one in the same SFNode field; an IMPORT without an `inlineDEF` or `importedDEF`, kept; an interface field with an unknown type or access type |
    | ClassicVRML, VRML97 | A stray token or `}`, a missing `}`, an assumed VRML97 header, a number, string or list where a node belongs, an instance field without a value |
    | JSON | A value that is not an object where a node or statement belongs. `null` counts as absent |
    | XML | An unescaped quote inside an attribute value, a repeated attribute, a head statement out of place |

    - `Vrml97Reader::warnings()` keeps its own string list of the same recoveries for strict mode.

- String lists in XML attributes: ISO/IEC 19776-1 5.15 has every string of an MFString in double quotes and does not say how to read text without them. `parseMFString` (`codecs/FieldValueIO.cpp`) reads:

    | Attribute text | Strings |
    |---|---|
    | `"a b" "c"`, with or without commas or one pair of brackets | `a b` and `c` |
    | `Hello World` | One: all the text, without the white space at its ends. Backslashes, quotes further in and brackets are kept. A preserved `value` warning says so |
    | Empty or only white space | None |

    A field the X3D model limits to fixed values, such as `Layout.align`, reads each bare word as one value, since no value holds a space. A list in ClassicVRML or VRML97 keeps bare words apart.

- Version fit (ADR-0077, `runtime/X3DVersionFit.cpp`) — the front door runs `collectVersionWarnings(doc)` after the read and before PROTO and Inline expansion, so only authored content counts.

    | Piece | Behaviour |
    |---|---|
    | `X3DNode::introducedIn()`, `FieldInfo::since` | Earliest X3D version (3.0 to 4.1) that defines the node type, or the field on that node type. Generated. |
    | `X3DDocument::versionDeclared` | False when a reader found no version and read the document as 3.0. A `#VRML V2.0` file declares no X3D version. |
    | `versionUsesAbove(scene, v)` | Authored node types, fields and values newer than `v`, one per distinct use, sorted. Walks the scene graph and every PROTO declaration body. A field counts when the reader recorded it (`Scene::authoredScalarFields`, or `ProtoDeclaration::authoredScalarFields` in a body), when a node-valued field holds a node, or when a ROUTE or IS connection names it (`set_`/`_changed` aliases resolved); a generated default never counts. Three uses outside the field table are version-checked, all needing 4.1: HAnim `loa` 5, an environmental sensor `size` of -1 -1 -1, and a `description` on IMPORT or EXPORT. |
    | `applyVersionDefaults(doc)` | Run after `collectVersionWarnings`. Gives a field whose default changed between versions the declared version's default when the document leaves it out: a `TextureProjector` without `upVector` in a document declaring a version below 4.1 (or undeclared, the 3.0 floor) gets `0 0 1`, the 4.0 default, instead of the generated 4.1 default `0 1 0`, and a `SpotLight` without `beamWidth` below 4.0 gets pi/4 instead of 3 pi/16. The X3D writers always write these two fields (`defaultVariesByVersion`), so the value survives a conversion. |
    | `requiredVersion(scene)` | The lowest version covering the authored content; `x3d validate` prints it as `version fit`. |
    | `collectVersionWarnings(doc)` | One `ReaderWarning{Kind::Version}` per entry of `versionUsesAbove(scene, declared)`, e.g. `IndexedFaceSet.tangent needs X3D 4.1 but the document declares 4.0`. Silent for an undeclared or non-`MAJOR.MINOR` version. The node is still read and typed. |

    - It parallels `rangeWarnings`/`protoWarnings`/`inlineWarnings`.
    - A third kind, `Value`, records an authored value the reader could not take as written:
        - A single value that is short a number (`scale='2'`), or has a word where a number belongs (`radius='big'`), or an integer that does not fit, leaves the field at its default, or at the interface default for a ProtoInstance `fieldValue`. The message ends in "the default is kept".
        - The same value in the declaration of a PROTO, Script or shader `field` counts as no value: a Script or shader field gets its type's default, and a PROTO field leaves the body field it is connected to as the body has it. The message ends in "the declaration has no value".
        - In ClassicVRML a short value ends at the next word, so the field after it is read.
        - A single value with a number that has a tail (`5px`) or with extra numbers is read as far as it goes.
        - A boolean in another letter case (`True`, as Python writes it) or written `1` or `0` is read as the value it means.
        - In a list, a word is read as 0 and a trailing partial tuple is dropped.
        - An enum token the field does not list is ignored.
    - Readers check node fields, the default of a Script, shader or PROTO `field` (named `field.<name>`), and ProtoInstance fieldValues; `parseDocument` collects them through a thread-local `ValueDiagnosticScope` (`runtime/codecs/FieldValueIO.hpp`) and appends them after the read (VALIDATE-VALUE-SYNTAX).
    - A fourth kind, `CyclicUse`, records a USE dropped because it names an enclosing node (READ-CYCLIC-USE).

- Enclosing USE — a reader registers a node's DEF before reading its body, so a USE inside that body can name the node itself or an ancestor. Attaching it would make the node contain itself, a `shared_ptr` cycle that leaks whenever the document is not passed to `buildSceneGraph`.
    - While a DEF'd node's body is read it is open on a thread-local set (`OpenNodeScope`, `runtime/codecs/OpenNodeScope.hpp`).
    - Every reader refuses an open node as a child (`build::attachChild`, XML's own `attachChild`, the XML unknown-element child list) or as a node value of a ProtoInstance `fieldValue` nested in it. The USE is dropped with a `CyclicUse` warning.
    - A Script or shader author field may still name its own node, because that value lives in the scene's `DynamicFieldStore`.
    - A USE of a node whose body is closed is ordinary sharing and is unaffected.

- Names before their declaration — in a document that declares 4.1 or later, a USE may come before its DEF and an `IMPORT` before its Inline, in the same file or PROTO body (4.1 draft §4.4.3, §4.4.6). Earlier documents keep the older rule: the USE or `IMPORT` is dropped with a `Syntax` warning.

    | Piece | Behaviour |
    |---|---|
    | Reading | `build::ForwardUses` (`parse/ForwardUses.hpp`) notes each DEF and USE. Only when a USE names a later DEF is the text read a second time; that reading makes the node at the USE and fills the same node in at its DEF. So the child goes where the type of the node puts it, and siblings keep their order. |
    | Cycles | A USE before its DEF that would make a node contain itself is dropped with a `CyclicUse` warning. Author fields of a Script or shader do not count as containment. |
    | Depth | A chain of such USEs nests as if each node were written at its USE; past `kMaxNestingDepth` levels the document is refused. |
    | `IMPORT` | `build::AuthoredNames::checkScope` looks for the Inline once the scope has been read, and drops an `IMPORT` that names none. |
    | ROUTE | Must still follow its nodes (§4.4.8.2). One that comes first connects, with a `Syntax` warning. |
    | Writers | Write the node at its first place and a USE after it, whatever the order was. |

- Profile token preservation — `X3DDocument::setProfileToken` records the authored `profile=` spelling verbatim in `profileRaw` (exposed via `profileToken()`), resolves it to a `Profile` for profile-fit, and diagnoses a non-canonical token. The XML/JSON/VRML writers emit `profileToken()`, so a round-trip never rewrites the declared conformance class (DIAG-PROFILE-COERCE).

- UNIT header validation — `parseDocument()` checks UNIT declarations before scene expansion for all supported X3D encodings.
    - Declarations require X3D 3.3 or later, one of `angle`/`force`/`length`/`mass`, no duplicate category, a nonempty name without whitespace, and a finite positive conversion factor.
    - An invalid declaration throws; valid authored factors and field values remain unchanged for round-tripping.
    - Runtime conversion is described by `runtime/UnitConversion.hpp`.
    - Writers convert normalized values back to the document's units ([Codecs writers](codecs-writers.md#unit-output-after-normalization)).

- PROTO built-in-shadow quarantine — after `readDocument`, `parseDocument()` runs `quarantineBuiltinShadowingProtos` (`runtime/parse/X3DParse.cpp`): any `ProtoDeclare`/`ExternProtoDeclare` whose name is a built-in (`X3DNodeFactory::registry()`) is dropped and recorded as `ProtoWarning{Kind::BuiltinShadow}`, so the built-in keeps precedence (ADR-0033, `PROTO-SHADOW`). The same holds for declarations nested in PROTO bodies, and every instance of such a name (top level, in a body, or in a node fieldValue) becomes the built-in. A double field accepts a value that the dropped declaration typed as a string or a single float, as GeoVRML 1.0 did. The walk stops descending past `kMaxNestingDepth` levels. Applies uniformly across all four encodings from the single front door; lenient by default.

- Reflection / field population — all readers set fields through the `FieldInfo` thunks exposed by `node.fields()` (the reflection `FieldTable`). `build::applyField` routes enum fields through `setEnumString` (which accepts both the 4.0 and the 4.1 spelling of a respelled token, such as `SPHERE-LOCAL`/`SPHERE_LOCAL`; the read-back check compares with `canonicalEnumTokens`) and everything else through `parseFieldValue` and `set`. The `outputOnly`/`inputOnly` access guards in `applyField` skip read-only fields during parse.

- DynamicFieldStore (S1 seam) — `ClassicVrmlReader`, `JsonReader`, and `XmlReader` capture author `<field>` declarations into the current `Scene::authorFields` owner as `AuthorFieldDecl` entries (see `runtime/DynamicField.hpp`).
    - Script fields are captured across the supported readers; XML, Classic, and JSON also capture programmable-shader author declarations such as `ComposedShader` uniforms, including node-valued defaults.
    - Declaration-local Scenes transfer their owner to `ProtoDeclaration::authorFields`; callers do not depend on a process-global table.
    - This seam is the parse-reader touchpoint for the Script/SAI and author-shader runtimes; all other nodes are fully handled by the reflection layer.
    - Inline `<![CDATA[...]]>` source is mirrored into the node's `sourceCode` slot — `Script.sourceCode` for scripts, `ShaderPart.sourceCode` for a ComposedShader's GLSL stages and `ShaderProgram.sourceCode` for a ProgramShader's — so the runtime has a uniform source path. CR LF and CR in XML text read as LF (XML 1.0 §2.11). JSON source is read from `#sourceCode`, the Web3D schema's name, or `#sourceText`, its name in older files.

- Instances in a PROTO body — an instance with a DEF, or one held in a node field value, is a `ProtoInstanceTemplate` node in the body, so a later USE in that body shares it; other instances are `ProtoBody::nestedInstances`. IS connections on nodes inside an instance's field values belong to the enclosing body. A field the prototype does not declare keeps its value: nodes, or the value as XML attribute text.

- PROTO body order — direct body declarations, nodes and instances are recorded in `ProtoBody::statements`.
    - The statement records retain unused local/extern declarations and the point at which a nested declaration shadows an inherited name.
    - Node and instance values remain in the existing body collections.
    - Ordinary body-node children and declarations are also recorded in `ProtoBody::nodeStatements`, keyed by weak parent identity.
    - Reflected fields and `nestedInstances` remain the value authority.
    - Ordinary interface-default node graphs share this context.
    - Direct ProtoInstance defaults occupy `nodeDefault` as authored `ProtoInstanceTemplate` nodes.
    - The local DEF table resolves USE references to the same template across fields and body graphs; these defaults do not become direct body instances.
    - XML, Classic and JSON also capture direct and contained ProtoInstances in SFNode/MFNode fieldValues as bound templates in the owning value graph.
    - All scene structural instances, named or unnamed, occupy an authored template slot in `rootNodes` or their ordinary parent's node field.
    - The structural record's weak `placementTemplate` link preserves the exact identity; expansion replaces the slot without appending it after ordinary nodes.
    - USE references reuse the same expanded primary.
    - Raw writers read source values from the linked structural record while retaining slot order.

- PROTO DEF scoping — XML, JSON, and Classic readers parse each declaration's interface defaults and body through one local `Scene`.
    - DEF/USE aliases therefore resolve across fields and into the body, while outer scene DEFs and nested PROTO DEFs remain separate (§4.4.4.4).
    - Previously declared PROTO/EXTERNPROTO declarations remain available for nested instances; a same-name nested declaration shadows the inherited name across both declaration kinds without changing the enclosing scene.
    - The declaration carries authored scalar-field marks from both interface and body after the local scene is consumed.
    - IS-connection links are threaded through as `runtime::IsConnection` entries on `runtime::ProtoBody`.

## Scene text created at run time

`codec::parseSceneText(text, limits, containing, references)` parses scene text made at
run time into a document. It accepts a full document or a fragment in any
encoding, expands PROTOs declared in the text, holds the content to the
containing scene's declared profile and components, and reads nothing itself.
`SceneTextFactory::References` names what it may load: `protos` loads its
EXTERNPROTOs (null: none), and `baseUrl` is the directory of its relative urls.
Its Inlines load after they join a running scene.

| Caller | Use |
|---|---|
| `codec::makeStringSceneFactory()` | The parser behind the script services `Browser.createX3DFromString` and `createVrmlFromString`; returns the root nodes, the DEF names, the parsed scene (`Content::scene`: ROUTEs, author fields, PROTO declarations, IMPORT and EXPORT statements), what makes the text invalid X3D (`problems`) and the EXTERNPROTOs that did not load (`unresolved`). Each call takes a `Budget`; `SaiContext` passes the deadline of the script call that asked, so parsing (a PROTO bomb included) stops with `OperationCancelled` once that call's budget is spent. See [Script execution](system-script.md). |
| `RuntimeSession::createNodes` | Host node creation; keeps the text's ROUTEs, PROTO interfaces and author fields. See [Live scene edits](../runtime-session.md#live-scene-edits). |

## Fetched-source diagnostics

- [ADR-0072](../../explanation/decisions/0072-fetched-document-diagnostics.md)
  preserves warnings from selected asset-loaded child documents as
  source-qualified `SourceWarning` details in the enclosing document's
  Inline/PROTO warning channel.
- Top-level reader and range diagnostics keep their existing structured
  channels.
- For an EXTERNPROTO only the selected declaration carries the fetched
  document's warnings, and expansion reports each one once per warning
  collection however many instances resolve it.
- The registered `inline_diagnostics_test.cpp` cases run in
  `x3d_extract_tests`.

## Key files

Hosts that preprocess raw X3D bytes can call `x3d::codec::stripUtf8Bom` from
`X3DParse.hpp` before invoking a lower-level reader or rewriter. It removes a
leading UTF-8 BOM and preserves the rest of the source, including whitespace.

| File / directory | Role |
|---|---|
| `runtime/parse/X3DParse.hpp` | Umbrella front door: `parseFile()`, `parseDocument()`, `makeReader`, `stripUtf8Bom`, default `localFileProtoResolver`, default `localFileInlineResolver` |
| `runtime/parse/X3DReader.hpp` | Pure-virtual base `X3DReader` — the common interface all concrete readers implement |
| `runtime/parse/Encoding.hpp` | `Encoding` enum + `sniff`, `sniffByContent`, `sniffByExtension`, `isGzip`, `skipBomAndSpace` |
| `runtime/parse/XmlReaderAdapter.hpp` | Thin adapter wrapping `codec::XmlReader` (in `runtime/codecs/`) to satisfy the `X3DReader` interface |
| `runtime/parse/ClassicVrmlReader.hpp` | Full Classic VRML reader (ISO/IEC 19776-2); also the base class for `Vrml97Reader`; defines all dialect hooks |
| `runtime/parse/Vrml97Reader.hpp` | VRML97 reader (ISO/IEC 14772-1) — header handling, built-in defaults, field aliases, and strict diagnostics |
| `runtime/parse/Vrml97Dialect.hpp` | VRML97 and X3D field-name aliases shared by the reader and writer |
| `runtime/parse/JsonReader.hpp` | X3D-JSON reader — walks the Web3D X3D-JSON shape, converts JSON values to X3D wire strings, applies fields via `build::applyField` |
| `runtime/parse/NodeBuilder.hpp` | Encoding-independent build helpers shared by all text/JSON readers: `beginNode`, `applyField`, `attachChild`, `defineDef`, `collectFieldValue`; `namespace x3d::codec::build` |
| `runtime/parse/ForwardUses.hpp`, `ForwardUses.cpp` | Resolves a USE, and reads a text twice when one comes before its DEF (X3D 4.1) |
| `runtime/codecs/OpenNodeScope.hpp` | Thread-local set of DEF'd nodes whose body is being read; readers refuse to attach an open node (enclosing USE) and record `CyclicUse` |
| `runtime/X3DAuthoredScalarFields.hpp` | Weak node-identity field presence shared by scenes and PROTO declarations |
| `runtime/parse/VrmlTokenizer.hpp` | Streaming VRML lexer with one-token (and two-token) lookahead; shared by `ClassicVrmlReader` and `Vrml97Reader`. Tokens are views into the source text, which must outlive them |
| `runtime/parse/NumberRun.hpp` | `readNumbers`: decodes a numeric field value from source text for the ClassicVRML, VRML97 and JSON readers |
| `runtime/parse/JsonLite.hpp` | Bundled minimal JSON parser used by `JsonReader`, the glTF importer's extras and X3DRC (`x3d::json::parseComplete` returns a `Document`). A counting pass sizes one block for the whole tree; a `Value` is a 24-byte view into it (`str()`, `numberLexeme()`, `array()`, `object()`, `member()`, `at()`), so a document takes at most about 13 times its input size. `JsonReader` parses with `parseCompleteBorrowed`, which points numbers and unescaped strings at the input and keeps an array of numbers as one `Value` over its text (`isNumberList()`, `numberList()`) |
| `runtime/parse/Inflate.hpp` | In-memory gzip decompression (`inflateGzip`) and raw DEFLATE (`inflateRaw`, used by the DICOM deflated transfer syntax) using `tinfl.h` (bundled); `parseFile()` and `parseDocument()` call `inflateGzip` when gzip magic is detected |
| `runtime/parse/X3DProtoResolver.hpp` | `ProtoDeclarationResolver` typedef (a `std::function`) + `noopProtoResolver`; the seam for EXTERNPROTO resolution |
| `runtime/parse/tests/` | Per-encoding and per-feature unit tests. `reader_text_test.cpp` compares the scene, warnings and errors for the inputs in `data/reader_text/` with the text there; add a malformed or unusual input as a case in those files |

## Interfaces and seams

### Exposed interface

The primary consumer-facing API (`namespace x3d::codec`):

```cpp
// runtime/parse/X3DParse.hpp

// Parse from a file path (sniffs encoding, inflates gzip, resolves protos/inlines).
runtime::X3DDocument parseFile(const std::string &path,
                               const std::string &confineRoot = "",
                               const ParseLimits &limits = {});

// The same with the EXTERNPROTO and Inline/InlineGeometry loaders to use.
runtime::X3DDocument parseFile(const std::string &path, const std::string &confineRoot,
                               const ParseLimits &limits,
                               const ProtoDeclarationResolver &resolver,
                               const runtime::InlineResolver &inlineResolver);

// Parse from in-memory text with optional encoding hint and resolver overrides.
runtime::X3DDocument
parseDocument(const std::string &text,
              Encoding hint = Encoding::Unknown,
              const std::string &baseUrl = "",
              const ProtoDeclarationResolver &resolver = localFileProtoResolver,
              const runtime::InlineResolver &inlineResolver = localFileInlineResolver,
              const std::string &confineRoot = "",
              const ParseLimits &limits = {});

// Sniff an encoding from path + content bytes (content wins when confident).
Encoding sniff(std::string_view path, std::string_view bytes); // Encoding.hpp

// Construct the concrete reader for a known encoding; null for Unknown.
std::unique_ptr<X3DReader> makeReader(Encoding enc);
```

The base reader contract:

```cpp
// runtime/parse/X3DReader.hpp, namespace x3d::codec
class X3DReader {
public:
  virtual Encoding encoding() const = 0;
  // Returns a document with scene.resolveRoutes() already applied.
  // Throws std::runtime_error only on unrecoverable malformation.
  virtual runtime::X3DDocument readDocument(const std::string &text) = 0;
};
```

Encoding classification:

```cpp
// runtime/parse/Encoding.hpp
enum class Encoding { Unknown, XML, ClassicVRML, VRML97, JSON };
// Content sniffing: inspects leading bytes after BOM/whitespace.
Encoding sniffByContent(std::string_view raw);
// Extension sniffing:.x3d->XML,.x3dv->ClassicVRML,.wrl->VRML97,.json->JSON;
//.gz/.gzip suffix stripped first.
Encoding sniffByExtension(std::string_view path);
```

### Seam points

- EXTERNPROTO resolver — `ProtoDeclarationResolver` (`runtime/parse/X3DProtoResolver.hpp`): a `std::function` injected into `parseDocument()`. The default `localFileProtoResolver` resolves relative file-system URLs and guards against cross-file cycles with a `thread_local` active-file stack. Embedders (network fetch, virtual FS) supply their own function.

- Inline resolver — `runtime::InlineResolver` (`runtime/InlineResolver.hpp`): a `std::function<shared_ptr<Scene>(urls, baseUrl)>` injected into `parseDocument()`. The default `localFileInlineResolver` follows the same lenient file-local pattern. Embedders override for custom asset resolution and pass that resolver plus the base URL to the runtime when deferred `load=TRUE` events should load content.

### Recursive asset loader policy

How Inline and EXTERNPROTO loads are confined, bounded and reported is in
[Asset loader policy](asset-loader-policy.md).

## Related

- [ADR-0007: Version-inference ladder](../../explanation/decisions/0007-version-inference-ladder.md)
- [ADR-0014: Dynamic-field foundation](../../explanation/decisions/0014-dynamic-field-foundation.md)
- [Proto Expand](proto-expand.md)
- [Inline Expand](inline-expand.md)
- [Codecs Writers](codecs-writers.md)
- [Scene graph](scene-graph.md)
- [ADR-0062](../../explanation/decisions/0062-classic-prototype-metadata-comments.md)
- [Architecture](../../explanation/architecture.md)
