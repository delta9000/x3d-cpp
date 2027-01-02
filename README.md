# x3d-cpp

<p align="center">
  <strong>Run interactive 3D worlds inside your own application.</strong><br>
  A headless X3D runtime for C++ and C. It loads and runs the scene; your renderer draws it.
</p>

<p align="center">
  <a href="https://delta9000.github.io/x3d-cpp/viewer/"><strong>Live demo</strong></a> ·
  <a href="https://delta9000.github.io/x3d-cpp/download/"><strong>Download the browser</strong></a> ·
  <a href="#quick-start"><strong>Quick start</strong></a> ·
  <a href="https://delta9000.github.io/x3d-cpp/"><strong>Documentation</strong></a>
</p>

<p align="center">
  <a href="https://github.com/delta9000/x3d-cpp/actions/workflows/ci.yml"><img src="https://github.com/delta9000/x3d-cpp/actions/workflows/ci.yml/badge.svg?branch=main&event=push" alt="CI"></a>
  <a href="https://delta9000.github.io/x3d-cpp/"><img src="https://img.shields.io/badge/docs-delta9000.github.io-blue" alt="Documentation"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-green" alt="License: MIT"></a>
</p>

<p align="center">
  <a href="https://delta9000.github.io/x3d-cpp/download/"><img src="docs/images/gallery/orrery.webp" alt="A brass orrery of six planets in a round hall under a painted night sky" width="880"></a>
</p>

<p align="center"><em>
  The orrery, one X3D file: Scripts cut the gear teeth and turn the planets, a lamp throws their shadows<br>
  round the hall, and a pendulum swings on a physics joint. It is the first example world of the
  <a href="https://delta9000.github.io/x3d-cpp/reference/desktop-browser/#example-worlds">desktop browser</a>.
</em></p>

