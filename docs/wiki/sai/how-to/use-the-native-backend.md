---
title: Build and link the native SAI backend
summary: Install the SAI SDK, the runtime and the native provider into one prefix and link x3d_cpp::sai_provider.
tags: [sai, how-to, native, cmake]
updated: 2026-11-14
related:
  - ../reference/native-provider.md
  - consume-the-sdk.md
---

# Build and link the native SAI backend

The native backend runs the portable contract over a real x3d-cpp
`RuntimeSession`. (For the reference backend see
[Consume the SDK from CMake](consume-the-sdk.md).) It is three packages: the SAI SDK, the runtime and the
adapter. Build all three from the **same x3d-cpp revision** with the same
compiler; the contract has no stable ABI.

## Install into one prefix

From the x3d-cpp root:

```sh
sai_source="$PWD/sai"
sai_prefix="$PWD/install-sai"

# 1. SAI SDK
cmake -S "$sai_source" -B build/sai-package -G Ninja \
  -DBUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX="$sai_prefix"
cmake --build build/sai-package --parallel 2
cmake --install build/sai-package

# 2. Runtime
cmake -S . -B build/native-package -G Ninja \
  -DX3D_CPP_BUILD_TESTS=OFF -DX3D_CPP_ENABLE_DEV_TOOLING=OFF \
  -DCMAKE_INSTALL_PREFIX="$sai_prefix"
cmake --build build/native-package --parallel 2
cmake --install build/native-package

# 3. Adapter
cmake -S adapters/sai_provider -B build/sai-adapter -G Ninja \
  -DCMAKE_PREFIX_PATH="$sai_prefix" -DCMAKE_INSTALL_PREFIX="$sai_prefix"
cmake --build build/sai-adapter --parallel 2
cmake --install build/sai-adapter
```

## Link your host

```cmake
find_package(x3d_cpp_sai CONFIG REQUIRED)
target_link_libraries(my_host PRIVATE x3d_cpp::sai_provider)
```

Configure with `-DCMAKE_PREFIX_PATH="$sai_prefix"`. The target supplies its own
dependencies.

## Create the service

```cpp
#include <x3d/sai_provider.hpp>

namespace sai = x3d::sai::experimental;

auto service = sai::native::make_service();
if (!service) { /* inspect service.error() */ }
```

From here on, use `provider::service` exactly as you would on the reference
backend.

## Build from source instead

To skip installation, add the three source trees in this order:

```cmake
add_subdirectory(path/to/x3d-cpp/sai x3d-sai EXCLUDE_FROM_ALL)
add_subdirectory(path/to/x3d-cpp x3d-cpp EXCLUDE_FROM_ALL)
add_subdirectory(path/to/x3d-cpp/adapters/sai_provider adapter EXCLUDE_FROM_ALL)
target_link_libraries(my_host PRIVATE x3d_cpp::sai_provider x3d_cpp::x3d_cpp)
```

`examples/sai_host/CMakeLists.txt` does this when you pass
`X3D_CPP_SOURCE_DIR` and `X3D_SAI_SOURCE_DIR`.

## Check what you can do

Query `service.supported()` and each field's `supported` flag before issuing
operations. The constructible slice and its limits are in
[Native provider](../reference/native-provider.md).

## Run the CAVEOS X3D SAI plugin

The CAVEOS plugin authors 24 animated columns and uses the native presentation
feed to render them. Its headless test edits live fields, reloads the plugin,
checks the restored values, takes a screenshot, and quits.

Use CAVEOS revision `bb7e51469584dee2f007b829ad0631f445493111` from
`docs-consolidate`. The same test also runs on `x3d-next` at `32306d7`,
whose BinaryGeometry preprocessor uses the installed `stripUtf8Bom` helper.
You need access to the CAVEOS repository, its staged build dependencies,
FreeType, fontconfig, Python 3, and a Vulkan driver. The headless test can use
Mesa's software Vulkan driver and runs without a CAVE installation.
Stage the dependencies using the
[CAVEOS build instructions](https://code.vt.edu/arc-viz/caveos/-/blob/bb7e51469584dee2f007b829ad0631f445493111/docs/getting-started/build.md).
If the NVIDIA modeset module is loaded, CAVEOS requires matching NVKMS headers
at build time, including for a headless run.

Follow [Install into one prefix](#install-into-one-prefix) above, using the same
compiler for the SDK and CAVEOS. Use a fresh SDK prefix and CMake build
directories. Add `-DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib` to all
three configure commands. Add the following options to the runtime configure
command for the CAVEOS plugin:

```text
-DCMAKE_POSITION_INDEPENDENT_CODE=ON
-DX3D_CPP_SHARED_NODES=OFF
-DX3D_CPP_BUILD_EXT=ON
-DX3D_CPP_BUILD_EXAMPLES=OFF
```

Set `caveos_source` to the absolute path of your CAVEOS checkout. From the
x3d-cpp root, configure and build in a new directory so CMake picks up all three
packages from `sai_prefix`. An existing CAVEOS build can cache the old
two-repository package paths. If your wlroots installation has
`lib/pkgconfig/wlroots-0.18.pc`, add that `lib/pkgconfig` directory to
`PKG_CONFIG_PATH` before configuring CAVEOS.

```sh
caveos_build="$PWD/build/caveos-sai"
cmake -S "$caveos_source/caveos" -B "$caveos_build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$sai_prefix"
cmake --build "$caveos_build" --target caveos x3d_sai --parallel 2
(cd "$caveos_source/caveos" &&
  tests/x3d_sai.sh "$caveos_build/caveos" "$caveos_build/apps/x3d_sai.so")
```

To select software Vulkan, set `VK_DRIVER_FILES` to your installed Mesa
Lavapipe ICD JSON before running the test. The test prints
`x3d SAI test passed` after it verifies that `Column0.scale` stays `1 3 1`
and `Column0.translation` stays `0 2 -3` across a real module reload.

The plugin owns the console syntax, the replay of saved values, and rendering.
It re-resolves DEF and field names in the new service when it restores a pose.
Close the old service on its owner thread before unloading the module. Release
any retained SDK objects before unloading the module that owns their code.
The reference provider exercises the same portable save/restore operations in
`sai_provider_parity`. Presentation, Vulkan rendering, and module reload
are exercised by the native CAVEOS test.

## Next steps

- [Run the host loop](run-the-host-loop.md)
- [Adopt a loaded session](adopt-a-session.md)
- [Present frames from the native feed](present-frames.md)
