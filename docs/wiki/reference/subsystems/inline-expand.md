---
title: Inline expansion
summary: Parse-time Inline expansion enabling foreign-asset ingestion and general sub-scene composition via the X3D Inline seam.
tags: [subsystem, inline, expansion, ingestion, obj, gltf, parse-time]
updated: 2026-12-07
related:
  - ../../explanation/architecture.md
  - parse-readers.md
  - proto-expand.md
  - scene-graph.md
  - codecs-writers.md
  - ext-firewall.md
  - ../../explanation/decisions/0017-inline-expansion-parse-time.md
---

# Inline expansion

## Purpose

The Inline Expansion subsystem resolves `<Inline url='…'/>` nodes at parse time, loads and splices the referenced sub-scene into the parent scene graph, and preserves the Inline reference when writers serialize the expanded scene. Runtime loading uses the same expansion machinery with an injected resolver.

## Behavior

The subsystem handles the following operations.

- URL resolution — try each candidate URL in order. For a declared X3D 4.x
  profile, the SDK calls the resolver with one candidate at a time and checks
  its effective component declarations against the containing document's
  profile and component levels before attachment. A mismatch emits a typed
  diagnostic and advances to the next URL. If that URL is pending, the SDK
  resumes there when it polls again.
- DEF isolation — the child scene's name scope never leaks into the parent (ISO 19775-1 §9.4.2). The sanctioned escape hatch — an explicit `<IMPORT inlineDEF='…' importedDEF='…' AS='…'/>` — is wired by `wireInlineImports()` (see below), which is the only way a child DEF becomes visible in the parent.
- Route hoisting — the child's internal ROUTEs are pre-resolved against the child's own DEF scope and registered as concrete `resolvedInlineRoutes` so self-animating assets tick correctly.
- Bounded-object fields — the synthetic `Group` takes the Inline's `visible`, `bboxDisplay`, `bboxCenter` and `bboxSize` at expansion, and `InlineRuntimeSystem` forwards later writes to it, so a hidden Inline's content leaves the render feed (§9.4.2).
- Writer round-trip — expanded Inlines are recorded in `Scene::expandedInlines` so all four writers re-emit the original `<Inline url='…'/>` rather than the synthetic `Group` subtree.

This mirrors the EXTERNPROTO expansion machinery in `runtime/X3DProtoExpand.hpp` and uses the `expandedSources` writer redirect.

Inline tries URL candidates in authored order and skips loaded documents
incompatible with the active scene capabilities. On replacement, the session
handles departing bindables before retiring the old content. An EXTERNPROTO
pending in a mounted Inline can resolve on a later tick.

## InlineGeometry (X3D 4.1)

