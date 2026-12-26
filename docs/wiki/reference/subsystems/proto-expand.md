---
title: PROTO and EXTERNPROTO expansion
summary: Clones and splices PROTO/EXTERNPROTO instances into the live scene graph after parsing, forwarding field values and wiring IS-connections.
tags: [subsystem, proto, externproto, expansion, is-connection]
updated: 2026-12-12
related:
  - ../../explanation/architecture.md
  - parse-readers.md
  - scene-graph.md
  - routes.md
  - execution-context.md
---

# PROTO and EXTERNPROTO expansion

## Purpose

PROTO/EXTERNPROTO expansion is the post-parse pass that turns structural prototype records into live scene-graph nodes. After any reader (XML, VRML, JSON, Classic VRML) has built the raw document, the scene holds `ProtoInstance` records but the node graph has no expanded content from them.

## Behavior

- The expansion subsystem iterates those records, deep-clones the prototype
  body for each instance, forwards `initializeOnly`/`inputOutput` field values
  through IS-connections, pre-resolves body-internal ROUTEs to concrete cloned
  endpoints, registers event-redirect maps for exposed interface fields, and
  splices the primary cloned node back into its parent slot (or the scene
  root).
- For body-nested `ProtoInstance`s, reader-captured `nodeField IS protoField`
  mappings on the nested instance are applied before recursive expansion, so
  outer overrides/defaults propagate across proto boundaries (including
  `MFNode` chains).
- EXTERNPROTO instances resolve through a configurable
  `ProtoDeclarationResolver` callback; local PROTOs expand without any I/O.
  The pass is lenient: every failure becomes a `ProtoWarning` collected in
  `X3DDocument::protoWarnings`, never an exception that aborts the parse.
  Resource limits and out-of-memory errors are the exceptions: they propagate.

The boundary owned by this subsystem is: from collected `Scene::protoInstances` (structural, reader-produced) to expanded primary nodes in the scene graph with `Scene::resolvedProtoRoutes`, `Scene::protoRedirects`, and `Scene::expandedSources` populated.

A pending EXTERNPROTO can resume in an active PROTO body or a mounted Inline.
The execution context retries pending attachments on subsequent ticks,
validates the resolved interface and seeds authored fields before attaching
the instance.

## Key files

| File | Role |
|---|---|
| `runtime/X3DProtoExpand.hpp` | Declares `expandScene`, `expandInstance` and the `proto_detail` helpers. Defines the depth limiter `ExpandGuard`. |
| `runtime/X3DProtoExpand.cpp` | Implements expansion using the clone, field ordering, reflection and codec helpers. |
| `runtime/X3DProtoClone.hpp` | `deepClone` remaps node references and author fields, dispatches to generated copies and handles unknown and extension nodes |
| `runtime/X3DProto.hpp` | Data model: `ProtoDeclaration`, `ExternProtoDeclaration`, `ProtoBody`, `ProtoField`, `ProtoFieldValue`, `ProtoInstance`, `IsConnection`, `ResolvedProtoRoute`, `ProtoRedirect`, `ProtoWarning` |
| `runtime/X3DScene.cpp` | Records `ProtoBody` statements and restores their order in `orderedStatements()`. |
| `runtime/parse/X3DProtoResolver.hpp` | `ProtoDeclarationResolver` function type + `noopProtoResolver` default |
| `runtime/parse/AssetProtoResolver.hpp` | `protoResolverFrom(AssetResolver)` — EXTERNPROTO resolution over the AssetResolver seam |
| `runtime/parse/X3DParse.hpp` | Front door `parseDocument` — invokes `expandScene` after the reader and range-warning passes; defines `localFileProtoResolver` (file-local default) |
| `runtime/X3DScene.hpp` | `Scene` — owns `protoInstances`, `resolvedProtoRoutes`, `protoRedirects`, `expandedSources`, `protoDeclarations`, `externProtoDeclarations` |

## Interfaces and seams

### Exposed interface

- Successful EXTERN resolution retains the selected `ProtoDeclaration` on the
  instance and its `Scene::expandedSources` record.
- Its `sourceUnits` snapshot preserves the defining document's UNIT
  declarations.
