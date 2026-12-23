---
title: "ADR-0022: Second ScriptEngine Backend (QuickJS) + Behavioral Swap-Test as the Genericity Proof"
summary: An interface counts as generic only when two independent backends pass the same behavioural test in CI; QuickJS proved ScriptEngine.
tags: [adr, seam, genericity, scriptengine, quickjs, swap-test, ci-gate, thesis]
updated: 2026-12-23
related:
  - 0124-quickjs-default-engine.md
  - 0023-assetresolver-second-backend-swap-test.md
  - 0025-fontmetrics-second-backend-swap-test.md
  - 0026-audiobackend-second-backend-swap-test.md
  - ../architecture.md
  - ../../reference/seam-matrix.md
  - ../../reference/subsystems/system-script.md
  - 0013-js-engine-choice.md
---

# ADR-0022: Second ScriptEngine Backend (QuickJS) + Behavioral Swap-Test as the Genericity Proof

## Status

Accepted (2026-06-23). QuickJS, the second engine here, is now the default
([ADR-0124](0124-quickjs-default-engine.md)).

## Context

Hosts plug their own code into the runtime through interfaces: scripting, audio,
image decoding, asset access and others. An interface with one implementation is
shaped by that implementation, and reading the code does not show where. A second,
independent implementation does.

`ScriptEngine` was the first test. Duktape already implemented it. QuickJS has a
different value model (reference counts instead of a value stack), so anything
specific to Duktape in the interface would show.

## Decision

An interface is called generic when all three hold:

1. Two independent backends implement it unchanged, with no backend `#ifdef` in
   the core.
2. One test runs the same inputs through both and compares observable behaviour,
   never engine state.
3. CI runs that test on every change.

For scripting the test is `x3d_quickjs_swap`. It compares the field writes and
route deliveries that both engines produce from the same scripts.

## Consequences

**Positive:**

- A backend-specific assumption shows up as a failing test.
- Script conformance findings hold for the interface, not for one engine.

**Trade-offs / costs:**

- The second engine has to be maintained. Each engine converts every field type
  to and from script values.
- The rule finds leaks but does not justify keeping a backend nobody uses.
  Several second backends were removed later
  ([ADR-0023](0023-assetresolver-second-backend-swap-test.md),
  [ADR-0025](0025-fontmetrics-second-backend-swap-test.md),
  [ADR-0026](0026-audiobackend-second-backend-swap-test.md)).

## Related

- [Architecture](../architecture.md)
- [Seam matrix](../../reference/seam-matrix.md)
- [Script runtime](../../reference/subsystems/system-script.md)
- [ADR-0013: ECMAScript engine choice](0013-js-engine-choice.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-22-scriptengine-quickjs-design.md)
