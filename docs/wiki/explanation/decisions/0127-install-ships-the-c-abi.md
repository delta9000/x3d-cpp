---
title: "ADR-0127: The install ships the C ABI and the tools; the C++ SDK is used from source"
summary: Installing gives the C library, its header and the tools; C++ hosts build the source tree, and only development builds are published.
tags: [adr, c-api, sdk, build, packaging]
updated: 2026-12-29
related:
  - 0089-c-api-abi.md
  - 0122-api-roles.md
  - ../../reference/c-api/index.md
  - ../../reference/subsystems/sdk-facade.md
---

# ADR-0127: The install ships the C ABI and the tools; the C++ SDK is used from source

## Status

Accepted

## Context

[ADR-0122](0122-api-roles.md) made the C ABI the boundary for hosts outside
the source tree and the C++ SDK the interface for code built with it. The
install rules predate that decision.

| Installed until then | Size |
|---|---|
| C++ headers under `include/x3d_cpp` | 601 files, found through 15 include directories by bare names such as `Mat4.hpp` and `Ray.hpp` |
| C++ shared libraries | Four, exporting 27,616 symbols with no ABI promise |
| `libx3d_c` (Linux and macOS default) | Depends on those four libraries |

The C++ surface exposes runtime types, so it cannot be a binary boundary, and
an installed copy implies one. Every known host either uses the C ABI or
builds x3d-cpp from source inside its own build, as the CAVE host does. No
host consumes the installed C++ package.

Keeping the package behind an option was considered. It would keep the
install rules, the export set, the relocation check and the package version
contract alive for no user.

## Decision

1. `cmake --install` provides the C library, `x3d/x3d_c.h`, the CMake target
   `x3d_cpp::c_api`, a pkg-config file (`x3d_c.pc`), a Clang module map
   (`CX3D`, which Swift imports), the command-line tools with the data files they read
   (browser viewer, X3DRC console, Java Script host) and the licence files.
2. The installed C library is self-contained on every platform: the runtime
   is linked into it and it exports the C entry points alone.
3. No C++ header, C++ library or C++ CMake target is installed.
4. A C++ host adds the source tree to its build (`add_subdirectory` or
   `FetchContent`) and links `x3d_cpp::sdk`. The C++ SDK carries no source or
   binary compatibility promise between commits.
5. `X3D_CPP_SHARED_NODES` remains a build-tree option for link times and is
   not part of an install. It defaults to ON only in a top-level build outside
   Windows; `cmake --install` of a build with it ON stops with an error.
6. The `install` preset turns on every host-facing feature that needs no
   download: scripting, X3DRC, external Script hosts and the extensions. Each
   does nothing until a host asks for it. Jolt physics is fetched at configure
   time and stays an option.
7. The SDK is distributed as source. The project publishes no prebuilt SDK
   archive and no package to a registry, so there is no publishing credential
   to protect. The [download page](https://delta9000.github.io/x3d-cpp/download/)
   has nightly development builds of three things: the desktop browser, the
   command-line tools, and Python wheels. The Pages workflow puts them there
   from CI's artifacts, with their checksums. The tools and wheels are there
   because an AI agent or a script that needs `x3d` for one task cannot spend
   ten minutes compiling it. The wheel of `x3d_c` contains the C library.

| Piece | Where |
|---|---|
| Install rules | `cmake/x3d/install.cmake` (guard, licences), `adapters/c_api/CMakeLists.txt` (library, header, module map, CMake package, `x3d_c.pc`), `cmake/x3d/cli.cmake` (tool, web viewer), `cmake/x3d/x3drc.cmake` (`x3drc-serve`, console, Java host), `cmake/x3d/ext.cmake` (fallback PROTOs) |
| Install build | The `install` preset: Release, `X3D_CPP_SHARED_NODES=OFF`, `X3D_CPP_BUILD_C_API=ON`, `X3D_CPP_BUILD_X3DRC=ON`, `X3D_CPP_BUILD_EXT=ON`, tests off |
| Install check | `scripts/verify_install_embed.sh` (`mise run build-install`, CI `variants` job): exact include tree and library directory, exported symbols and `NEEDED` entries on Linux, a C99 host built and run in place and from a moved prefix with CMake, pkg-config and the module map, reported features against the build options, X3DRC, Java Scripts and `x3d view` from the moved prefix, and [hosts in other languages](../../reference/gates.md#installed-library-hosts) |
| Development builds | `scripts/package_tools.py`, CI `tools` job, `scripts/downloads.py` ([gates](../../reference/gates.md#tool-packages)) |
| C++ host example | `examples/embed_minimal/`, added with `add_subdirectory`; its programs also run in-tree as ctests |

## Consequences

**Positive:**

- The installed artefact is the supported boundary and nothing else.
- A wheel, a crate or a CAVE deployment ships one library.
- Make, Meson, Zig, cgo and Swift builds find the library without CMake.
- Runtime headers can be renamed or moved without an installed consumer.
- The install-tree C++ checks and the package version contract are deleted.
- A project that adds x3d-cpp as a subdirectory links it statically by
  default, so its own install needs no x3d library.

**Trade-offs / costs:**

- Every SDK user outside Python compiles the library, about ten minutes on four cores.
- A C++ host cannot use a prebuilt x3d-cpp and compiles the runtime.
- Tools installed beside the library link the runtime statically, so the
  install grows by the runtime's size for each tool unless the tools share
  one private library.
- The installed-consumer smoke test is rewritten for a C99 program.

## Related

- [ADR-0122: The C++ runtime is canonical and the C ABI is the host boundary](0122-api-roles.md)
- [SDK facade](../../reference/subsystems/sdk-facade.md)
- [ADR-0089: Version the C ABI independently of the C++ SDK](0089-c-api-abi.md)
- [C API](../../reference/c-api/index.md)
