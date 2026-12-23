---
title: "ADR-0002: Event API for inputOnly Fields"
summary: inputOnly fields are exposed as a dispatch method and a handler setter (onX, setOnXHandler), with no setter that implies stored state.
tags: [adr, event-api, inputonly, field-access, codegen]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/event-cascade.md
  - ../../reference/subsystems/generated-bindings.md
  - ../../reference/subsystems/reflection.md
---

# ADR-0002: Event API for inputOnly Fields

## Status

Accepted (2026-06-02)

## Context

An `inputOnly` field receives events and has no value to read. It is never
serialized, and only the node's own behaviour consumes it: `IntegerTrigger`
emits an integer when `set_boolean` receives TRUE.

The alternative was a write-only `setX()`. A setter suggests that the node
stores the value and that a getter exists. It also gives a System no place to
install behaviour without subclassing the generated node.

## Decision

For an `inputOnly` field `foo` of type `T` the generator emits:

- `void onFoo(const T&)`, the method the event cascade calls. It does nothing
  when no handler is set.
- `void setOnFooHandler(std::function<void(const T&)>)`, which replaces any
  earlier handler.
- A private handler member.

There is no getter, stored value or `setFoo()`. In the reflection table the
field's `set` thunk calls `onFoo` and its `get` thunk is null.

## Consequences

**Positive:**

- The C++ API matches the X3D access types.
- The cascade delivers to every field type through the same reflection table.
- Systems, tests and Script backends install behaviour through one call.

**Trade-offs / costs:**

- An event for a field with no handler is dropped silently.
- Each node instance carries one `std::function` per `inputOnly` field.

## Related

- [Architecture](../architecture.md)
- [Event cascade](../../reference/subsystems/event-cascade.md)
- [Generated bindings](../../reference/subsystems/generated-bindings.md)
- [Reflection](../../reference/subsystems/reflection.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-03-event-system-design.md)
