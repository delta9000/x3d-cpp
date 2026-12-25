---
title: x3d-cpp documentation
summary: Entry point to the tutorials, how-to guides, reference and explanation for the runtime SDK.
tags: [index]
updated: 2026-12-24
related: []
---

# x3d-cpp documentation

x3d-cpp is a headless C++20 X3D runtime SDK. It parses a scene, advances its
behavior, and hands meshes, materials, lights and cameras to your renderer. The
node bindings are generated from the Unified Object Model of the X3D 4.1 draft;
X3D 4.0 is the current ISO standard.

[![A skinned H-Anim figure walking a circle](images/walker.webp)](https://delta9000.github.io/x3d-cpp/viewer/)

The [demo worlds](https://delta9000.github.io/x3d-cpp/viewer/) and the
[playground](https://delta9000.github.io/x3d-cpp/viewer/playground.html) run in
any browser with WebGPU.

Choose a starting point:

| You want to | Go to |
|---|---|
| Learn X3D itself, in the browser | [Learn X3D in the browser](tutorials/learn-x3d/index.md) |
| Open X3D worlds in a window on Linux, macOS or Windows | [Install and start the desktop browser](how-to/use-the-desktop-browser.md) |
| Try the runtime without writing code | [Tour the x3d command line](tutorials/cli-tour.md) |
| Write a first C++ host | [Load, run and extract your first scene](tutorials/first-scene.md) |
| Write a first C host | [Run your first scene from C](tutorials/first-scene-c.md) |
| Run a scene in a Python program | [Use x3d-cpp from Python](how-to/use-x3d-cpp-from-python.md) |
| Add the runtime to an existing application | [Integrate a native host](how-to/integrate-a-native-host.md) |
| See a scene in the browser while you edit it | [View a scene while you edit it](how-to/view-a-scene-live.md) |
| Check whether a feature or node is supported | [SDK capabilities](reference/capabilities.md), [Node reference](reference/nodes/index.md) |
| Look up session methods and option defaults | [RuntimeSession and SessionOptions](reference/runtime-session.md) |
| Report a bug | [Report a bug with a scene](how-to/report-a-bug.md) |
| Understand the runtime's layers | [Architecture](explanation/architecture.md) |
| Control a running scene from another process | [Watch and change a running scene](tutorials/x3drc-first-session.md) |

## Sections

| Section | Use it to |
|---|---|
| [Tutorials](tutorials/index.md) | Learn by building something that works |
| [How-to guides](how-to/index.md) | Complete one task: embed the runtime, control a running scene, or work on x3d-cpp |
| [Reference](reference/index.md) | Look up the C API, options, X3D nodes, X3DRC, examples and subsystems |
| [Explanation](explanation/index.md) | Understand the design and the [decisions](explanation/decisions/index.md) behind it |
