# X3D 4.0 Part 1 SDK conformance closure plan

## Goal text

> Execute docs/conformance/sdk-closure-plan.md on feat/codex-conformance. Close every applicable X3D 4.0 Part 1 SDK obligation, including SDK work identified in host and binding rows. Reuse existing evidence, fix reproduced failures, and finish when the plan’s closure checks pass and every baseline obligation has an accounted-for outcome.

Use [obligations.yaml](obligations.yaml) as the live ledger. The wave descriptions below assign work by shared implementation and observable behavior. The strict audit supplies the complete list of open IDs, including rows that span work packages.

## Starting point

The strict audit pins the 2,062 original obligations at `47d51ec5`. At working-branch checkpoint `8feeac4c`, the register has 2,137 rows, all 56 chapter and annex reviews are complete, and all 700 historical sentence candidates have links. This completes the prose inventory. Behavior and evidence closure are measured separately.

| Strict audit queue at `8feeac4c` | Count | What to do |
| --- | ---: | --- |
| Baseline reconciliation | 0 | Preserve the original IDs, source locators, and historical sentence links. |
| Pending SDK ownership | 520 | Review 486 host, 29 reference, and 5 binding rows for SDK prerequisites. Assign the remaining duties to a named owner with an acceptance criterion. |
| Known SDK work | 582 | Review 53 document, 314 runtime, 193 host, 21 binding, and 1 reference row. The surface describes where the requirement appears. The disposition assigns the work. |

Of the 582 SDK rows, 398 already cite evidence. Review those assertions first. The other 184 need their evidence located, a focused check added, or their applicability resolved. Count implementation work after grouping reproduced mismatches by shared cause. A new test, a missing reference link, and a missing feature are different kinds of work.

## Scope and ownership

- **SDK.** Include supported XML, Classic, and JSON document entry points, generated types and reference tables, validators and writers, scene ownership and field access, runtime events and node behavior, existing script and binding entry points, resource lifecycle, and geometry and state extraction. Include document-side profile checks, SDK-owned limits, and the SDK’s use of the capabilities supplied by a named host.
- **Runtime consumers.** The SDK owns resource and capability descriptors, placement transforms, clip planes, bounds, and extracted state. CPU raster owns the pixel operations that consume them. Use the same boundary for graphics, audio, input, and network consumers. A black-box CPU raster or scene-runner case can prove an SDK contract when its inputs and observations isolate that contract.
- **Configurations and bindings.** Record the edition, component level, supported profile or capability set, and relevant backend for conditional work. Where a claimed configuration requires a service, codec, or operating mode, keep its SDK prerequisite in scope even when an adapter supplies the final operation. Record implementation of additional bindings and companion encoding or SAI specifications under their own owners and scope. Part 1 behavior exposed through existing bindings belongs here.
- **Standards decisions.** Keep the agreed one-based LayerSet behavior linked to `LAY-ORDINAL-BASE` in [findings.yaml](findings.yaml). Use the applicable edition and component level when deciding other rows. Record a source-backed interpretation when the prose admits several readings and exercise that reading. Leave unresolved SDK decisions open. Any additional deviation requires an explicit decision and approval in the strict audit.
- **Conformance claims.** Report the SDK outcome, the configurations tested, and outstanding host acceptance by ID. Full-profile application acceptance requires the complete named application and its host capabilities.

## Process for every work package

