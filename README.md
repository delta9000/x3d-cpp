# x3d-cpp

A C++20 headless X3D runtime SDK. Parse XML, ClassicVRML, VRML97, or JSON,
advance scene behavior, and extract meshes, materials, lights, and cameras for
an application renderer. The node bindings are generated from the X3D 4.1
Unified Object Model. The
[conformance status](https://delta9000.github.io/x3d-cpp/reference/conformance-status/)
page lists the known gaps and what the tests reach.

The [documentation](https://delta9000.github.io/x3d-cpp/) is one tree of
tutorials, how-to guides, reference and explanation, published from
[`docs/wiki/`](docs/wiki/index.md) on every push to `main`. Start with the
[first-scene tutorial](https://delta9000.github.io/x3d-cpp/tutorials/first-scene/), or serve the tree
locally with `mise run docs`.

## Gallery — real X3D, rendered headless

The [CPU rasterizer example](examples/cpu_raster/) produces these images.

| | |
|---|---|
| ![Textured lion bust](docs/images/gallery/lion-head.png) | ![PhysicalMaterial spheres in a skybox](docs/images/gallery/skybox-pbr.png) |
| [CC0 lion model](https://polyhaven.com/a/lion_head) | PhysicalMaterial and Background |
| ![Metallic-roughness grid](docs/images/gallery/pbr-grid.png) | ![RGB three-point lighting](docs/images/gallery/rgb-lighting.png) |

### Animated — interpolators over time

The CPU example steps the scene clock with `--animate`; ffmpeg encodes the frames.

![Kelp Forest flythrough](docs/images/gallery/anim-kelp.gif)

The [Kelp Forest example](examples/cpu_raster/assets/kelp_flythrough/) uses the
NPS/MOVES exhibit, fetched separately with attribution. See the
[animation demos](docs/wiki/reference/examples/cpu-raster.md#animation-demos) for reproduction.

## Supported platforms & versions

The [CI workflow](.github/workflows/ci.yml) defines compiler and platform checks.
The CMake package requires C++20 and CMake 3.21 or later.

Readers accept X3D 3.0–4.1; the generated node model is 4.1, with each node and
field tagged by the version that introduced it, so content newer than a file's
declared version is reported. See the
[parse readers](docs/wiki/reference/subsystems/parse-readers.md) for version handling.

## Quick start

Requires a C++20 compiler, a C compiler, CMake 3.21+, Ninja, and Git.

```bash
git clone https://github.com/delta9000/x3d-cpp
cd x3d-cpp
cmake --preset install
cmake --build --preset install --parallel 2
cmake --install build-install --prefix "$PWD/install"
```

The build takes about ten minutes on four cores. The install holds the `x3d` and `x3drc-serve` tools and the C library
(`include/x3d/x3d_c.h`, `x3d_cpp::c_api`). Try the `x3d` tool:

```bash
cp examples/web/web/worlds/campfire.x3d scene.x3d
install/bin/x3d validate scene.x3d
install/bin/x3d convert scene.x3d -o scene.x3dv
install/bin/x3d sim scene.x3d --ticks 3
install/bin/x3d extract scene.x3d -o scene.glb
install/bin/x3d import scene.glb -o model.x3d
```

Or embed the C++ SDK by adding the source tree to your build:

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
| Learn X3D itself, in the browser | [Learn X3D in the browser](https://delta9000.github.io/x3d-cpp/tutorials/learn-x3d/) |
| Try the tool without code | [Tour the x3d command line](https://delta9000.github.io/x3d-cpp/tutorials/cli-tour/) |
| See a scene in the browser while you edit it | [View a scene while you edit it](https://delta9000.github.io/x3d-cpp/how-to/view-a-scene-live/) |
| Build, install and link | [Build, embed and install x3d-cpp](https://delta9000.github.io/x3d-cpp/how-to/build-and-install/) |
| Integrate with a renderer and event loop | [Integrate a native host](https://delta9000.github.io/x3d-cpp/how-to/integrate-a-native-host/) |
| Build scenes in code | [Build a scene in code](https://delta9000.github.io/x3d-cpp/how-to/build-a-scene-in-code/) |
| See what is covered | [SDK capabilities](https://delta9000.github.io/x3d-cpp/reference/capabilities/) |
| Render headless, convert assets, run the examples | [Examples](https://delta9000.github.io/x3d-cpp/reference/examples/) |
| Embed the runtime in a C program | [Use x3d-cpp from C](https://delta9000.github.io/x3d-cpp/how-to/use-x3d-cpp-from-c/) |
| Control a running scene from another process | [Watch and change a running scene](https://delta9000.github.io/x3d-cpp/tutorials/x3drc-first-session/) |
| Regenerate the bindings | [Generator](https://delta9000.github.io/x3d-cpp/reference/subsystems/generator/) and [Regenerate the golden bindings](https://delta9000.github.io/x3d-cpp/how-to/regenerate-goldens/) |
| Contribute | [CONTRIBUTING.md](CONTRIBUTING.md) |

## License

[MIT](LICENSE) © 2026 Ben Sandbrook. Third-party components and model sources
are credited in [NOTICE](NOTICE).
