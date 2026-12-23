---
title: "ADR-0011: ECS-Flavored Architecture, Not Full ECS"
summary: X3D nodes are the only scene model. Behaviour is grouped into Systems that hold their state in side tables, without an entity-component store.
tags: [adr, ecs, architecture, oop, system-abstraction]
updated: 2026-12-23
related:
  - 0114-typed-animation-delivery.md
  - ../architecture.md
  - ../../reference/subsystems/execution-context.md
  - ../../how-to/add-a-behavior-system.md
---

# ADR-0011: ECS-Flavored Architecture, Not Full ECS

## Status

Accepted (2026-06-03). Amended 2026-11-05: the older `ActiveNode` protocol is
removed and `System` is the only registration interface.

## Context

An entity-component system stores data in flat arrays and iterates quickly. X3D
defines its semantics on nodes: DEF and USE share instances, and ROUTEs join
named fields. An entity store would either duplicate the generated nodes or
replace them, and with them the link to the object model. X3DOM, Xj3D, FreeWRL
and Castle Game Engine all keep the node graph as the scene.

## Decision

- Nodes and their reflection tables are the single source of truth.
- A `System` (`runtime/events/X3DSystem.hpp`) owns the behaviour of one family
  of nodes. It works in `update(now, ctx)`, in handlers installed by `attach`,
  or both.
- A System keeps its own state in side tables. Its results reach the scene as
  field events.
- Flat component storage may be added inside one System when a profile shows the
  need.

## Consequences

**Positive:**

- Parsing, serialization, events and Scripts see one model.
- A System can change how it stores data without affecting the others.

**Trade-offs / costs:**

- Systems read inputs through node pointers, which costs more per node than an
  array scan. Hot paths such as interpolators keep their own prepared data
  ([ADR-0114](0114-typed-animation-delivery.md)).

## Related

- [Architecture](../architecture.md)
- [Execution context](../../reference/subsystems/execution-context.md)
- [Add a behavior System](../../how-to/add-a-behavior-system.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-03-event-system-design.md)
