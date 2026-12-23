---
title: "ADR-0066: Native SAI presentation materials and frame deltas"
summary: "Superseded design for materials and frame differences in the SAI SDK's presentation feed."
tags: [adr, sai, provider, extraction]
updated: 2026-12-23
related:
  - 0098-retire-sai-sdk.md
---

# ADR-0066: Native SAI presentation materials and frame deltas

## Status

Superseded by [ADR-0098](0098-retire-sai-sdk.md) (2026-12-04), which removed the
SAI SDK and its native provider.

## Context

A host of the native SAI provider had to invent a material for each placement and
compare whole frames itself to find changes.

## Decision

Each presentation item carried the extracted `MaterialDesc` with a revision number,
and `changes_between(previous, current)` listed added, removed, moved and changed
placements.

## Related

- [Presentation feed, as removed](https://github.com/delta9000/x3d-cpp/blob/5da1870/docs/wiki/sai/reference/presentation-feed.md)
