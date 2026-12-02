---
title: PoC OpenGL renderer
summary: What x3d_poc_renderer does, how to build it, and its headless probes.
tags: [reference, examples, rendering]
updated: 2026-12-02
related:
  - index.md
  - ../subsystems/layering.md
---

# PoC OpenGL renderer

- Source: `examples/poc_renderer/`.
- A small out-of-SDK OpenGL renderer that consumes the headless `x3d_cpp`
  runtime SDK through the extraction seam.
- It links `x3d_cpp::x3d_cpp`, the SDK's glyph and movie decoders, and
  GLFW, glad, Dear ImGui, and stb_image.
- It is firewalled behind `X3D_CPP_BUILD_POC=OFF`, so the normal `mise run
  build` / `mise run golden` / `ctest` path never configures, compiles, or
  links any of it.

## What it does

- `FillProperties` in the built-in Phong, Physical and Unlit shaders: independent
  filling/hatching, hatch color, styles 1–6 and fallback to style 1. Polygon
  holes discard fragments before depth writes; lines and points are unaffected.
  The eight-pixel hatch grid preserves material alpha/coverage and receives fog.
- `parseFile(scenePath)` → `X3DDocument` → `Scene`
- `X3DExecutionContext::buildSceneGraph` + `buildFrom` (the `BridgeResult` is
  checked and logged; rejected ROUTEs are non-fatal — geometry still renders)
- `tick(0)`, then a GLFW window with a GL core 3.3 context
  (forward-compatible, 24-bit depth) loaded via glad
- a `GL_KHR_debug` callback when supported
- [Layer compositing](../subsystems/layering.md) in `LayerSet.order`, with
  viewport and scissor rectangles, per-layer depth clears, and each layer's
  bound camera, fog, and headlight. Layout frames use the framebuffer size
  and window content scale. Pointer picking uses rays through the drawn layers,
  and `activeLayer` selects the navigation camera.
- per-layer `Background` sky and ground gradients and
  `TextureBackground.transparency`. Panorama fields (`frontUrl`, `backUrl`,
  `leftUrl`, `rightUrl`, `topUrl`, `bottomUrl` and the corresponding
  `*Texture` fields) are ignored.
- Phong, Physical, and Unlit programs selected from the extracted
  `MaterialDesc`, with per-draw back-face culling honoring
  `MeshData.ccw` and `MeshData.solid`
    - Lights are the extractor's world-resolved `LightDesc` directional, point, and spot lights (with per-fragment radius, attenuation, and spot-cone evaluation) plus, per §23.4.4, the bound `NavigationInfo` headlight (default true) as an additional camera-space light whenever it is on, independent of the scene's own lights.
- an interactive Dear ImGui diagnostics overlay for frame timing, render-item
  counts, texture-cache counts, runtime time, a wireframe toggle, and the ImGui
  demo window; F1 toggles the panel. It is disabled for `--headless`, `--screenshot`, and `--animate`
  so CI captures stay deterministic.

## Build

The PoC is OFF by default. Build it into a separate build dir so the dev
preset's `build/` (which `golden`/`ctest` depend on) stays pristine.

The build uses GLFW 3.4 and Dear ImGui v1.91.9b via CMake `FetchContent`.
Configure with internet access or supply local source trees using
`FETCHCONTENT_SOURCE_DIR_GLFW` and `FETCHCONTENT_SOURCE_DIR_IMGUI`.
The repository includes the generated glad loader.

```sh
mise run poc
# → ./build-poc/examples/poc_renderer/x3d_poc_renderer
```

or by hand:

```sh
cmake -S . -B build-poc -G Ninja -DX3D_CPP_BUILD_POC=ON
cmake --build build-poc --target x3d_poc_renderer
./build-poc/examples/poc_renderer/x3d_poc_renderer            # bundled multishape
./build-poc/examples/poc_renderer/x3d_poc_renderer examples/poc_renderer/assets/triangle.x3d
```

### CLI

| Flag | Meaning |
|---|---|
| `[scene.x3d]` | Input scene (default `assets/multishape.x3d`) |
| `--headless` | Extract and print counts without opening a window. Exit 1 if no render items are extracted |
| `--front` | Fit a straight-on camera looking down −Z for scenes without a `LayerSet` |
| `--screenshot <file.ppm>` | Write a P6 PPM after three frames and exit |
| `--animate <dir>` | Capture P6 PPMs in an existing directory, starting at `frame_0001.ppm`, then exit |
| `--fps <n>` | Frames per second for `--animate` (default 30) |
| `--duration <s>` | Duration in seconds for `--animate` (default 4.0) |
| `--pbr-shader <name>` | Select a PBR fragment shader by name. Overrides `X3D_POC_PBR_SHADER`. The default is `pbr.frag`. Other names are resolved first in `runtime/import/shaders/`, then in `examples/cpu_raster/shaders/` |

### Headless probe (no display required)

`--headless` parses + extracts a scene, prints the `RenderItem` count and the
first item's vertex count, then exits `0` without creating a GL context or a
window (so it runs over SSH / in CI). This is the T10 build-side acceptance
check that the asset is drawable, independent of the on-screen visual verify:

```sh
./build-poc/examples/poc_renderer/x3d_poc_renderer --headless examples/poc_renderer/assets/triangle.x3d
# Output starts with render_items=1 first_item_vertices=3
```

The same check runs in the default `mise run build` ctest path, inside the
grouped `x3d_geometry_scene` test (no GL, so it needs no display).

### Headless GL validation (Xvfb + software mesa)

The real GL pipeline is also exercised without a display via the `--screenshot`
path, which renders a few frames, reads the framebuffer back with `glReadPixels`,
writes a PPM, and exits. CI's `examples-gate` job and `mise run validate-examples`
run it under `xvfb-run` with mesa's software rasterizer (llvmpipe), mirroring the
sibling `../x3d-render` validation approach:

```sh
mise run validate-examples   # builds all three renderers and runs headless and GL checks
# or directly:
xvfb-run -a env LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe __GLX_VENDOR_LIBRARY_NAME=mesa \
  XDG_SESSION_TYPE=x11 ./build-poc/examples/poc_renderer/x3d_poc_renderer \
  --screenshot out.ppm examples/poc_renderer/assets/triangle.x3d
```

`__GLX_VENDOR_LIBRARY_NAME=mesa` selects the Mesa GLX vendor where GLVND
honors it. The validation task checks the renderer's `GL_RENDERER` log to
identify which driver produced the capture.

## Arch / Wayland prerequisites

The build enables both GLFW's Wayland and X11 backends. On Arch, install
their build dependencies and the OpenGL libraries:

```sh
sudo pacman -S --needed \
    wayland wayland-protocols libxkbcommon \
    libx11 libxrandr libxinerama libxcursor libxi \
    mesa libglvnd
```

On a proprietary NVIDIA setup (e.g. the RTX 4080 here) also install:

```sh
sudo pacman -S --needed egl-wayland
```

GLFW uses Wayland in a Wayland session. With a valid XWayland `DISPLAY`,
set `XDG_SESSION_TYPE=x11` for the renderer to select GLFW's X11 backend.

## Scope

This example exercises the native OpenGL path. The CPU reference host supplies
the display-free image path. See the [capability index](../capabilities.md)
for subsystem contracts and the findings register (`docs/conformance/findings.yaml`)
for conformance status.

## Related

- [Examples](index.md)
