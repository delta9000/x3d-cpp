# Networking — conformance

_Generated. Levels 2,3,4 · 4 nodes · profiles: Interactive, Immersive, Full._

| Node | Lvl | Exists | Extract | Behaves | Findings | Interfaces |
|------|-----|--------|---------|---------|----------|------------|
| Anchor | 2 | ✓ | — | — | AUD-NET-3, GRP-ADDCHILDREN, IACC-4, META-EXTENDED-ATTRIBUTES-WRITE, NSN-11, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DBoundedObject, X3DChildNode, X3DGroupingNode, X3DUrlObject |
| Inline | 2 | ✓ | — | — | ASSET-LOADER-TRANSITIVE-POLICY, AUD-NET-1, AUD-NET-2, IMPORT-EXPORT-WIRE, IMPORT-PROTO-ROUTE, INLINE-VISIBLE, JSON-STATEMENT-PLACEMENT, LOADSENSOR-EMPTY-NESTED-INLINE, LOADSENSOR-INLINE-URL-RELOAD, META-EXTENDED-ATTRIBUTES-WRITE, NATIVE-AUTHOR-FIELD-OWNERSHIP, NSN-12, PROTO-BODY-IMPORT-MODEL, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL, VRML-IMPORT-EXPORT-WRITE | X3DBoundedObject, X3DChildNode, X3DUrlObject |
| InlineGeometry | 4 | ✓ | ✗ | — | DELTA-PACKED-PAYLOAD, META-EXTENDED-ATTRIBUTES-WRITE, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, REQ-FTP, ROUTE-IO-ALIAS, V41-BINDINGS, V41-INLINE-GEOMETRY, X41-UOM-DRAFT-DIFFS | X3DGeometryNode, X3DUrlObject |
| LoadSensor | 3 | ✓ | — | ? | AUD-NET-3, LOADSENSOR-EMPTY-NESTED-INLINE, LOADSENSOR-FAILED-LOAD-ACTIVE, LOADSENSOR-INLINE-URL-RELOAD, LOADSENSOR-SAMETICK-ACTIVE, META-EXTENDED-ATTRIBUTES-WRITE, NSN-1, NSN-11, NSN-12, NSN-2, NSN-3, NSN-4, NSN-5, NSN-6, NSN-7, NSN-9, PROTO-EMPTY-OVERRIDE-WRITE, PROTO-INSTANCE-IS-WRITE, ROUTE-IO-ALIAS, ROUTE-LOST-ON-REMOVAL | X3DChildNode, X3DNetworkSensorNode, X3DSensorNode |

## Findings

- **NSN-2** [critical/CLOSED `9bb71c2`] — §9.4.3: isActive (TRUE on load start; FALSE on all-done/timeout) not emitted.
- **NSN-3** [critical/CLOSED `9bb71c2`] — §9.4.3: isLoaded (TRUE when all children load; FALSE on any failure/timeout) not emitted.
- **NSN-4** [critical/CLOSED `9bb71c2`] — §9.4.3: loadTime (now, on successful completion only) not emitted.
- **NSN-5** [critical/CLOSED `9bb71c2`] — §9.4.3: progress events (advancing to 1.0 on full load) not emitted.
- **NSN-6** [critical/CLOSED `597e5a0`] — §9.4.3: timeOut deadline tracking (emit isLoaded=FALSE/isActive=FALSE on expiry) unimplemented.
- **NSN-9** [critical/CLOSED `9bb71c2`] — §9.4.3: Already-resolved children at scene-build must emit the immediate isLoaded/loadTime/progress burst.
- **ASSET-LOADER-TRANSITIVE-POLICY** [critical/FIXED] — §4.4.4.2; 9.2 (host I/O policy and source-URL integration): Nested Inline and EXTERNPROTO parsing preserves the supplied AssetResolver policy and declaration-source bases without local-file fallback.
  - asset_loader_policy_test.cpp, asset_proto_resolver_test.cpp: Paired synchronous loaders preserve resolver policy and source bases throughout recursive loading.
- **NATIVE-AUTHOR-FIELD-OWNERSHIP** [critical/FIXED] — §4.4.4; 9.2; 29.2 (native ownership and host integration): Scene and declaration owners replace process-global author-field storage and clone factory configuration.
  - scene_author_field_ownership_test.cpp: Fresh scenes own separate author stores while deliberate graph copies and retained children preserve their intended entry identities.