1. Refresh the strict queue and select related obligation IDs. Read the source scope, clause conditions, and current `remaining` text. Include nearby host, binding, and reference rows that depend on the same API or behavior.
2. Trace the public entry point to the relevant assertion and implementation. Record which profile, input, boundary, event, or state the test actually exercises. Reuse a test or reference check when it covers the full duty. Add the smallest focused case for any missing condition. Keep separate assertions when a row covers several observable outcomes.
3. Reproduce suspected defects through the supported entry point. Keep the failing result, fix the shared cause, rerun the reproduction, and run the affected integration paths. For an executable oracle, derive the expected behavior from the clause and record any interpretation or explicit omission. For a changed recorded baseline, review the exact observable differences against the clause before rerecording it.
4. Update the register in the same change. Mark a row `verified` when its cited evidence proves the scoped result. Keep `partial` with a precise `remaining` entry for anything still open. Link findings for defect fixes, interpretations, and deviations. Use the existing evidence types and the [requirement audit guide](../wiki/how-to/audit-a-requirement.md).
5. For a mixed obligation, retain the baseline row and its source and legacy locators. Give the newly split row a new ID, the same `source`, and `split_from` pointing to the original ID. Assign any SDK portions `sdk.disposition: sdk`, including those with a host, binding, or reference surface. For each external part, use `host`, `optional`, or `external` and fill `owner`, `configuration`, and `acceptance`. Acceptance must specify an input or condition and an observable outcome. Verify the SDK boundary before handing off its downstream obligation.
6. Commit coherent behavior, evidence, and register changes on the working branch. Record the revision, IDs closed or split, IDs still open and why, the changed queue counts, and the exact output summaries from the checks run. If a configuration cannot be exercised, name it and the affected IDs and leave any SDK closure it would prove open.

## Wave 1 — Ownership, applicability, and reuse of evidence

Start with the open rows that cite evidence and with capability requirements that affect several components. Batch profile-annex rows by the same profile matrix, component level, or capacity rule. Batch host rows by graphics, media, input, platform, or network boundary. Treat reference values that feed the SDK as checkable data, and assign publication-only requirements to the appropriate external owner.

Continue the implementation waves while the corresponding ownership batches are resolved. Re-run the queue after each batch, since splitting a mixed row can expose additional SDK work. Use the register to track individual IDs and group fixes by shared mechanism when estimating the rest.

**Exit criterion.** The ownership queue reaches zero. Each remaining SDK row has existing evidence to review, a defined missing assertion, a failing reproduction, or a named standards decision. The effort forecast is based on those work groups.

## Wave 2 — Document, types, and authored conformance

| Work package | Closure checks |
| --- | --- |
| Names, statements, and scopes | Validate duplicate DEF, Script, and PROTO declarations, import/export aliases, ROUTE definition order, IS field endpoints, and external prototype library references across applicable encodings. Exercise distinct scopes and reference the already-landed validation tests first. |
| Field and geometry constraints | Check field type, units, ranges, cardinality, interpolation row widths, rotation axes and normals, and level-sensitive geometry rules. Cover IndexedFaceSet indexing, coincident positions, planarity, and crossings. Resolve contradictory spline and easing wording before enforcing an interpretation. Test valid boundaries and the first invalid value. |
| Edition, profiles, and limits | Verify header/version restrictions, fields and statements by edition, authored string/index/field/geometry limits, component and profile declarations, prerequisites, and the profile union required by Inline content. Cover disabled, deferred, and failed loads where they change the applicable requirement. |
| Writers and reference tables | Check the applicable readers, strict validation entry point, writer output, and round trips. Verify UOM and profile/reference data by field, node, level, and edition against the right source. Preserve existing parser recovery while making strict diagnostics observable. |

**Exit criterion.** Each authored requirement has evidence through the applicable encoding and edition. Diagnostics distinguish invalid authored content from capability rejection by the running host.

## Wave 3 — Scene and event semantics

| Work package | Closure checks |
| --- | --- |
| Event admission and ROUTEs | Resume at `event-model-output-admission-limit` and `event-model-per-route-limit`. Cover generated and Script outputs, repeated input delivery, dynamic and aliased ROUTEs, and detach/reattach during a cascade. Exercise native scripts, active script engines, and binding pathways where they share the dispatcher. Verify bind-stack state when multiple bind requests arrive in one timestamp and check TimeSensor boundaries before accepting any changed fixture. |
| Scene lifecycle and access | Cover their public paths for StaticGroup descendant protection, DEF lifetime, PROTO/IS initialization and fan-in, EXTERNPROTO replacement, instance containment, and cross-scene access. Exercise add/remove/reload, local and shared placements, and the retained node/field handles exposed by existing services. |
| Sensors, navigation, and layers | Exercise active-placement unions, transformed sensor output, insertion into occupied regions, removal events, overlapping sensors, viewer focus input, idle avatar collision, bind/transition timing, layers, and viewports. Include half-open timing or boundary conditions where the clause distinguishes them. |
| Runtime component behavior | Group by implementation for interpolation and followers, particle cohorts, geographic coordinates and reference frames, picking, physical joints and contact, audio graphs, HAnim motion, and DIS state. Confirm optional backend applicability before adding core behavior. Cover enable/disable, reconfiguration, transitions, and multiple placements where applicable. |
| Resources and networking | Verify URL resolution from containing Inline and EXTERNPROTO documents, ordered capability and decoder fallback, imports and exports across loads, and LoadSensor terminal and completion state. Exercise detach, reload, cancellation, late completion, and shared references through the normal resolver API. |

