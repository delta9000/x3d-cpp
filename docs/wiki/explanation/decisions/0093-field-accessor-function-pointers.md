---
title: "ADR-0093: Field accessors as function pointers"
summary: Generated field accessors are plain function pointers, which makes every binary that links the nodes smaller.
tags: [adr, reflection, generator, size, wasm]
updated: 2026-12-23
related:
  - ../../reference/subsystems/reflection.md
  - ../../reference/subsystems/generator.md
  - ../../reference/c-api/index.md
---

# ADR-0093: Field accessors as function pointers

## Status

Accepted

## Context

Every node's generated `FieldTable` binds `get`, `set`, `getEnumString` and
`setEnumString` accessors, about fifteen thousand in all. They were
`std::function` objects. Each distinct lambda stored in a `std::function`
instantiates its own manager, invoker, vtable and RTTI name. The generated
lambdas capture nothing, so that machinery carries no state.

A size profile of the C API built for WebAssembly (`-Oz`, LTO, wasm
exceptions, no filesystem) put the node bindings at 39.5% of the code, and
most of the 3.17 MB data section in `std::function` type names and vtables.
The module was 6.52 MB raw and 1.65 MB gzipped.

Author-declared Script and PROTO interface fields bind accessors that capture
the field's index or name, so some accessors need state.

## Decision

- `X3DReflection.hpp` defines `FieldAccessor<R(A...)>`. Constructed from a
  callable convertible to `R (*)(A...)`, it stores the function pointer;
  otherwise it stores a `std::function`.
- `FieldInfo::get`, `set`, `getEnumString` and `setEnumString` are
  `FieldAccessor`s. Call sites are unchanged: it is callable, tests as `bool`
  and compares with `nullptr`.
- The generator emits captureless lambdas for every generated field, so all
  generated accessors take the pointer path.

## Consequences

- The WebAssembly module of the same build drops from 6.52 MB to 3.02 MB raw
  and from 1.65 MB to 1.00 MB gzipped.
- A call through a generated accessor is one indirect call, without the
  `std::function` invoker.
- `FieldInfo` grows by one pointer per accessor (the pointer beside an empty
  `std::function`).
- Code that took the address of, or `target()` of, the `std::function` must
  call the accessor instead. Nothing in the tree did.

## Related

- [Reflection layer](../../reference/subsystems/reflection.md)
- [Generator pipeline](../../reference/subsystems/generator.md)
- [C API](../../reference/c-api/index.md)
