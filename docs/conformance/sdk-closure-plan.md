# X3D 4.0 SDK conformance closure plan

Complete the SDK implementation and verification work in the [Part 1 obligation register](obligations.yaml). Start from commit 47d51ec5 on `feat/codex-conformance`. At that revision all 56 source reviews and 700 historical sentence links are complete. The register contains 38 document gaps, 63 document partials, 42 runtime gaps, and 328 runtime partials. Of the runtime partials, 322 already cite executable evidence. Use the register to find work and the implementation and tests to estimate it.

## Goal text

> Execute docs/conformance/sdk-closure-plan.md on feat/codex-conformance. Close every applicable X3D 4.0 Part 1 SDK obligation, including SDK work identified in host and binding rows. Reuse existing evidence, fix reproduced failures, and finish when the plan's closure checks pass and every baseline obligation has an accounted-for outcome.

## Scope and ownership

Include the supported XML, Classic, and JSON readers and writers, document validation, the shared scene graph and event runtime, existing SDK and script services, mesh and state extraction, and renderer-facing resource, event, and capability contracts. Include the SDK portion of profile limits, such as authored-file restrictions, shared capacity limits, and checks against the capabilities supplied by a named host.

Use the CPU raster renderer as an integration host when its input or output proves an SDK contract. The SDK owns the clip planes, transforms, and bounds it supplies. The renderer owns the pixel operations that consume them. An integration failure can require work on both sides. Give the SDK and host portions of mixed obligations separate, testable dispositions and preserve the source references. Record renderer work in the existing register with its owner and reproducible case.

Review conditional language and profile requirements against the configurations actually claimed. HLSL and Cg are optional when a Shaders configuration supports another listed language. A required binding or decoder missing from a claimed configuration is a capability gap with an owner. Whole-host Full profile acceptance, implementation of additional language bindings, and comprehensive audits of companion encoding and SAI standards have their own scope. Include the Part 1 behavior exposed through existing SDK binding entry points. Keep the agreed one-based LayerSet behavior recorded as the compatibility deviation `LAY-ORDINAL-BASE` in [findings.yaml](findings.yaml).

## Wave 1 — Establish the SDK queue

1. Run the strict audit at the branch tip and record the revision, configurations and counts. Identify the available SDK runner and native CPU raster, physics, sound and scripting targets.
2. Review the unresolved rows, starting with the runtime partials that already cite evidence. Check the assertion, input conditions and implementation before estimating a code change. Review host and binding rows for SDK dependencies such as loader policy, file limits, capability negotiation, or missing data in a renderer descriptor.
3. Verify rows using existing executable evidence wherever it covers the requirement. Add focused cases for missing boundaries or interactions. For known defects, reproduce the behavior through the public entry point before changing it.
4. Track ownership, applicability and remaining work by obligation ID in [obligations.yaml](obligations.yaml) and linked findings. Preserve the source locator when splitting a broad row. Group related rows around shared fixes or tests when estimating.

**Exit criterion.** Every unresolved baseline row has an owner or an applicability decision. The SDK queue identifies which rows need test coverage, which have a failing reproducer, and which need a standards decision. Re-estimate from those groups.

## Wave 2 — Document validation and authoring

- **Names and statements.** Preserve the authored information needed to diagnose duplicate DEF names, import/export alias collisions, and repeated Script declarations. Test distinct scopes, ROUTE definition order, and statement placement where the encoding imposes an order.
- **Geometry and numeric constraints.** Finish level-aware IndexedFaceSet checks for repeated indices, coincident positions, planarity and self-intersection. Close interpolator cardinality, including row widths and event-populated values. Resolve conflicting spline velocity and easing wording before enforcing a rule. Cover unit normals, rotation axes, and the distinction between durations and absolute timestamps.
- **Edition, profile and authored limits.** Check required headers, version-specific fields and declarations, authoring output, and applicable string, index and geometry limits. Test exact limits and one value beyond them. Preserve ordinary parser recovery where the strict validation entry point can diagnose the error separately.

**Exit criterion.** Relevant reader, validator and writer entry points have valid and invalid examples across applicable encodings and editions. Verified rows cite the diagnostic, round-trip assertion, or other scoped evidence.

## Wave 3 — Shared runtime behavior

