# x3d-cpp

[![CI](https://github.com/delta9000/x3d-cpp/actions/workflows/ci.yml/badge.svg?branch=main&event=push)](https://github.com/delta9000/x3d-cpp/actions/workflows/ci.yml)
[![Documentation](https://img.shields.io/badge/docs-delta9000.github.io-blue)](https://delta9000.github.io/x3d-cpp/)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)

x3d-cpp runs [X3D](https://www.web3d.org/x3d/what-x3d) scenes inside your
application. It loads a scene, runs its animation, sensors, Scripts and
physics, and tells your renderer what to draw and what changed. It is a C++20
library with a C API, and it opens no window and draws nothing itself.

[![A skinned H-Anim figure walking a circle](docs/wiki/images/walker.webp)](https://delta9000.github.io/x3d-cpp/tutorials/learn-x3d/11-characters/)

*A skinned H-Anim character with a motion-driven walk, physically based
materials and shadows, drawn by the in-tree
[CPU renderer](https://delta9000.github.io/x3d-cpp/reference/examples/cpu-raster/).*

## Try it in a web browser

The runtime also compiles to WebAssembly. These pages need a web browser with
WebGPU and no installation:

- [Demo worlds](https://delta9000.github.io/x3d-cpp/viewer/): walk around, click
  things, follow Anchors.
- [Playground](https://delta9000.github.io/x3d-cpp/viewer/playground.html): edit
  X3D source beside the running world.
- [Learn X3D](https://delta9000.github.io/x3d-cpp/tutorials/learn-x3d/): eleven
  lessons with exercises, from a first shape to animated characters.

## Desktop browser

X3D Browser opens X3D, VRML and glTF worlds from your disk and the web in a window
on Linux, macOS and Windows. It comes with 17 example worlds, each about one part
of X3D.

[![The start page of X3D Browser, with pictures of its example worlds](docs/images/gallery/desktop-browser.webp)](https://delta9000.github.io/x3d-cpp/download/)

[Download](https://delta9000.github.io/x3d-cpp/download/) the newest nightly
package and follow the
[install guide](https://delta9000.github.io/x3d-cpp/how-to/use-the-desktop-browser/),
or [build it yourself](https://delta9000.github.io/x3d-cpp/how-to/build-the-desktop-browser/).
The packages are unsigned previews, so macOS and Windows ask before the first start.

## What it does

| | |
|---|---|
| **Reads and writes** | X3D 3.0 to 4.0 and the 4.1 draft as XML, ClassicVRML and JSON, plus VRML97. Imports glTF, BVH and Gaussian splat captures, streams 3D Tiles, and exports glTF |
| **Runs** | ROUTEs, interpolators, sensors, navigation, prototypes, Inlines, ECMAScript Scripts, particles, H-Anim, sound, and rigid-body physics with the optional Jolt backend |
| **Feeds a renderer** | Meshes, materials, textures, movies, lights, cameras, volumes and splats: one full snapshot, then only the changes each frame |
| **Embeds** | C++ from source, or an installed C library with Python and Rust bindings |
| **Can be controlled** | Another process can read, watch and change a running scene over [X3DRC](https://delta9000.github.io/x3d-cpp/explanation/x3drc/), a JSON-RPC protocol with an MCP adapter for agents |

[SDK capabilities](https://delta9000.github.io/x3d-cpp/reference/capabilities/)
has the full list. The
[conformance status](https://delta9000.github.io/x3d-cpp/reference/conformance-status/)
page lists the known gaps against the standard and what the tests reach.

x3d-cpp is alpha software with no release yet: pin a commit, and see
[API stability](https://delta9000.github.io/x3d-cpp/reference/api-stability/)
for what may change.

## Gallery

| | |
|---|---|
| <img src="docs/images/gallery/campfire.png" alt="A campfire among pine trees at dusk" width="420"> | <img src="docs/images/gallery/garden.png" alt="A garden with a red gate, stepping stones and a pond" width="420"> |
| [Campfire](examples/web/web/worlds/campfire.x3d): point light and animated flames | [Garden](examples/web/web/worlds/garden.x3d): built from primitive shapes |
| <img src="docs/images/gallery/teapot.png" alt="A copper-coloured teapot" width="420"> | <img src="docs/images/gallery/playground.png" alt="The playground: X3D source on the left, the running world on the right" width="420"> |
| [Teapot](examples/cpu_raster/assets/gallery/hero_teapot_nurbs.x3d): NURBS patches | The [playground](https://delta9000.github.io/x3d-cpp/viewer/playground.html?scene=worlds/village.x3d), drawn with WebGPU |

![A flight through the Kelp Forest exhibit](docs/images/gallery/anim-kelp.gif)

The [Kelp Forest exhibit](examples/cpu_raster/assets/kelp_flythrough/) by Don
Brutzman, NPS MOVES Institute, with a flight path added. The CPU renderer drew every picture in this
gallery except the playground.

## Quick start

You need a C++20 compiler, a C compiler, CMake 3.21+, Ninja and Git.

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
install/bin/x3d extract scene.x3d -o scene.glb   # export glTF
install/bin/x3d import scene.glb -o model.x3d    # and import it back
```

To embed the C++ SDK, add the source tree to your CMake build:

```cmake
add_subdirectory(path/to/x3d-cpp x3d_cpp EXCLUDE_FROM_ALL)
target_link_libraries(my_app PRIVATE x3d_cpp::sdk)
```

```cpp
#include "x3d/sdk.hpp"
namespace sdk = x3d::sdk;

auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3d"));
auto initial = session->fullSnapshot();   // upload every item once
// each frame:
session->tick(now);                       // seconds on a monotonic clock
auto changes = session->delta();          // apply only what changed
```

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
