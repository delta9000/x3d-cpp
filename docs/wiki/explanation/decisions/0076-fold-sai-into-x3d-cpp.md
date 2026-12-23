---
title: "ADR-0076: Fold the SAI SDK back into x3d-cpp"
summary: Superseded return of the SAI SDK from its own repository to this one.
tags: [adr, sai, repository, build]
updated: 2026-12-23
related:
  - 0098-retire-sai-sdk.md
  - 0047-sai-sister-repo-split.md
  - 0094-x3drc-control-protocol.md
---

# ADR-0076: Fold the SAI SDK back into x3d-cpp

## Status

Superseded by [ADR-0098](0098-retire-sai-sdk.md) (2026-12-04), which removed the SDK.
Superseded [ADR-0047](0047-sai-sister-repo-split.md).

## Context

After the split, most SAI work changed both repositories at once, and by November
2026 the native provider here no longer built against the SDK there. No CI job
built the pair.

## Decision

The SDK returned as `sai/` with its history, still a separate CMake project with no
dependency on the runtime. `adapters/sai_provider` connected the two, and CI built
them together.

## Consequences

One pull request could change the contract and its backend together. ADR-0098 later
found no consumer for the SDK: hosts use the C++ SDK or the C ABI, and other
processes use X3DRC ([ADR-0094](0094-x3drc-control-protocol.md)).

## Related

- [SAI SDK, as removed](https://github.com/delta9000/x3d-cpp/blob/5da1870/docs/wiki/sai/index.md)
