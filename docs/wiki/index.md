---
title: x3d-cpp documentation
summary: Entry point to the tutorials, how-to guides, reference and explanation for the runtime SDK.
tags: [index]
updated: 2026-12-29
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
any web browser with WebGPU. To open worlds of your own in a window,
[download X3D Browser](https://delta9000.github.io/x3d-cpp/download/) for
Linux, macOS or Windows, as a development build. It comes with 18
[example worlds](reference/desktop-browser.md#example-worlds).

Choose a starting point:

| You want to | Go to |
|---|---|
| Learn X3D itself, in a web browser | [Learn X3D in the browser](tutorials/learn-x3d/index.md) |
| Install X3D Browser and open a first world | [Install and start the desktop browser](how-to/use-the-desktop-browser.md) |
| Get the tools without compiling, also for an AI agent | [Get the tools](how-to/get-the-tools.md) |
| Try the runtime without writing code | [Tour the x3d command line](tutorials/cli-tour.md) |
| Write a first C++ host | [Load, run and extract your first scene](tutorials/first-scene.md) |
| Write a first C host | [Run your first scene from C](tutorials/first-scene-c.md) |
| Run a scene in a Python program | [Use x3d-cpp from Python](how-to/use-x3d-cpp-from-python.md) |
| Run a scene in a Rust program | [Rust crate](reference/subsystems/rust-crate.md) |
| Add the runtime to an existing application | [Integrate a native host](how-to/integrate-a-native-host.md) |
| Put a world on your own web page | [Put a world on your own web page](how-to/put-a-world-on-your-web-page.md) |
| See a scene in a web browser while you edit it | [View a scene while you edit it](how-to/view-a-scene-live.md) |
| Get a picture of a scene from the command line, and learn why one is empty | [Draw a picture of a scene](how-to/draw-a-picture-of-a-scene.md) |
| Have an AI agent write a scene that works | [Write a scene with an agent](how-to/write-a-scene-with-an-agent.md) |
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