`expandInlines` also loads each InlineGeometry whose `load` is TRUE, through the
same Inline loader (an InlineGeometry in a fetched document keeps that
document's loader). The node is replaced in its Shape's geometry slot by one
geometry node of the loaded document, and `expandedInlines` maps that node back
to the InlineGeometry, so writers emit the InlineGeometry.

| Step | Rule |
|---|---|
| Candidates | Each url is tried in order; the loader gets it without its fragment. |
| Selection | `url#Name` selects the X3DGeometryNode the document DEFs as `Name`; without a fragment, the first X3DGeometryNode met depth-first from the document's roots. A candidate with no such node is skipped with a warning. |
| `solid` | Written to the geometry's `solid`. |
| Child state | ROUTEs, deferred PROTO routes and nested Inline state (expanded, pending, retained loaders) come along only for nodes inside the selected geometry's subtree. |
| `smooth` | For a geometry without a Normal node: `creaseAngle` π (TRUE) or 0 (FALSE) and `normalPerVertex` to match, where the geometry has those fields. A changed `smooth` (inputOutput) reloads the geometry. |
| Rest of the document | Not placed: its Transforms, other Shapes, bindable nodes and sensors are dropped. ROUTEs whose two ends lie in the selected geometry's subtree are kept. |
| Run time | `InlineRuntimeSystem` treats an InlineGeometry like an Inline: `load` FALSE puts the InlineGeometry back in the slot, a changed url or an [autoRefresh](system-asset-io.md#autorefresh) loads again. |

Failures are `InlineWarning`s whose `resource.nodeType` is `InlineGeometry`:
`LoadError` with reason `Malformed` for a candidate without the geometry, and
`UnresolvedUrl` when no candidate loaded. The local-file loader reads X3D
encodings only; `importer::meshInlineResolver()` ([Mesh
import](asset-import.md#inline-and-inlinegeometry-urls)) also imports glTF and
the other mesh formats.

Child Scenes returned by the parsing front door retain their source UNIT
declarations in `Scene::sourceUnits`, including when reached through
`expandedInlineScenes`. An empty snapshot means that the child declared no
units. Parsing retains authored units; runtime entry normalizes mapped authored fields through `normalizeRuntimeUnits`.

## Fetched and runtime diagnostics

- The paired asset loaders forward selected child documents' reader, range,
  PROTO, and Inline warnings into the parent's `inlineWarnings` (or
  `protoWarnings` for EXTERNPROTO), with source URLs in each detail.
- During a parse each Inline and InlineGeometry load attempt counts against
  `ParseLimits::maxInlineLoads`, and the default resolver reads each file
  once per top-level parse ([Parsing](parse-readers.md)).
- Runtime asset-loader cycle rejection becomes an Inline `Cycle` warning
  containing the normalized rejected URL and Inline DEF.
- Candidate fallback still applies.
- `RuntimeSession::tick` appends runtime warnings to
  `session.document().inlineWarnings`. After ticking, read the new entries
  with `session.newInlineWarnings(cursor)`, which advances a host-kept index.
- Each `InlineWarning`, and each `UnresolvedExtern` or `SourceWarning`
  `ProtoWarning`, carries a typed `resource` (`ResourceDiagnostic`):

    | Warning | `resource.reason` | `url` | Node fields |
    |---|---|---|---|
    | `UnresolvedUrl` | `Unresolved` | empty (whole list failed) | `Inline`, its DEF, `url` |
    | `Cycle` | `Cycle` | the rejected document | `Inline`, its DEF, `url` |
    | `CapabilityMismatch` | `CapabilityMismatch` | the rejected candidate | `Inline`, its DEF, `url` |
    | `SourceWarning` from a child document | `Source` | the fetched document | the fetching Inline |
    | `SourceWarning` wrapping a nested typed failure | the nested reason | the nested URL | the nested node |
    | `UnresolvedExtern` (PROTO) | `Unresolved` | empty | `ExternProtoDeclare`, its name, `url` |

    `sourceUrl` is the base of the document that authored the node. See
    [ADR-0079](../../explanation/decisions/0079-resource-requests-and-typed-diagnostics.md).
- Low-level contexts leave them in `scene.pendingInlineWarnings` for the
  caller to consume and drain.
- See
  [ADR-0072](../../explanation/decisions/0072-fetched-document-diagnostics.md)
  for the resolver exception contract and scope.
- The focused cases in `inline_diagnostics_test.cpp` are registered in
  `x3d_extract_tests`.

## Key files

| File / directory | Role |
|---|---|
| `runtime/InlineResolver.hpp` | The `InlineResolver` loader typedef, `InlineCycleError` and `InlinePendingError`, kept apart so the parse and bridge headers can name them without the expansion engine |
| `runtime/InlineExpand.hpp` | Entry point `expandInlines()`, helpers `readUrl`/`readLoad`/`makeGroup`/`hoistChildRoutes`/`replaceInParent` (all in `inline_detail` namespace), and `wireInlineImports()` — the §9.2 cross-Inline escape hatch |
| `runtime/X3DImportExport.hpp` | Data-only structs `Import` and `Export`; stored in `Scene` and consumed by `wireInlineImports()` |
| `runtime/parse/X3DParse.hpp` | `parseDocument` — calls `expandInlines()` immediately after the PROTO pass, then `wireInlineImports()`, then re-runs `resolveRoutes`; provides `localFileInlineResolver` (the default, file-relative, cycle-guarded resolver) |
| `runtime/parse/PathConfine.hpp` | `makeLocalFileInlineResolver(root)` confines deferred loads to the document tree. |
| `runtime/X3DScene.hpp` | `Scene::expandedInlines` (`unordered_map<X3DNode*, shared_ptr<X3DNode>>`), `Scene::expandedInlineScenes` (original Inline node -> child `Scene`, retained for IMPORT resolution), and `Scene::resolvedInlineRoutes` (`vector<ResolvedProtoRoute>`) — the side tables this subsystem populates |
| `runtime/X3DDocument.hpp` | `X3DDocument::inlineWarnings` — the lenient-diagnostic channel for unresolvable or cyclic Inline URLs |
| `runtime/events/X3DSceneBridge.hpp` | Registers `resolvedInlineRoutes` directly (bypasses parent name lookup), making child-internal ROUTEs live |
| `runtime/codecs/{XmlWriter,CanonicalXmlWriter,VrmlWriter,JsonWriter}.hpp` | Each checks `scene_->expandedInlines` before writing a Group node and re-emits the stored Inline instead |
| `runtime/parse/tests/inline_expand_test.cpp` | Unit: composition, DEF isolation, `parseDocument` injection seam, walk depth cap |
| `runtime/parse/tests/inline_routes_test.cpp` | Unit: child-internal ROUTEs fire after tick |
| `runtime/parse/tests/inline_carriers_test.cpp` | Unit: `<IMPORT>`/`<EXPORT>` carrier structs parsed and stored |
| `runtime/parse/tests/core_diagnostics_test.cpp` | Unit: `IMPORT... AS` alias wired to the Inline's exported DEF so a ROUTE to the imported name resolves (`import_export_wire_*`) |
| `runtime/parse/tests/inline_cycle_test.cpp` | Unit: direct/indirect self-reference terminates with a diagnostic |
| `runtime/parse/tests/inline_containment_cycle_test.cpp` | Unit: containment-cycle guard in the expansion walk (visited-set) |
| `runtime/parse/tests/inline_roundtrip_test.cpp` | Integration: parse-then-write round-trip produces byte-identical output across all encodings |

## Interfaces and seams

### Exposed interface

```cpp
namespace x3d::runtime {

/// Callable that resolves an Inline's url list to a parsed sub-Scene.
/// Returns nullptr on failure; may throw InlineCycleError for a cycle reason.
using InlineResolver = std::function<std::shared_ptr<Scene>(
    const std::vector<std::string> &urls, const std::string &baseUrl)>;

/// Expand every load=TRUE Inline in `scene` (only those `select` accepts,
/// when set). Failures are lenient: unresolvable/cyclic Inlines emit into
/// `warnings` and the Inline node remains un-expanded (round-trips normally).
/// A loader that throws InlinePendingError leaves the node un-expanded in
/// Scene::pendingInlines, with no warning.
void expandInlines(Scene &scene,
                   const InlineResolver &resolver,
                   const std::string &baseUrl,
                   std::vector<InlineWarning> &warnings,
                   const std::function<void(X3DNode *,
                       const std::shared_ptr<X3DNode> &)> &onExpanded = {},
                   const std::function<bool(const X3DNode *)> &select = {});

} // namespace x3d::runtime
```

`expandInlines()` is called from `parseDocument` in `runtime/parse/X3DParse.cpp` immediately after `expandScene` (the PROTO pass). Nested Inlines recurse automatically because `localFileInlineResolver` calls `parseFile`, which re-enters `parseDocument` and expands any Inlines in the child before returning.

`InlineWarning::Kind` has `UnresolvedUrl`, `LoadError`, `Cycle` and
`SourceWarning` values. `expandInlines` converts `InlineCycleError` to a `Cycle`
warning and `InlinePendingError` to an entry in `Scene::pendingInlines`. A
`ParseResourceLimitError` propagates inside a parse, where the limit belongs to
the whole document; a load outside a parse (an Inline loaded after the session
started) becomes a `LoadError` warning on that Inline, which stays unloaded.
Other resolver exceptions propagate. Direct callers of an asset
loader's Inline callback must handle its cycle exception themselves.

### Seam points

- `InlineResolver` injection — `parseDocument` accepts an `InlineResolver` parameter (default: `localFileInlineResolver`). An embedder supplying a network fetcher, virtual filesystem, or format-converting resolver (e.g. a glTF-to-Scene converter) passes it here; the core never changes.

- Runtime injection — `attachStandardRuntime` and `SessionOptions` accept an
  `InlineResolver` plus `baseUrl`. A nonempty fallback resolver enables the
  standard runtime's Inline system; no fallback means it is not installed.
  Asset-loaded Inline nodes retain value-owned loaders in
  `Scene::deferredInlineResolvers`. Their captured loading policy and source
  ancestry take precedence over the fallback for those nodes; replacing the
  fallback does not replace retained callbacks. Nodes without retained state
  use the supplied fallback. `InlineRuntimeSystem` attempts a deferred URL
  once per value; `load=FALSE` unloads an expanded subtree, and an event to
  `url`, the value already loaded included, replaces it (§9.4.2).

### Pending content

A host that fetches asynchronously answers `Pending` until a URL's bytes
arrive ([ADR-0101](../../explanation/decisions/0101-pending-inline-content.md)).

| Where | What a pending Inline does |
|---|---|
| Asset loader (`assetResolversFrom`) | Throws `InlinePendingError` for the Inline, or for an Inline whose document names a pending EXTERNPROTO |
| `expandInlines` | Leaves the Inline or InlineGeometry un-expanded, adds it to `Scene::pendingInlines`, records no warning |
| Fetched child document | Its pending nested Inlines stay pending after the splice, with their retained loader |
| `InlineRuntimeSystem` | Asks again once per tick until the loader returns content (spliced that tick) or fails (one warning); `load=FALSE` drops the request |
| GeoLOD tiles | Retry each update while a tile is not loaded |
| LoadSensor | A watched Inline whose nested content is pending stays loading; it becomes loaded or failed when that content does |

The host keeps a pending URL's bytes once they arrive and answers the next
request from them. See [session options](../runtime-session.md#sessionoptions).

- Retained-loader lifetime — Inline expansion transfers retained callbacks
  alongside source base URLs when splicing child scenes. Their captures can
  retain host asset backends and decorators until that loader state is
  released. Weak node keys prevent policy from attaching to a reused node
  address. Custom and local-file resolvers remain responsible for their own
  source ancestry and cycle rules; see
  [ADR-0070](../../explanation/decisions/0070-deferred-inline-loader-ancestry.md).

- `localFileInlineResolver` (in `X3DParse.hpp`) — the default resolver. Resolves file-like URLs relative to `baseUrl`, calls `parseFile` on the target, and guards cycles via a `thread_local std::vector<std::string> activeFiles` stack. `http`/`https`/`urn:` schemes are skipped (embedder-override territory), matching `localFileProtoResolver`'s policy.

- `Scene::expandedInlines` — a `Group*`-keyed map populated by `expandInlines()`. Each writer checks this map when it would emit a `Group` node; on a hit it emits the stored `Inline` node instead. This is the writer round-trip contract: the map must remain valid for the lifetime of any writer pass over the scene.

- `Scene::resolvedInlineRoutes` — a `vector<ResolvedProtoRoute>` populated by `hoistChildRoutes`. `X3DSceneBridge` registers these directly into the event graph, bypassing parent DEF lookup (child nodes are reachable via pointer; they are just not named in the parent scope).

- `X3DDocument::inlineWarnings` — the diagnostic collection for the lenient error path. Callers inspect this after `parseDocument` to surface unresolvable or cyclic Inline diagnostics.

- `Scene::expandedInlineScenes` — an `Inline*`-keyed map from the ORIGINAL Inline node to the child `Scene` it expanded to, retained so `wireInlineImports()` can resolve an imported DEF/`<EXPORT AS>` alias. The child's full DEF table is still never merged into the parent.

- `wireInlineImports(Scene&)` — called after expansion. It registers a parent alias only when the child explicitly EXPORTs the requested public name (`AS` or the DEF name). A private child DEF cannot be imported. Routes to the new alias then resolve against the exported node.

- `X3DImportExport.hpp` (`Import`/`Export` structs) — parsed and stored in `Scene::imports`/`Scene::exports` by the readers and consumed by `wireInlineImports()` for cross-Inline routing. `<EXPORT>` in a child scene is fully honoured; a parent `<EXPORT>` (exposing a local DEF upward) is still only carried as data.

### Expansion mechanics

1. Walk the scene graph collecting `(parent, inlineNode)` pairs. A `visited` set prevents re-walking through USE-shared or cyclic containment structures (this guard is needed because `expandInlines()` runs before `breakContainmentCycles`). The walk also stops descending at `kMaxNestingDepth`: proto expansion can nest deeper than the parse-time cap, and the walk recurses on the native stack. Field values are read with `FieldRead.hpp`'s exception-free `fieldValueAs`, so an error inside the walk propagates instead of silently dropping a subtree.
2. For each collected Inline with `load=TRUE`, call the resolver. On success:
    - Wrap the child's `rootNodes` in a synthetic `Group` via `X3DNodeFactory::create("Group")`.
    - Call `hoistChildRoutes`: resolve the child's `routes` against the child's own `defs`, append concrete endpoints to `scene.resolvedInlineRoutes`. Also hoist any already-resolved `resolvedProtoRoutes` and `resolvedInlineRoutes` from nested expansions.
    - Record `scene.expandedInlines[group.get()] = inl` for writer round-trip.
    - Replace the Inline node in every place it stands (`replaceInParent` per parent, `scene.rootNodes` for a root). An Inline USEd in several places (two Transforms, a LoadSensor's `children`) loads once, and each place holds the same Group; `InlineRuntimeSystem` records every place and puts the Inline back in each on unload.
3. `load=FALSE` Inlines stay in place. With an injected resolver, `InlineRuntimeSystem` runs this same expansion pass after a later `load=TRUE` event, enrolls the new subtree with live systems, and connects child and IMPORT routes. On unload it removes routes, queued events, aliases and per-node system state, and drops the unloaded nodes from the scene's PROTO maps and weak-keyed per-node maps (`nodeBaseUrls`, `deferredInlineResolvers`, `unitFieldSources`), before restoring the original Inline; reload cycles do not grow them. The extractor diffs a fresh topology snapshot on load, unload and replacement, reporting removed and added RenderItems.
4. Child DEFs are never merged into `scene.defs`, enforcing ISO §9.4.2 DEF isolation.

## Related

- [ADR-0017: OBJ/glTF Ingestion via Parse-Time Inline Expansion](../../explanation/decisions/0017-inline-expansion-parse-time.md)
- [ADR-0001: Ext Firewall](../../explanation/decisions/0001-ext-firewall.md)
- [Proto Expand subsystem](proto-expand.md)
- [Parse Readers subsystem](parse-readers.md)
- [Scene Graph subsystem](scene-graph.md)
- [Codecs / Writers subsystem](codecs-writers.md)
- [Ext Firewall subsystem](ext-firewall.md)

- ISO 19775-1 §9.4.2 — normative prose for Inline node semantics, DEF isolation, and the self-referential-loading prohibition
- [Architecture](../../explanation/architecture.md)
