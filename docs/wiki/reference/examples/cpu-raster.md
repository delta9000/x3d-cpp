---
title: Headless CPU rasterizer
summary: What x3d_cpu_raster covers, how to build and run it, its options and author-shader conventions.
tags: [reference, examples, rendering]
updated: 2026-12-25
related:
  - index.md
  - ../subsystems/layering.md
  - ../spec-models/index.md
  - ../../explanation/decisions/0027-reference-lighting-evaluator.md
  - ../../explanation/decisions/0113-reference-shadow-maps.md
  - ../../explanation/decisions/0116-mip-splatting.md
  - ../../explanation/decisions/0119-reverse-z.md
---

# Headless CPU rasterizer

Source: `examples/cpu_raster/`. An out-of-SDK consumer of the `x3d_cpp` extraction seam — like
`examples/poc_renderer/`, but it draws on the CPU and writes an image
instead of opening an OpenGL window. No GPU, GLFW, glad, or OpenGL: both the
binary and its unit tests run on a bare CI runner with no display. The tests
include image regressions for the extraction pipeline.

Image I/O uses single-header stb (vendored, not system libraries, so the
bare-runner property holds): output is PNG by default (vendored
`stb_image_write`, a consumer-side encoder; pass `-o foo.ppm` for the
dependency-free P6 writer), and PPM/PNG/JPEG/DDS texture *input* is decoded by
the SDK's stb `TextureResolver` decode-seam backend (ADR-0024) — the example
composes a first-party SDK seam rather than vendoring its own decoder. `proc:`
textures stay built-in.

Inlines load X3D and glTF files, with the images embedded in them. Files are
read from the scene's directory and below, and a url is relative to the
document that contains it. An Inline or texture that does not load is named on
stderr.

Set `X3D_CPP_BUILD_CPURASTER=ON` (default OFF) to build the example; it also
builds the stb backend (`X3D_CPP_BUILD_STB`).