- **Sensors and navigation.** Reproduce the active-placement union and local output frame for instanced TransformSensor nodes. Exercise insertion into occupied regions, removal events and overlapping sensors. Check avatar collision while stationary, viewpoint binding and transition timing, and layer and viewport interactions.
- **Scene and event lifecycle.** Enforce StaticGroup descendant write protection through the applicable DEF, SAI and ROUTE paths. Verify PROTO/IS initialization and fan-in, delayed EXTERNPROTO output and replacement, bind-stack defaults and exclusions, Switch and LOD placement and bounds, and runtime name removal.
- **Networking and resources.** Verify relative URLs under Inline and external prototypes, candidate rejection and ordered fallback on capability mismatch, imports and exports across loaded children, and the SDK portion of LoadSensor readiness. Exercise detach, reload and late completion through normal runtime entry points.
- **Component behavior.** Group the remaining edge cases by shared code. Cover particle cohorts after geometry or size changes, geographic touch coordinates and frame handling, derived UNIT conversions, and supported physics and audio graph behavior where evidence is missing.

**Exit criterion.** Each reproduced SDK mismatch has a fix and regression evidence or a source-backed decision. Tests observe the relevant output field, event timestamp, scene state, or published descriptor.

## Wave 4 — SDK and renderer integration

- **Extracted state.** Check geometry, materials, lights, clipping and volume descriptors, bounds, and per-placement transforms. Verify initial extraction and incremental updates after scene edits, resource replacement, and detach. Use pixel, audio, or host acceptance tests where the consumer provides the relevant observable result.
- **Shaders and script services.** Test shared GLSL source staging, explicit relink, validity and selection events through a compatible host seam. Verify that URL edits preserve the current executable until explicit relinking where Annex I applies. Cover Part 1 script semantics and link the [SAI service evidence](sai-services.yaml) for requirements reached through existing SDK services.
- **Capabilities and resources.** Verify that the SDK handles the capabilities enabled in a named configuration, including prerequisites, rejection paths and resource fallback. Test authored limits separately from shared capacity and host presentation. Exercise supported resolver and decoder callbacks at their SDK boundaries.

**Exit criterion.** All SDK failures found in integration have regression coverage and fixes. Remaining renderer or application cases have named owners, a configuration, and an observable acceptance criterion.

## Wave 5 — Verify closure

Run `mise run conformance-gate` and the scene suite using the `scenes` task or its constituent commands in [mise.toml](../../mise.toml). Rebuild and run affected native suites, including enabled optional configurations touched by the work. Run affected behavior, geometry and pixel oracles with the relevant runner or renderer. Use oracle self-checks for new or changed models and report checked results, stated readings, comparisons left open and differences separately. Run `mise run sai-services` when service coverage changes.

The strict prose gate validates the inventory and checks that its evidence references resolve. Run `uv run python scripts/requirements_register.py audit --sdk-closure` to check the final dispositions against the pinned baseline. Add `--verbose-sdk` to list open IDs. Keep the baseline ID and source locator on the original row. For each new split, reuse that source locator and set `split_from` to the baseline ID. Use `sdk.disposition: sdk` for SDK work disclosed by a host, binding or reference row. For each remaining duty assigned outside SDK scope, set `sdk.disposition` to `host`, `optional` or `external` and record `owner`, `configuration` and `acceptance` in the same mapping. Confirm that each verified row cites evidence that actually exercised the scoped behavior. Record interpretations in findings and keep approved deviations linked to their decisions. A pending SDK standards decision remains open work.

Completion requires all of the following.

- Zero applicable SDK-owned `gap` or `partial` rows, including the SDK portions of mixed obligations.
- Every baseline obligation has an accounted-for outcome. Verified SDK rows have executable evidence or an applicable reference-data check. Other outcomes name the owner, conditional configuration, or approved exception.
- The strict audit, affected native tests, scene checks, and affected oracles pass. The closeout gives the branch revision, exact verification summaries, and remaining renderer or optional-configuration work by obligation ID.

## Delivery and estimate

The working estimate is **5–10 engineer-weeks** for SDK closure. The main uncertainty is how many missing edge-case tests expose code defects. Re-estimate after Wave 1 from reproduced failures and shared fixes. Commit by coherent behavior and evidence on the working branch. At each wave boundary, record what closed, what still needs evidence or a fix, and any decision that affects the scope.
