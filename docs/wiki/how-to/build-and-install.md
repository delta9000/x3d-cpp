---
title: Build, embed and install x3d-cpp
summary: Add x3d-cpp to a C++ project's build, or install the C library and the tools to a prefix.
tags: [how-to, build, cmake, embedding]
updated: 2026-12-21
related:
  - ../reference/build-and-tasks.md
  - ../reference/api-stability.md
  - ../explanation/decisions/0127-install-ships-the-c-abi.md
  - view-a-scene-live.md
---

# Build, embed and install x3d-cpp

You need a C++20 compiler, a C compiler, CMake 3.21 or later, Ninja and `git`
([prerequisites](../reference/build-and-tasks.md#prerequisites)).

| You are writing | Use |
|---|---|
| A C++ host | The source tree, added to your build ([below](#embed-it-in-a-c-project)) |
| A host in C or another language | The installed C library ([below](#install-the-c-library-and-the-tools)) |
| Nothing; you want the `x3d` tool | The install |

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

- Inside another project the runtime links statically and x3d-cpp's tests are
  off. Set x3d-cpp options such as `X3D_CPP_BUILD_PHYSICS` before
  `add_subdirectory`.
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
```

| Installed | Path under the prefix |
|---|---|
| The C library, with the runtime linked in | `lib/libx3d_c.so` (`.dylib`, `x3d_c.dll`) |
| Its header | `include/x3d/x3d_c.h` |
| The CMake package, target `x3d_cpp::c_api` | `lib/cmake/x3d_cpp/` |
| The `x3d` tool | `bin/x3d` |
| The [X3DRC server tool](../reference/x3drc-serve.md) and its browser console page (not on Windows) | `bin/x3drc-serve`, `share/x3d_cpp/x3drc-console.html` |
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
| X3DRC listener and external Script hosts (not on Windows) | `X3D_CPP_BUILD_X3DRC` | [`x3d_session_x3drc_listen`](../reference/c-api/sessions.md#x3drc), [`script_host`](../reference/c-api/services.md#scripts) |
| Extension nodes | `X3D_CPP_BUILD_EXT` | [`x3d_load_options.extensions`](../reference/c-api/render-feed.md#external-geometry); off unless a load asks |

- Rigid-body physics is left out. Add it with
  `cmake --preset install -DX3D_CPP_BUILD_PHYSICS=ON`, which downloads Jolt.
- `x3d view` needs the browser viewer. Run `mise run web` (needs emsdk) before
  `cmake --install`, or run both again later: the install picks up
  `build-web/site/` when it is there and says so when it is not
  ([View a scene while you edit it](view-a-scene-live.md)).
- [Use x3d-cpp from C](use-x3d-cpp-from-c.md) links a C program against the
  prefix.
- Check the tool with `"$x3d_prefix/bin/x3d" --help`.

## Turn on optional backends

Choose the CMake options for the backends you need from the
[option table](../reference/build-and-tasks.md#cmake-options). Configure each backend
combination in its own build directory.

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
before and after moving it, and runs the installed X3DRC, Java Script and
viewer pieces.

## Next steps

- [Load, run and extract your first scene](../tutorials/first-scene.md)
- [Integrate a native host](integrate-a-native-host.md)
