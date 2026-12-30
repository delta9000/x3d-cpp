---
title: Inline expansion
summary: Parse-time Inline expansion enabling foreign-asset ingestion and general sub-scene composition via the X3D Inline seam.
tags: [subsystem, inline, expansion, ingestion, obj, gltf, parse-time]
updated: 2026-12-29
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

An Inline owns a child scene while its URL is loaded. The authored Inline stays in its parent field or root slot across load, unload and URL replacement. DEF lookup and every USE refer to that same node (ISO/IEC 19775-1 §9.4.2 and §4.4.2).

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
- Bounded-object fields — traversal reads the Inline's own visibility and bounding-box fields at each placement. A hidden Inline continues to route events.
- Writer round-trip — writers serialize the authored Inline and its URL. The child scene roots are runtime traversal edges, outside the Inline's reflected fields.

Inline tries URL candidates in authored order and passes over:

- a file that cannot be read;
- a file that is not X3D: it has no X3D root element, root object or file header, and nothing after it
  reads as an X3D node or PROTO, as in an HTML error page or a JSON error object
  (`detail::requireX3D`, §9.3.2);
- a document incompatible with the active scene capabilities.

An X3D file with an empty scene is loaded. On replacement, the session handles departing bindables
before retiring the old content. An EXTERNPROTO pending in a mounted Inline can resolve on a later tick.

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
| Rest of the document | Not placed: its Transforms, other Shapes, bindable nodes and sensors are dropped. Its [FontLibrary](system-font-metrics.md#fontlibrary-x3d-41) nodes still serve a selected Text. ROUTEs whose two ends lie in the selected geometry's subtree are kept. |
| Run time | `InlineRuntimeSystem` treats an InlineGeometry like an Inline: `load` FALSE puts the InlineGeometry back in the slot, a changed url or an [autoRefresh](system-asset-io.md#autorefresh) loads again. |

Failures are `InlineWarning`s whose `resource.nodeType` is `InlineGeometry`:
`LoadError` with reason `Malformed` for a candidate without the geometry, and
`UnresolvedUrl` or `LoadError` when no candidate loaded
([reasons](#fetched-and-runtime-diagnostics)). The local-file loader reads X3D
encodings only; `importer::meshInlineResolver()` ([Mesh
import](asset-import.md#inline-and-inlinegeometry-urls)) also imports glTF and
the other mesh formats.

Child Scenes returned by the parsing front door retain their source UNIT
declarations in `Scene::sourceUnits`, including when reached through
`expandedInlineScenes`. An empty snapshot means that the child declared no
units. Parsing retains authored units. Runtime entry normalizes mapped authored
fields through `normalizeRuntimeUnits`. For a single level of mounts with
implicit units throughout, the membership walk can record normalization
directly in each source scene. It visits mounted roots after the Inline's
own node fields.

## Fetched and runtime diagnostics

- The paired asset loaders forward selected child documents' reader, range,
  PROTO, and Inline warnings into the parent's `inlineWarnings` (or
  `protoWarnings` for EXTERNPROTO), with source URLs in each detail. The local file
  loader does so for authored errors, profile and interface mismatches, and
  a url inside a loaded file that is missing, does not parse or is a cycle.
- During a parse each Inline and InlineGeometry load attempt counts against
  `ParseLimits::maxInlineLoads`, and the default resolver reads each file
  once per top-level parse ([Parsing](parse-readers.md)).
- Within one `expandInlines` pass (an eager load, or one tick's deferred
  mounts) the default resolver parses each file once and returns an
  independent clone for every further request (`InlineLoadBatch`,
  `cloneInlineScene`). Every request still reaches the resolver, and each
  clone charges the input bytes and nodes a fresh parse would. A document
  with PROTOs, Inlines, Scripts, shaders, H-Anim nodes, author fields or
  read-time events is parsed for every use. An XML recovery warning on
  stderr appears once per pass.
- `cloneInlineScene` uses the [PROTO node copier](proto-expand.md#node-copies)
  with one clone map across all child roots. Generated nodes copy their
  fields directly. The same map remaps DEFs, ROUTE endpoints, authored
  field marks, child order and base URLs to the new nodes.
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
    | `UnresolvedUrl` | `Unresolved` | the url, or empty for a list of several | `Inline`, its DEF, `url` |
    | `LoadError` of a file that arrived and does not parse | `Malformed` | the first such url | `Inline`, its DEF, `url` |
    | `Cycle` | `Cycle` | the rejected document | `Inline`, its DEF, `url` |
    | `CapabilityMismatch` | `CapabilityMismatch` | the rejected candidate | `Inline`, its DEF, `url` |
    | `SourceWarning` from a child document | `Source` | the fetched document | the fetching Inline |
    | `SourceWarning` wrapping a nested typed failure | the nested reason | the nested URL | the nested node |
    | `UnresolvedExtern` (PROTO) | `Unresolved` or `Malformed` | as for an Inline | `ExternProtoDeclare`, its name, `url` |

    The detail of a `Malformed` report has the parser's message. A loader passes over a candidate
    that does not parse and tells `LoadFailureScope::note` (`runtime/InlineResolver.hpp`), as a
    loader of your own can; the expansion opens the scope around the call.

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
| `runtime/InlineExpand.cpp` | Implements expansion and checks for generated `Inline` and `InlineGeometry` nodes in `isInlineLike` and `isInlineGeometry`. |
| `runtime/InlineExpand.hpp` | Declares the entry point `expandInlines()`, helpers `readUrl`/`readLoad`/`makeGroup`/`hoistChildRoutes`/`replaceInParent` (all in `inline_detail` namespace), and `wireInlineImports()` — the §9.2 cross-Inline escape hatch |
| `runtime/X3DImportExport.hpp` | Data-only structs `Import` and `Export`; stored in `Scene` and consumed by `wireInlineImports()` |
| `runtime/parse/X3DParse.hpp` | `parseDocument` — calls `expandInlines()` immediately after the PROTO pass, then `wireInlineImports()`, then re-runs `resolveRoutes`; provides `localFileInlineResolver` (the default, file-relative, cycle-guarded resolver) |
| `runtime/parse/PathConfine.hpp` | `makeLocalFileInlineResolver(root)` confines deferred loads to the document tree. |
| `runtime/X3DScene.hpp` | `Scene::expandedInlines` (`unordered_map<X3DNode*, shared_ptr<X3DNode>>`), `Scene::expandedInlineScenes` (original Inline node -> child `Scene`, retained for IMPORT resolution), and `Scene::resolvedInlineRoutes` (`vector<ResolvedProtoRoute>`) — the side tables this subsystem populates |
| `runtime/X3DDocument.hpp` | `X3DDocument::inlineWarnings` — the lenient-diagnostic channel for unresolvable or cyclic Inline URLs |
| `runtime/events/X3DSceneBridge.hpp` | Registers `resolvedInlineRoutes` directly (bypasses parent name lookup), making child-internal ROUTEs live |
| `runtime/codecs/{XmlWriter,CanonicalXmlWriter,VrmlWriter,JsonWriter}.hpp` | Serialize Inline directly and consult `expandedInlines` for InlineGeometry geometry slots |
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
/// onExpanded receives (nullptr, Inline) for a mounted child scene and
/// (parent, geometry) for an InlineGeometry substitution.
/// A loader that throws InlinePendingError leaves the node un-expanded in
/// Scene::pendingInlines, with no warning.
void expandInlines(Scene &scene,
                   const InlineResolver &resolver,
                   const std::string &baseUrl,
                   std::vector<InlineWarning> &warnings,
                   const std::function<void(X3DNode *,
                       const std::shared_ptr<X3DNode> &)> &onExpanded = {},
                   const std::function<bool(const X3DNode *)> &select = {},
                   const extract::ResourceDiagnostic *requestOrigin = nullptr);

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

Run-time loads go through a fallback resolver, passed with a `baseUrl` to `attachStandardRuntime` or
`SessionOptions`. Without one the standard runtime installs no Inline system.

| Case | Behaviour |
|---|---|
| An asset-loaded Inline | Keeps its own loader in `Scene::deferredInlineResolvers`. Its captured loading policy and source ancestry win over the fallback, also after the fallback is replaced |
| A node without retained state | Uses the fallback |
| A cycle refused while the document loaded | Recorded in `Scene::refusedInlines`, so ordinary ticks do not request it again |
| Another failure while the document loaded | Tried once more on the first tick. The same failure is reported once |
| `url` written | Starts from the first candidate, even when the list is unchanged and a later candidate is pending, and replaces content already loaded (§9.4.2) |
| An ordinary tick | Keeps polling the pending candidate |
| `load` set to FALSE | Unloads an expanded subtree |

### Pending content

A host that fetches asynchronously answers `Pending` until a URL's bytes
arrive ([ADR-0101](../../explanation/decisions/0101-pending-inline-content.md)).

| Where | What a pending Inline does |
|---|---|
| Asset loader (`assetResolversFrom`) | Throws `InlinePendingError` for the Inline, or for an Inline whose document names a pending EXTERNPROTO |
| `expandInlines` | Leaves the Inline or InlineGeometry un-expanded, adds it to `Scene::pendingInlines`, records no warning |
| Fetched child document | Its pending nested Inlines stay pending after the parent loads, with their retained loader |
| `InlineRuntimeSystem` | Asks again once per tick until the loader returns content (mounted that tick) or fails (one warning); `load=FALSE` drops the request |
| GeoLOD tiles | Retry each update while a tile is not loaded. See [GeoLOD tiles](geospatial.md#geolod-tiles) |
| LoadSensor | A watched Inline whose nested content is pending stays loading; it becomes loaded or failed when that content does |

The host keeps a pending URL's bytes once they arrive and answers the next
request from them. See [session options](../runtime-session.md#sessionoptions).

### Removed Inlines

An Inline that leaves a running scene keeps its loaded content while something
else holds the Inline (a Script value, a USE, a host pointer), because it can
return. Once only the loader's own records hold it, `InlineRuntimeSystem`
frees the content on a later tick: the child scene, its ROUTEs, the hidden nodes of its
PROTO instances and nested Inlines. Content that an edit placed elsewhere in the scene keeps
the whole child scene.

The same holds for an InlineGeometry whose loaded geometry leaves the scene. Its content
also stays while something outside the document it came from holds the geometry, such as
a removed Shape or a Script value.

- Retained-loader lifetime — Inline expansion transfers retained callbacks
  alongside source base URLs when mounting child scenes. Their captures can
  retain host asset backends and decorators until that loader state is
  released. Weak node keys prevent policy from attaching to a reused node
  address. Custom and local-file resolvers remain responsible for their own
  source ancestry and cycle rules; see
  [ADR-0070](../../explanation/decisions/0070-deferred-inline-loader-ancestry.md).

- `localFileInlineResolver` (in `X3DParse.hpp`) — the default resolver. Resolves file-like URLs relative to `baseUrl`, calls `parseFile` on the target, and guards cycles via a `thread_local std::vector<std::string> activeFiles` stack, throwing `InlineCycleError` when no other candidate loads. `http`/`https`/`urn:` schemes are skipped (embedder-override territory), matching `localFileProtoResolver`'s policy.

- `Scene::expandedInlines` maps each substituted geometry node to its authored InlineGeometry for serialization.

- `Scene::resolvedInlineRoutes` — a `vector<ResolvedProtoRoute>` populated by `hoistChildRoutes`. `X3DSceneBridge` registers these directly into the event graph, bypassing parent DEF lookup (child nodes are reachable via pointer; they are just not named in the parent scope).

- `X3DDocument::inlineWarnings` — the diagnostic collection for the lenient error path. Callers inspect this after `parseDocument` to surface unresolvable or cyclic Inline diagnostics.

- `Scene::expandedInlineScenes` retains each loaded Inline and its child scene. Spatial and event walks use `forEachSceneChild` to visit the child roots at the Inline's placement. IMPORT resolves public names in the retained child scope.

- `wireInlineImports(Scene&)` — called after expansion. It registers a parent alias only when the child explicitly EXPORTs the requested public name (`AS` or the DEF name). A private child DEF cannot be imported. Routes to the new alias then resolve against the exported node.

- `X3DImportExport.hpp` (`Import`/`Export` structs) — parsed and stored in `Scene::imports`/`Scene::exports` by the readers and consumed by `wireInlineImports()` for cross-Inline routing. `<EXPORT>` in a child scene is fully honoured; a parent `<EXPORT>` (exposing a local DEF upward) is still only carried as data.

### Expansion mechanics

1. Collect distinct Inline nodes from the scene roots and PROTO peers. A visited set handles shared USE references and cycles. The walk stops at `kMaxNestingDepth`. When one known Inline is due in a verified layer-zero tree, the runtime can resolve that site directly with its source declarations, base URL, retained loader and pending candidate.
2. Resolve each Inline whose `load` field is TRUE and mount the returned child scene. Resolve its ROUTEs in its own DEF scope and hoist their concrete endpoints, including routes from nested scenes.
3. On runtime load, index the new subtrees, enroll the mounted nodes with the live systems and bind IMPORT routes. On unload, retire child routes, queued events, aliases and per-node state and remove the child edges. A URL write can replace the content in the same tick. [ADR-0115](../../explanation/decisions/0115-session-load.md#runtime-inline-edits) lists the cases that require a full index rebuild.
4. Extraction can report a batch of mounts or unloads as a [scoped delta](extract-deltas.md#scoped-structural-deltas). A shared site needs a replacement snapshot so every USE placement traverses the child scene in its own spatial frame.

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
