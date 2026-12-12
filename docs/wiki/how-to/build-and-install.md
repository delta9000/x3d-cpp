---
title: Build and install the SDK
summary: Build x3d-cpp from a checkout, install it to a prefix and link it from another CMake project.
tags: [how-to, build, cmake, embedding]
updated: 2026-12-12
related:
  - ../reference/build-and-tasks.md
  - ../reference/api-stability.md
---

# Build and install the SDK

You need a C++20 compiler, a C compiler, CMake 3.21 or later, Ninja and `git`
([prerequisites](../reference/build-and-tasks.md#prerequisites)).

## Build and install

Run these commands from the x3d-cpp checkout and keep using the same shell:

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DX3D_CPP_BUILD_TESTS=OFF
cmake --build build --parallel 2
x3d_prefix="$PWD/install"
cmake --install build --prefix "$x3d_prefix"
```

- Use `RelWithDebInfo` when you need debug information.
- The node and runtime libraries are static by default on Windows. On other
  platforms, add `-DX3D_CPP_SHARED_NODES=OFF` to build static libraries.
- The install puts the `x3d` tool in `$x3d_prefix/bin`; check it with
  `"$x3d_prefix/bin/x3d" --help`.

## Link it from your project

In your application's `CMakeLists.txt`, after defining the `my_app` target:

```cmake
find_package(x3d_cpp CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE x3d_cpp::sdk)
```

From your application's source directory, configure and build with the SDK
install prefix:

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$x3d_prefix"
cmake --build build
```

In your C++ source, include the SDK header:

```cpp
#include "x3d/sdk.hpp"
namespace sdk = x3d::sdk;
```

## Choose a target

| You are writing | Link | Include |
|---|---|---|
| A host that loads, runs and extracts scenes | `x3d_cpp::sdk` | `x3d/sdk.hpp` |
| A tool that only builds and writes scenes | `x3d_cpp::authoring` | `x3d/authoring.hpp` |
| A host that also needs the opt-in extensions | `x3d_cpp::sdk` and `x3d_cpp::ext` | `x3d/ext.hpp` (build with `-DX3D_CPP_BUILD_EXT=ON`) |
| A host that simulates §37 rigid bodies with Jolt | `x3d_cpp::physics_jolt` | `x3d/physics.hpp` (build with `-DX3D_CPP_BUILD_PHYSICS=ON`) |

Target compatibility is described in [API stability](../reference/api-stability.md).

## Turn on optional backends

Choose the CMake options for the backends you need from the
[option table](../reference/build-and-tasks.md#cmake-options). Configure each backend
combination in its own build directory and install it to a separate prefix.

See [Supply resources through the seams](supply-resources.md) for wiring
backends into a host.

### Build with the full preset

The [full preset](../reference/build-and-tasks.md#build-presets) adds every
optional runtime backend that needs no system package except libcurl, and the
3D Tiles sample fixtures. Install the libcurl development package
(`libcurl4-openssl-dev` on Debian and Ubuntu). CMake downloads the remaining
dependencies (QuickJS, KTX2, DIS, Draco, Jolt and the Cesium samples) at
configure time.

```sh
cmake --preset full
cmake --build --preset full
ctest --preset full
```

## Check the install

`examples/embed_minimal/` is a complete downstream project that uses only the
installed package. Run these commands from the SDK checkout after installing:

```sh
cmake -S examples/embed_minimal -B build-embed -G Ninja \
  -DCMAKE_PREFIX_PATH="$x3d_prefix"
cmake --build build-embed
cd build-embed && ./x3d_embed_authoring && ./x3d_embed_minimal
```

The authoring example writes `hello.x3d`. The SDK example loads it and reports
one render item.

## Next steps

- [Load, run and extract your first scene](../tutorials/first-scene.md)
- [Integrate a native host](integrate-a-native-host.md)