- **NSN-7** [major/CLOSED `632d8a2`] — §9.4.3: watched child url/load change must reset LoadSensor state and re-evaluate.
- **AUD-NET-1** [major/CLOSED] — §9.2.5: IMPORT resolves an Inline DEF that the Inline never EXPORTed.
  - wireInlineImports now requires an explicit child EXPORT whose public name matches importedDEF; a private DEF no longer becomes a parent alias. Regression: import_requires_explicit_export.
- **AUD-NET-2** [major/CLOSED] — §9.4.2: Runtime load and url events unload or replace Inline content.
  - The runtime detaches old content before loading its replacement (events_misc_test.cpp). The C adapter resolves deferred loads from the declaring file within the original document tree and invalidates handles to replaced imports (x3d_c_api_doctest).
- **REQ-FTP** [major/FIXED] — §B.6 Table B.4; F.6 Table F.4; 9.2.1: The optional curl backend supplies separate HTTP/HTTPS and FTP adapters; the CPU reference host routes these alongside confined local files.
  - interchange_test.cpp, interchange_test.cpp: The CPU reference host fetches FTP resources through its configured resolver.
- **JSON-STATEMENT-PLACEMENT** [major/FIXED] — §ISO/IEC 19776-5 Annex A: JSON statement wrappers in child arrays retain ROUTE, IMPORT, and EXPORT records.
  - ROUTE wrappers inside ProtoBody child arrays and nested body nodes belong to the enclosing prototype, while scene routes remain in the scene. Test: reader_audit_test.cpp, JSON statement wrappers in children retain their execution scope.
- **PROTO-INSTANCE-IS-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.8: All four writers retain IS mappings on nested prototype instances.
- **VRML-IMPORT-EXPORT-WRITE** [major/FIXED] — §ISO/IEC 19776-2, A.2: Classic writer emits IMPORT and EXPORT statements with their effective aliases.
- **PROTO-EMPTY-OVERRIDE-WRITE** [major/FIXED] — §ISO/IEC 19775-1, 4.8; ISO/IEC 19776-1, 4.3.10: JSON and Classic writers retain explicit NULL and empty MFNode prototype overrides.
- **DELTA-PACKED-PAYLOAD** [major/FIXED] — §ISO/IEC 19775-1 4.4.8: Packed geometry deltas refresh resolver payloads and retry Pending placements.
- **V41-INLINE-GEOMETRY** [major/FIXED] — §ISO/IEC 19775-1 v4.1 Networking component: InlineGeometry parsed and round-tripped but its url was not loaded into geometry.
  - expandInlines loads an InlineGeometry through the Inline loader and puts the document's geometry node (the url fragment's DEF, else the first X3DGeometryNode) in the Shape's geometry slot, with solid written through and smooth setting creaseAngle and normalPerVertex on a geometry without a Normal; expandedInlines keeps the InlineGeometry for the writers, and InlineRuntimeSystem handles load and url changes. meshInlineResolver (runtime/import/ImportInlineResolver.hpp) imports glTF and the optional backends' formats; the x3d CLI uses it. The rest of the document is not placed (only ROUTEs inside the geometry come along); autoRefresh is not acted on. Tests: inline_geometry_test (x3d_extract_tests), inline_import_test (x3d_import).
- **INLINE-VISIBLE** [major/FIXED] — §9.4.2, 10.3.1: Inline.visible and bboxDisplay were ignored, authored or sent: the loaded content was always drawn.
  - The Group that stands in for a loaded Inline takes both fields at expansion (copyBoundedFields in InlineExpand.hpp), and InlineRuntimeSystem forwards later writes to it. Tests: inline_runtime_test.cpp, tests/scenes/Networking/inline.
- **LOADSENSOR-INLINE-URL-RELOAD** [major/FIXED] — §9.4.3: Changing the url of a watched, loaded Inline did not reset the LoadSensor, so the new content's load was never reported.
  - The reload replaces the Group that stands in for the Inline within one tick. A newly watched stand-in Group after the sensor's first evaluation now reopens the sensor (LoadSensorSystem.hpp). Tests: tests/scenes/Networking/reload-restarts-monitoring.
- **IMPORT-PROTO-ROUTE** [major/FIXED] — §4.4.4; 9.4.2: A ROUTE to an IMPORTed PROTO instance's interface field was rejected (Inline loaded while parsing) or silently dropped (Inline loaded at run time).
  - buildRoutes looks the instance up in the Inline's retained scene; ROUTEs a runtime Inline load binds go through the same checks (detail::bridgeSceneRoutes) and a rejection reaches RuntimeSession::routes(). Tests: proto_import_runtime_test.cpp "A ROUTE reaches an IMPORTed PROTO instance's interface field".
