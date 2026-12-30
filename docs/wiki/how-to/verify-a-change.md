---
title: Verify a change
summary: Build and test only what a change touches while you work, then run the gates before a pull request.
tags: [how-to, contributing, gates]
updated: 2026-12-29
related:
  - ../reference/gates.md
  - ../reference/build-and-tasks.md
---

# Verify a change

Work is: branch off `main`, make the change, get the fast gate green, update
the docs in the same diff, open a pull request. This guide picks the commands.
What each gate checks is in [Gate system](../reference/gates.md).

## 1. Build and run the tests of what you change

A first build of everything takes over 20 minutes on 4 cores. While you work,
build only the test binary that covers the change:

```sh
cmake --preset dev
cmake --build --preset dev --target x3d_events_tests
./build/x3d_events_tests --test-case="LoadSensor:*"
```

| You change | Target | Run |
|---|---|---|
| `runtime/math/`, `runtime/scene/` | `x3d_geometry_scene_tests` | `./build/x3d_geometry_scene_tests` |
| `runtime/codecs/` | `x3d_codecs_tests` | `./build/x3d_codecs_tests` |
| `runtime/parse/`, except the next row | `x3d_parse_tests` | `./build/x3d_parse_tests` |
| The file readers | `x3d_parse_reader x3d_classic_vrml_reader x3d_vrml97_reader x3d_json_reader` | `ctest --preset dev -R _reader$` |
| `runtime/events/` | `x3d_events_tests` | `./build/x3d_events_tests` |
| `runtime/extract/`, `runtime/geometry/` | `x3d_extract_tests` | `./build/x3d_extract_tests` |
| `adapters/c_api/` | `x3d_c_api_doctest` | `./build/x3d_c_api_doctest` |
| `adapters/x3drc/` | `x3drc_server_test` | `./build/x3drc_server_test` |
| The `x3d` command | `x3d_cli x3d_scene_run` | `ctest --preset dev -R x3d_cli_test` |
| What a scene does | `x3d_scene_run` | `uv run python scripts/scene_suite.py check --runner build/x3d_scene_run tests/scenes/<Component>` |

For another directory, and for a test file of these that has its own binary
(Inline, PROTO and Script field tests among them), find the target that lists it:
`grep -rn my_feature_test.cpp cmake adapters`. A new test file goes in that same
list.

`--test-case` takes a pattern of case names; `--list-test-cases` prints them.
Run the whole binary once the case passes.

What to expect on 4 cores with nothing else running, without ccache (two jobs or a busy machine take
three times as long):

| Step | Time |
|---|---|
| One test binary, from nothing | 2 to 5 min |
| The same after an edit to one `.cpp` | 5 to 20 s |
| Everything in the `dev` preset, from nothing | 22 min |
| `ctest --preset dev` | 9 min |
| `ctest --preset dev -E spec_models` | 2 min |

- Some headers reach most of the tree:
  `runtime/events/X3DExecutionContext.hpp` is in over 350 objects and
  `runtime/geometry/RenderItem.hpp` in over 250. After an edit to one, build a
  single target until the interface settles; the whole tree takes 10 minutes.
- Install ccache and mold (`sudo apt-get install ccache mold`) before the first
  configure. The build finds both by itself, and ccache makes a rebuild after a
  branch switch or a deleted `build/` quick.
- Run one build at a time. Each takes every core, so two at once finish later
  than one after the other.

## 2. Run the fast gate

```sh
mise run build   # configure, build and ctest with the dev preset
mise run ci      # Python tests, conformance and doc checks, C++ contracts, corpus regressions
```

`mise run ci` mirrors the required CI gates, in three build directories (`dev`,
`ci` and `ext`), and takes about an hour from nothing on 4 cores. Get it green
before opening the pull request. Without mise, run
[each gate's commands](../reference/gates.md#commands-without-mise).

## 3. Add the checks `ci` does not cover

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

## 4. Update the docs in the same diff

Grep `docs/wiki/` for the files and symbols you changed and check every page
that cites them. Then update:

- the matching page under `reference/subsystems/` (a new subsystem needs a new
  page and a `mkdocs.yml` nav entry)
- the [findings register](audit-a-requirement.md#record-a-finding), then
  `mise run conformance-gate`
- `changelog.d/<topic>.md`, for a [notable change](../reference/doc-conventions.md#changelog-entries)
- [SDK capabilities](../reference/capabilities.md)
- the root `NOTICE`, if you added a third-party dependency or backend

## 5. Open the pull request

Fill in `.github/PULL_REQUEST_TEMPLATE.md`: a conformance claim you can point
at, a test that fails without your change (or a stated N/A), and the docs
update.

## Related

- [Build and mise tasks](../reference/build-and-tasks.md)
