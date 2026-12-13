---
title: "ADR-0071: Public node inspection"
summary: Viewer discovery through an identity walk and owned typed field reads.
tags: [adr, sdk, reflection]
updated: 2026-12-12
related:
  - ../../reference/subsystems/sdk-facade.md
---

# ADR-0071: Public node inspection

## Status

Accepted. Implemented; `sdk_node_inspection_test.cpp` covers it.

## Problem

A viewer host needs viewpoint discovery, labels, and NavigationInfo.headlight,
but could only get them through the internal `runtime::detail::forEachNode` and
`runtime::geombounds::getField`, and read URL fields through
`runtime::FieldRef<MFString>`.

## Decision

The experimental templates in `x3d/extract.hpp` are also available through `x3d/sdk.hpp`.

```cpp
sdk::forEachNode(scene, [&](sdk::X3DNode *node) { /* discover */ });
auto description = sdk::readField<x3d::core::SFString>(*view, "description")
                       .value_or("");
bool headlight = sdk::readField<x3d::core::SFBool>(*nav, "headlight")
                     .value_or(true);
```

Reuse the runtime's existing identity walk. Visit roots, then PROTO peers,
depth first before children, following generated SFNode/MFNode slots in
reflection order. Include inactive branches and already loaded Inline children;
skip nulls and repeat identities. Do not load resources, descend uninstantiated
declarations, or resolve author-declared Script fields. Callbacks borrow node
pointers and must not mutate the graph during traversal.

Read generated reflected getters by exact name and C++ type into an owned
optional value. Missing/unreadable fields and type mismatches return `nullopt`;
there is no debug-only assertion, conversion, event alias resolution, or
exception suppression. Callers choose their fallback. Author fields continue
to require the context-aware Script/SAI APIs.

## Consequences

Existing callers are unchanged. The host can replace the private walk calls
with `sdk::forEachNode`, and bounds-helper reads with the optional reads above.
An MFString read uses
`sdk::readField<x3d::core::MFString>(*node, field.x3dName.c_str())`. URL
rewriting is a separate concern, covered by the base-aware resolvers
([ADR-0063](0063-resolver-base-urls.md)). Gzip loading is outside this decision.

Reads copy values, including vectors. This deliberately avoids exposing the
borrow-or-box lifetime of `FieldRef` for occasional viewer inspection. A walk
is not a render-path walk and does not report USE placements separately.

The registered `x3d_sdk_node_inspection` test includes only `x3d/sdk.hpp` for
SDK APIs. It checks SFNode/MFNode descent, inactive branches, peers, USE sharing,
cycles, nulls, empty scenes, typed labels and booleans, missing names, wrong
types, alias rejection, and ownership after a later field write.

## Alternatives

Re-exporting `FieldRef` exposes borrowed storage and fallback boxing to the
host. Re-exporting `geombounds::getField` carries debug assertions for wrong
types and requires a fallback even when the caller wants to detect absence.
Context-aware author-field discovery would widen this decision beyond viewer
inspection.

## Related

- [SDK façade](../../reference/subsystems/sdk-facade.md)
