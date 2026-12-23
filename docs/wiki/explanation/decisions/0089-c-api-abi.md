---
title: "ADR-0089: Version the C ABI independently of the C++ SDK"
summary: Define opaque C handles, explicit ownership, status errors, and an independent ABI version.
tags: [adr, c-api, sdk]
updated: 2026-12-23
related:
  - ../../reference/c-api/index.md
  - ../architecture.md
---

# ADR-0089: Version the C ABI independently of the C++ SDK

## Status

Superseded in part by [ADR-0131](0131-c-abi-7.md): structs the library fills now follow
its growth rule. The rest stands.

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

| Design choice | Effect |
|---|---|
| Opaque handles | The SDK can change its node and session representations while C callers retain the same function signatures. |
| Library-owned allocation and release | A host can keep a result independently of its session. Copying field data and mesh coordinates into C arrays costs time and memory. |
| An independent ABI major | Compatible additions can introduce new symbols and types. Changing an existing layout, tag value, or signature requires a new major. `scripts/c_abi_layout.py` enforces the layout rule against `adapters/c_api/abi/x3d_c_layout.json`; [ADR-0131](0131-c-abi-7.md) says which structs may grow by appending members. |

## Related

- [C API](../../reference/c-api/index.md)
- [Architecture](../architecture.md)
