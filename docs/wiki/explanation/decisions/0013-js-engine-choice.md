---
title: "ADR-0013: ECMAScript Engine Choice for Script/SAI"
summary: Duktape was the first ECMAScript engine, behind a ScriptEngine interface that carries no JavaScript types. QuickJS has replaced it as the default.
tags: [adr, ecmascript, duktape, script, sai]
updated: 2026-12-23
related:
  - 0124-quickjs-default-engine.md
  - 0022-scriptengine-second-backend-swap-test.md
  - ../architecture.md
  - ../../reference/subsystems/system-script.md
---

# ADR-0013: ECMAScript Engine Choice for Script/SAI

## Status

Superseded by [ADR-0124](0124-quickjs-default-engine.md): QuickJS is the
default engine and Duktape is opt-in. The `ScriptEngine` interface chosen here
stands.

## Context

X3D Scripts need an ECMAScript engine that builds without external
dependencies and runs on one thread. V8 and SpiderMonkey are too large to
vendor as source. Duktape 2.7.0 is three files under the MIT licence and
supports ES5.1. QuickJS supports current ECMAScript and was larger and harder
to embed.

## Decision

- Duktape is vendored as the reference engine.
- `ScriptEngine` (`runtime/script/ScriptEngine.hpp`) carries field values and no
  JavaScript types, so another engine needs no change to `ScriptSystem`,
  `SaiContext` or the cascade.

## Consequences

- ES5.1 rejects `let`, `const` and arrow functions, and Duktape gets no new
  features. Those limits led to ADR-0124.
- The interface took a second engine without a change
  ([ADR-0022](0022-scriptengine-second-backend-swap-test.md)).

## Related

- [Architecture](../architecture.md)
- [Script runtime](../../reference/subsystems/system-script.md)
