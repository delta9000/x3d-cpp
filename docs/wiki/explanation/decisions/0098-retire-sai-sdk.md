---
title: "ADR-0098: Retire the sai/ SDK and its native provider"
summary: The sai/ SDK, adapters/sai_provider, examples/sai_host and their gates are removed; hosts embed through the C++ SDK or the C ABI, and other processes control a scene over X3DRC.
tags: [adr, sai, x3drc, c-api, repository]
updated: 2026-12-04
related:
  - 0076-fold-sai-into-x3d-cpp.md
  - 0094-x3drc-control-protocol.md
  - 0089-c-api-abi.md
  - ../../reference/x3drc.md
  - ../../reference/c-api/index.md
---

# ADR-0098: Retire the sai/ SDK and its native provider

- Status: Accepted
- Date: 2026-12-04
- Supersedes: [ADR-0076](0076-fold-sai-into-x3d-cpp.md),
  [ADR-0066](0066-sai-presentation-materials-and-deltas.md),
  [ADR-0067](0067-provider-named-node-discovery.md),
  [ADR-0074](0074-sai-adopt-session.md),
  [ADR-0075](0075-sai-live-route-addition.md)
- Amends: [ADR-0094](0094-x3drc-control-protocol.md) (its last bullet kept `sai/` until a
  later ADR decided)

## Context

The `sai/` SDK was a portable C++20 provider contract with a reference backend, a reference
kernel and its own generator; `adapters/sai_provider` served that contract over a bounded
subset of native nodes. It served two uses:

| Use | What serves it now |
|---|---|
| A host program that links the runtime and drives a scene | The C++ SDK (`include/x3d/`) and the C ABI (`adapters/c_api`, [ADR-0089](0089-c-api-abi.md)) reach the whole node set directly, on the host's own thread and build |
| A second program that attaches to a scene another program runs | X3DRC ([ADR-0094](0094-x3drc-control-protocol.md)): a wire protocol with roles, a policy, subscriptions and per-op outcomes, usable from any language |

In a native library an in-process SAI layer only repeats what the C++ and C APIs already
expose, over a smaller node subset. X3DRC took the provider's decided semantics (one
submission per tick, composition, two-stage checks, faulting) and puts them on a wire, which
is the case a scene-access interface exists for. The SDK had no consumer and cost a CI job,
a second generator, a second register and 44 documentation pages.

## Decision

- Remove `sai/`, `adapters/sai_provider/`, `examples/sai_host/`, `tests/cmake/sai_provider/`,
  `tests/cmake/sai_coexistence/`, `scripts/verify_sai_provider.sh`,
  `scripts/verify_sai_coexistence.sh`, the `sai` and `sai-adapter` CI jobs, the `sai-*` mise
  tasks except `sai-services`, and the SAI SDK part of the documentation tree.
- Hosts embed through the C++ SDK or the C ABI. Other processes use X3DRC.
- "SAI" stays the name of the Script binding surface, which the specification calls the
  Scene Access Interface: `runtime/script/SaiContext` for ECMAScript, the
  `org.web3d.x3d.sai` subset for Java Scripts (ISO/IEC 19777-2), and their register
  `docs/conformance/sai-services.yaml`.
- The removed source stays in git history at `5da1870`.

## Consequences

- The runtime build, the generator and CI lose a separate CMake project, uv package and
  generator that depended on the runtime generator's front end.
- `FieldDescriptor.unique_non_null_nodes`, set only by the SAI generator, is removed.
- A future in-process portable contract would start from the C ABI, not from `sai/`.