- **NSN-1** [minor/CLOSED `9bb71c2`] — §9.4.3: LoadSensor not wired as an active System observing child URL-object load state per tick.
  - Closed by LoadSensorSystem (runtime/events/LoadSensorSystem.hpp): a time-driven System over the AssetResolver seam (ADR-0023, ADR-0046). Wired by attachStandardRuntime/attachFullRuntime. See docs/wiki/reference/subsystems/system-loadsensor.md. Drives NSN-2..9.
- **NSN-11** [minor/CLOSED] — §9.4.3, 9.4.1: Spec-literal Anchor children cases (b) replacement-world / (c) separate-window are not the SDK default; the headless default policy treats "#Name" as loaded iff a Viewpoint DEF exists and other Anchor urls as resolver load-request-acknowledged.
  - AnchorSystem activates Anchors on click. A matching '#Name' binds the viewpoint. A missing viewpoint produces an Unresolved diagnostic and falls through. External URLs reach the embedder's activation handler with authored candidate provenance for host-owned replacement-world and separate-window policy (ADR-0084, events_misc_test).
- **NSN-12** [minor/CLOSED] — §9.4.3: LoadSensor's per-child readiness check does not recurse into a watched Inline's own nested sub-Inlines.
  - An Inline counts as loaded only when every nested sub-Inline it asks to load has loaded; an un-expanded Inline left in an expanded child's content makes that child Failed (LoadSensor ruling R8, events_misc_test).
- **IMPORT-EXPORT-WIRE** [minor/CLOSED] — §9.4.2; 4.4.6: IMPORT/EXPORT statements parse and round-trip but are never wired to routing — a ROUTE to an imported name hits the unresolved-endpoint drop.
  - core_diagnostics_test.cpp: Inline imports resolve explicit child exports into parent route aliases.
- **AUD-NET-3** [minor/CLOSED] — §9.4.3: LoadSensor counts an Anchor's target Viewpoint as loaded before it is bound.
  - LoadSensor now waits until the Anchor's #Viewpoint target is actually bound, and ignores Anchor.load as required by §9.4.1. Regression: events_misc_test checks unbound then bound target with load FALSE.
- **IACC-4** [minor/FIXED] — §9.4.1: A RuntimeSession host could not receive Anchor activations whose url is not an in-scene viewpoint.
  - SessionOptions::anchorActivationHandler receives authored URL candidates, source base, description and parameters whenever Anchor activation hands off an external URL. Anchors can be enabled independently of SDK navigation. SessionOptions::anchorHandler and the attachInteractive handler retain the original signature. Covered by the Anchor cases in interactive_profile_test, pointing_without_navigation_test and resolver_base_test.
- **PROTO-BODY-IMPORT-MODEL** [minor/FIXED] — §ISO/IEC 19775-1 9.2.5: Prototype-local IMPORT records round-trip and body ROUTEs bind within each instance's Inline scope.
  - Deferred endpoint identities bind after Inline loading without publishing aliases in enclosing DEF tables. Explicit exports and exported PROTO interfaces are resolved with access/type checks; unload removes concrete edges, and reload rebinds them. Auxiliary ProtoBody Inline roots are included. Tests: proto_roundtrip_test.cpp and proto_import_runtime_test.cpp (two-instance isolation, bidirectional events, deferred loading, nested unload, and peer-root reload).
- **LOADSENSOR-EMPTY-NESTED-INLINE** [minor/FIXED] — §9.4.3: A watched Inline whose content holds an Inline with an empty url counted as failed.
  - hasUnloadedInline skips an Inline that names nothing to load. Test: tests/scenes/Networking/load-sensor.
- **LOADSENSOR-SAMETICK-ACTIVE** [minor/FIXED] — §9.4.3: A watched child that began and finished loading between two evaluations produced isLoaded and loadTime with no isActive TRUE and FALSE.
  - After its first evaluation the sensor sends isActive TRUE when it finds every child loaded and the completion events (isLoaded, loadTime, progress 1, isActive FALSE) at the next evaluation. Children already loaded at the first evaluation still give the single isLoaded and progress burst. Tests: events_misc_test.cpp, tests/scenes/Networking/load-sensor.
- **LOADSENSOR-FAILED-LOAD-ACTIVE** [minor/FIXED] — §9.4.3: A load that began and failed between two LoadSensor evaluations sent isLoaded FALSE with no isActive TRUE and FALSE pair.
  - LoadSensorSystem sends isActive TRUE when it finds such a failure and the failure events at the next evaluation, as it does for a load that began and finished. Tests: tests/scenes/Networking/failed-load-has-no-success-time.

