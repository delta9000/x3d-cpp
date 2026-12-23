---
title: "ADR-0005: Golden Files Committed to Git"
summary: The generated C++ bindings are committed, the generator is deterministic, and a gate fails when the two differ.
tags: [adr, golden-files, determinism, codegen, git]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../how-to/regenerate-goldens.md
  - ../../reference/subsystems/generator.md
  - ../../reference/subsystems/generated-bindings.md
---

# ADR-0005: Golden Files Committed to Git

## Status

Accepted (2026-06-02). Amended 2026-11-05: both entry points share one
comparator.

## Context

The bindings are generated from the X3D Unified Object Model. A generator bug
changes hundreds of files at once and is invisible if the output exists only in
a build directory. The claim that the bindings follow the object model can be
checked only against a pinned output.

## Decision

Every generated `.hpp` and `.cpp` under `generated_cpp_bindings/` is committed.
The generator's output order never depends on set or hash order.

`tests/test_golden_tree.py` regenerates the tree and compares it byte for byte.
A missing, extra or changed file fails. `mise run golden` runs the same test
through `scripts/check_golden.sh`. The pinned `clang-format` is part of the
contract: plain pytest skips the check without it, and the `test` and `golden`
tasks and CI fail.

An emitter change and the regenerated files go in the same commit. CI never
regenerates and commits on its own, because that would hide accidental drift.

## Consequences

**Positive:**

- A generator change shows its full effect in review, and `git log` shows when
  a node's API changed.
- Consumers build without running Python.

**Trade-offs / costs:**

- One emitter change can touch several hundred files.
- Contributors who edit the generator need the exact formatter version.

## Related

- [Architecture](../architecture.md)
- [Regenerate goldens](../../how-to/regenerate-goldens.md)
- [Generator](../../reference/subsystems/generator.md)
- [Generated bindings](../../reference/subsystems/generated-bindings.md)
