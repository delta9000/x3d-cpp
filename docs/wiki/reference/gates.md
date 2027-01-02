---
title: Gate system
summary: What the verification gates check and where their definitions live.
tags: [reference, gates]
updated: 2026-12-29
related:
  - scene-suite.md
  - spec-models/index.md
---

# Gate system

Run `mise tasks` for the task catalog. `mise.toml` owns task commands and
aggregate dependencies; `.github/workflows/ci.yml` owns the GitHub job selection.
Local aggregates and GitHub jobs do not select every optional configuration.

| Aggregate | Runs |
|---|---|
| `mise run ci` | Python tests and golden drift, the conformance view check, the doc CTest check, the dev and CI builds with their CTest labels, the ext build, corpus regressions and the authoring footprint |
| `mise run ci-all` | `ci` plus the sanitizer suite, `build-import` (Assimp and USD import backends), `build-physics` (Jolt backend tests and the scene suite with physics), `build-install` (the `install` preset, installed and checked with [hosts in several languages](#installed-library-hosts), X3DRC clients and a Java Script), `validate-examples` and `build-java` (the Java Script host tests, example and Javadoc check; needs JDK 17+) |

### Commands without mise

Each part of `mise run ci`, to run by hand from the checkout. They need
[uv](https://docs.astral.sh/uv/) and the
[build prerequisites](build-and-tasks.md#prerequisites).

| Task | Commands |
|---|---|
| `test` | `uv sync`<br>`CI=1 uv run pytest` |
| `conformance-gate` | `uv run python scripts/conformance_view.py check` |
| `doc-ctest-gate` | `uv run python scripts/doc_ctest_gate.py` |
| `build` | `cmake --preset dev`<br>`cmake --build --preset dev`<br>`ctest --preset dev -j "$(getconf _NPROCESSORS_ONLN)"` |
| `build-ci` | `cmake --preset ci`<br>`cmake --build --preset ci --target x3d_behavior_tests`<br>`ctest --preset ci -L behavior --output-on-failure -j "$(getconf _NPROCESSORS_ONLN)"`<br>`cmake --build --preset ci --target x3d_compile_contracts`<br>`ctest --preset ci -L compile-contract --output-on-failure -j "$(getconf _NPROCESSORS_ONLN)"` |
| `build-ext` | `cmake --preset ext`<br>`cmake --build --preset ext --target x3d_ext_tests`<br>`ctest --preset ext -j "$(getconf _NPROCESSORS_ONLN)"` |
| `cli-gate-regression` | `cmake --preset dev`<br>`cmake --build --preset dev --target x3d_cli x3d_cli_gate x3d_canon_gate`<br>`scripts/fetch_corpus.sh`<br>`./build/x3d_cli_gate ./build/x3d .x3d-corpus tools/x3d-cli/goldens --gate`<br>`./build/x3d_canon_gate ./build/x3d .x3d-corpus tools/x3d-cli/goldens --gate` |
| `authoring-footprint` | `scripts/authoring-footprint.sh` |

`docs-build`, which `ci` leaves out, is
`uv run --group docs mkdocs build --strict`. Every other task's commands are in
`mise.toml`.

## GitHub jobs

`.github/workflows/ci.yml` runs on pull requests, on pushes to `main`, on four
schedules on `main` (nightly at 07:17 UTC, and 01:17, 13:17 and 19:17 UTC) and
on manual dispatch. Pull requests and merges run the fast gate; the heavy jobs
run only on the schedules and on dispatch.

On a pull request, `scripts/classify_ci_changes.py` puts the changed paths into
classes, and the classes select the jobs:

| Class | Changes to |
|---|---|
| `cpp` | C++ |
| `cpp_tests` | The spec models and the scripts that CTest runs against the runtime. Runs the gcc `cpp` job alone |
| `physics` | The physics backend and its scenes |
| `examples` | The renderers under `examples/` and their pixel models |
| `wasm` | The C ABI adapter, the importer (glTF, 3D Tiles), the web build and its page modules |
| `webgpu` | The browser renderer on WebGPU and WebGL2, `x3d_cpu_raster`, `runtime/extract/`, `runtime/geometry/`, shader and texture extraction in `runtime/events/`, the placement traversal and scene edges in `runtime/scene/`, the public headers, the suite scenes and the pixel models |
| `wgpu` | The native wgpu host, the shaders and page modules it embeds, the `x3d` Rust crate and `x3d_cpu_raster` |
| `browser` | The desktop browser, the wgpu host, its shaders and the crate |

Some paths select several classes or all of them:

| Paths | Classes |
|---|---|
| The C ABI's header and sources | `cpp`, `wasm`, `webgpu`, `wgpu` and `browser` |
| The C ABI's tests and Python binding, and CMake files that only register tests | `cpp` |
| Other build files, and paths that no pattern knows | Every class, as on pushes, schedules and dispatch |

| Job | Pull request | Push to `main` | Schedules and dispatch |
|---|---|---|---|
| `checks` (pytest, golden, conformance view, wiki build) | yes | yes | yes |
| `cpp` | on `cpp` or `cpp_tests` | yes | yes |
| `variants`, `cpp-fuzz` | on `cpp` | yes | yes (fuzzing 10 min per harness in the nightly run, 45 s otherwise) |
| `cpp-soak` (every suite scene and a combined kiosk for a long session, [memory must not keep growing](build-and-tasks.md#long-session-soak)) | no | no | nightly and dispatch only |
| `cpp-tsan` ([thread races](build-and-tasks.md#thread-races) under ThreadSanitizer) | no | no | nightly and dispatch only |
| `cpp-clang` (current Clang with libc++, as on macOS; `full` preset plus the CPU and OpenGL renderers and `x3d2svg`, `-Werror`) | on `cpp`, without the spec models, the pixel models and header isolation | same as a pull request | yes (every test in the nightly run and on dispatch) |
| `physics` | on `physics` | no | yes |
| `examples-gate` | on `examples` | no | yes |
| `wasm-compile` (both wasm viewers, Emscripten, `-O0`, no LTO; page-module tests) | on `wasm` | yes | dispatch only (`examples-webgpu-pixels` builds the optimized viewer) |
| `examples-gl-pixels` (500-case GL pixel models) | no | no | yes |
| `examples-webgpu-pixels` (browser renderer on WebGPU and WebGL2 against `x3d_cpu_raster`, SwiftShader) | on `webgpu` (pixel models at 1 seed) | no | yes (pixel models at 4 seeds) |
| `examples-wgpu-pixels` (native wgpu host against `x3d_cpu_raster`, lavapipe, Vulkan validation) | on `wgpu` | no | nightly and dispatch only |
| `browser` (the desktop browser's window on lavapipe, and its packages) | on `browser` | no | nightly and dispatch only |
| `tools-viewer`, `tools` ([tools and Python wheels](#tool-packages) for Linux, macOS and Windows) | no | no | nightly and dispatch only |
| `browser-desktop` (the desktop browser's tests and packages on macOS with Metal and on Windows with Direct3D 12) | no | no | yes |
| `cpp-san` (ASan + UBSan build) and `cpp-san-test` (its behavior suite, two shards) | no | no | yes |
| `cross-platform` (macOS with Apple Clang: every test of the `full` preset plus Assimp, and an install for macOS 13.3 checked by `scripts/verify_install_embed.sh`; Windows with MSVC: the behavior suite, `dev` preset) | no | no | yes |
| `cpp-matrix` (GCC 11 with CMake 3.21.0, Clang 14, current GCC, and GCC on arm64 Linux; `full` preset, `-Werror`) | no | no | nightly and dispatch only |

A scheduled run skips every job when its commit already went through a full
scheduled run (`scripts/ci_scheduled_skip.py`). The nightly run needs an
earlier run whose baseline matrix completed; the daytime runs accept a full run
of either kind. Cancelled runs and runs that skipped do not count. If that full
run failed, the skipping run fails too, so `main` shows red until a new commit
passes or the failed run is rerun and passes.

A regression in a heavy job surfaces within about six hours of its merge, in
the next scheduled run. Dispatch `ci.yml` on a branch to run every job on it
before merging a risky change.

| Job | Also covers |
|---|---|
| `cpp` | The `x3d` Rust crate (`adapters/c_api/rust/check.sh`), backend tests (texture decoders, the Duktape backend and its QuickJS swap test, libcurl, stbtt, DIS UDP, pl_mpeg `x3d_movie_tests`) and `x3d_c_api_exports` (the built `libx3d_c` exports exactly the header's functions) |
| `variants` | One runner, one tree each: the variants [below](#build-variants), in order. A failing variant does not stop the later ones. |
| `cpp-clang` | `scripts/check_clang14_captures.py` runs the build and fails on a lambda that captures a structured binding, which Clang 14 rejects and newer compilers accept (`tests/test_clang14_captures.py` finds the `std::views` and `std::ranges` calls that Clang 14 rejects). It compiles the OpenGL renderer, whose drawing tests stay in `examples-gate` |
| `examples-gate` | Every `x3d_cpuraster_*` test (including all 500-case pixel models), fast `x3d_poc_*` tests, and a 20-case GL pixel smoke per model (`X3D_POC_FULL_PIXELS=1` runs all 500 cases) |
| `examples-gl-pixels` | The GL pixel model tests (`-L gl_pixel_models`). This job and `examples-gate` render through OSMesa (`X3D_POC_OSMESA=1`), without an X server, and `gl_test_helpers.py` turns off llvmpipe's shader optimizer (`GALLIVM_PERF=nopt`), because compiling each case's shader variants takes longer than drawing them |
| `examples-wgpu-pixels` | `examples/wgpu_host/check.sh` in a Fedora container: the pixel models, the scene suite, the off-axis views and the CAVE tests, every render under the Khronos validation layer except the CAVE tests |
| `wasm-compile` | `mise run web-compile`: compiles and links `x3d_viewer` (QuickJS) and `x3d_viewer_pagejs` (page Scripts), with emsdk pinned in the job; then `mise run web-test`: `examples/web/tests/` (interactive canvas loop, tiles helpers, Learn X3D lesson checks) against that build. Changes under `docs/wiki/tutorials/learn-x3d/scenes/` also start it |
| `examples-webgpu-pixels` | `mise run web`, `mise run web-wgsl` (the shaders of both hosts in naga), `mise run web-webgpu-suite` (the scene suite against `x3d_cpu_raster` at 1 and 4 samples, per scene against a committed baseline; see [WebGPU suite gate](examples/webgpu.md#suite-gate)), `mise run web-webgl2-suite` (the same on WebGL2) and `mise run web-webgpu` (37 pixel models, 25 cases per seed), in headless Chromium on SwiftShader with emsdk and Playwright pinned in the job. About 12 minutes on a pull request. Uploads the suite images when it fails |

A new push to a pull request cancels that pull request's older run. Pushes to
`main` share one concurrency group that never cancels a running run: one runs at
a time, and a newer merge replaces an older merge's run that is still waiting,
so the next run covers both merges. Scheduled and dispatch runs are never
cancelled. Run `mise run build-san` locally before pushing a change with
memory-safety risk.

### Build variants

| Variant | Runs |
|---|---|
| `ext` preset | Its suite |
| `import` preset | Its suite (Assimp and USD backends) |
| PROJ | The GeoProjection swap-test (`x3d_proj_geo_swap`) |
| libmpg123 | The MP3 decoder on the system library (`x3d_mpg123_tests`) |
| `install` preset | `scripts/verify_install_embed.sh`, below |

`verify_install_embed.sh` installs the preset, then:

- builds and runs a C99 host against the prefix, in place and moved, with CMake, pkg-config and the module map;
- compares the library's reported features with the build options;
- drives the moved prefix's X3DRC listener, `x3drc-serve` and Java Script host;
- runs [hosts in other languages](#installed-library-hosts).

`scripts/check_shader_translations.py` then compiles [translated scene shaders](#translated-shaders)
with that build's library.

### GCC test scheduling

The `cpp` job runs behavior, compile contracts, backends and Java in separate
CTest steps. Each step uses one slot per runner CPU. CTest uses the `COST`
properties to start expensive tests early on a fresh runner.

In unsanitized builds, CMake splits the largest groups in the scene, parser,
extraction and event binaries by doctest case. The parent entry excludes the
same cases its shards select. The extraction capacity entries also divide the
profile fixtures by case. Use `ctest --preset ci -L behavior -j4` to include
all behavior shards. To inspect a single entry, run its command from
`ctest --preset ci -N -V` with `--list-test-cases` appended.

### Installed library hosts

`scripts/verify_install_hosts.sh` builds one small program per language against a
moved install prefix, with its sources in `tests/install_hosts/`. Each loads
`world.x3d` from memory, serves its Inline from a resource callback, runs a ROUTE
and a Script, reads the placements, transforms and meshes, and provokes a parse
error. All must print the header's ABI version and then `expected.txt`.

| Host | Reaches the library through |
|---|---|
| `dlopen` | `dlopen` and `dlsym`, with nothing linked |
| `python` | The `x3d_c` package installed by pip, and `X3D_C_LIBRARY` |
| `rust` | A copy of the `x3d` crate outside the repository: with `X3D_C_PREFIX` and a run path, then with `cargo run`, pkg-config and no build script |
| `swift` | The installed Clang module, `import CX3D` |
| `node` | A Node-API addon in C |

`X3D_INSTALL_HOSTS` names the hosts that must run. The `variants` job on Linux and
the macOS `cross-platform` job name all five. Without it, `mise run build-install`
skips hosts whose tools are missing. No job runs these hosts on Windows.

### Translated shaders

`mise run shader-translations` (`scripts/check_shader_translations.py`) loads the worlds that
carry GLSL, passes each placement's program through
[`x3d_shader_translate`](c-api/render-feed.md#translated-programs) and compiles every stage:

| Compiler | Checks |
|---|---|
| naga, from `examples/web/glsl` | GLSL 4.50 to validated WGSL, as the browser viewer does |
| glslang and `spirv-val` | SPIR-V for Vulkan 1.1 |

`tests/shader_translation/programs.x3d` has a program for each form the translator
rewrites. The check fails when the worlds no longer cover the triangle, point and
glyph stages, `sampler2D`, `sampler3D` and `samplerCube`, when a fragment stage reads a location its vertex
stage does not write with the same type, or when a compiler accepts
a stage that is broken on purpose. It compiles only. The renderer jobs check the pictures.

### Wall-clock limits in tests

A CI machine can stop a process for seconds. A test must pass anyway:

| The limit is there to | Use |
|---|---|
| bound work that must finish (a Script call budget, a reply) | tens of seconds: `makePatientEngine()` in `runtime/script/tests/PatientEngine.hpp`, `kPatientScriptBudgetMs` in the C ABI tests |
| end work that never finishes | a short budget, set only around that call |
| tell "it ended" from "it hung" | 30 s |

A Script's default call budget is 2 s of wall-clock time, so a test that keeps
it fails on a machine that stalls longer than that.

### GCC build

The `cpp` job configures `ci-backends` and builds the selected targets together
with the `ci` build preset. Both presets use `build-ci/` and treat warnings as
errors. On GCC, `ci-backends` enables `X3D_CPP_CI_BATCHES` by default.
This option adds unity batches for the runtime, adapters,
tools and large test suites. Configuring `ci` again restores the usual batches.
Test files that declare the same helper name go into different batches
(`_x3d_test_batches` in `cmake/x3d/ci-batches.cmake`), so two tests can use the
same name for a local helper.

With `X3D_CPP_TEST_PCH` on, the doctest suites share a precompiled header for
the execution context and parser. The suites that exercise sessions share a
version that also includes `RuntimeSession.hpp`. The C API suite precompiles
doctest only for its C++ sources. Tools and examples share a separate
precompiled `x3d/sdk.hpp`.

Header isolation compiles one translation unit per header. Only generated
headers that start with the same literal include of `X3Dtypes.hpp` share that
precompiled prefix. CMake rechecks the prefix when a generated header changes.

The CLI and scene runner share the runner objects. Both tools and the sound
tests share the DSP objects. Seven sound tests run the same executable with
a separate doctest source-file filter for each CTest name.

### Caches

| Rule | Why |
|---|---|
| Only runs on `main` (push, schedules, dispatch) save caches; pull requests and dispatches on other branches restore them (`actions/cache/restore`) and never save | Every PR run saved its own cache set, crowding `main`'s caches out of the repository's 10 GB store |
| Clang builds through ccache pass `-Xclang -fno-pch-timestamp` (`cmake/x3d/dev-tooling.cmake`) | A Clang precompiled header records its headers' modification times, so every fresh checkout missed the cache for each compile that uses one |
| Before saving, a job drops the ccache entries that no compile used in the last hour (`ccache --evict-older-than 3600s`) | Restored caches kept growing to their size limit with objects of older commits |
| `prune-caches` ends every run on `main`: `scripts/ci_prune_caches.py` keeps the newest `ccache-*` and `fuzz-corpus-*` entry of each kind and lists what is left with its size | Two merges filled the store and evicted the caches that only the scheduled runs save, so sanitizer, renderer, macOS and compiler matrix builds started cold |
| `CCACHE_SLOPPINESS=pch_defines,time_macros` (workflow env), and the same setting on the ccache launcher with ccache 4.8+ (`cmake/x3d/dev-tooling.cmake`) | ccache requires these settings to reuse objects compiled with a precompiled header |

`cpp-san` builds `x3d_sanitizer_tests` once (45-minute limit) and uploads the
build tree without object files. The two `cpp-san-test` jobs download it and
run CTest with a 30-minute limit each:

| Shard | Tests |
|---|---|
| a | `-L san-shard-a`: `x3d_scene_suite`, with one worker per runner CPU |
| b | `-L behavior -LE san-shard-a`: the rest of the behavior label |

Sanitized builds exclude all [spec model shards](#spec-models),
`x3d_scene_relations` and `x3d_cli_test` from the `behavior` label.
They also omit `x3d_scene_suite_mutation` from CTest. The unsanitized gates
run all of these tests.

### Tool packages

`tools` builds the `install` preset with Jolt physics on the oldest system each package supports,
with the C++ runtime linked in, and adds the `x3d view` page that `tools-viewer` compiled.

| Script | Does |
|---|---|
| `scripts/package_tools.py BUILD_DIR OUT_DIR` | Writes the tools archive and the wheels. Stops when a program needs a library that a fresh system lacks, or a glibc after 2.35 |
| `scripts/test_tool_packages.py OUT_DIR` | Unpacks and installs them in new folders without the network, then runs both tools, `x3d render`, `x3d view` (not on Windows), a Java Script, the Python host and the MCP adapter. The wheels' build tools are pinned by hash in `scripts/wheel-requirements.txt`. On Linux it also runs in a Debian 12 container that has no compiler |

A wheel's version ends in `.dev` and the commit's UTC minute, so that pip replaces an older build.

## Generated bindings

`tests/test_golden_tree.py` compares regenerated `*.hpp` and `*.cpp` files with
`generated_cpp_bindings/` in both directions. Missing, extra, or changed files
fail. `scripts/check_golden.sh` runs that comparison for `mise run golden`.
The Python suite shares one regenerated tree; `ci` does not run a second
standalone golden comparison.

`uv sync` installs the formatter, clang-format, in the version that the dev
group of `pyproject.toml` pins, and `uv run` puts it first on `PATH`. CI, `test`,
and `golden` fail on another version, which only a set `CLANG_FORMAT` or a
pytest outside `uv run` can bring in. Ordinary local pytest skips the golden
test in that case. See
[Golden regeneration](../how-to/regenerate-goldens.md) for intentional changes.

## Runtime layers

`tests/test_layers.py` runs `scripts/check_layers.py`, which resolves every
`#include` under `runtime/` and fails when a file includes a
[higher layer](../explanation/architecture.md#runtime-layers). `homes` in
`scripts/layers.json` gives a file another layer than its directory, and `allow`
excuses one include. An entry that nothing needs any more also fails, so both
lists only shrink. `--fix-config` drops such entries and `--graph` prints the
include counts per layer pair. The check reads includes, not forward
declarations or friends.

## Conformance records

- `docs/conformance/findings.yaml` and the files in `docs/conformance/findings/` own
  conformance judgments.
- `scripts/conformance_view.py check` validates records and renders every
  generated file in memory.
- It rejects schema errors and unknown node/interface references.
- The generated view (`model.json`, the node reference, the status page, the errata page, the
  spec model rules) is not
  committed; the wiki build renders it (`scripts/mkdocs_hooks.py`).
- It does not execute normative behavior.
- See [Conformance audits](../how-to/audit-a-requirement.md) for the evidence
  workflow and [Conformance infrastructure](subsystems/conformance-infra.md)
  for the model.

## Corpus regressions

- `mise run cli-gate-regression` builds the CLI and its two differential
  harnesses and takes 10 seconds after that. The GitHub `cpp` job runs both
  harnesses too, on a cached corpus.
- It rejects failures of items recorded as passing in the committed CLI and
  canonical baselines.
- The task first fetches the scenes that `.x3d-corpus/` lacks from web3d.org
  (300 files, 9 MB), with their Inline and EXTERNPROTO dependencies. It
  fails when a file of the subset is still missing, so offline it passes only
  after a complete fetch. `mise run corpus-fetch` does the same alone.
- An argument or `X3D_CORPUS_DIR` names another corpus, which the task does not
  add to. An empty or missing corpus fails.
- A round trip treats a Script or shader program in `sourceCode` as equal to the
  same program in the first `url` entry, where ClassicVRML writes it.

Canonical tier 1 checks idempotence on every input and needs no baseline rows.
Tiers 2 and 3 compare with local X3DJSAIL canonical fixtures. Without those
fixtures, the harness reports tier-1-only coverage. Generate them with
`mise run canon-golden-gen` when those comparisons are needed. A tier-1 result
alone does not establish canonical agreement with X3DJSAIL.

After reviewing an intentional divergence, `mise run cli-gate-baseline`
refreshes the two baseline TSVs under `tools/x3d-cli/goldens/`. Review those
diffs before accepting them. An incomplete tier-2 run cannot overwrite an
existing tier-2 baseline with empty results.

## Documentation

`mise run docs-build` invokes MkDocs with `--strict`. The configuration makes
missing heading anchors and pages omitted from `mkdocs.yml` warnings, alongside
broken internal page links; `scripts/mkdocs_hooks.py` adds warnings for invalid
or incomplete frontmatter, missing `related` pages and decision records without
a status. Warnings fail the build. Keep pages in navigation and check incoming
anchors before changing headings. The build does not check external URLs, API
accuracy, or tutorial output.

The GitHub checks job runs this build. The local `ci` aggregate includes the
CTest documentation check below; run `mise run docs-build` separately for wiki
changes.

The `Pages` workflow (`.github/workflows/pages.yml`) runs `mise run pages-site`
on every push to `main` and on dispatch: the strict build, plus the release
browser viewer (`mise run web`, emsdk pinned in the job) in `viewer/`, which the
[Learn X3D](../tutorials/learn-x3d/index.md) lessons embed. It also runs after each
scheduled or manual CI run of `main`, and `scripts/downloads.py` puts the newest packages of
the [desktop browser](desktop-browser.md#packages) and the [tools](#tool-packages) from those runs in `download/`, beside the browser viewer packed from the same commit (`x3d-viewer.zip`). It deploys the
site, including the generated node reference and errata pages, to
[GitHub Pages](https://delta9000.github.io/x3d-cpp/).

`mise run doc-ctest-gate` (`scripts/doc_ctest_gate.py`) checks that documented `ctest -R x3d_*`
patterns match a CTest registration in the CMake sources. It includes gated
registrations; it does not prove that an optional target is configured locally.

## Scene suite

- `mise run scenes` builds `x3d_scene_run` and the `x3d` tool and runs
  `scripts/scene_suite.py` `check` and `mutate` and `scripts/scene_relations.py`
  `check` over `tests/scenes/`. CTest registers `x3d_scene_suite` and
  `x3d_scene_relations` under the `behavior` label and adds
  `x3d_scene_suite_mutation` in unsanitized builds. Sanitized builds keep
  only `x3d_scene_suite` in the label (see [GitHub jobs](#github-jobs)).
- `check` fails on an assertion that does not hold, a rejected ROUTE, a
  recorded baseline that moved, and a `finding`-marked assertion that holds.
- `mutate` fails on a scene whose assertions all hold when the scene is broken.
- `scripts/scene_relations.py check`, CTest `x3d_scene_relations`, runs each
  scene beside nine rewrites that cannot change its behaviour (three
  encodings, other DEF names, a wrapping group, reversed attributes and
  ROUTEs, added metadata, a later clock) and fails when a delivered event, a
  field change, a render delta or a feed value differs.
  `tests/test_scene_relations.py` checks the rewrites without a build.
- `tests/test_scene_suite.py` lints every expectation file without a build.
- The suite covers the nodes its scenes name; `scene_suite.py coverage` lists
  the rest. See [Scene suite](scene-suite.md).

## Requirements register

- `scripts/requirements_register.py report` prints how many of the standard's
  normative sentences lie in clauses a spec model or a scene cites. It is a
  measure, not a gate; `tests/test_requirements_register.py` checks the
  register's format. See [Requirements register](requirements-register.md).

## Spec models

- `mise run models` builds `x3d_scene_run` and runs `scripts/spec_oracle.py`
  `run` and `selfcheck` over the models in `tests/spec_models/`. CTest splits
  the models across 24 `x3d_spec_models_run_N` shards and four
  `x3d_spec_models_selfcheck_N` shards. In unsanitized builds, every shard
  carries the `behavior` label.
- The `ci` preset runner has no physics, so those runs skip the physics
  models. The Jolt CI job runs them with `--requires physics`, which fails if
  the runner lacks the backend.
- `run` fails when the runtime differs from a prediction on any generated
  case: a wrong value, a missing event, or an event the model gives no cause
  for.
- `selfcheck` fails on a rule whose falsified predictions still pass, and on a
  rule no generated case reaches.
- `tests/test_spec_models.py` checks, without a build, that each model names
  real fields and clauses, generates the same cases for a seed, and reproduces
  values worked out by hand from the clause formulas.
- The models cover the nodes listed in [Spec model rules](spec-models/rules.md), driven by
  direct input events. Outcomes a clause leaves undefined are not compared.
- `mise run cpuraster` and `scripts/validate-examples.sh` run the pixel models
  against `x3d_cpu_raster` as CTest `x3d_cpuraster_spec_pixels` and
  `x3d_cpuraster_spec_pixels_selfcheck`. The first fails when a sampled pixel
  is more than 1.02 8-bit steps from the colour the clause equations give; the
  second fails on a rule no pixel can fail. `tests/test_spec_pixel_models.py`
  checks the pixel models and their comparison without a build.
- `scripts/validate-examples.sh` also runs the pixel models against the GL
  renderer under software GL: the lighting model as CTest
  `x3d_poc_spec_pixels_gl` at 1.02 steps and the texturing model as
  `x3d_poc_spec_texture_pixels_gl` at 1.52 steps.

## Consumer and authoring checks

`tools/tests/x3d_cli_test.sh` validates the gallery scenes and checks that
extraction produces triangles. `scripts/validate-examples.sh` builds example
consumers and checks selected renders for non-background pixels, alongside
their behavior tests. Renderer conformance is established only for what the
pixel models cover ([Spec models](spec-models/pixels.md)), for the CPU
rasterizer and the GL renderer under software GL.

`scripts/authoring-footprint.sh` rejects excluded subsystem symbols in the
slim authoring consumer. It has no absolute executable-size threshold.
