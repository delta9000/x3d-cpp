---
title: Load, run and extract your first scene
summary: Build a small host that loads an animated scene, ticks it and reads the render feed.
tags: [tutorial, embedding, extraction, getting-started]
updated: 2026-12-25
related:
  - ../how-to/build-and-install.md
  - ../how-to/integrate-a-native-host.md
  - ../reference/native-host-contract.md
  - first-scene-c.md
---

# Load, run and extract your first scene

Write a small host that loads a spinning box, advances the scene clock, and
prints how the box turns. You'll take a `fullSnapshot()`, advance time with
`tick(now)`, and read each frame's changes with `delta()`.

You need a C++20 compiler, a C compiler, CMake 3.21 or later, Ninja, `git`, and an
x3d-cpp checkout. To write the host in C or another language, follow
[Run your first scene from C](first-scene-c.md) instead.

## 1. Note the checkout

Your project builds x3d-cpp from the checkout. Run this in the x3d-cpp checkout
and keep using the same shell:

```sh
x3d_src="$PWD"
```

## 2. Create the project

Make a directory outside the checkout:

```sh
mkdir ~/first-scene
cd ~/first-scene
```

Save this as `CMakeLists.txt` in it:

```cmake
cmake_minimum_required(VERSION 3.21)
project(first_scene LANGUAGES CXX)

set(X3D_CPP_SOURCE_DIR "" CACHE PATH "x3d-cpp checkout")
add_subdirectory("${X3D_CPP_SOURCE_DIR}" x3d_cpp EXCLUDE_FROM_ALL)

add_executable(first_scene main.cpp)
target_link_libraries(first_scene PRIVATE x3d_cpp::sdk)
```

## 3. Write the scene

Save this as `spin.x3d` in the same directory. A `TimeSensor` drives an
`OrientationInterpolator`, which turns the box once every four seconds.

```xml
<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <Transform DEF="Spin">
      <Shape>
        <Appearance><Material diffuseColor="0.8 0.2 0.2"/></Appearance>
        <Box size="2 1 1"/>
      </Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="4" loop="true"/>
    <OrientationInterpolator DEF="Turn" key="0 0.5 1"
        keyValue="0 1 0 0  0 1 0 3.14159  0 1 0 6.28318"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Turn" toField="set_fraction"/>
    <ROUTE fromNode="Turn" fromField="value_changed" toNode="Spin" toField="rotation"/>
  </Scene>
</X3D>
```

## 4. Load the scene

Create `main.cpp`:

```cpp
#include "x3d/sdk.hpp"

#include <iomanip>
#include <iostream>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  sdk::X3DDocument doc = sdk::parseFile("spin.x3d");
  std::cout << "loaded: version " << doc.version << ", "
            << doc.rangeWarnings.size() << " range warnings\n";
}
```

Build and run from the directory containing `main.cpp` and `spin.x3d`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DX3D_CPP_SOURCE_DIR="$x3d_src"
cmake --build build
./build/first_scene
```

The first build compiles the x3d-cpp runtime and takes about six minutes on four
cores. Later builds compile only `main.cpp`.

```text
loaded: version 4.0, 0 range warnings
```

`parseFile` detected the XML encoding. A range warning would report a field
value outside the limits X3D sets for it, such as a colour above 1.

`parseFile` throws an exception when it cannot read or parse the file. If the
program ends with `cannot open file: spin.x3d`, run it from the directory that
holds the scene.

## 5. Create a session and take the first snapshot

A document is the parsed scene. A session runs it. Add this before the closing
brace of `main`:

```cpp
  auto session = sdk::RuntimeSession::create(std::move(doc));

  sdk::RenderDelta first = session->fullSnapshot();
  for (sdk::RenderItemId id : first.added) {
    const sdk::RenderItem &item = session->extractor().item(id);
    std::cout << "item " << id << ": " << item.mesh->positions.size()
              << " vertices, " << item.mesh->indices.size() << " indices\n";
  }
```

Build and run again:

```sh
cmake --build build
./build/first_scene
```

```text
loaded: version 4.0, 0 range warnings
item 0: 36 vertices, 36 indices
```

The session owns the document, the execution context and the extractor.
`fullSnapshot()` lists every render item in `added`. The scene has one `Shape`,
so there is one item: the box, as 12 triangles of 3 vertices. A renderer would upload
`item.mesh`, `item.material` and `item.worldTransform` here.

## 6. Tick the scene and read the deltas

Add the frame loop after the snapshot loop, still before the closing brace of
`main`:

```cpp
  std::cout << std::fixed << std::setprecision(2);
  for (int frame = 0; frame <= 4; ++frame) {
    const double now = frame * 0.5;
    session->tick(now);
    sdk::RenderDelta d = session->delta();
    std::cout << "t=" << now << "  added=" << d.added.size()
            << "  updatedTransform=" << d.updatedTransform.size();
    for (sdk::RenderItemId id : d.updatedTransform) {
      const sdk::Mat4 &world = session->extractor().item(id).worldTransform;
      const auto x = world.transformDirection(x3d::core::SFVec3f{1, 0, 0});
      std::cout << "  local +X -> (" << x.x << ", " << x.y << ", " << x.z << ")";
    }
    std::cout << "\n";
  }
```

Build and run:

```sh
cmake --build build
./build/first_scene
```

```text
loaded: version 4.0, 0 range warnings
item 0: 36 vertices, 36 indices
t=0.00  added=0  updatedTransform=1  local +X -> (1.00, 0.00, 0.00)
t=0.50  added=0  updatedTransform=1  local +X -> (0.71, 0.00, -0.71)
t=1.00  added=0  updatedTransform=1  local +X -> (0.00, 0.00, -1.00)
t=1.50  added=0  updatedTransform=1  local +X -> (-0.71, 0.00, -0.71)
t=2.00  added=0  updatedTransform=1  local +X -> (-1.00, 0.00, -0.00)
```

Your program sets the time: each `tick(now)` moves the scene clock to `now`, in
seconds. The ROUTEs carry the TimeSensor's fraction through the
interpolator into the Transform. Each `delta()` reports a transform update
for the box. After two seconds the box has made half a turn, so its local +X
axis points along world -X.

The first tick reports the box too, although it has not turned yet: it replaces
the Transform's default rotation with the interpolator's first key.

## What you built

You have a host that:

- loads a scene with `parseFile`
- owns it through a `RuntimeSession`
- reads the box's mesh from `fullSnapshot()`
- advances time with `tick(now)` and applies only the changes from `delta()`

A real host replaces the `std::cout` lines with renderer calls and the fixed
loop with its frame loop.

## Next steps

- [Integrate a native host](../how-to/integrate-a-native-host.md) covers input,
  cameras and the checks to make before accepting a scene.
- [Build, embed and install x3d-cpp](../how-to/build-and-install.md) covers build
  options and optional backends.
- [Native host contract](../reference/native-host-contract.md) has the exact
  rules for deltas, lifetimes and resources.
- [Tour the x3d command line](cli-tour.md) covers running scenes without a host.
