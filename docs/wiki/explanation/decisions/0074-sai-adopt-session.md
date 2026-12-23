---
title: "ADR-0074: Adopt a native session into the SAI provider"
summary: Superseded design for attaching the SAI SDK to a running RuntimeSession.
tags: [adr, sai, ownership, runtime]
updated: 2026-12-23
related:
  - 0098-retire-sai-sdk.md
  - ../../reference/subsystems/execution-context.md
---

# ADR-0074: Adopt a native session into the SAI provider

## Status

Superseded by [ADR-0098](0098-retire-sai-sdk.md) (2026-12-04), which removed the
SAI SDK and its native provider.

## Context

A host loaded its scenes into a `RuntimeSession` with its own assets and sensors.
The SAI provider could only serve scenes it had created itself.

## Decision

`native::adopt_session` took sole ownership of an existing session and served its
root nodes, names and routes. The provider ran the ticks and the host kept
extraction. PROTO, Inline and Script contents stayed closed to SAI clients, and a
small set of scalar field types could be written.

## Related

- [Native SAI provider, as removed](https://github.com/delta9000/x3d-cpp/blob/5da1870/docs/wiki/sai/reference/native-provider.md)
- [Execution context](../../reference/subsystems/execution-context.md)
