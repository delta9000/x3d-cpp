---
title: "ADR-0006: Generated Layer as Compiled Static Library"
summary: Each generated node has a header and a source file, and the sources compile once into the x3d_cpp_nodes library.
tags: [adr, static-lib, build, compile-time]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/build-and-tasks.md
  - ../../reference/subsystems/generated-bindings.md
  - 0093-field-accessor-function-pointers.md
---

# ADR-0006: Generated Layer as Compiled Static Library

## Status

Accepted (2026-06-16)

## Context

The generated headers were fully inline, reflection tables included. Every
translation unit that used the node factory compiled 265 node headers and
instantiated their `std::function` thunks again. In a profile of one such unit,
template instantiation and code generation took about 70% of the time and
parsing 26%.

A shared precompiled header was tried first. It saves only parsing: the cold
build went from 1296 s to 1260 s.

## Decision

- `<Node>.hpp` holds the class, inline getters and simple setters.
- `<Node>.cpp` holds field defaults, range validators and the reflection table.
- The node factory's constructor table moves to its own `.cpp`.
- The sources build one library, `x3d_cpp_nodes`, which `x3d_cpp` links.

## Consequences

**Positive:**

- The cold build fell from 1296 s to 76 s at `-j4` on the same machine.
- Peak compiler memory fell to about 0.9 GB per job, so the job count follows
  the core count (`X3D_CPP_COMPILE_JOBS` overrides it).

**Trade-offs / costs:**

- Consumers must link a library; an include path alone is not enough.

## Related

- [Architecture](../architecture.md)
- [Build and mise tasks](../../reference/build-and-tasks.md#compiled-libraries)
- [Generated bindings](../../reference/subsystems/generated-bindings.md)
- [ADR-0093: Field accessors as function pointers](0093-field-accessor-function-pointers.md)
- [Original design and profile](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-16-c1-decl-def-split-design.md)
