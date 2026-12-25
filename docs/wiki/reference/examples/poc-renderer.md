---
title: PoC OpenGL renderer
summary: What x3d_poc_renderer does, how to build it, and its headless probes.
tags: [reference, examples, rendering]
updated: 2026-12-23
related:
  - index.md
  - cpu-raster.md
  - ../spec-models/index.md
  - ../subsystems/layering.md
---

# PoC OpenGL renderer

`examples/poc_renderer/` consumes the SDK's extraction API. It links
`x3d_cpp::x3d_cpp`, the glyph and movie decoders, GLFW, glad, Dear ImGui, and
stb_image.

## What it does

| Input or feature | Behavior |
|---|---|
| Scene | Parses the document, builds the runtime scene and its ROUTEs, and reports rejected ROUTEs. |
| Graphics context | Uses OpenGL 3.3 core with 24-bit depth and installs a `GL_KHR_debug` callback when available. |
| Layers | Composites and picks at the framebuffer size, intersecting each item's viewport scissor with `clipRegion(item.clip, W, H)` (§36.4.3). See the [renderer contract](../subsystems/layering.md#renderer-contract). |
| Background | Draws the bound Background or TextureBackground in each layer. Sky and ground use the authored opacity, and each available panorama face blends over the gradient using its texel alpha. Without a bound node the window is black, the default `skyColor` (§7.2.2). |
| Bounding boxes | Draws the boxes of `bboxDisplay` as white lines after the opaque items (`boxes.cpp`), as [the reference renderer does](cpu-raster.md#what-it-covers). |
| Materials | Selects Phong, Physical, or Unlit from `MaterialDesc`. Back-face culling follows `MeshData.ccw` and `MeshData.solid` for lit and unlit faces; with `solid` FALSE a back face is lit with its normal inverted (§12.2.3). Phong follows the §17.2.2.5 equations as written. |
| Lights | Evaluates directional, point, and spot lights per fragment, including radius, attenuation, and spot-cone falloff, plus the layer's `NavigationInfo` headlight (§23.4.4) whenever it is on. The first seven authored lights of a layer are uploaded once; each draw masks the ones out of its scope (§17.2.1.2, `lightApplies`, uniform `uLightMask`), volumes and author shaders receive only the lights in scope. A fragment source chosen with `--pbr-shader` that does not read `uLightMask` is lit by every uploaded light. |
| `LineProperties` | With `applied` TRUE, `linewidthScaleFactor` sets the GL line width and `linetype` 2 to 5 draws the [runs of the reference renderer](cpu-raster.md#what-it-covers). `uploadDashes` cuts each line into its dashes for every view, along the whole polyline. An author's shader program draws the line solid. |
| `FillProperties` | Supports independent fill and hatch, hatch color, and styles 1–6. Other styles select style 1. Polygon holes discard depth and color. Hatching uses an eight-pixel grid with material alpha and fog. Lines and points keep their own styles. |
| EnvironmentLight (X3D 4.1) | Up to two EnvironmentLights per draw (`shaders/env.glsl`): nine irradiance coefficients each, and a specular cube on units 21-22 in contexts with at least 23 texture units. A generated cube is drawn from the light's origin; a generated diffuse cube is read back and projected. Formulas in [Shaders](../subsystems/shaders.md#ibl-environmentlight). |
| 2D textures | Each texture takes its boundary modes, border colour and filters from the extracted sampler (`TextureRef.extSampler`, §18.4.9); CLAMP under an averaging filter holds the coordinate in [0, 1] in the shader (`uMapClamp`, `shaders/texgen.glsl`). A Material's occlusion texture is on unit 4, its ambient and shininess textures on units 26-27 in contexts with at least 28 texture units (else they are not applied); every material texture samples its own mapping. |
| 3D textures (§33) | A `GL_TEXTURE_3D` on unit 20, sampled through the MultiTexture stage combiner (`shaders/multitexture.glsl`) at the 3D coordinates of its channel (the `aVolumeCoords` attribute, else `texCoords3Of`'s box default or the 2D set) after the TextureTransform3D matrix; one per material, in contexts with at least 23 texture units (else four stages and no 3D texture). The local texture resolver decodes DDS, NRRD, DICOM and .vol volumes. A mesh carries up to four different sets of 3D coordinates; a texture whose set is past them uses its 2D coordinates. |
| GaussianSplats | Draws X3D 4.1 splats after the transparent pass in each layer's viewport: the SDK's sorted screen-space splats (`projectSplats`) as instanced quads (`shaders/splat.vert`, `splat.frag`) with the ellipse kernel, depth-tested without depth writes. See [Gaussian splats](../subsystems/extract-splats.md). |
| Particle systems (§40) | Each ParticleSystem's `particleMesh` re-uploaded every frame for the main view's camera and drawn through the ordinary mesh path (see [Particle systems](../subsystems/particles.md)) |
| Volume rendering (§41) | Ray-marches each volume per pixel over a full-viewport triangle (`shaders/volume.frag`), following the SDK's reference evaluator, with rays stopped at the scene depth; volume textures are 3D textures, the style tree is flattened by `volume_gl.hpp`. Limits are listed in [Volume rendering](../subsystems/extract-volume.md#example-renderers). |
| `RenderedTexture` | Draws each texture due this frame into its own colour and depth target from `renderedTexturePass` (`examples/LayerRender.hpp`), before cube maps and the frame. A scene without a Background clears to transparent black. |
| Diagnostics | F1 toggles the interactive ImGui panel with frame timing, item and texture counts, simulation time, wireframe mode, and the demo window. Capture and headless modes omit the panel. |

## Checked against the reference renderer

The [pixel models](../spec-models/pixels.md) that the
[CPU rasterizer](cpu-raster.md) passes as the reference renderer run against
this renderer too, under software GL:

| CTest | Model | Scenes | Pixels checked | Within |
| --- | --- | --- | --- | --- |
| `x3d_poc_spec_pixels_gl` | LitFace (lighting) | 500 | 11,250 | 1.02 8-bit steps |
| `x3d_poc_spec_texture_pixels_gl` | TexturedFace (texturing) | 500 | 9,041 | 1.52 8-bit steps |
| `x3d_poc_spec_layout_pixels_gl` | LayoutRectangles (layout) | 500 | 40,147 | 1.02 8-bit steps |

The texturing gate allows half a step more than the reference renderer holds:
software GL filters 8-bit textures and blends in fixed point. The largest
difference in its 9,041 pixels is 1.25 steps, and three pixels exceed 1.02.
What the models do not generate (PhysicalMaterial, shadows, curved surfaces)
is not checked against an equation.

## Build

`X3D_CPP_BUILD_POC` defaults to `OFF`.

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
| `--screenshot <file.ppm>`, `-o <file.ppm>` | Write a P6 PPM after three frames and exit |
| `-w <pixels>`, `-H <pixels>` | Window and screenshot size (default 1280 x 720) |
| `--animate <dir>` | Capture P6 PPMs in an existing directory, starting at `frame_0001.ppm`, then exit. At most 100000 frames |
| `--fps <n>` | Frames per second for `--animate` (default 30) |
| `--duration <s>` | Duration in seconds for `--animate` (default 4.0) |
| `--pbr-shader <name>` | Select a PBR fragment shader by name. Overrides `X3D_POC_PBR_SHADER`. The default is `pbr.frag`. Other names are resolved first in `runtime/import/shaders/`, then in `examples/cpu_raster/shaders/` |

An unknown option, or an image that cannot be written, exits 1.

### Bundled scenes

`examples/poc_renderer/assets/`:

| Scene | Shows |
|---|---|
| `multishape.x3d` | The default: one Shape under two Transforms, a Box and a Sphere |
| `triangle.x3d` | One IndexedFaceSet triangle |
| `lit_scene.x3d` | A DirectionalLight without a headlight, back-face culling and per-vertex colour |
| `transparent_scene.x3d` | A half-transparent box in front of an opaque one, and a specular highlight |
| `textured_text.x3d` | ImageTexture, PixelTexture and Text |
| `alpha_mask_cutout.x3d`, `alpha_mask_opaque.x3d` | The `alphaMode` MASK check of `scripts/validate-examples.sh` and its control |

### Headless probe (no display required)

The probe prints the item and vertex counts for the bundled triangle.

```sh
./build-poc/examples/poc_renderer/x3d_poc_renderer --headless examples/poc_renderer/assets/triangle.x3d
# render_items=1 first_item_vertices=3
```

### Software OpenGL screenshots

| Environment | Screenshot backend |
|---|---|
| Default GL regression tests | Xvfb with Mesa software rendering |
| `X3D_POC_OSMESA=1` | GLFW Null with an OSMesa core context. Requires a loadable OSMesa library. `--screenshot`, `--animate` and the registered GL screenshot tests support this setting. CI uses it. |

The renderer reports the driver in its `GL_RENDERER` line.

## Linux prerequisites

The build enables both GLFW's Wayland and X11 backends. Install their build
dependencies and the OpenGL libraries. Without them the configure step stops at
`Failed to find wayland-scanner`.

On Debian and Ubuntu:

```sh
sudo apt-get install \
    libwayland-dev wayland-protocols libxkbcommon-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
    libgl-dev
```

`libosmesa6` adds the offscreen backend of
[`X3D_POC_OSMESA=1`](#software-opengl-screenshots).

On Arch:

```sh
sudo pacman -S --needed \
    wayland wayland-protocols libxkbcommon \
    libx11 libxrandr libxinerama libxcursor libxi \
    mesa libglvnd
```

For proprietary NVIDIA drivers on Arch, also install the matching EGL and OpenGL libraries.

```sh
sudo pacman -S --needed egl-wayland
```

GLFW uses Wayland in a Wayland session. With a valid XWayland `DISPLAY`,
set `XDG_SESSION_TYPE=x11` for the renderer to select GLFW's X11 backend.

## Scope

This example exercises the native OpenGL path. The CPU reference host renders images in software. See the [capability index](../capabilities.md)
for subsystem contracts and the findings register (`docs/conformance/findings.yaml`)
for conformance status.

## Related

- [Examples](index.md)
