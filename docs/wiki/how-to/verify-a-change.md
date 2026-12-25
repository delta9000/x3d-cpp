---
title: Verify a change
summary: Run the gates that match what you changed before you open a pull request.
tags: [how-to, contributing, gates]
updated: 2026-12-25
related:
  - ../reference/gates.md
  - ../reference/build-and-tasks.md
---

# Verify a change

Work is: branch off `main`, make the change, get the fast gate green, update
the docs in the same diff, open a pull request. This guide picks the commands.
What each gate checks is in [Gate system](../reference/gates.md).

## 1. Build and run the fast gate

```sh
mise run build   # configure, build and ctest with the dev preset
mise run ci      # Python tests, conformance and doc checks, C++ contracts, corpus regressions
```

`mise run ci` mirrors the required CI gates. Get it green before opening the
pull request. Without mise, run the commands of `mise run build` yourself:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev -j "$(getconf _NPROCESSORS_ONLN)"
```

## 2. Add the checks `ci` does not cover

| You changed | Also run |
|---|---|
| Risky C++ | `mise run ci-all` (adds sanitizers, the import backends, the Jolt physics build, the example renderers and the Java Script host) |
| Code that threads may share: the C ABI's sessions and results, X3DRC, DIS, a resolver or decoder | `mise run build-tsan` (needs `libcurl4-openssl-dev`) |
| Mesh import (`runtime/import/`, `x3d import`) | `mise run build-import` (needs `libassimp-dev`) |
| Physics (`runtime/physics/`) | `mise run build-physics` (fetches Jolt) |
| The public surface used by the example renderers | `mise run validate-examples` |
| The browser viewer or a Learn X3D scene | `mise run web-compile`, then `mise run web-test` (needs emsdk) |
| The shaders or the native wgpu host | `mise run wgpu-pixels` |
| The desktop browser (`apps/browser/`) | `mise run browser-check` |
| The Rust crate | `mise run rust-check` |
| The Java Script host | `mise run build-java` (needs JDK 17 or newer) |
| Generator emitters or templates | [Regenerate the golden bindings](regenerate-goldens.md) |
| Any wiki page | `mise run docs-build` |

## 3. Update the docs in the same diff

Grep `docs/wiki/` for the files and symbols you changed and check every page
that cites them. Then update:

- the matching page under `reference/subsystems/` (a new subsystem needs a new
  page and a `mkdocs.yml` nav entry)
- the [findings register](audit-a-requirement.md#record-a-finding), then
  `mise run conformance-gate`
- `changelog.d/<topic>.md`, for a [notable change](../reference/doc-conventions.md#changelog-entries)
- [SDK capabilities](../reference/capabilities.md)
- the root `NOTICE`, if you added a third-party dependency or backend

## 4. Open the pull request

Fill in `.github/PULL_REQUEST_TEMPLATE.md`: a conformance claim you can point
at, a test that fails without your change (or a stated N/A), and the docs
update.

## Related

- [Build and mise tasks](../reference/build-and-tasks.md)
