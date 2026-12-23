---
title: "ADR-0047: Split the experimental SAI semantic kernel into a sister repository"
summary: Superseded split of the SAI SDK into its own repository.
tags: [adr, sai, superseded]
updated: 2026-12-23
related:
  - 0076-fold-sai-into-x3d-cpp.md
  - 0098-retire-sai-sdk.md
---

# ADR-0047: Split the experimental SAI semantic kernel into a sister repository

## Status

Superseded by [ADR-0076](0076-fold-sai-into-x3d-cpp.md) (2026-11-11), which
[ADR-0098](0098-retire-sai-sdk.md) superseded in turn by removing the SDK
(2026-12-04).

## Context

An experimental C++ SDK for the Scene Access Interface (SAI) had grown to about
50,000 lines on a branch. It was a standards proposal with its own audience, added
CI work and a second conformance register, and generated files into the runtime's
node bindings.

## Decision

The SDK moved to a separate repository in July 2026 with its own generator, and
neither repository depended on the other. It would return once its own conformance
gate passed.

## Consequences

About 1,650 lines of generator code were duplicated, and the two repositories
drifted apart. ADR-0076 brought the SDK back for that reason.
