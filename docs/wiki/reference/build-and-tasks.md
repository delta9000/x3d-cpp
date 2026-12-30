---
title: Build and mise tasks
summary: Build prerequisites, presets, CMake options, compiled libraries, and developer tooling.
tags: [reference, build]
updated: 2026-12-29
related: []
---

# Build and mise tasks

Run `mise tasks` for the task catalog maintained in `mise.toml`.
Use `mise run build` for local C++ iteration and `mise run build-ci` for the
behavior and compile-contract suites. See [Gate system](gates.md) for
verification boundaries.

## Prerequisites

| Tool | Version | Notes |
|---|---|---|
| C++20 compiler | GCC 11, Clang 14 or later; current Apple Clang and MSVC | The oldest GCC and Clang are the ones CI builds with. Configure warns on an older one |
| C compiler | From the same toolchain | Vendored decoders and QuickJS are C |
| CMake | 3.21 or later | |
| Ninja | Any | The presets select it; `-G "Unix Makefiles"` after `--preset <name>` overrides it |
| `git` | Any | Configure patches vendored sources with `git apply`, also in a source archive |

On Debian and Ubuntu: `sudo apt-get install g++ cmake ninja-build git`.
On macOS: `xcode-select --install`, then `brew install cmake ninja`.

The default options need nothing else and no network access.
[Optional dependencies](#optional-dependencies) lists what each option adds.
Running the test suite also needs [uv](https://docs.astral.sh/uv/), or Python 3
with PyYAML. `uv sync` installs the Python tools and the clang-format that
formats the generated bindings; a system clang-format is not used.

The tasks run on [mise](https://mise.jdx.dev/getting-started.html).
`mise install` installs the tools pinned in `mise.toml`. Tasks use `uv run`
for Python commands, so you don't need to activate a virtual environment.
[Commands without mise](gates.md#commands-without-mise) has the gates' commands
for running by hand.

Where the network allows npm but not mise's own downloads, as in many
containers, take mise from npm and let it use the uv that is on `PATH`:

```sh
npm install -g @jdxcode/mise
mise trust
export MISE_DISABLE_TOOLS=uv,conda:shader-slang
```

### Python and architectures

| Part | Supported | Tested by |
|---|---|---|
| Generator and repository scripts (`pyproject.toml`) | Python 3.11 or later | `checks`, on 3.11 |
| Python packages `x3d_c` and `x3drc` | Python 3.10 or later, no dependencies | `cpp-matrix` (`gcc-11`), on Ubuntu 22.04's 3.10 |
| Processor architectures | x86-64 and arm64, 64-bit little-endian | `cpp-matrix` on Linux for both; `cross-platform` on macOS (arm64) and Windows (x86-64) |

[Gate system](gates.md) says when each job runs.

### macOS

- The oldest supported target is macOS 13.3; configure stops on an older
  `CMAKE_OSX_DEPLOYMENT_TARGET`.
- A build runs on the macOS version of the Mac that made it, and later. For
  older ones, pass `-DCMAKE_OSX_DEPLOYMENT_TARGET=13.3` in a new build directory.
- Before macOS 26 the system C++ library cannot read floating-point numbers with
  `std::from_chars`. Builds for those versions use `strtod` and give the same
  values (`runtime/codecs/FromChars.hpp`).
- For Apple silicon and Intel in one binary, pass
  `"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"`.

## Build presets

`CMakePresets.json` defines separate build directories:

| Preset | Directory | Configuration |
|---|---|---|
| `dev` | `build/` | Unoptimized; per-header isolation disabled |
| `full` | `build-full/` | `dev` with stb_image, Wuffs, KTX2 (Basis Universal), stb_truetype, libcurl, Duktape, DIS, pl_mpeg, Draco and Jolt physics; fetches the pinned Cesium 3D Tiles samples for the importer tests (`X3D_CPP_FETCH_TILES_SAMPLES`) |
| `ext` | `build-ext/` | `dev` with the `runtime/ext` extensions and warnings as errors |
| `import` | `build-import/` | `dev` with the Assimp and USD import backends, stb_image and warnings as errors |
| `install` | `build-install/` | Release; static runtime, the C API with X3DRC and the `runtime/ext` extensions, tests and examples off. The build for `cmake --install` ([ADR-0127](../explanation/decisions/0127-install-ships-the-c-abi.md)) |
| `ci` | `build-ci/` | Warnings as errors; per-header isolation enabled by default |
| `ci-backends` | `build-ci/` | `ci` with stb_image, Wuffs, stb_truetype, libcurl, Duktape, DIS, and pl_mpeg enabled. Requires Java for the X3DRC Script host. |
| `san` | `build-san/` | Debug; AddressSanitizer and UndefinedBehaviorSanitizer; behavior suite |
| `tsan` | `build-tsan/` | RelWithDebInfo; ThreadSanitizer; the C ABI, X3DRC and the backends whose objects threads may share. Needs libcurl |
| `fuzz` | `build-fuzz/` | Clang; libFuzzer, AddressSanitizer, and UndefinedBehaviorSanitizer |
| `bench` | `build-bench/` | Release with frame pointers; examples and benchmark tools (`x3d_cave_bench`, `x3d_runtime_tick_profile`); tests off. The [benchmark recipe](benchmarks.md#generated-scenes) uses it |

`cmake --list-presets` prints them. A preset takes further options:
`cmake --preset install -DX3D_CPP_BUILD_PHYSICS=ON`.

A top-level configure ends with a summary of the compiler, the build type, the
`X3D_CPP_BUILD_*` options that are on and off, and how to install the build.

For a focused run after configuring and building:

```sh
ctest --preset dev -R x3d_extract_tests --output-on-failure
```

CTest selects executable-level tests. To select a doctest case, run its grouped
binary with `--test-case`. Case names are not separate CTest registrations. The exception is
the full-capacity `RuntimeSession` cases of `x3d_extract_tests`: each runs as its own
`x3d_extract_capacity_*` entry so `ctest -j` runs them in parallel, and `x3d_extract_tests`
excludes them.
Each case covers one scenario and is named `<file stem>: <scenario>` (for example
`mat4 inverse: rank-2 matrix has no tryInverse`), so
`--test-case="mat4 inverse:*"` runs one file's cases.

## CMake options

Every `X3D_*` cache option the build declares. Pass them as `-D<option>=<value>`
at configure time; optional backends that fetch sources do so at configure time.
CMake warns about a misspelled name at the end of configure
(`Manually-specified variables were not used by the project`).

| Option | Default | Effect |
|---|---|---|
| `X3D_CPP_BUILD_TESTS` | ON at top level | Test suites and compile contracts |
| `X3D_CPP_PER_HEADER_CHECKS` | ON | One isolation translation unit per listed header (off in `dev`) |
| `X3D_CPP_TEST_PCH` | ON | Precompiled headers for the grouped doctest binaries |
| `X3D_CPP_CI_BATCHES` | ON | Use unity batches, shared objects and grouped sound tests in the [GCC `ci-backends` build](gates.md#gcc-build) |
| `X3D_CPP_BUILD_EXAMPLES` | ON at top level | SDK examples, benchmark and profile tools |
| `X3D_CPP_SHARED_NODES` | ON at top level except Windows | Node and runtime libraries as shared libraries (build tree only; `cmake --install` needs OFF) |
| `X3D_CPP_BUILD_C_API` | OFF | Shared and static C API (`adapters/c_api`) |
| `X3D_C_API_SCRIPT_ENGINE` | `AUTO` | Script engine in the C API: `AUTO`, `QUICKJS`, `DUKTAPE` or `NONE` |
| `X3D_CPP_BUILD_X3DRC` | OFF | X3DRC control-protocol server and `x3drc-serve` |
| `X3D_CPP_X3DRC_REQUIRE_JAVA` | OFF | Fail configure without Java 17+ instead of omitting the Java Script host |
| `X3D_CPP_BUILD_QUICKJS` | ON | ECMAScript Script engine on vendored QuickJS (quickjs-ng) |
| `X3D_CPP_BUILD_DUKTAPE` | OFF | ES5 Script engine on vendored Duktape; also builds its tests and `x3d_quickjs_swap` |
| `X3D_CPP_BUILD_EXT` | OFF | Opt-in `runtime/ext` extensions (foreign-format codecs, binary geometry) |
| `X3D_CPP_BUILD_STB` | OFF | stb_image texture decoder |
| `X3D_CPP_BUILD_WUFFS` | OFF | Wuffs texture decoder |
| `X3D_CPP_BUILD_KTX2` | OFF | Basis Universal KTX2 texture decoder (fetched) |
| `X3D_CPP_BUILD_STBTT` | OFF | stb_truetype font metrics |
| `X3D_CPP_BUILD_CURL` | OFF | libcurl HTTP asset resolver (needs a system libcurl) |
| `X3D_CPP_BUILD_PLMPEG` | OFF | pl_mpeg MPEG-1 movies with MP2 sound, in the C library too (`X3D_FEATURE_MOVIES`) |
| `X3D_CPP_BUILD_MPG123` | OFF | MP3 audio decoder (needs a system libmpg123 and pkg-config) |
| `X3D_CPP_BUILD_DIS` | OFF | open-dis-cpp and asio UDP DIS network backend (fetched) |
| `X3D_CPP_BUILD_PROJ` | OFF | PROJ GeoProjection backend (needs a system PROJ) |
| `X3D_CPP_BUILD_PHYSICS` | OFF | Jolt rigid-body physics (fetches Jolt 5.5.0 and applies its vendored patch with `git apply`) |
| `X3D_CPP_BUILD_DRACO` | OFF | Draco decoding for `KHR_draco_mesh_compression` (fetches Draco 1.5.9) |
| `X3D_CPP_BUILD_ASSIMP` | OFF | Assimp mesh-import backend (needs a system Assimp) |
| `X3D_CPP_BUILD_USD` | OFF | USD mesh-import backend (fetches tinyusdz and applies its vendored patch) |
| `X3D_CPP_FETCH_TILES_SAMPLES` | OFF | Fetch the pinned Cesium 3D Tiles samples for the importer tests |
| `X3D_TILES_SAMPLE_DIR` | empty | Local Cesium 3D Tiles samples checkout for the importer tests |
| `X3D_CPP_CORPUS_DIR` | `$X3D_CORPUS_DIR` | X3D conformance archive for the corpus smoke test; skipped when empty |
| `X3D_CPP_WEB_SITE` | empty | Staged browser viewer to install for `x3d view`; empty installs the checkout's `build-web/site` when it is staged |
| `X3D_CPP_BUILD_POC` | OFF | OpenGL proof-of-concept renderer ([poc renderer](examples/poc-renderer.md)) |
| `X3D_CPP_BUILD_CPURASTER` | OFF | Headless CPU rasterizer, the reference renderer (also builds stb_image) |
| `X3D_CPP_BUILD_X3D2SVG` | OFF | Headless X3D-to-SVG projector example |
| `X3D_CPP_WERROR` | OFF | Warnings as errors (on in `ci`) |
| `X3D_CPP_HARDEN` | ON | [Hardening](#hardening) |
| `X3D_CPP_SAN` | OFF | AddressSanitizer and UndefinedBehaviorSanitizer on every project target (on in `san`) |
| `X3D_CPP_TSAN` | OFF | ThreadSanitizer on every project target; excludes the other two (on in `tsan`) |
| `X3D_CPP_FUZZ` | OFF | libFuzzer harnesses; Clang only (on in `fuzz`) |
| `X3D_CPP_ENABLE_DEV_TOOLING` | ON at top level | ccache, fast linker and Ninja job pool ([developer tooling](#developer-tooling)) |
| `X3D_CPP_COMPILE_JOBS` | logical cores | Ninja compile pool size |

Subsystem pages describe what each backend provides; the
[seam matrix](seam-matrix.md) lists the seams they implement.

## Optional dependencies

These options need a system package. Configure stops with the package names
when it is missing. For a copy in another prefix, pass
`-DCMAKE_PREFIX_PATH=<prefix>`.

| Option | Debian, Ubuntu | Fedora | Homebrew |
|---|---|---|---|
| `X3D_CPP_BUILD_CURL` | `libcurl4-openssl-dev` | `libcurl-devel` | `curl` |
| `X3D_CPP_BUILD_MPG123` | `pkg-config libmpg123-dev` | `pkgconf-pkg-config mpg123-devel` | `pkgconf mpg123` |
| `X3D_CPP_BUILD_PROJ` | `libproj-dev` | `proj-devel` | `proj` |
| `X3D_CPP_BUILD_ASSIMP` | `libassimp-dev` | `assimp-devel` | `assimp` |

`X3D_CPP_BUILD_X3DRC` also builds the Java Script host when configure finds a
JDK 17 or newer (`openjdk-17-jdk` on Debian and Ubuntu) on `PATH` or in
`JAVA_HOME`. The summary says when it does not.

These options download pinned sources into `<build directory>/_deps`. Without
network access at configure time, pass a
[local copy](#build-without-network-access) of the sources:

| Option | Fetches | Local copy |
|---|---|---|
| `X3D_CPP_BUILD_PHYSICS` | Jolt Physics 5.5.0 | `FETCHCONTENT_SOURCE_DIR_JOLTPHYSICS` |
| `X3D_CPP_BUILD_DIS` | open-dis-cpp 1.2.0 and asio 1.36.0 | `FETCHCONTENT_SOURCE_DIR_OPEN_DIS_CPP`, `FETCHCONTENT_SOURCE_DIR_ASIO_STANDALONE` |
| `X3D_CPP_BUILD_KTX2` | Basis Universal 2.50 | `FETCHCONTENT_SOURCE_DIR_BASIS_UNIVERSAL` |
| `X3D_CPP_BUILD_DRACO` | Draco 1.5.9 | `FETCHCONTENT_SOURCE_DIR_DRACO` |
| `X3D_CPP_BUILD_USD` | tinyusdz, at the commit in `cmake/x3d/import.cmake` | `FETCHCONTENT_SOURCE_DIR_TINYUSDZ` |
| `X3D_CPP_FETCH_TILES_SAMPLES` | Cesium 3D Tiles samples | `X3D_TILES_SAMPLE_DIR` |

### Build without network access

Fetch the sources of the options in use on a connected machine, copy them
over, and name them at configure time. For Jolt:

```sh
git clone --depth 1 --branch v5.5.0 https://github.com/jrouwe/JoltPhysics.git
cmake --preset install -DX3D_CPP_BUILD_PHYSICS=ON \
  -DFETCHCONTENT_SOURCE_DIR_JOLTPHYSICS="$PWD/JoltPhysics" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
```

- `FETCHCONTENT_FULLY_DISCONNECTED` makes CMake stop instead of trying a
  download.
- Use a git clone for Jolt and tinyusdz: configure applies x3d-cpp's patches to
  that copy. Later configures find them applied.
- A build directory that has already fetched its sources configures again
  without network access.
- The default build and the `install` preset download nothing.

## Compiled libraries

`cmake/x3d/libraries.cmake` defines the implementation layers:

| Target | Contents |
|---|---|
| `x3d_cpp::nodes` | Generated node definitions and reflection; include path: the generated bindings only |
| `x3d_cpp::authoring_runtime` | Field formatting and codec writers; include path adds the runtime root and `codecs/`, `math/`, `validate/` |
| `x3d_cpp::runtime` | Parsers and mesh construction, linked to the authoring layer; full runtime include path |
| `x3d_cpp::authoring` | Interface target for authoring consumers: the authoring include path plus `include/`, without `parse/`, `extract/`, `script/`, `sound/`, `import/`, `dis/`, `physics/` or `scene/` |
| `x3d_cpp::import` | Model import with the built-in glTF, BVH and splat backends ([Mesh import](subsystems/asset-import.md)) |
| `x3d_cpp::sdk` | Interface target for the full SDK |

The four implementation libraries combine compiled sources and headers; the runtime is not
header-only. `X3D_CPP_SHARED_NODES` selects how they are built:

| Build | Default |
|---|---|
| Top level, outside Windows | Shared, which shortens relinks |
| Windows | Static. CMake rejects `X3D_CPP_SHARED_NODES=ON`, because the C++ runtime exceeds the DLL export limit of 65,535 symbols |
| In a project that adds x3d-cpp with `add_subdirectory()` or FetchContent | Static |

An install needs static libraries, so set `-DX3D_CPP_SHARED_NODES=OFF` for it
([ADR-0127](../explanation/decisions/0127-install-ships-the-c-abi.md)). Fetched dependencies (Jolt,
QuickJS) build static without changing `BUILD_SHARED_LIBS` for this project or its parent.

Optional backend libraries are configured in `cmake/x3d/backends.cmake`,
`script-backend.cmake` and `import.cmake` (the Assimp and USD import backends,
built and tested by the `import` preset). See the [seam matrix](seam-matrix.md).

## Developer tooling

`cmake/x3d/dev-tooling.cmake` enables ccache when found and prefers mold, then
lld, when available (on macOS it keeps Apple's linker). It applies this tooling by default only in a top-level
build. An `add_subdirectory` consumer can opt in with
`X3D_CPP_ENABLE_DEV_TOOLING`.

The Ninja compile pool defaults to the logical core count. Lower the cached
limit on memory-constrained hosts:

```sh
cmake --preset dev -DX3D_CPP_COMPILE_JOBS=3
cmake --build --preset dev -j3
```

Reset the cached limit with `cmake --preset dev -U X3D_CPP_COMPILE_JOBS`.
Use separate build directories for different backend or instrumentation choices.

## Header checks and warnings

`cmake/x3d/tests.cmake` builds one isolation translation unit per listed header
when `X3D_CPP_PER_HEADER_CHECKS` is enabled. Ninja builds can precompile the
opening includes shared by generated nodes. CMake rechecks the exact prefix
on edits and compiles nonmatching headers without it. The `build-ci` task builds
`x3d_behavior_tests` and `x3d_compile_contracts` separately, then runs their
corresponding CTest labels. `cmake/x3d/test-suites.cmake` owns these lists.

`cmake/x3d/compiler-flags.cmake` defines the warning and instrumentation flags.
The `ci` preset and `scripts/validate-examples.sh` (for the CPU rasterizer) enable
`X3D_CPP_WERROR`; the `dev` preset leaves it disabled.

<a id="sanitizer-and-fuzz-gates-bld-2"></a>
## Sanitizer and fuzz gates

Use `mise run build-san` for the instrumented behavior suite. The `san` preset
uses Debug. Both `san` and `fuzz` add `float-cast-overflow` (a NaN or huge
floating-point value converted to an integer), which `undefined` leaves out.
`mise run fuzz` (`scripts/fuzz.sh [SECONDS] [HARNESS...]`) builds the
`fuzz` preset and runs each harness for SECONDS (default 60):

| Harness | Source | Input |
| --- | --- | --- |
| `x3d_parse_fuzz` | `runtime/parse/tests/parse_fuzz.cpp` | bytes through `parseDocument` in every encoding; what was read is saved in all four and must read back |
| `x3d_shader_fuzz` | `runtime/extract/tests/shader_fuzz.cpp` | GLSL of one shader stage or a program, through `ShaderTranslate.hpp` |
| `x3d_script_fuzz` | `runtime/script/tests/script_ops_fuzz.cpp` | statements from a fixed table of Browser and scene edits, assembled into a Script's functions and ticked on QuickJS |
| `x3d_lifecycle_fuzz` | `runtime/script/tests/lifecycle_fuzz.cpp` | choices that build a scene and its host: Scripts with top-level code and `shutdown()`, Inlines, an InlineGeometry and PROTO instances whose files come late or never, host edits between ticks, and nodes kept after the session. Leaks fail too |
| `x3d_live_edit_fuzz` | `runtime/extract/tests/live_edit_fuzz.cpp` | choices that edit a running scene. The deltas added up must equal the full extraction, a hidden and shown scene must look as before, and a new session on the same nodes must extract the same |
| `x3d_field_value_fuzz` | `tools/field_value_fuzz.cpp` | choices that write extreme values (NaN, infinities, huge, tiny, negative, out-of-range indices, odd lengths) to the fields of a node from the suite scenes, before and while it runs with physics and sound |
| `x3d_decode_fuzz` | `runtime/io/tests/decode_fuzz.cpp` | first byte selects DDS, NRRD, DICOM, .vol, WAV, or the glTF/GLB/BVH/splat importers |
| `x3d_draco_fuzz` | `runtime/import/tests/draco_fuzz.cpp` | a Draco payload in a glTF envelope |
| `x3d_media_fuzz` | `runtime/io/tests/media_fuzz.cpp` | fonts and MPEG-1 movies |
| `x3d_tiles_fuzz` | `runtime/import/tiles/tests/tiles_fuzz.cpp` | 3D Tiles manifests, subtrees and legacy containers |
| `x3d_tileset_fuzz` | `runtime/import/tiles/tests/tileset_fuzz.cpp` | a script byte string and files that a host serves to `Tileset::tick` in any order |
| `x3d_ktx2_fuzz` | `runtime/io/tests/ktx2_fuzz.cpp` | KTX2 textures; runs when named |
| `x3d_dis_fuzz` | `runtime/io/dis/tests/dis_fuzz.cpp` | DIS datagrams, decoded and heard by a scene with a DISEntityManager and a reader of every kind |
| `x3d_x3drc_fuzz` | `adapters/x3drc/tests/x3drc_fuzz.cpp` | newline-separated JSON-RPC messages from an admin, or from an editor where a line starts with `@`, one tick each. Code or connections that an editor brought in count as a crash |

Corpora persist under `build-fuzz/corpus/<harness>` and start from repository
fixtures; reproducers go to `build-fuzz/artifacts/<harness>/`. Replay one with
`./build-fuzz/x3d_<harness>_fuzz <file>`. CI's `cpp-fuzz` job runs 45 s per
harness on pushes and PRs and 10 minutes each nightly, keeping the corpora
between runs.

| Variable | Effect |
| --- | --- |
| `X3D_FUZZ_JOBS` | Harnesses that run at a time (default: one per CPU). Each one's output prints when it ends |
| `X3D_FUZZ_TRACE=1` | `x3d_live_edit_fuzz` and `x3d_field_value_fuzz` print the scene and each edit; for the replay of a reproducer |
| `X3D_FUZZ_MINIMIZE=1` | First cuts each corpus to a small set of inputs with the same edge coverage. CI does this in the nightly run and on dispatch |

A run replays its corpus before it tries new inputs, and the replay counts
against SECONDS. The harnesses that run whole scenes (`script`, `lifecycle`,
`live_edit`, `field_value`) start from a random sample of a large corpus, so the
replay takes about half the time.

The compiled node and runtime libraries receive `fuzzer-no-link` coverage and
ASan/UBSan instrumentation. Each harness supplies the libFuzzer driver.
Instrumenting only the harness would leave compiled code without coverage feedback.
A bounded run is a smoke check, not exhaustive input coverage.

<a id="thread-races"></a>
## Thread races

`mise run build-tsan` builds `x3d_thread_tests` with ThreadSanitizer and runs
the `threads` CTest label. A race fails the test that has it. The label holds
the suites whose code starts threads (X3DRC, DIS, text, textures, movies, the
HTTP resolver, the C ABI sessions) and `x3d_c_api_threads`
(`adapters/c_api/tests/c_api_threads.cpp`), which uses the library as
[the thread rules](c-api/calling-rules.md#threads) allow:

| Mode | Three threads |
| --- | --- |
| `sessions` | each run a session of their own over the same scenes |
| `results` | hand owned results from sessions to threads that read and free them |
| `roam` | pass sessions between them, one group of calls at a time |
| `busy` | call into a session that ticks. Each call works or returns `X3D_ERR_BUSY` |
| `tiles` | run the documents that a ticking tileset selected |
| `race` | break the rule for documents on purpose. `x3d_c_api_threads_race` passes when ThreadSanitizer reports it |

Ordinary builds run the same modes, except `race`, on the `Scripting` suite
scenes. The `tsan` preset runs them on every suite scene.

<a id="long-session-soak"></a>
## Long-session soak

`mise run soak` (`scripts/soak.sh [SECONDS]`) builds `x3d_scene_soak` and
`x3d_kiosk_soak` in `build-soak/` (Release, with physics). It runs the suite
scenes in the first, each for SECONDS (default 2) in every mode, and then
300,000 ticks of the second. It fails when the heap keeps growing, a scene
cannot run or a check of the kiosk does not hold. Linux with glibc only.

| Mode | One iteration |
| --- | --- |
| `tick` | A tick with a moving pointer, keys and sound output |
| `edit` | The whole scene goes into a running session, ticks and leaves again. The session must end with the nodes it started with |
| `reload` | A new session |
| `scripts` | A tick of each built-in scene whose Script creates, replaces or removes something |
| `teardown` | One session, whose nodes are read and written after it is gone. It measures no memory: `ctest` runs it over all suite scenes as `x3d_scene_soak_teardown`, also under the sanitizers |

The verdict compares the lowest heap samples of two later stretches of the run,
because tables that are swept once they double grow for a while without leaking.
A scene that seems to grow runs four times as long before it counts as a leak.
Run one scene with
`build-soak/x3d_scene_soak edit --seconds 10 tests/scenes/Networking/inline-geometry.x3d`.

`x3d_kiosk_soak [--ticks N] [--leak BYTES]` is one session of a C API host at
30 Hz. Every 600 ticks it goes through the same visit:

| Part | In one visit |
| --- | --- |
| `autoRefresh` | An Inline, a texture and an AudioClip reload, with late answers and an outage in which every fetch fails |
| Inline swaps | One Inline goes through an animation, a physics scene, a Script with PROTO instances, and particles with an audio graph |
| X3DRC | One client inserts, changes, removes and puts back nodes and watches a field; a second one connects and leaves |
| Physics, sound | Jolt drops four bodies; the host pulls the sound of every tick |
| Input | A click that a Script counts, picks, and nodes that the host inserts and removes |

After each visit:

- the items left by the render deltas must equal a fresh snapshot;
- item ids stay small and are never added twice;
- handles of nodes that stayed are unchanged, and those of removed nodes report `X3D_ERR_DETACHED`;
- no file descriptor or thread is left over.

Over the run neither the heap nor the resident set may keep growing, apart from the node handles and
load warnings that a session keeps until it is destroyed. The first 60 visits, in which the tables of
a session fill, do not count, and a run of fewer than 120 visits does not judge the memory at all.
`ctest` runs 6,000 ticks as `x3d_kiosk_soak_smoke`, for the other checks.

## Floating-point determinism

x86-64, arm64 and MSVC builds give the same numbers
([ADR-0128](../explanation/decisions/0128-portable-floating-point.md)):

- GCC and Clang build every C and C++ target with `-ffp-contract=off`, so no
  multiply and add fuse into an FMA. MSVC does not contract under its default
  `/fp:precise`.
- The runtime computes in `float` and `double`, never `long double`, which is
  80-bit only on x86-64 Linux.

MSVC also builds with `/utf-8`, since sources hold UTF-8 literals, and its
executables reserve an 8 MB stack (`/STACK`), as Linux and macOS give, for
inputs at the nesting caps.

## File names on Windows

The runtime and the C ABI take and return file names as UTF-8 on every
platform (`runtime/FilePath.hpp`), whatever the system code page of the host
process. Bytes that are not UTF-8 are read in that code page. The exception is
the grid file of the optional tinygeoid backend, always read in the code page.

`x3d_utf8_executable(<target>)` gives an MSVC program
`cmake/x3d/utf8.manifest`: UTF-8 `argv` on Windows 10 1903 and later, and paths
over 260 characters where the system allows them. `x3d`, `x3d_scene_run`,
`x3d_cpu_raster` and `x3d_x3d2svg` have it. A C++ host whose `argv` is in the
system code page can use the same function, or convert the arguments itself.

## Hardening

`X3D_CPP_HARDEN` (default ON, not MSVC) defines `_GLIBCXX_ASSERTIONS` and
`_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST` for project targets in every
configuration, so an out-of-range `operator[]` on a standard container aborts
instead of reading or writing past it. In Release, RelWithDebInfo and MinSizeRel
it also adds `-D_FORTIFY_SOURCE=3` (Linux) and `-fstack-protector-strong`
(skipped for Emscripten and WASI). The `san` and `fuzz` presets keep the container
checks and leave FORTIFY to ASan. Measured on GCC 13 Release: all ctests pass and
ticks cost about 2 to 3%, within run-to-run noise. Turn it off with
`-DX3D_CPP_HARDEN=OFF`.

## Optional dependency manifest

`vcpkg.json` supplies the optional curl port. You can also use system libcurl.
To configure through vcpkg:

```sh
cmake -S . -B build-curl -G Ninja -DX3D_CPP_BUILD_CURL=ON \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
```
