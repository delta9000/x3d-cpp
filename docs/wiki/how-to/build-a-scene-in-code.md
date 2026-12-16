---
title: Build a scene in code
summary: Construct an X3D document with SceneBuilder and write it as XML, JSON, or Classic VRML.
tags: [how-to, authoring]
updated: 2026-12-16
related:
  - ../reference/subsystems/authoring.md
  - ../reference/subsystems/codecs-writers.md
---

# Build a scene in code

Use `SceneBuilder` to create a scene and write the document to standard
output. Your project adds the x3d-cpp source tree to its build
([Build, embed and install x3d-cpp](build-and-install.md#embed-it-in-a-c-project)).

## 1. Link the authoring target

Add these lines after declaring the `my_tool` executable in `CMakeLists.txt`.

```cmake
add_subdirectory(path/to/x3d-cpp x3d_cpp EXCLUDE_FROM_ALL)
target_link_libraries(my_tool PRIVATE x3d_cpp::authoring)
```

```cpp
#include "x3d/authoring.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"

#include <iostream>
```

A host that already links `x3d_cpp::sdk` gets the same class as
`sdk::SceneBuilder`.

## 2. Add nodes

In `main()`, add a root transform and put a sphere inside its shape. The
child overload of `add` uses the child's default container field when you
omit the field name.

```cpp
x3d::authoring::SceneBuilder scene;
auto spin = scene.add<x3d::nodes::Transform>().def("Spin");
spin.add<x3d::nodes::Shape>().add<x3d::nodes::Sphere>().set("radius", "2");
```

- `add<T>()` takes a C++ node type. The root overload `add("TypeName")` takes
  an X3D type name.
- `set(field, "text")` parses X3D attribute text. `set(field, value)` stores a
  typed value; `with(fn)` hands you the node for its typed setters.
- `def(name)` names the node.

## 3. Add ROUTEs

In the same `main()`, route the clock's fraction to an interpolator and send
its rotation to the transform.

```cpp
auto clock = scene.add<x3d::nodes::TimeSensor>().set("loop", "true");
auto turn = scene.add("OrientationInterpolator")
                .set("key", "0 1").set("keyValue", "0 1 0 0  0 1 0 3.14");
scene.route(clock, "fraction_changed", turn, "set_fraction");
scene.route(turn, "value_changed", spin, "rotation");
```

`route` rejects an unknown field, a wrong direction and mismatched field types.
An endpoint without a DEF gets a generated name.

## 4. Write the document

Write the scene at the end of `main()`.

```cpp
std::cout << x3d::authoring::XmlWriter{}.writeDocument(scene.document());
```

Build and run the executable. Look for a `Sphere` with `radius="2"` and two
`ROUTE` elements in its output.

Use `JsonWriter` or `VrmlWriter` to write another encoding.
[Codec writers](../reference/subsystems/codecs-writers.md)

For the builder's field and route checks, see the
[SceneBuilder reference](../reference/subsystems/authoring.md#scenebuilder).
