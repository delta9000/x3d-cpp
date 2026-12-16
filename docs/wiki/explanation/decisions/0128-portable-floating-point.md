---
title: "ADR-0128: The same floating-point arithmetic on every platform"
summary: "GCC and Clang build every target with -ffp-contract=off and the runtime uses no long double, so a scene gives the same numbers on x86-64, arm64 and MSVC."
tags: [adr, build, determinism, conformance]
updated: 2026-12-16
related:
  - 0110-spec-models.md
  - ../../reference/build-and-tasks.md
  - ../../reference/gates.md
---

# ADR-0128: The same floating-point arithmetic on every platform

## Status

Accepted

## Context

Clang fuses `a * b + c` into one fused multiply-add (FMA) by default
(`-ffp-contract=on`). GCC does the same when the target has FMA instructions,
which every arm64 target has. An x86-64 build without `-march` flags has no
FMA, so the Linux CI builds never contracted.

The first full behavior-suite run on macOS (Apple Clang, arm64) failed 15
tests that pass on Linux. A Linux Clang build with `-march=x86-64-v3` failed
the same tests, and passed them all with `-ffp-contract=off`:

| Test | What moved |
|---|---|
| `x3d_geometry_scene` (Billboard basis) | `cross(up, dir)` of parallel vectors is no longer exactly zero, so the degenerate-up fallback is skipped |
| `x3d_tiles` (box distance) | A collapsed (line) bounding box no longer reads as collapsed |
| `x3d_extract_tests` (Layout, Arc2D) | A screen-group origin and the winding of nearly straight arc chords |
| `x3d_sim_behavior_test`, `x3d_cli_test` | A ProximitySensor exit lands one tick early at the region edge; golden `sim` traces drift |
| `x3d_spec_models_run_7`–`9` | One TouchSensor, PlaneSensor and CylinderSensor case each differs from the executable model |

With contraction off, one scene still differed: `NURBS/contour-2d` built
303 trimmed texture coordinates on macOS and 277 on Linux. NURBS evaluation
and the trimming triangulation used `long double`, which is 80-bit on x86-64
Linux and 64-bit on arm64 and MSVC. A Linux build with `double` there gives
303 too.

The spec models ([ADR-0110](0110-spec-models.md)), the golden `sim` traces
and the `x3d_cpu_raster` reference renderer compare exact values, so they need
the same arithmetic on every host.

## Decision

- `cmake/x3d/compiler-flags.cmake` adds `-ffp-contract=off` to every C and
  C++ target built with GCC or Clang. MSVC does not contract under its default
  `/fp:precise`, so it gets no flag. Jolt's own build already turns
  contraction off.
- The runtime does not use `long double`. NURBS evaluation
  (`NurbsEval`) and trimming (`ConstrainedTriangulation`, `MeshBuilderNurbs`)
  compute in `double`, and the `contour-2d` baseline records 303.

## Consequences

**Positive:**

- x86-64, arm64 and MSVC builds give the same results, and the exact-value
  tests and goldens hold on all of them.
- Results no longer depend on `-march`.

**Trade-offs / costs:**

- Code that would gain from FMA (mesh building, matrix products) runs a
  separate multiply and add, one more rounding step and one more instruction
  each.
- A host that compiles the runtime sources with its own flags, outside this
  CMake build, has to pass `-ffp-contract=off` itself to get the same numbers.

## Related

- [Build and tasks](../../reference/build-and-tasks.md)
- [Gates](../../reference/gates.md)
