---
title: Use x3d-cpp from C
summary: Link a C99 program to the C adapter, extract a mesh from an in-memory scene, and edit and save a document.
tags: [how-to, c-api, sdk]
updated: 2026-12-25
related:
  - ../reference/c-api/index.md
  - ../tutorials/first-scene-c.md
---

# Use x3d-cpp from C

Install the C library, then link a C99 application against it. For a guided first
host that animates a scene, follow
[Run your first scene from C](../tutorials/first-scene-c.md). You need the
x3d-cpp source tree, C and C++ compilers, CMake 3.21 or later, and Ninja. Only
the library needs CMake: your program can use
[any build tool](#build-without-cmake) or [Swift](#import-it-in-swift).

## Install the C library

Run these commands from the x3d-cpp checkout, unless you already have an
[install](build-and-install.md#install-the-c-library-and-the-tools).

```sh
cmake --preset install
cmake --build --preset install
cmake --install build-install --prefix "$PWD/install"
```

The prefix holds `libx3d_c` with the runtime linked in, `x3d/x3d_c.h`, the
CMake package with the `x3d_cpp::c_api` target, and `x3d_c.pc` for pkg-config.

## Build and run a C program

In a new application directory, save this as `main.c`.

```c
#include <stdio.h>
#include <x3d/x3d_c.h>

int main(void)
{
    static const uint8_t xml[] =
        "<X3D version='4.0' profile='Interchange'>"
        "<Scene><Shape><Box/></Shape></Scene></X3D>";
    x3d_doc *doc = NULL;
    x3d_session *session = NULL;
    x3d_delta *snapshot = NULL;
    x3d_mesh *mesh = NULL;
    x3d_render_changes changes;
    x3d_mesh_data data;
    int result = 1;

    if (x3d_doc_load_memory(xml, sizeof xml - 1, NULL, &doc) ||
        x3d_session_create(&doc, NULL, &session) ||
        x3d_session_snapshot(session, X3D_VIEW_NONE, &snapshot) ||
        x3d_delta_view(snapshot, &changes, sizeof changes))
        goto error;
    if (changes.added.count == 0) {
        fputs("The scene has no render items.\n", stderr);
        goto done;
    }
    if (x3d_session_item_mesh(session, changes.added.data[0], &mesh) ||
        x3d_mesh_view(mesh, &data, sizeof data))
        goto error;

    printf("Box has %zu vertices and %zu indices.\n", data.vertex_count, data.index_count);
    result = 0;
    goto done;

error:
    fprintf(stderr, "%s\n", x3d_last_error());
done:
    x3d_mesh_free(mesh);
    x3d_delta_free(snapshot);
    x3d_session_destroy(session);
    x3d_doc_free(doc);
    return result;
}
```

Save this as `CMakeLists.txt` beside `main.c`.

```cmake
cmake_minimum_required(VERSION 3.21)
project(c_host LANGUAGES C)
find_package(x3d_cpp CONFIG REQUIRED)
add_executable(c_host main.c)
set_target_properties(c_host PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_link_libraries(c_host PRIVATE x3d_cpp::c_api)
```

A project that builds x3d-cpp from source with `add_subdirectory` can link the
static archive `x3d_cpp::c_api_static` instead; enable the C++ linker with
`project(c_host LANGUAGES C CXX)`.

To pin the release, write `find_package(x3d_cpp 0.1 CONFIG REQUIRED)`. This
accepts any 0.1 release and refuses 0.2.

Configure with the absolute path to the installation prefix. On Linux and macOS,
build and run the program with the following commands.

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/x3d-cpp/install
cmake --build build
./build/c_host
```

The program prints `Box has 36 vertices and 36 indices.` To animate a scene,
keep the session, call `x3d_session_tick` with elapsed seconds, and read
`x3d_session_delta` after each tick. To draw the item, read its material and
textures with `x3d_session_item_material`, its lights with
`x3d_session_item_lights`, and the camera and background with
`x3d_session_camera` and `x3d_session_environment`.
[Drawing one frame](../reference/c-api/render-feed.md#drawing-one-frame) has the loop and the
shading rules.

## Build without CMake

`x3d_c.pc` tells pkg-config where the header and the library are, wherever the
prefix has moved. Compile the same `main.c` on Linux or macOS with:

```sh
export PKG_CONFIG_PATH=/path/to/x3d-cpp/install/lib/pkgconfig
cc -std=c99 main.c $(pkg-config --cflags --libs x3d_c) \
  -Wl,-rpath,"$(pkg-config --variable=libdir x3d_c)" -o c_host
./c_host
```

The `rpath` option lets the program find the library outside the system's
library directories. On Linux, a prefix can have `lib64` in place of `lib`.

| Build tool | Use |
|---|---|
| Make | `CFLAGS += $(shell pkg-config --cflags x3d_c)` and `LDLIBS += $(shell pkg-config --libs x3d_c)` |
| Meson | `dependency('x3d_c')` |
| cgo | `// #cgo pkg-config: x3d_c` |
| Cargo | The [`x3d` crate](../reference/subsystems/rust-crate.md#building), which asks pkg-config itself |
| Zig (`build.zig`) | `linkSystemLibrary("x3d_c", .{})` on the module |

To pin the release, check `pkg-config --exists 'x3d_c >= 0.1 x3d_c < 0.2'`.

## Import it in Swift

The install holds a module map, so Swift needs no bridging header.
Save this as `main.swift`:

```swift
import CX3D

var info = x3d_build_info()
guard x3d_get_build_info(&info, MemoryLayout<x3d_build_info>.size) == X3D_OK else {
    fatalError(String(cString: x3d_last_error()))
}
print("x3d-cpp", String(cString: info.sdk_version))
```

`import CX3D` also links the library, so the compiler needs only its directories:

```sh
x3d_prefix=/path/to/x3d-cpp/install
swiftc main.swift -I "$x3d_prefix/include" -L "$x3d_prefix/lib" \
  -Xlinker -rpath -Xlinker "$x3d_prefix/lib" -o swift_host
./swift_host
```

The program prints `x3d-cpp 0.1.0`. Objective-C with modules on imports it with
`@import CX3D;`.

## Let the user navigate and click

Create the session with options to install pointing-device sensors, Anchors,
key-device sensors and navigation:

```c
x3d_session_options options = { .struct_size = sizeof options };
options.interaction = X3D_INTERACTION_ALL;
options.anchor_handler = on_anchor;
options.anchor_user = app;
x3d_session_create(&doc, &options, &session);
x3d_session_set_surface(session, 1280, 720, 0);   /* again when the window changes */
```

Pass the window's events on as they arrive. The library finds the ray through the pixel with the
session's own camera:

```c
/* On every move, press and release. x and y count from the window's top left. */
static void on_mouse(x3d_session *session, float x, float y, int button_down)
{
    x3d_window_pointer at = { .struct_size = sizeof at };
    at.x = x;
    at.y = y;
    at.present = 1;
    at.button = button_down != 0;
    x3d_session_set_window_pointer(session, &at);
}

/* On the press and the release of W or the up arrow. */
static void on_forward(x3d_session *session, int down)
{
    x3d_session_set_nav_key(session, X3D_NAV_KEY_FORWARD, down != 0);
}
```

A tick takes one change of the button, so a click takes two: `touchTime` of a TouchSensor comes with
the tick that takes the release. To drag a PlaneSensor, or the view, keep `button` 1 while you pass
the moves. To make a click from code, tick between its parts:

```c
on_mouse(session, 640, 360, 1);
x3d_session_tick(session, now);
on_mouse(session, 640, 360, 0);
x3d_session_tick(session, now + 0.016);
```

To hear what the click did, add a listener for the sensor's `touchTime` or `isActive` with
`x3d_session_add_field_listener`, or watch the draw list.
A held navigation key walks at each tick by the time that went by, along the ground in WALK. It does
nothing where `NavigationInfo.type` is `"NONE"`. The keys that KeySensor nodes read are separate
calls: `x3d_session_key_character` and `x3d_session_action_key`.

The other input, all of it for the next tick:

| Input | Call |
|---|---|
| Pointer in a host that draws with a projection of its own | `x3d_session_set_pointer` with the normalized screen position, the world ray through it from your camera, the button and the Shift, Ctrl and Alt modifiers |
| Wheel | `x3d_session_nav_zoom` |
| Secondary-button drag | `x3d_session_nav_pan` |
| View All and Home commands | `x3d_session_nav_view_all` and `x3d_session_nav_reset` |
| Double click | `x3d_session_nav_view_object` |
| Speed and collision settings | `x3d_session_set_nav_speed` and `x3d_session_set_nav_collision` |
| Next, previous, first and last viewpoint | `x3d_session_change_viewpoint` |
| Gamepad sticks that move and turn the view | `x3d_session_nav_move` and `x3d_session_nav_look` |
| Captured mouse that turns the view | `x3d_session_nav_look_delta` |
| Level the view | `x3d_session_nav_level` |

While the scene is paused, tick at an unchanged time and pass the seconds that
went by to `x3d_session_advance_viewer`, so that the user can still move.

After each tick, read the camera from `x3d_session_camera`, and the clip and
mode details from `x3d_session_navigation`.

To offer a viewpoint menu, list the entries with `x3d_session_viewpoint_at` and
nest them under the groups that `x3d_session_viewpoint_group_at` reports. Leave
out entries whose groups are hidden or out of range, and bind the chosen one
with `x3d_session_bind_viewpoint`.

`on_anchor` receives each Anchor url that leaves the scene. Return
`X3D_RESOURCE_STATUS_READY` to accept it, and load it after the tick returns.

## Edit and save a document

Edit the document before you create a session from it. Field values go in and
out as XML attribute text:

```c
x3d_doc_node *spin = NULL, *shape = NULL, *ball = NULL;
x3d_doc_find_def(doc, "Spin", &spin);
x3d_doc_set_field_text(doc, spin, "translation", "0 1 0");
x3d_doc_create_node(doc, "Shape", &shape);
x3d_doc_create_node(doc, "Sphere", &ball);
x3d_doc_insert(doc, shape, NULL, SIZE_MAX, ball);   /* Shape.geometry */
x3d_doc_insert(doc, spin, "children", 0, shape);

x3d_buffer xml = {0};
x3d_doc_write(doc, X3D_ENCODING_XML, &xml);
/* write xml.data to the file */
x3d_buffer_free(&xml);
```

A NULL parent names the scene's root nodes. `x3d_doc_child_count` and
`x3d_doc_child_at` walk the scene, and `x3d_doc_add_route` and
`x3d_doc_remove_route` change its ROUTEs. The
[C API reference](../reference/c-api/documents.md#editing-a-document) lists the checks
each call makes.

## Edit and save a running scene

A session has edit calls of its own. Make new nodes from X3D text, then place
them with a list of edits that the scene takes as a whole or refuses as a whole:

```c
const x3d_node *spin = NULL, *lamp = NULL;
size_t made = 0, failed = 0;
x3d_session_find_def(session, "Spin", &spin);
x3d_session_create_nodes(session, "<Shape DEF='Lamp'><Sphere radius='0.2'/></Shape>",
                         &lamp, 1, &made);

x3d_scene_edit edit = { sizeof edit };
edit.kind = X3D_SCENE_EDIT_INSERT;
edit.node = lamp;
edit.into = spin;          /* NULL: among the root nodes */
edit.field = "children";
if (x3d_session_edit(session, &edit, 1, &failed) != X3D_OK)
    fprintf(stderr, "edit %zu: %s\n", failed, x3d_last_error());
```

The next `x3d_session_tick` settles the edit, and its delta lists the new item.
`x3d_session_create_diagnostics` tells what the text had that could not be used.
To save the scene with everything that changed since it loaded, write it as text:

```c
x3d_buffer saved = {0};
x3d_session_write(session, NULL, X3D_ENCODING_XML, 0, &saved, NULL);
/* write saved.data to the file */
x3d_buffer_free(&saved);
```

[Editing a running scene](../reference/c-api/sessions.md#editing-a-running-scene)
has the rules and says what the text leaves out.
