---
title: Build, embed and install x3d-cpp
summary: Add x3d-cpp to a C++ project's build, or install the C library and the tools to a prefix.
tags: [how-to, build, cmake, embedding, troubleshooting]
updated: 2026-12-29
related:
  - ../reference/build-and-tasks.md
  - ../reference/api-stability.md
  - ../explanation/decisions/0127-install-ships-the-c-abi.md
  - view-a-scene-live.md
---

# Build, embed and install x3d-cpp

You need a C++20 compiler (GCC 11, Clang 14, or later), a C compiler, CMake 3.21
or later, Ninja and `git`
([prerequisites](../reference/build-and-tasks.md#prerequisites)). On Debian and
Ubuntu:

```sh
sudo apt-get install g++ cmake ninja-build git
```

| You are writing | Use |
|---|---|
| A C++ host | The source tree, added to your build ([below](#embed-it-in-a-c-project)) |
| A host in C or another language | The installed C library ([below](#install-the-c-library-and-the-tools)) |
| Nothing; you want the `x3d` tool | A [prebuilt package](get-the-tools.md), or the install |

The install holds no C++ headers or C++ libraries
([ADR-0127](../explanation/decisions/0127-install-ships-the-c-abi.md)).

## Embed it in a C++ project

Add the checkout to your application's `CMakeLists.txt`, after defining the
`my_app` target:

```cmake
add_subdirectory(path/to/x3d-cpp x3d_cpp EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE x3d_cpp::sdk)
```

`FetchContent_Declare(x3d_cpp GIT_REPOSITORY ... GIT_TAG <commit>)` with
`FetchContent_MakeAvailable(x3d_cpp)` works the same way. Configure and build
your project as usual:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

In your C++ source, include the SDK header:

```cpp
#include "x3d/sdk.hpp"
namespace sdk = x3d::sdk;
```

- Pass `CMAKE_BUILD_TYPE`. Without one, CMake builds your project and the
  runtime unoptimized.
- Inside another project the runtime links statically and x3d-cpp's tests are
  off. Your build compiles only the x3d-cpp targets you link, and your
  project's `cmake --install` installs nothing from x3d-cpp.
- Set x3d-cpp options before `add_subdirectory` or `FetchContent_MakeAvailable`,
  for example `set(X3D_CPP_BUILD_PHYSICS ON)`.
- The C++ SDK carries no compatibility promise between commits; pin a commit.

## Choose a target

| You are writing | Link | Include |
|---|---|---|
| A host that loads, runs and extracts scenes | `x3d_cpp::sdk` | `x3d/sdk.hpp` |
| A tool that only builds and writes scenes | `x3d_cpp::authoring` | `x3d/authoring.hpp` |
| A host that also needs the opt-in extensions | `x3d_cpp::sdk` and `x3d_cpp::ext` | `x3d/ext.hpp` (build with `-DX3D_CPP_BUILD_EXT=ON`) |
| A host that simulates §37 rigid bodies with Jolt | `x3d_cpp::physics_jolt` | `x3d/physics.hpp` (build with `-DX3D_CPP_BUILD_PHYSICS=ON`) |

Target compatibility is described in [API stability](../reference/api-stability.md).

## Install the C library and the tools

Run these commands from the x3d-cpp checkout and keep using the same shell:

```sh
cmake --preset install
cmake --build --preset install
x3d_prefix="$PWD/install"
cmake --install build-install --prefix "$x3d_prefix"
"$x3d_prefix/bin/x3d" --help
```

The build takes about ten minutes on four cores. A compile uses up to about 1 GB
of memory; on a machine with less than that per core, add `--parallel 2` to the
build command.

`cmake --preset install` ends with a summary of what the build will hold.
Without `--prefix`, `cmake --install` writes to `/usr/local`, which usually
needs `sudo`. The prefix can be moved after installing.

| Installed | Path under the prefix |
|---|---|
| The C library, with the runtime linked in | `lib/libx3d_c.so` (`.dylib`, `x3d_c.dll`) |
| Its header | `include/x3d/x3d_c.h` |
| The CMake package, target `x3d_cpp::c_api` | `lib/cmake/x3d_cpp/` |
| The [pkg-config](use-x3d-cpp-from-c.md#build-without-cmake) file | `lib/pkgconfig/x3d_c.pc` |
| The Clang module map, module [`CX3D`](use-x3d-cpp-from-c.md#import-it-in-swift) for Swift | `include/CX3D/` |
| The `x3d` tool | `bin/x3d` |
| The [X3DRC server tool](../reference/x3drc-serve.md) and its browser console page | `bin/x3drc-serve`, `share/x3d_cpp/x3drc-console.html` |
| The Java Script host, when configure finds a JDK 17 or newer | `share/x3d_cpp/x3drc-script-host.jar` |
| The browser viewer for `x3d view`, when it is staged | `share/x3d_cpp/web/` |
| Fallback PROTOs for the CAVE extension nodes | `share/x3d_cpp/ext/cave-fallbacks.x3d` |
| Licence texts | `share/licenses/x3d_cpp/` |

- The `install` preset is a Release build with `X3D_CPP_SHARED_NODES=OFF`
  and no tests. `cmake --install` stops on a build with shared runtime libraries.
- `x3d_get_build_info` reports what the library holds. The preset turns on:

| In the library | Option | Used through |
|---|---|---|
| QuickJS Script engine | `X3D_CPP_BUILD_QUICKJS` (default) | `x3d_session_options.scripts` |
| X3DRC listener and external Script hosts | `X3D_CPP_BUILD_X3DRC` | [`x3d_session_x3drc_listen`](../reference/c-api/sessions.md#x3drc), [`script_host`](../reference/c-api/services.md#scripts) |
| Extension nodes | `X3D_CPP_BUILD_EXT` | [`x3d_load_options.extensions`](../reference/c-api/render-feed.md#external-geometry); off unless a load asks |

- Rigid-body physics is left out. Add it with
  `cmake --preset install -DX3D_CPP_BUILD_PHYSICS=ON`, which downloads Jolt at
  configure time. For a machine without network access, see
  [local copies](../reference/build-and-tasks.md#build-without-network-access).
- `x3d view` needs the browser viewer. Run `mise run web` (needs emsdk and Rust) before
  `cmake --install`, or run both again later: the install picks up
  `build-web/site/` when it is there and says so when it is not
  ([View a scene while you edit it](view-a-scene-live.md)).
- [Use x3d-cpp from C](use-x3d-cpp-from-c.md) links a C program against the
  prefix.

## Turn on optional backends

Choose the CMake options for the backends you need from the
[option table](../reference/build-and-tasks.md#cmake-options). Some need a
[system package or a download](../reference/build-and-tasks.md#optional-dependencies).
Configure each backend combination in its own build directory (`-B <directory>`).

See [Supply resources through the seams](supply-resources.md) for wiring
backends into a host.

### Build with the full preset

The [full preset](../reference/build-and-tasks.md#build-presets) adds every
optional runtime backend that needs no system package except libcurl, and the
3D Tiles sample fixtures. Install the libcurl development package
(`libcurl4-openssl-dev` on Debian and Ubuntu). CMake downloads the remaining
dependencies (KTX2, DIS, Draco, Jolt and the Cesium samples) at
configure time.

```sh
cmake --preset full
cmake --build --preset full
ctest --preset full
```

## When it does not build

| Message | Do this |
|---|---|
| `CMake was unable to find a build program corresponding to "Ninja"` | Install Ninja (`ninja-build` on Debian, Ubuntu and Fedora), or add `-G "Unix Makefiles"` after the preset name |
| `X3D_CPP_BUILD_…=ON needs …` | Install the package the message names, or turn the option off |
| `Failed to clone repository`, or a download error under `_deps` | The option fetches sources at configure time. Restore network access and configure again, or [pass a local copy](../reference/build-and-tasks.md#optional-dependencies) |
| `Killed signal terminated program cc1plus` | The machine ran out of memory. Build fewer files at a time: `cmake --build --preset install --parallel 2` |
| `is configured but not built` from `cmake --install` | Run `cmake --build` on that directory first |
| `cmake --install needs a build configured with -DX3D_CPP_SHARED_NODES=OFF` | Install from the `install` preset's `build-install/`. The `dev` and `full` builds link the runtime as shared libraries |
| `Package x3d_c was not found in the pkg-config search path` | Set `PKG_CONFIG_PATH` to `<prefix>/lib/pkgconfig`. Some systems use `lib64` or `lib/<architecture>` in place of `lib` |
| `Could not find a package configuration file provided by "x3d_cpp"` in your own project | Pass `-DCMAKE_PREFIX_PATH=<prefix>`, as an absolute path |

## Try the example host

`examples/embed_minimal/` is a complete C++ host that adds this checkout with
`add_subdirectory`. Run these commands from the checkout:

```sh
cmake -S examples/embed_minimal -B build-embed -G Ninja
cmake --build build-embed
cd build-embed && ./x3d_embed_authoring && ./x3d_embed_minimal
```

The authoring example writes `hello.x3d`. The SDK example loads it and reports
one render item. `mise run build-install` checks an install: it builds the
`install` preset, installs it, builds and runs a C99 host against the prefix
before and after moving it, with CMake and with pkg-config, runs the installed X3DRC, Java Script and
viewer pieces, and runs [hosts in other languages](../reference/gates.md#installed-library-hosts).

## Next steps

- [Load, run and extract your first scene](../tutorials/first-scene.md)
- [Integrate a native host](integrate-a-native-host.md)