- Each explicit expansion attempt still calls the supplied resolver; a failed
  resolution clears the instance's retained declaration.
- The retained source factors and authored-field marks are consumed when the
  expanded graph enters runtime.
- Conversion applies only to authored concrete fields with a known dimension;
  a custom PROTO interface value uses its source-unit provenance and the
  dimension of each concrete IS target, so one interface value can be
  converted differently at separate targets.
- See `runtime/UnitConversion.hpp` and [Execution
  Context](execution-context.md).
- `ProtoDeclaration::authoredScalarFields` retains parse-time field presence.
- Expansion copies those marks onto cloned body nodes, interface node
  defaults, and literal node values on body-nested instances.
- All declaration-owned node graphs, including interface defaults and body
  nodes in one declaration DEF scope, use one clone map per instance,
  preserving DEF/USE aliases within that instance while keeping separate
  instances and the declaration independent.
- Caller-supplied node overrides retain their shared identity.
- A present empty node override forwards `NULL`/`[]` rather than falling back
  to the interface default.
- Expansion also records successful scalar IS assignments, including explicit
  values equal to generated defaults.
- The marks describe parsed initialization; later application writes do not
  update them.
- Runtime normalization uses these marks to distinguish explicit values from
  built-in defaults, and records normalized fields to prevent a second
  application of the conversion factor.

```cpp
namespace x3d::runtime {

// Front door: expand every ProtoInstance captured in `scene`.
// `resolver` resolves EXTERNPROTO url lists to their declaration.
// `baseUrl` is the directory of the source file (for relative url resolution).
// Diagnostics land in `warnings`; exceptions never escape.
void expandScene(Scene &scene,
                 const x3d::codec::ProtoDeclarationResolver &resolver,
                 const std::string &baseUrl,
                 std::vector<ProtoWarning> &warnings);

// Low-level: expand a single instance. Returns null + a ProtoWarning on any
// failure (unresolved EXTERN, missing/empty body, recursion depth exceeded).
std::shared_ptr<X3DNode>
expandInstance(ProtoInstance &inst, Scene &scene,
               const x3d::codec::ProtoDeclarationResolver &resolver,
               const std::string &baseUrl,
               ExpandGuard &guard,
               std::vector<ProtoWarning> &warnings);

// Recursion/cycle guard. maxDepth = 32. Depth does not bound fan-out: each
// expandInstance and cloned node is charged to the active parse's
// ParseLimits (maxProtoInstances, maxNodes; runtime/ResourceBudget.hpp).
struct ExpandGuard { int depth = 0; int maxDepth = 32; };

// Deep-clone a node tree. cloneMap preserves DEF/USE shared identity.
SFNode deepClone(const SFNode &src, clone_detail::CloneMap &cloneMap,
                 const CloneContext &context = {});
SFNode deepClone(const SFNode &src, const CloneContext &context = {});

} // namespace x3d::runtime

namespace x3d::codec {

// Resolver callback type. Must not throw; return null for any unresolvable url.
using ProtoDeclarationResolver =
    std::function<std::shared_ptr<x3d::runtime::ProtoDeclaration>(
        const std::vector<std::string> &urls, const std::string &baseUrl)>;

// No-op resolver: always returns null (local PROTOs still expand).
std::shared_ptr<x3d::runtime::ProtoDeclaration>
noopProtoResolver(const std::vector<std::string> &, const std::string &);

} // namespace x3d::codec
```

### Node copies

`deepClone` registers each destination before copying its fields. For an
exact generated type, `cloneFields` uses typed getters and the same data
setters and output emitters as reflection. It skips input-only handlers
and preserves omitted `HAnimMotion.endFrame` and `frameIndex` values.
Large values are not copied: the instance and the declaration share them until
one is written ([ADR-0132](../../explanation/decisions/0132-shared-field-storage.md)).
All SFNode and MFNode fields, including metadata and IS nodes, use the
instance's clone map. Expansion uses that map to locate IS targets and
copy authored-field marks and URL provenance.

Extensions use their reflected field tables. An `UnknownNode` also
retains its opaque attributes, text, container field and child order.

### Seam points

