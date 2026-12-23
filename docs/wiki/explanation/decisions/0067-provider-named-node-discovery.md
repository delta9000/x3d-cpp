---
title: "ADR-0067: Provider named-node discovery"
summary: Superseded design for listing named nodes in the SAI SDK.
tags: [adr, sai, provider]
updated: 2026-12-23
related:
  - 0098-retire-sai-sdk.md
---

# ADR-0067: Provider named-node discovery

## Status

Superseded by [ADR-0098](0098-retire-sai-sdk.md) (2026-12-04), which removed the
SAI SDK and its native provider.

## Context

A host kept its own table of node names because the SAI provider could not list
them.

## Decision

The provider listed a scene's DEF names from the runtime's own table, sorted by
name, and gave the names of one node.

## Related

- [Named-node discovery, as removed](https://github.com/delta9000/x3d-cpp/blob/5da1870/docs/wiki/sai/reference/named-nodes.md)
