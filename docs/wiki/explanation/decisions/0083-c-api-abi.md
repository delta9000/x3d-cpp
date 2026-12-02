---
title: "ADR-0083: Version the C ABI independently of the C++ SDK"
summary: Define opaque C handles, explicit ownership, status errors, and an independent ABI version.
tags: [adr, c-api, sdk]
updated: 2026-12-02
related:
  - ../../reference/c-api.md
  - ../architecture.md
---

# ADR-0083: Version the C ABI independently of the C++ SDK

## Status

Accepted

## Context

C and foreign-language hosts need a binary interface for loading documents,
advancing sessions, and reading render data. The C++ SDK uses C++ standard
library containers, exceptions, and reflected values. Its node and event
representations can change as the runtime evolves.

## Decision

The C adapter owns opaque document, session, node, and result handles. Public
data uses C99 structures, fixed-width status and type tags, and pointer and
length pairs. Fallible operations return a status and store diagnostic text
in thread-local storage. An ABI major identifies the public symbols and data
layouts independently of the C++ SDK release.

## Consequences

**Positive**

- Changes to SDK node identity, field values, validation, and listener payloads
  can fit behind the same C entry points.
- Explicit destroy and free functions keep allocation and release in the same
  library. Owned result data survives ticks, session destruction, and nested
  field reads.
- The shared artifact exposes C symbols under the ABI major. ABI-compatible
  additions can use new symbols and types while existing layouts, tag values,
  and function signatures stay fixed.

**Trade-offs and costs**

- The adapter checks session affinity and resolves node handles before calls
  enter the SDK.
- The adapter copies values and marshals mesh coordinates into C arrays.
- The C boundary reports failures as status codes and diagnostic strings.
  Changes incompatible with the published symbols or layouts require a new
  ABI major.

## Related

- [C API](../../reference/c-api.md)
- [Architecture](../architecture.md)
