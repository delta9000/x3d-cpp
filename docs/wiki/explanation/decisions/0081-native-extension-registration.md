---
title: "ADR-0081: Native extension registration through EXTERNPROTO resolvers"
summary: Bind native node factories and reflected fields in resolver-local declarations at each EXTERNPROTO load boundary.
tags: [adr, ext-firewall, externproto, embedding]
updated: 2026-12-02
related:
  - 0001-ext-firewall.md
  - 0057-scene-owned-author-fields.md
  - ../../reference/subsystems/ext-firewall.md
---

# ADR-0081: Native extension registration through EXTERNPROTO resolvers

## Status

Accepted.

## Context

A host can already bind a native node to an EXTERNPROTO declaration, but has
to hand-build the declaration, copy reflected fields, connect each field with
IS, and recreate the resolver interception logic. The firewall keeps node
types and loading choices local to the embedding host, and the runtime
already scopes native clone services to individual declarations. [ADR-0001](0001-ext-firewall.md) · [ADR-0057](0057-scene-owned-author-fields.md)

## Decision

Bind a literal URN to a native factory and a selection of reflected fields in
the opt-in extension layer. Each installed resolver builds its own PROTO
declarations and clone factories. The asset loader decorator applies that same
registration policy at each recursive document boundary.

The declaration owns the IS connections and reuses the runtime's normal PROTO
expansion and event routing. The built-in extensions use the same registration
mechanism, including field selection for the primary Transform in the composed
RoomGroup declaration.

## Consequences

- Worlds can load different registrations in the same process. Hosts can
  retain their existing file or asset resolver as the base policy.
- Native fields must have reflection descriptors. The registered factory and
  its captures must remain usable when the declaration is expanded.
- Hosts own source dialect adaptation and data decoding. Standard X3D source
  uses EXTERNPROTO declarations and can include a portable fallback URL.

## Related

- [Ext firewall](../../reference/subsystems/ext-firewall.md)