**Exit criterion.** Each SDK row has evidence for its effect on fields, event order and timestamps, scene state, or resource lifecycle. Binding, input, or backend differences are accounted for where they change the outcome.

## Wave 4 — Extraction, adapters, and capability contracts

| Work package | Closure checks |
| --- | --- |
| Geometry and placement extraction | Verify primitive and composed topology, winding and normals, per-vertex attributes, text and NURBS results, bounds, instancing, level selection, and incremental replacement. Assert on the SDK-transferred geometry or layout, with reference-host output when it can isolate the handoff. |
| Rendering state and resources | Test material and alpha state, light/fog scope, clip planes, texture and projector transforms, background, layer/view clipping, and volume descriptors. Exercise initial extraction, changes, detach, and resource replacement. Leave downstream pixel acceptance with its consumer when the descriptor is correct and sufficient. |
| Shader and Script integration | Verify supported backend selection and rejection, shader source staging, explicit relink and validity/selection events, and executable retention across URL edits where Annex I applies. Exercise existing Script services through the compatible runtime and bindings and cite the [SAI service evidence](sai-services.yaml) where relevant. |
| Advertised support, capacities, and adapters | Compare required capabilities to SDK enumeration, profile limits, resource failure handling, and the host-reported set. Test positive and negative configurations, exact capacity boundaries, and callbacks used by existing graphics, sound, physics, and network adapters. Record which duty remains with the application and the precise host acceptance case. |

**Exit criterion.** The SDK side has evidence at each published boundary. Each remaining consumer duty has a named owner, configuration, and acceptance criterion. Optional configurations claimed by the SDK have scoped evidence for the claimed behavior.

## Wave 5 — Verify and reconcile closure

Run the register gates from the branch tip.

```sh
mise run conformance-gate
uv run python scripts/requirements_register.py audit --sdk-closure --verbose-sdk
```

Then run the applicable behavior gates. Use the task definitions in [mise.toml](../../mise.toml) with binaries built from the closing revision.

| Evidence | Closing run |
| --- | --- |
| Native binaries | Rebuild affected configurations and run the relevant CTest suites, including affected script engines, C API, Java host, physics, or example consumers. Use `mise run build-ci` and the applicable optional build tasks, or run the corresponding commands in the configuration that enables those features. |
| Scene corpus | Run `mise run scenes` or the integrated equivalent: `scene_suite.py check`, `scene_suite.py mutate`, and `scene_relations.py check`. Include the affected enabled backends. |
| Behavior, geometry, and pixel models | Run `spec_oracle.py run` for the affected models with their required runner or renderer, and `selfcheck` for new or changed models. Record comparisons checked, stated readings, silent samples, open comparisons, and differences separately. |
| Script service, generated output, and validation changes | Run `mise run sai-services` when service coverage changes. Run generator drift, validator/canonical corpus, or other existing gates relevant to changes in tables, generated bindings, validation, or encoding. |

The default dev runner and the integrated configuration can yield different coverage. Record the settings for each run, including enabled engines, backends, decoders, or host seams that the results rely on. Inspect the assertions behind the cited references at closeout. The prose audit checks the inventory and that evidence references resolve, while the runtime suites exercise the behavior.

### Definition of done

- The strict command reports **0 baseline, 0 ownership, 0 SDK work** against `47d51ec5`. Every baseline ID survives with its source locator and historical links, and every split and applicability decision is accounted for.
- Every applicable SDK obligation has evidence for its full scoped requirement. Each approved incompatibility is linked to its decision. All remaining host, optional, and external acceptance cases have an owner, configuration, and observable criterion.
- The relevant register, native, scene, and oracle runs pass in their recorded configurations. The final report gives the closing revision, commands and exact summaries, and the remaining non-SDK cases by obligation ID.