[X3D](https://www.web3d.org/x3d/what-x3d) is the ISO standard for interactive 3D
scenes and the successor to VRML: geometry, materials, animation, sensors, sound
and scripting in one open file format. x3d-cpp is a C++20 library with a C API
that runs those scenes. It loads a world, runs its animation, sensors, Scripts
and physics, and tells your renderer what to draw and what changed. It opens no
window and draws nothing itself, so it fits a game engine, a CAVE, a web page or
a command-line tool equally well.

## Three ways in

<table>
<tr>
<td width="33%" valign="top">
<a href="https://delta9000.github.io/x3d-cpp/viewer/playground.html?scene=worlds/village.x3d"><img src="docs/images/gallery/playground.png" alt="The playground: X3D source on the left, the running world on the right"></a>
<h3>1. In a web page</h3>

Nothing to install. The runtime compiles to WebAssembly and draws with WebGPU or WebGL2.

- [Put a world on your own page](https://delta9000.github.io/x3d-cpp/how-to/put-a-world-on-your-web-page/):
  one folder of static files and an `<x3d-viewer>` element.
- [Demo worlds](https://delta9000.github.io/x3d-cpp/viewer/): walk around, click
  things, follow Anchors.
- [Playground](https://delta9000.github.io/x3d-cpp/viewer/playground.html): edit
  X3D source beside the running world.
- [Learn X3D](https://delta9000.github.io/x3d-cpp/tutorials/learn-x3d/): eleven
  lessons with exercises, from a first shape to animated characters.

</td>
<td width="33%" valign="top">
<a href="https://delta9000.github.io/x3d-cpp/download/"><img src="docs/images/gallery/desktop-browser.webp" alt="The start page of X3D Browser, with pictures of its example worlds"></a>
<h3>2. On your desktop</h3>

X3D Browser opens X3D, VRML and glTF worlds from your disk and the web in a
window on Linux, macOS and Windows. It comes with 18 example worlds: the orrery,
and 17 that each show one part of X3D.

- [Download](https://delta9000.github.io/x3d-cpp/download/) the newest
  development build.
- Follow the [install guide](https://delta9000.github.io/x3d-cpp/how-to/use-the-desktop-browser/),
  or [build it yourself](https://delta9000.github.io/x3d-cpp/how-to/build-the-desktop-browser/).

These are unsigned development builds, not releases, so macOS and Windows ask before the first
start.

</td>
<td width="33%" valign="top">
<a href="#quick-start"><img src="docs/images/gallery/teapot.png" alt="A copper-coloured teapot made of NURBS patches"></a>
<h3>3. In your application</h3>

Embed the runtime and keep your own renderer, window and event loop.

- [Quick start](#quick-start): build it and try the `x3d` tool on a demo world.
- First host, step by step:
  [in C++](https://delta9000.github.io/x3d-cpp/tutorials/first-scene/) or
  [in C](https://delta9000.github.io/x3d-cpp/tutorials/first-scene-c/).
- From [Python](https://delta9000.github.io/x3d-cpp/how-to/use-x3d-cpp-from-python/)
  or [Rust](https://delta9000.github.io/x3d-cpp/reference/subsystems/rust-crate/).

</td>
</tr>
</table>

## How it fits into your program

```mermaid
flowchart LR
    files["<b>Scene files</b><br>X3D, VRML, glTF"] --> runtime
    host["<b>Your application</b><br>clock, input, file access"] -- "tick, events in" --> runtime
    runtime(["<b>x3d-cpp</b><br>loads the world, runs it,<br>works out what to draw"])
    runtime -- "one full snapshot,<br>then only the changes" --> renderer["<b>Your renderer</b>"]
    runtime -- "sound, events out" --> host
```

Your program stays in charge. The runtime starts no threads and reads no clock:
time advances when you call `tick`. The images, Inlines, sounds and Scripts a
scene asks for come through resolvers that you can replace, so a world reaches
only the files and addresses you allow.

```cpp
#include "x3d/sdk.hpp"
namespace sdk = x3d::sdk;

auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3d"));
auto initial = session->fullSnapshot();   // upload every item once
// each frame:
session->tick(now);                       // seconds on a monotonic clock
auto changes = session->delta();          // apply only what changed
```

The [example renderers](https://delta9000.github.io/x3d-cpp/reference/examples/)
in the tree show the other half and are there to build on: a CPU rasterizer,
WebGPU in a web page, a native wgpu host, OpenGL and SVG.

## What it does

| | |
|---|---|
| **Reads and writes** | X3D 3.0 to 4.0 and the 4.1 draft as XML, ClassicVRML and JSON, plus VRML97. Imports glTF, BVH and Gaussian splat captures, streams 3D Tiles, and exports glTF |
| **Runs** | ROUTEs, interpolators, sensors, navigation, prototypes, Inlines, ECMAScript Scripts, particles, H-Anim, sound, and rigid-body physics with the optional Jolt backend |
| **Feeds a renderer** | Meshes, materials, textures, movies, lights, cameras, volumes and splats: one full snapshot, then only the changes each frame |
| **Treats files as untrusted** | Size, depth, time and file paths are limited while a scene loads and runs, and a scene's Scripts run under time and memory limits |
| **Embeds** | C++ from source, or an installed C library with Python and Rust bindings |
| **Can be controlled** | Another process can read, watch and change a running scene over [X3DRC](https://delta9000.github.io/x3d-cpp/explanation/x3drc/), a JSON-RPC protocol. [An MCP adapter](https://delta9000.github.io/x3d-cpp/how-to/x3drc-mcp-agent/) lets an AI agent look at a scene, click in it and edit it |

[SDK capabilities](https://delta9000.github.io/x3d-cpp/reference/capabilities/)
has the full list. The
[conformance status](https://delta9000.github.io/x3d-cpp/reference/conformance-status/)
page lists the known gaps against the standard and what the tests reach.

> [!NOTE]
> x3d-cpp is alpha software with no release yet: pin a commit, and see
> [API stability](https://delta9000.github.io/x3d-cpp/reference/api-stability/)
> for what may change.

## Gallery

| | |
|---|---|
| <img src="docs/images/gallery/campfire.png" alt="A campfire among pine trees at dusk" width="420"> | <img src="docs/images/gallery/garden.png" alt="A garden with a red gate, stepping stones and a pond" width="420"> |
| [Campfire](examples/web/web/worlds/campfire.x3d): point light and animated flames | [Garden](examples/web/web/worlds/garden.x3d): built from primitive shapes |
| <a href="https://delta9000.github.io/x3d-cpp/tutorials/learn-x3d/11-characters/"><img src="docs/wiki/images/walker.webp" alt="A skinned H-Anim figure walking a circle" width="420"></a> | <img src="docs/images/gallery/anim-kelp.gif" alt="A flight through the Kelp Forest exhibit" width="420"> |
| [Walker](https://delta9000.github.io/x3d-cpp/tutorials/learn-x3d/11-characters/): a skinned H-Anim character with a motion-driven walk | [Kelp Forest exhibit](examples/cpu_raster/assets/kelp_flythrough/) by Don Brutzman, NPS MOVES Institute, with a flight path added |

The in-tree [CPU renderer](https://delta9000.github.io/x3d-cpp/reference/examples/cpu-raster/)
drew these four pictures and the [teapot](examples/cpu_raster/assets/gallery/hero_teapot_nurbs.x3d)
above.

## Quick start

To use the tools or the Python packages without compiling, get a nightly
[development build](https://delta9000.github.io/x3d-cpp/how-to/get-the-tools/).
To build from source you need a C++20 compiler, a C compiler, CMake 3.21+, Ninja and Git.

```bash
git clone https://github.com/delta9000/x3d-cpp
cd x3d-cpp
cmake --preset install
cmake --build --preset install --parallel 2
cmake --install build-install --prefix "$PWD/install"
```

The build takes about ten minutes on four cores. It installs the `x3d` and
`x3drc-serve` tools and the C library. Try the `x3d` tool on a demo world:

```bash
cp examples/web/web/worlds/campfire.x3d scene.x3d
install/bin/x3d validate scene.x3d               # check it against the standard
install/bin/x3d convert scene.x3d -o scene.x3dv  # XML to ClassicVRML
install/bin/x3d sim scene.x3d --ticks 3          # run it, print the fields that change
install/bin/x3d render scene.x3d -o scene.png    # draw a picture of it
install/bin/x3d extract scene.x3d -o scene.glb   # export glTF
install/bin/x3d import scene.glb -o model.x3d    # and import it back
```

To embed the C++ SDK, add the source tree to your CMake build:

```cmake
add_subdirectory(path/to/x3d-cpp x3d_cpp EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE x3d_cpp::sdk)
```

Then drive a session as in [How it fits into your program](#how-it-fits-into-your-program).
The [first C++ host](https://delta9000.github.io/x3d-cpp/tutorials/first-scene/)
tutorial builds a complete program from here. A C program links the installed
library instead:

```cmake
find_package(x3d_cpp CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE x3d_cpp::c_api)
```

[Other build tools and Swift](https://delta9000.github.io/x3d-cpp/how-to/use-x3d-cpp-from-c/#build-without-cmake)
find the same library through pkg-config or a module map.

## Where to go next

| You want to | Read |
|---|---|
| Build a first host step by step | [in C++](https://delta9000.github.io/x3d-cpp/tutorials/first-scene/) or [in C](https://delta9000.github.io/x3d-cpp/tutorials/first-scene-c/) |
| Try the tool without code | [Tour the x3d command line](https://delta9000.github.io/x3d-cpp/tutorials/cli-tour/) |
| See a scene in a web browser while you edit it | [View a scene while you edit it](https://delta9000.github.io/x3d-cpp/how-to/view-a-scene-live/) |
| Build, install and link | [Build, embed and install x3d-cpp](https://delta9000.github.io/x3d-cpp/how-to/build-and-install/) |
| Integrate with a renderer and event loop | [Integrate a native host](https://delta9000.github.io/x3d-cpp/how-to/integrate-a-native-host/) |
| Build scenes in code | [Build a scene in code](https://delta9000.github.io/x3d-cpp/how-to/build-a-scene-in-code/) |
| See what is covered | [SDK capabilities](https://delta9000.github.io/x3d-cpp/reference/capabilities/) |
| Render headless, convert assets, run the examples | [Examples](https://delta9000.github.io/x3d-cpp/reference/examples/) |
| Look up what the desktop browser does | [Desktop browser](https://delta9000.github.io/x3d-cpp/reference/desktop-browser/) |
| Embed the runtime in a C program | [Use x3d-cpp from C](https://delta9000.github.io/x3d-cpp/how-to/use-x3d-cpp-from-c/) |
| Control a running scene from another process | [Watch and change a running scene](https://delta9000.github.io/x3d-cpp/tutorials/x3drc-first-session/) |
| Regenerate the bindings | [Generator](https://delta9000.github.io/x3d-cpp/reference/subsystems/generator/) and [Regenerate the golden bindings](https://delta9000.github.io/x3d-cpp/how-to/regenerate-goldens/) |
| Contribute | [CONTRIBUTING.md](CONTRIBUTING.md) |

The [documentation](https://delta9000.github.io/x3d-cpp/) is built from
[`docs/wiki/`](docs/wiki/index.md) on every push to `main`. Found a problem?
[Report a bug with a scene](https://delta9000.github.io/x3d-cpp/how-to/report-a-bug/).

## License

[MIT](LICENSE) © 2026 Ben Sandbrook. Third-party components and model sources
are credited in [NOTICE](NOTICE).
