---
title: Run your first scene from C
summary: Write a C99 host that loads an animated scene through the installed C library, ticks it and reads the render feed.
tags: [tutorial, embedding, c-api, getting-started]
updated: 2026-12-25
related:
  - ../how-to/build-and-install.md
  - ../how-to/use-x3d-cpp-from-c.md
  - ../reference/c-api/index.md
  - first-scene.md
---

# Run your first scene from C

Write a small C99 host that loads a spinning box, advances the scene clock, and
prints how the box turns. You'll take a snapshot of what to draw, tick the
session, and read each frame's changes from a delta.

You need a C++20 compiler, a C compiler, CMake 3.21 or later, Ninja, `git`, and
an x3d-cpp checkout. The C++ compiler builds the library; your program is plain
C.

## 1. Install the library

Run these in the x3d-cpp checkout and keep using the same shell. If you already
ran the [install](../how-to/build-and-install.md#install-the-c-library-and-the-tools),
run only the last line:

```sh
cmake --preset install
cmake --build --preset install
cmake --install build-install --prefix "$PWD/install"
x3d_prefix="$PWD/install"
```

The build takes about ten minutes on four cores.

## 2. Create the project

Make a directory outside the checkout:

```sh
mkdir ~/first-scene-c
cd ~/first-scene-c
```

Save this as `CMakeLists.txt` in it:

```cmake
cmake_minimum_required(VERSION 3.21)
project(first_scene_c LANGUAGES C)

find_package(x3d_cpp CONFIG REQUIRED)

add_executable(first_scene_c main.c)
set_target_properties(first_scene_c PROPERTIES
  C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_link_libraries(first_scene_c PRIVATE x3d_cpp::c_api)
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

Save this as `main.c`:

```c
#include <stdio.h>
#include <stdlib.h>
#include <x3d/x3d_c.h>

/* Every call that can fail returns a status, and x3d_last_error says why. */
static void check(x3d_status status)
{
    if (status != X3D_OK) {
        fprintf(stderr, "x3d error %d: %s\n", (int)status, x3d_last_error());
        exit(1);
    }
}

int main(void)
{
    x3d_doc *doc = NULL;
    check(x3d_doc_load_file("spin.x3d", NULL, &doc));
    printf("loaded spin.x3d\n");

    x3d_doc_free(doc);
    return 0;
}
```

Build and run it from the directory that holds `main.c` and `spin.x3d`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$x3d_prefix"
cmake --build build
./build/first_scene_c
```

```text
loaded spin.x3d
```

The `NULL` argument asks for the default load options. To see `check` at work,
run the program from another directory, where there is no `spin.x3d`:

```sh
(cd build && ./first_scene_c)
```

```text
x3d error 15: parseFile: cannot open file: /home/you/first-scene-c/build/spin.x3d
```

The path is the one on your machine.

## 5. Create a session and take the first snapshot

A document is the parsed scene. A session runs it. Add this after the `printf`
line:

```c
    x3d_session *session = NULL;
    check(x3d_session_create(&doc, NULL, &session));

    x3d_delta *snapshot = NULL;
    x3d_render_changes first;
    check(x3d_session_snapshot(session, X3D_VIEW_NONE, &snapshot));
    check(x3d_delta_view(snapshot, &first, sizeof first));
    for (size_t i = 0; i < first.added.count; ++i) {
        uint32_t id = first.added.data[i];
        x3d_mesh *mesh = NULL;
        x3d_mesh_data data;
        check(x3d_session_item_mesh(session, id, &mesh));
        check(x3d_mesh_view(mesh, &data, sizeof data));
        printf("item %u: %zu vertices, %zu indices\n", (unsigned)id,
               data.vertex_count, data.index_count);
        x3d_mesh_free(mesh);
    }
    x3d_delta_free(snapshot);
```

Then destroy the session at the end of `main`, before `x3d_doc_free(doc)`:

```c
    x3d_session_destroy(session);
```

Build and run again:

```sh
cmake --build build
./build/first_scene_c
```

```text
loaded spin.x3d
item 0: 36 vertices, 36 indices
```

- The session takes over the document and sets `doc` to `NULL`, which
  `x3d_doc_free` accepts.
- The snapshot lists every item to draw in `added`. The scene has one `Shape`,
  so there is one item: the box, as 12 triangles of 3 vertices. A renderer
  would upload the arrays in `data` here.
- `X3D_VIEW_NONE` extracts for the scene's own viewpoint. A host with several
  cameras or screens names one of its own views instead.
- `x3d_delta_view` and `x3d_mesh_view` fill a struct whose pointers stay valid
  until you free the delta or the mesh.

## 6. Tick the scene and read the deltas

Add the frame loop after `x3d_delta_free(snapshot);`:

```c
    for (int frame = 0; frame <= 4; ++frame) {
        double now = frame * 0.5;
        x3d_delta *delta = NULL;
        x3d_render_changes changes;
        check(x3d_session_tick(session, now));
        check(x3d_session_delta(session, X3D_VIEW_NONE, &delta));
        check(x3d_delta_view(delta, &changes, sizeof changes));
        printf("t=%.2f  added=%zu  updated_transform=%zu", now,
               changes.added.count, changes.updated_transform.count);
        for (size_t i = 0; i < changes.updated_transform.count; ++i) {
            float world[16];
            check(x3d_session_item_transform(session, changes.updated_transform.data[i], world));
            printf("  local +X -> (%.2f, %.2f, %.2f)", world[0], world[1], world[2]);
        }
        printf("\n");
        x3d_delta_free(delta);
    }
```

Build and run:

```sh
cmake --build build
./build/first_scene_c
```

```text
loaded spin.x3d
item 0: 36 vertices, 36 indices
t=0.00  added=0  updated_transform=1  local +X -> (1.00, 0.00, 0.00)
t=0.50  added=0  updated_transform=1  local +X -> (0.71, 0.00, -0.71)
t=1.00  added=0  updated_transform=1  local +X -> (0.00, 0.00, -1.00)
t=1.50  added=0  updated_transform=1  local +X -> (-0.71, 0.00, -0.71)
t=2.00  added=0  updated_transform=1  local +X -> (-1.00, 0.00, -0.00)
```

Your program sets the time: each `x3d_session_tick` moves the scene clock to
`now`, in seconds. The ROUTEs carry the TimeSensor's fraction through the
interpolator into the Transform, and the delta then lists the box in
`updated_transform`. The world matrix is column-major, so its first three
floats are where the box's local +X axis points. After two seconds the box has
made half a turn, and that axis points along world -X.

The first tick lists the box too, although it has not turned yet: it replaces
the Transform's default rotation with the interpolator's first key.

## What you built

You have a C host that:

- loads a scene with `x3d_doc_load_file`
- runs it in an `x3d_session`
- reads the box's mesh from `x3d_session_snapshot`
- advances time with `x3d_session_tick` and reads only the changes from
  `x3d_session_delta`

A real host replaces the `printf` lines with renderer calls, applies the
`removed` list before `added`, and ticks once per frame with a monotonic clock.

## Next steps

- [Use x3d-cpp from C](../how-to/use-x3d-cpp-from-c.md) covers navigation and
  clicks, and editing and saving a document.
- [C API](../reference/c-api/index.md) lists every function, with ownership,
  threading and status codes.
- [C API: render feed](../reference/c-api/render-feed.md) covers materials,
  textures, lights, cameras and the other data to draw.
- [Load, run and extract your first scene](first-scene.md) builds the same host
  with the C++ SDK.
