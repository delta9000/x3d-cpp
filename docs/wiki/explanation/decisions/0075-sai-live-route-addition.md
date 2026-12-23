---
title: "ADR-0075: Queued live SAI ROUTE addition"
summary: Superseded design for adding ROUTEs to a running scene through the SAI SDK.
tags: [adr, sai, routes, runtime]
updated: 2026-12-23
related:
  - 0098-retire-sai-sdk.md
  - 0074-sai-adopt-session.md
---

# ADR-0075: Queued live SAI ROUTE addition

## Status

Superseded by [ADR-0098](0098-retire-sai-sdk.md) (2026-12-04), which removed the
SAI SDK and its native provider.

## Context

The provider accepted ROUTEs only during setup, and an adopted session
([ADR-0074](0074-sai-adopt-session.md)) is already running.

## Decision

`enqueue_route` put a ROUTE in the same queue as field writes. The routes of one
batch were installed before its writes were applied, and a duplicate had no effect.

## Related

- [Live ROUTEs, as removed](https://github.com/delta9000/x3d-cpp/blob/5da1870/docs/wiki/sai/reference/live-routes.md)