- `ProtoDeclarationResolver` callback — the single pluggable seam for EXTERNPROTO resolution. The default (`localFileProtoResolver` in `runtime/parse/X3DParse.hpp`) resolves file-relative urls, parses the target file, and returns its matching `ProtoDeclaration`. It skips http/https/urn urls (embedder-override territory) and uses a `thread_local` active-file stack to terminate cross-file EXTERN cycles. Embedders replace this with a network fetch, virtual FS, or content-addressable cache. The opt-in extension resolver uses this seam to bind registered URNs to native nodes. [Ext firewall](ext-firewall.md#native-extension-registration)

- `protoResolverFrom` adapter — `runtime/parse/AssetProtoResolver.hpp` adapts the renderer-agnostic [`AssetResolver`](system-asset-io.md) seam into a `ProtoDeclarationResolver`, so an embedder can plug a routed http/s3 backend into parse-time expansion.
    - `protoResolverFrom(AssetResolver, Encoding hint = Unknown)` walks each url in order, strips a `#ProtoName` fragment, fetches the document bytes (`AssetKind::ExternProto`), sniffs the encoding, parses with `parseDocument`, and returns the named declaration (fragment) or the document's first.
    - `Failed` skips to the next candidate. `Pending` throws `ProtoPendingError`; `expandInstance` catches it, leaves the instance unexpanded with no warning and adds the URL to `Scene::pendingExternProtos`. `loadDocument` then reports `LoadResult::Status::Pending`. A pending declaration needed inside an Inline makes that Inline pending instead ([Pending content](inline-expand.md#pending-content)).
    - `urn:` resolves only when the injected resolver owns that scheme (e.g. a `makeSchemeRouter` with a `"urn"` entry).
    - Like the default resolver, it keeps a `thread_local` set of urls currently being resolved, so a self- or mutually-referencing EXTERNPROTO terminates (a re-entered url resolves to null) instead of recursing without bound.

- Scoped clone services — `ProtoDeclaration::createNode` supplies an optional fallback factory for that declaration.
    - `deepClone` takes a `CloneContext` with source/destination author-field stores and the factory; no process-global hook exists.
    - `ext::install()` returns a resolver-local declaration/factory, so enabling it does not change unrelated cloning.
    - Declaration owners survive temporary source-document destruction.
    - Author declarations and current boxed values are copied to fresh destination entries; SFNode/MFNode values use the same clone map as generated fields to preserve intra-instance sharing without pointing back into the source graph.
    - Calls without a CloneContext copy generated fields only.
    - See [ADR-0057](../../explanation/decisions/0057-scene-owned-author-fields.md).

- `Scene` expansion tables — `expandScene` writes to three `Scene` fields that other subsystems consume:
    - `Scene::resolvedProtoRoutes` — body-internal ROUTEs pre-resolved to concrete cloned endpoints; the event cascade (`X3DEventCascade`) picks these up alongside scene-level ROUTEs.
    - `Scene::protoRedirects` — maps each expanded primary node's interface field to the IS-connected body endpoints; the scene bridge (`X3DSceneBridge`) consults this map when resolving external ROUTEs that target a proto instance, and the execution context consults it for host writes, events, type queries, observers and retained ingress on an instance's interface fields ([PROTO interface fields](execution-context.md#proto-interface-fields)).
    - `Scene::expandedSources` — maps each expanded primary node back to its source `ProtoInstance`; codec writers consult this to re-emit `<ProtoInstance>` rather than the cloned body.

`Scene::protoPeerNodes` retains non-rendered body peers. Standard runtime systems and the CLI's ScriptSystem enroll them alongside reachable scene nodes; extraction still traverses only rendered roots (§4.4.4.3). `syncProtoPeers` (`runtime/events/SceneFragment.hpp`) follows live edits: the peers of an instance that leaves the scene leave too and wait in `Scene::pendingProtoPeers`, which drops them once the instance is destroyed. `adoptFragment` releases the removed instances that only the scene's own tables and their own nodes still own; it looks each time the number of run-time instances has doubled.

- `ProtoInstance::expanded` flag — set to `true` by `expandScene` on a successfully spliced instance. Writers check this flag: if `false`, a parsed instance retains its inert template at its authored node position. Writers use the linked structural record there. Only programmatic instances without a placement template need fallback emission from `Scene::protoInstances`.

- `ProtoBody::nestedInstances` — `ProtoInstance` records that appear inside a prototype body are stored here (not in `Scene::protoInstances`) so `expandInstance` recurses per outer instantiation, attaching parent-contained instances to the per-instantiation body clone. Direct body instances participate in primary/peer selection instead of becoming children of the primary.

### Authored body order

- `ProtoBody::statements` owns direct nested declarations and records the
  order of ordinary nodes and direct instances.
- `orderedStatements()` reconciles node occurrences against `nodes`, skips
  removed nodes and invalid instance indices, and appends unrecorded
  programmatic nodes and direct instances.
- Instance records use indices into `nestedInstances`; callers that reorder or
  erase that vector must update those indices.
- Repeated node handles preserve USE occurrences.

Expansion selects the first authored node or instance as primary. Later direct
nodes remain active in `Scene::protoPeerNodes`, outside the rendered hierarchy.
A body containing only an instance can expand. If its first instance fails,
expansion does not promote a later peer to change the prototype's type.
Interface event redirects are registered after the primary is known.

- XML, canonical XML, Classic and JSON writers preserve direct declaration and
  instance ordering, including unused nested declarations and shadowed names.
- Each declaration writer shares one DEF/USE context across interface defaults
  and body nodes; nested declarations get a fresh context.
- `ProtoBody::nodeStatements` records declarations and child occurrences
  against weak parent identities.
- `orderedNodeStatements()` reconciles these with live reflected node fields
  and `nestedInstances`: removed occurrences are skipped and new children
  appended.
- Child values follow each current reflected field vector, including reorders
  and insertions; declaration and instance entries retain their ledger
  positions.
- Its instance indices have the same caller maintenance requirement as direct
  records.
- Expansion rebuilds affected MFNode slots in this order, preserving USE
  aliases.
- XML and canonical XML replay the merged order.
- ClassicVRML assigns each node field once and admits no declaration inside
  an MFNode list; X3D-JSON holds each `-field` key once per object.
  `groupStatementsByField` (`runtime/codecs/BodyStatementOrder.hpp`) writes
  each field's statements together for both: Classic moves splitting
  declarations before the field assignment, JSON keeps them in the field's
  array.
- A moved declaration stays before every statement that followed it. When a
  statement it moves past names another prototype the same way (directly, in
  a descendant, a field value, an interface default or a nested declaration
  body), the declaration is written as `<name>_2` (the first unused suffix)
  and the instances that resolve to it use that name.
- Child order within each field and DEF/USE identity remain intact; the
  in-memory ledger is unchanged. Statements of different fields can change
  relative order, which no reader observes.
- Tests: `literalPrefixDeclarationRoundTripTest`, `node contained interleaved
  field test`, `descendant prototype hoist rename test`, `interleaved field
  groups with declarations round trip test`, `repeated node field json round
  trip test` (`proto_front_door_test.cpp`).
- JSON round trips demonstrate repository compatibility, not ISO encoding
  conformance.
- Ordinary interface-default graphs use the same capture and writer context,
  so contained declarations and instances survive serialization and expand
  against each outer instance's cloned default graph.
- Direct ProtoInstance defaults use authored `ProtoInstanceTemplate` nodes in
  the existing `nodeDefault` vector.
- Expansion materializes required templates into the shared clone map before
  IS forwarding; DEF/USE references across default fields and body graphs
  share the resulting primary.
- Explicit overrides suppress unused defaults, including their external
  resolution.
- Instances in SFNode/MFNode `fieldValue` graphs use the same template type.
- An ephemeral expansion context shares each caller template's primary across
  field values and scene-root USE aliases.
- Ordinary caller nodes retain their identity.
- Every parsed scene structural instance occupies a template slot in
  `rootNodes` or its ordinary parent's node field.
- A weak `placementTemplate` link associates that slot with the authoritative
  structural record.
- Expansion replaces slots in place, preserving authored root and child order,
  including repeated USE positions.
- Removing or reordering slots changes placement without resurrecting records
  from the structural list.
- `hasPlacementTemplate()` detects an authored identity even after its weak
  pointer expires; programmatic records that never had a slot retain
  append/attach behavior.
- Unresolved caller templates remain inert and serializable, and resolution
  may be retried in a fresh transaction.
- All four writers emit DEF/USE for shared expanded primaries.
- See
  [ADR-0056](../../explanation/decisions/0056-prototype-instance-default-templates.md).
- Source UNIT snapshots include retained unused nested declarations.

### Nested interface routes

- Body-local DEF lookup runs after nested instances expand.
- Expansion captures each nested interface's IS targets locally, resolves
  either or both ROUTE endpoints through the declared interface, and stores
  concrete endpoints in `Scene::resolvedProtoRoutes`.
- These snapshots keep inner and outer interfaces separate even when they
  share a primary node.
- The outer redirect map replaces the inner map at that pointer.
- Nested IS event connections forward their physical targets into the outer
  interface map.

`inputOutput` fields accept the source alias `name_changed` and sink alias
`set_name`. Access and field types are checked before adding routes; the scene
bridge checks the physical endpoints too. EXTERNPROTO endpoints use the authored
external interface. Other native primary fields are hidden from external routes,
except inherited `metadata`, which uses the primary's storage. A `fieldValue`
or a nested IS connection for `metadata` sets it there without an interface
field of that name. An outer instance's value wins over a nested one's.

- Every declared interface field exists on the instance as a real field with
  its initial value, whether or not the body IS-connects it (ISO/IEC 19775-1
  §4.4.2.2, §4.4.4.2).
- Expansion registers each unconnected interface field (all four access types)
  on the primary as independent storage in the dynamic-field store — the same
  side-table Script author fields use (`runtime/DynamicField.hpp`).
- An instance held by a Script or shader author field expands like one in a
  built-in node field, at scene level and inside a ProtoBody. The field then
  holds the primary, and a `USE` holds the shared one.
- The store seeds `initializeOnly`/`inputOutput` fields from the `fieldValue`
  override or the interface default, gives `inputOutput` fields a set (echoed
  as `_changed`) and a get, `inputOnly` fields a set (route sink),
  `outputOnly` fields a get (route source), and `initializeOnly` fields
  value-only storage.
- The scene bridge resolves an external ROUTE naming such a field to this
  independent endpoint when no IS redirect exists, instead of rejecting it; an
  enclosing PROTO's body-local ROUTEs resolve a nested instance's unconnected
  interface field the same way.
- Unconnected `SFNode`/`MFNode` fields also retain independent state: defaults
  reuse the instance clone map (preserving aliases), caller overrides retain
  identity, and explicit NULL/empty overrides suppress defaults.
- ROUTEs retain those node identities, including subsequent NULL/empty events.
- This is a state-and-endpoint contract, not a claim that arbitrary dynamic
  node graphs participate in every runtime traversal.
- Dynamic Script fields are available to physical ROUTE validation, but
  expansion's IS lookup still uses static reflection.

### IS-connection and access-type rules

- IS-connection forwarding follows ISO/IEC 19775-1 Table 4.4. An `inputOutput`
  body field may map to any interface access type; all other body fields must
  map to an interface field of the same access type.
- Violations produce an `InterfaceMismatch` `ProtoWarning` and are skipped.
- A forwarded `SFNode`/`MFNode` value that contains its receiving node is
  dropped with an `InterfaceMismatch` warning. This happens when a ProtoBody
  precedes its ProtoInterface and a default USEs a body node; the receiver is
  the IS-connected body node, the primary node for an unconnected field, or the
  parent of a nested instance.
- Field types must match; generated enum storage retains its SFString setter
  compatibility.
- Body inputOutput aliases `set_name` and `name_changed` can connect to
  inputOnly and outputOnly interface fields respectively, including across
  nested prototypes.
- Only `initializeOnly` and `inputOutput` connections forward values at
  expansion time. Every connection has a redirect entry in
  `Scene::protoRedirects`: for events to follow at run time, and for an
  `initializeOnly` field to say where its value went.

## Related

- [Architecture overview](../../explanation/architecture.md)
- [Parse readers subsystem](parse-readers.md)
- [Scene graph subsystem](scene-graph.md)
- [Routes subsystem](routes.md)
- [Execution context subsystem](execution-context.md)