The renderer is also built into `x3d render`, which draws
[a picture from any viewpoint and time](../subsystems/cli-suite.md#pictures):
`cpuraster/Picture.hpp` and the CMake target `x3d_picture` hold it.

## Reference renderer

`x3d_cpu_raster` is the reference renderer
([ADR-0027](../../explanation/decisions/0027-reference-lighting-evaluator.md)):
where ISO/IEC 19775-1 gives an equation for a pixel, it evaluates that
equation as written. The [pixel models](../spec-models/pixels.md) check
it per pixel as CTest `x3d_cpuraster_spec_pixels`.

| Checked per pixel | Not checked against an equation |
|---|---|
| Phong and unlit colour of a flat face: emissive, ambient, diffuse and specular terms; light colour, attenuation, radius and spot factor under ancestor transforms; light scope and defaults; the headlight; LINEAR and EXPONENTIAL fog; `solid`, `ccw` and two-sided lighting; Viewpoint projection; sky colour (§17.2.2.3 to §17.2.2.5, §17.4, §23.4.4, §24.4.2) | EnvironmentLight, particles, text |
| PhysicalMaterial, smooth Sphere, Cylinder and Cone normals, `creaseAngle`, clip planes, scoped and authored fog, texture projectors, volume styles and author shader programs, each by its own [model](../spec-models/pixels.md#physicallylitface) | What each model leaves open is listed with it |
| `GaussianSplats` checks the two filtered variances and opacity gains for rotated ellipses in perspective and orthographic views ([ADR-0116](../../explanation/decisions/0116-mip-splatting.md)). The splat render test checks two overlapping splats of different colour spaces over blue at 1× and 4×. `SplatHarmonics` checks the colour by direction for degrees 0 to 3 | Harmonics on elongated or overlapping splats |
| `ShadowedFace` checks a clear and a blocked path for directional, point and spot lights, full and partial `shadowIntensity`, `castShadow`, scope, BLEND, MASK and a receiver outside the shadow frustum (§12.3.5, §12.4.2, §17.2.1.2, §17.2.2.8, §17.3.1) | Shadow edges, bias and cube-face ties follow [ADR-0113](../../explanation/decisions/0113-reference-shadow-maps.md) |
| A textured face: PixelTexture images, boundary modes, NEAREST_PIXEL and AVG_PIXEL, texture coordinates and TextureTransform, `Appearance.texture` against the material's textures, a Material's emissive, specular, ambient, shininess and occlusion textures, Color and ColorRGBA, transparency and `alphaMode` (§5.3.6, §12.2.5, §12.4.2, §13.3.6, §17.2.2, §18.2.3, §18.4.9, §18.4.10) | JPEG and DDS decoding, mipmap filters, anisotropy |
| PNG formats, MultiTexture stages with every mode, source and function, texture mapping names, normal textures, 3D textures, projector lights, generated texture coordinates and the six faces of a cube map ([models](../spec-models/pixels.md#pngtextureformats)) | ImageCubeMapTexture, generated cube maps, RenderedTexture |
| Layout rectangles: `LayoutLayer` and nested `LayoutGroup` placement, alignment, offsets, `FRACTION`/`PIXEL`/`WORLD` units, `scaleMode` (`NONE`/`FRACTION`/`PIXEL`/`STRETCH`), `ScreenGroup`, `viewport` clipping and `LayerSet.order` (§35.4.2, §36.4.1–§36.4.3, §36.4.5) | `ScreenFontStyle`, `ImageTexture`, `Text` |

Conventions the standard leaves to the renderer, fixed by ADR-0027: Material
and UnlitMaterial colours are written without a transfer function, a component
above 1 is written as 1, and 0 to the power 0 in the specular term is 1.

In one `ShadowedFace` case the white receiver lies at z = 0 and the light
is at (3, 0, 4) with colour (1, 0.5, 0.25). Pixel (31, 31) sees the origin,
where N·L = 4/5. A box at (1.5, 0, 2) blocks that path. The pixel is black
at full shadow intensity and (0.4, 0.2, 0.1) at half intensity. With the
shadow near plane beyond the receiver it is (0.8, 0.4, 0.2). Pixel (43, 31)
sees the point directly below the light and receives (1, 0.5, 0.25).

Blended surfaces draw back to front by the eye-space depth of each mesh
centroid. For a skin the renderer uses the current deformed vertices.
This ordering is per placement and cannot resolve intersecting triangles.

### Camera depth

[ADR-0119](../../explanation/decisions/0119-reverse-z.md) defines the
reference depth test. The rasterizer clips to `0 ≤ z ≤ w` before the
perspective divide. Near maps to 1. Far maps to 0. Each layer clears
depth to 0 and keeps the first writer on a tie. Depth is affine in screen
space at each covered sample. The test is strictly greater at both sample
counts, including for LineSet, PointSet and GaussianSplats.

A positive `farDistance` overrides `visibilityLimit`. Without either
limit, perspective depth equals the near distance divided by eye distance.
Orthographic views use the layer's scene bound for their finite range.
RenderedTexture `depthMap` stores linear eye depth from black at near to
white at far, with empty pixels white. Unlimited captures use the scene
bound for white. Shadow maps keep their own forward depth test.

## What it covers

| Area | Behavior |
|---|---|
| Material models | Phong (`Material`: the §17.2.2.5 equations, with screen-space-derivative normal mapping), Physical (`PhysicalMaterial`, metallic-roughness GGX with directional, point, and spot lights), and Unlit (`UnlitMaterial`) |
| EnvironmentLight (X3D 4.1) | Every EnvironmentLight that applies to a draw (`EnvironmentEyeLight`): diffuse from the irradiance coefficients, specular from the specular cube along the reflection vector, generated cubes drawn from the light's origin. Formulas in [Shaders](../subsystems/shaders.md#ibl-environmentlight) |
| `LineProperties` | With `applied` TRUE: `linewidthScaleFactor` widens lines (a value at or below 0 is the 1-pixel minimum) and `linetype` 1 to 5 (§12.4.4 Table 12.3) draws solid, dashed (8 on, 4 off), dotted (2 on, 3 off), dashed-dotted and dash-dot-dot runs, in pixels times the width. The pattern (`examples/LinePattern.hpp`) runs on [along a polyline](../subsystems/extract-topology.md#lines), counted in the pixels inside the view. Any other linetype is drawn solid, as §12.4.4 requires for an unsupported value |
| `FillProperties` | Independent filling and hatching, hatch color, required styles 1 to 6 and fallback to style 1. Polygon holes leave depth untouched; lines and points are unaffected. Hatches use an eight-pixel window-space grid, preserve material alpha and coverage, and receive fog |
| GLSL math layer | `glsl::` vec, mat, builtins and samplers (2D, cube, 3D), so the fixed-function shaders read as near-verbatim ports of the GL GLSL: same lighting math, sRGB encode and texture-slot semantics, with `dFdx`/`dFdy` from a 2×2-quad rasterizer with helper invocations |
| GLSL interpreter | `GlslInterpreter.hpp` executes author `ComposedShader`/`ProgramShader` fragment source on triangle meshes outside the glyph-atlas path, with author `<field>`s as uniforms. The SDK falls through to the next shader or the material if a program cannot compile or has a GEOMETRY or tessellation part, which this host does not run. `--frag` overrides the selected program on that same draw path |
| Textures | Through a `TextureResolver`. `ImageTexture url="proc:<name>"` synthesizes a test texture (`checker`, `uvgrid`, `gradient`, `brick`, `bars`). PPM, PNG, JPEG and DDS files and NRRD, DICOM and .vol volumes decode through the SDK stb seam with bottom-left-origin pixels. `PixelTexture` works directly. §33 3D textures (PixelTexture3D, ImageTexture3D, ComposedTexture3D) sample trilinearly at the mesh's 3D texture coordinates after its TextureTransform3D (`Texture::sample3D`). `--gentex <dir>` dumps the procedural set as PPMs. `uvgrid` is an orientation probe: red is U, green is V |
| `TextureCoordinateGenerator` | The reference shaders evaluate the eleven modes and apply each stage's texture transform; see [texture extraction](../subsystems/extract-textures.md) |
| Text | Readable letters from a built-in public-domain 8×8 glyph atlas (`BuiltinFont.hpp`, `font8x8.hpp`): the rasterizer supplies a `FontMetrics` with atlas UVs and alpha-tests the atlas in the glyph draw. The material, lights and fog apply as to any surface. Without an atlas the SDK's metrics-only stub fills each glyph cell solid |
| Layers | Composites the extracted passes at the output image size, intersecting each item's viewport with `clipRegion(item.clip, W, H)` (§36.4.3). See the [layer renderer contract](../subsystems/layering.md#renderer-contract). |
| `Background` gradient | The bound `Background`'s `skyColor`/`skyAngle` and `groundColor`/`groundAngle` ramps fill the layer viewport. A lone `skyColor` gives a flat fill. Without a bound `Background` the image is black, the default `skyColor` (§7.2.2). `TextureBackground.transparency` controls the opacity of these colors. |
| `Background` skybox | Each panorama face blends over the accumulated color with its own texel alpha. A CC0 cubemap is in `assets/skybox/` (`assets/skybox_smoke.x3d`) |
| Bounding boxes | White 1-pixel lines along the edges of each box that `bboxDisplay` asks for (§10.3.1), aligned with the world and drawn after the opaque items of their layer or RenderedTexture with depth testing. Lights, fog and ClipPlanes do not change them, and the box of hidden content shows. The WebGPU, wgpu and OpenGL renderers draw them the same way |
| Two-sided materials | `Appearance.backMaterial`: back-facing fragments use the back material when present and model-compatible |
| Rasterization | Per-path world transforms, perspective and orthographic projections, perspective-correct interpolation, a z-buffer, back-face culling honoring `MeshData.ccw`/`solid`, near-plane clipping, and a back-to-front transparency pass. Triangle coverage is tested as a GPU tests it: on vertex positions snapped to 1/16 pixel, in integer arithmetic, with the top-left rule deciding a sample on an edge, so triangles that share an edge cover each sample once. The view-all camera fits unlayered scenes that lack a bound Viewpoint. |
| Antialiasing | `--samples 4` is 4x multisampling at the standard positions (0.375, 0.125), (0.875, 0.375), (0.125, 0.625) and (0.625, 0.875) from the pixel's top-left corner. Triangles test coverage and depth per sample and are shaded once per pixel at its centre; blending is per sample. Splats share one pixel-centre weight but test depth per sample. Lines, points, backgrounds and volumes cover every sample of a pixel they draw, and a volume ray ends at sample 0's depth. The image is the rounded mean of the samples. `RenderedTexture` and generated cube maps draw at 1 sample. The default is 1 sample, which the pixel models use |
| GaussianSplats | `SplatRender.hpp` projects the [splat attributes](../subsystems/extract-splats.md) with local 3D smoothing and a 0.3 px² Mip filter. Both filters compensate opacity. Splats draw back to front after transparent surfaces and volumes in each layer, cut at 3 sigma and depth-tested without depth writes. Each sample [accumulates in linear f32](../../explanation/decisions/0120-linear-splat-blending.md) and is encoded to sRGB once after the last splat. The pixel-centre evaluation is shared by all MSAA samples. |
| Splat level of detail | `--splat-lod 1 400000` enables a [1 px diameter threshold](../../explanation/decisions/0121-splat-lod.md) and a cap of 400000 splats per layer. The threshold must be finite and positive. The count is an integer from 1 to 4294967295. Omit the flag for full detail. Still renders report hierarchy construction and rendering separately in milliseconds, excluding scene loading and image encoding. |
| Particle systems (§40) | Each ParticleSystem expanded every frame by `SceneExtractor::particleMesh` with the camera's right and up axes (SPRITE faces the viewer); blended particle systems sort by their local origin (see [Particle systems](../subsystems/particles.md)) |
| Volume rendering (§41) | VolumeData, IsoSurfaceVolumeData and SegmentedVolumeData drawn after transparent items by casting one ray per pixel with a shared `Tracer` per volume, each ray ending at the depth already drawn; back to front, without depth writes (`VolumeRender.hpp`; see [Volume rendering](../subsystems/extract-volume.md)) |
| `RenderedTexture` | Each texture due this frame draws its scene (`renderedTexturePass` in `examples/LayerRender.hpp`: its items, lights, Background, Fog and headlight) into a `width` × `height` image before any pass samples it. A scene without a Background clears to transparent black. |
| Shadows | DirectionalLight, PointLight and SpotLight with `shadows TRUE` use [single-sample depth maps](../../explanation/decisions/0113-reference-shadow-maps.md) at both sample counts. In-scope opaque and alpha-tested triangles with `castShadow TRUE` cast. Lit surfaces receive even when blended or when `castShadow` is FALSE. A light whose 3 × 3 texel block around the receiver is fully blocked contributes `1 − shadowIntensity` of its usual amount; a partly blocked block scales `shadowIntensity` by the blocked fraction. The headlight and EnvironmentLight cast no shadows. Texture projectors use a separate ray test. |
| Lights | Eye-space directional and positional (point, spot) lights with distance attenuation and spot-cone falloff, each applied only to the placements in its scope (§17.2.1.2, `lightApplies`), plus the `NavigationInfo` headlight (§23.4.4: on whenever `headlight` is TRUE, independent of scene lights) |

### Visibility

Each layer, `RenderedTexture`, generated cube face and shadow map tests
placements against its own projection with the SDK's
[frustum test](../../explanation/decisions/0123-placement-visibility.md).
Camera passes use `reverseProjection`. The renderer bounds the mesh positions
from the current snapshot and applies each placement's world transform.
Placements that share a mesh reuse its local bounds for the frame. Skins and
particles use the positions after deformation or expansion.

For triangles, the renderer also checks each enabled `ClipPlane` in scope.
Coverage uses snapped positions, while clip-plane tests interpolate
from unsnapped positions. A sample can therefore pass even when all vertices
are beyond a `ClipPlane`. The renderer checks the possible
interpolation range before skipping these placements. Lines and points only
use frustum clipping. Volumes and Gaussian splats have separate draw paths.

For `solid TRUE` meshes, the renderer tests screen winding before shading the
vertices of an unclipped triangle. The test accounts for `ccw` and reflected
placements. Triangles cut by the clipper use the winding of each resulting
triangle. Shadow maps draw both faces of casters, including those outside the
camera view.

## Build & run

```sh
mise run cpuraster          # configure + build + ctest (build-cpuraster/)
# or manually:
cmake -S . -B build-cpuraster -G Ninja -DX3D_CPP_BUILD_CPURASTER=ON
cmake --build build-cpuraster

# render the bundled smoke scene to a PNG (default; -o out.ppm for P6)
./build-cpuraster/examples/cpu_raster/x3d_cpu_raster -o out.png -w 800 -H 600

# render the skybox demo (Background panorama cube)
./build-cpuraster/examples/cpu_raster/x3d_cpu_raster \
    examples/cpu_raster/assets/skybox_smoke.x3d -o skybox.png

# run an author GLSL fragment shader through the interpreter
./build-cpuraster/examples/cpu_raster/x3d_cpu_raster \
    --frag examples/cpu_raster/shaders/author_lambert.frag -o author.png

# headless self-check (counts only, no image) — CI-friendly
./build-cpuraster/examples/cpu_raster/x3d_cpu_raster --headless
```

Without a `CMAKE_BUILD_TYPE`, as above, the renderer itself is compiled with
`-O2` and most of the SDK is not optimized. `-DCMAKE_BUILD_TYPE=Release`
optimizes both.

### CLI

| Flag | Meaning |
|---|---|
| `[scene.x3d]` | scene to render (default `assets/raster_smoke.x3d`) |
| `-o, --out <file.png>` | output image (default `cpu_raster.png`; a `.ppm` extension writes PPM) |
| `-w, --width <px>` / `-H, --height <px>` | image size (default 800×600, each 1–16384) |
| `--camera <file>` | draw with the [host's matrices](#host-camera) |
| `--splat-lod <px> <count>` | splat level of detail: threshold in pixels and splats per layer ([What it covers](#what-it-covers)) |
| `--samples <1\|4>` | samples per pixel (default 1); 4 turns on 4x multisample antialiasing |
| `--frag <file.glsl>` | override the fragment shader on the triangle material path |
| `--gentex <dir>` | write the procedural test textures as PPM files to an existing directory and exit |
| `--animate` | write one PPM per timestep, starting at time zero, for `round(duration × fps)` frames (at most 100000). Scripts run, and what they print goes to stderr; a build without a Script engine says how many do nothing |
| `--fps <n>` | frames per second in `--animate` (default 30) |
| `--duration <s>` | seconds of animation to render in `--animate` (default 4.0) |
| `--frames-dir <dir>` | existing output directory for `frame_%04d.ppm`, starting at `frame_0000.ppm` (required with `--animate`) |
| `--headless` | extract and print counts without writing an image. Exit 1 if no render items are extracted |
| `-h, --help` | print the usage and exit |

### Bundled scenes

`examples/cpu_raster/assets/`, besides the [animation demos](#animation-demos):

| Scene | Shows |
|---|---|
| `raster_smoke.x3d` | The default: Phong, Physical and Unlit materials |
| `text_smoke.x3d` | Text |
| `textured_scene.x3d` | Primitives with `proc:` textures |
| `skybox_smoke.x3d` | A `Background` panorama cube |
| `gallery/hero_primitives.x3d` | Box, Sphere, Cone and Cylinder with `proc:` textures |
| `gallery/hero_lights.x3d` | Three coloured DirectionalLights on a sphere |
| `gallery/hero_pbr_grid.x3d` | A grid of `PhysicalMaterial` metallic and roughness values |
| `skybox_pbr.x3d` | `PhysicalMaterial` spheres in the skybox |
| `gallery/hero_teapot_nurbs.x3d` | The Utah teapot as `NurbsPatchSurface` nodes |
| `models/lion_head/lion_head_lit.x3d`, `lion_head_garden.x3d` | A 47,000-triangle textured mesh in a studio rig and in the skybox |

## Author-shader conventions

Author fragment shaders read the same `in` varyings the PoC's `lit.vert` emits —
`vPosEye`, `vNormalEye`, `vColor`, `vTexCoord` (+ `gl_FrontFacing`) — and write
`FragColor`. The interpreter seeds a generous uniform set from the
`MaterialDesc` + eye-space lights (`uDiffuse`, `uBaseColor`, `uEmissive`,
`uNumLights`, `uLightDirEye[]`, `uLightColor[]`, `uShininess`, `uMetallic`,
`uRoughness`, …) and defaults `uTime` to zero. If a base-color texture is
available, `uTexture` is an alias for its sampler. See
`shaders/author_lambert.frag` for a worked example.

Runtime `GlslError` failures keep the material fallback, log once per draw, and
increment the thread-local `interpreterRuntimeErrors` count per failed fragment.
Other exceptions propagate to the host.

Shader source is untrusted, so the interpreter checks what it reads from it:

| Limit | Failure |
|---|---|
| Vector and matrix indices, swizzle components, swizzle assignment widths | Runtime `GlslError` |
| Indexed writes to arrays (only uniforms are arrays) | Runtime `GlslError` |
| Argument counts of casts (`float`, `int`, `bool`), derivatives and builtins | Runtime `GlslError` |
| Parse nesting (blocks, parentheses, unary and binary chains, postfix chains) over `kMaxGlslDepth` (256) | Compile failure |
| Evaluation nesting (expressions, statements, user-function calls including recursion) over 256 | Runtime `GlslError` |
| 50,000,000 statements per fragment, 100,000 iterations per loop | Runtime `GlslError` |

`dFdx`/`dFdy` are exact for the two varyings the rasterizer precomputes
derivatives for (`vPosEye`, `vTexCoord`); any other argument yields zero.

## Animation demos

The `--animate` mode steps simulation time (`X3DExecutionContext::tick`) over a
range and writes one PPM frame per step, so the runtime's TimeSensor →
interpolator → ROUTE machinery produces a moving picture. The demo scenes live
in `assets/demos/` (all `loop="true"`):

- `anim_position.x3d` — a textured sphere orbiting via `PositionInterpolator`.
- `anim_orientation.x3d` — a uvgrid sphere spinning via `OrientationInterpolator` (SLERP).
- `anim_color.x3d` — a sphere cycling hue via `ColorInterpolator` (HSV arc).
- `anim_dvd.x3d` — the X3D "DVD logo": a `Text` node driven by a `PositionInterpolator`
  with true edge reflections, tuned to graze a corner without hitting it (8 s loop).

Encode them to WebM and animated GIF (needs `ffmpeg` with `libvpx-vp9`):

```sh
mise run demos     # -> build-cpuraster/demos/*.webm + anim-*.gif (not committed)
```

The `x3d_cpuraster_demo_animation_test` CTest compares fixed sample frames
byte-for-byte against committed golden PPMs without ffmpeg
(`examples/cpu_raster/tests/golden/demos/`). Regenerate goldens after an intentional visual change
with `mise run demos-bless`.

### README pictures

`mise run gallery` renders the walker animation and the campfire, garden and
teapot stills at 4 samples per pixel. It needs `ffmpeg` with `libwebp`. The
walker's 197 frames cover one lap of its path, so the picture loops.
`docs/images/gallery/playground.png` is a browser screenshot of the
[playground](web.md#playground-and-lessons) and is not rendered by the task.

### Kelp Forest flythrough

`assets/kelp_flythrough/flythrough_kelp.x3d` flies a bound `Viewpoint` through
the third-party NPS/MOVES Kelp Forest Exhibit, which is fetched on demand and
not committed. Provenance and the required credit are in
`examples/cpu_raster/assets/kelp_flythrough/README.md`. The committed outputs are
the README picture `docs/images/gallery/anim-kelp.gif` and
`docs/videos/demos/kelp_flythrough.webm`.

```sh
# 1. Build the rasterizer (once):
mise run cpuraster

# 2. Fetch the exhibit with wget into examples/cpu_raster/assets/kelp_flythrough/exhibit/:
examples/cpu_raster/assets/kelp_flythrough/fetch_kelp.sh

# 3a. One-shot, everything wired (fetch-if-needed + render + encode; needs ffmpeg):
mise run kelp-flythrough        # writes the WebM and GIF above

# 3b. …or drive the binary yourself — a still:
build-cpuraster/examples/cpu_raster/x3d_cpu_raster \
    examples/cpu_raster/assets/kelp_flythrough/flythrough_kelp.x3d -o kelp.png -w 800 -H 450

# …or the animated flythrough (PPM frames -> your encoder):
mkdir -p /tmp/kelp
build-cpuraster/examples/cpu_raster/x3d_cpu_raster \
    examples/cpu_raster/assets/kelp_flythrough/flythrough_kelp.x3d \
    --animate --fps 30 --duration 12 -w 800 -H 450 --frames-dir /tmp/kelp
```

`--animate` runs the standard behavior runtime (TimeSensor + interpolators), so
the kelp, fish, and pump mechanism move; a plain still freezes them in their
authored rest pose. The exhibit's `ElevationGrid` rock floor renders solid
with the §13.3.4 surface winding (conformance EXT-003).

## Layout

```
cpuraster/glsl.hpp            GLSL-emulation vec/mat/builtins/sampler
cpuraster/Framebuffer.hpp     RGBA8 + depth per sample, resolve, PNG/PPM writer
cpuraster/Texture.hpp         CPU sampler2D and 3D-texture sampling (§18.4.9 wrap/filter, sRGB-on-sample)
cpuraster/Rasterizer.hpp      2x2-quad scan-convert, clip, z-buffer, cull
cpuraster/ShadowMap.hpp       light projections, cube-face selection and filtered depth comparison
cpuraster/MaterialShader.hpp  Phong/PBR/Unlit CPU ports
cpuraster/GlslInterpreter.hpp GLSL-subset interpreter (author ComposedShader)
cpuraster/BuiltinFont.hpp     glyph atlas + FontMetrics so Text renders as letters
cpuraster/font8x8.hpp         vendored public-domain 8x8 font (CC0/Public Domain)
cpuraster/ProceduralTexture.hpp generated test textures + PPM IO + TextureResolver
cpuraster/SceneRender.hpp     extractor items -> framebuffer (framing/lights/text)
cpuraster/SplatRender.hpp     GaussianSplats smoothing, projection, sorting and blending
cpuraster/VolumeRender.hpp    §41 volumes: ray marching and compositing
main.cpp                      CLI driver
assets/raster_smoke.x3d       all-three-models smoke scene
assets/text_smoke.x3d         Text node for the glyph regression test
assets/textured_scene.x3d     primitives carrying proc: ImageTextures
shaders/author_lambert.frag   sample author shader for --frag
tests/                        ctest unit + end-to-end render tests
```

## Host camera

`--camera FILE` takes 32 whitespace-separated floats. Supply a right-handed
world-to-eye matrix followed by the eye-to-clip projection, both column-major.
Use reverse Z with near at W and far at zero. A finite or infinite far plane
works. Render one eye per call with its own image dimensions. The CPU option
in code is `RenderOptions::hostCamera`.

The host matrices control the navigation layer, including indexed layout,
background rays and depth clipping. Other layers and texture captures keep
their cameras. Each directional map fits the light's receiver bounds against
the eye's six clip inequalities and retains depth for off-screen casters.
Point and spot maps retain the light's radius and cone.
`examples/web/webgpu/off_axis.py` builds test matrices and requires identical
CPU and GPU RGB bytes at one and four samples.

## Related

- [Examples](index.md)
