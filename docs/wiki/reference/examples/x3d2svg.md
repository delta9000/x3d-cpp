---
title: Headless SVG projector
summary: What x3d2svg demonstrates, its options, camera resolution and scope.
tags: [reference, examples, rendering]
updated: 2026-12-23
related:
  - index.md
---

# Headless SVG projector

- Source: `examples/x3d2svg/`.
- An out-of-SDK consumer of the x3d-cpp extraction seam — not part of the SDK.
- It parses an X3D scene, resolves a camera, projects every extracted triangle
  through it, flat-shades each facet with a headlight using the
  material's composed colour, and paints them back-to-front (painter's
  algorithm) into an SVG.
- With `--animate` it steps the simulation clock and emits one SMIL-keyed
  `<g>` per frame, so an animated X3D world becomes a single self-contained
  animated SVG — all headless, no GPU, no display.

## What it demonstrates

- It links only `x3d_cpp::sdk` and includes only `"x3d/sdk.hpp"` — where
  `cpu_raster` links the internal `x3d_cpp::x3d_cpp` target and reaches into
  `runtime/` headers, this tool touches nothing private. (The one documented
  exception: `x3d::core::SFVec3f`, the value type `Mat4::transformPoint` needs,
  which the façade does not re-export.)
- Zero third-party dependencies — no image library, no font backend, no GL.
- The entire SDK contact surface is a handful of calls: `parseFile` →
  `RuntimeSession::create` → `extractor().sceneWorldBounds()` / `camera()` /
  `item()` → `MaterialDesc::toRGBA()` / `Mat4::transformPoint()`, and the
  per-frame `tick()` / `delta()` loop, whose `added`/`removed` lists keep the
  live item set. See `x3d2svg.hpp`.

## Build & run

```sh
mise run x3d2svg          # configure + build + ctest (build-x3d2svg/)
# or directly:
cmake -S . -B build-x3d2svg -G Ninja -DX3D_CPP_BUILD_X3D2SVG=ON
cmake --build build-x3d2svg
```

```sh
BIN=build-x3d2svg/examples/x3d2svg/x3d_x3d2svg
SCENE=examples/x3d2svg/assets/smoke.x3d
"$BIN" "$SCENE" -o smoke.svg                                 # a still
"$BIN" "$SCENE" -o anim.svg --animate 24 --fps 24              # an animated SVG
"$BIN" "$SCENE" --fit -o fit.svg                              # force a view-all camera
"$BIN" "$SCENE" --headless                                    # extract, project, report counts
```

### Options

| Flag | Meaning |
|---|---|
| `scene.x3d` | required input scene |
| `-o FILE` | output SVG (default `out.svg`) |
| `-w W`, `-h H` | pixel dimensions (default 900×600) |
| `--animate N` | emit `N` frames as one SVG. Values below 1 are treated as 1. Two or more frames loop using discrete SMIL opacity keys, one frame visible per slot |
| `--fps F` | frames per second for `--animate` (default 30; must be finite and above 0) |
| `--fit` | force a view-all camera, ignoring any bound `Viewpoint` |
| `--headless` | extract, project the first frame, and print counts without writing a file. Exit 1 if no facets project |
| `--help` | print usage and exit 0 |

## Camera resolution

- By default the tool honours the scene's bound `Viewpoint` or `OrthoViewpoint`,
  and follows it from frame to frame with `--animate`.
- An `OrthoViewpoint`'s `fieldOfView` rectangle is centred in the image and
  shown whole.
- When none is bound, the tool fits a camera to
  `extractor().sceneWorldBounds()` and frames the scene from a 3/4 angle.
- If the bound `Viewpoint` produces zero projected facets and scene bounds are
  available, the tool retries with the view-all camera.
- `--fit` forces the fit unconditionally. A fitted camera stays where the first
  frame put it.

## Scope

- The background is a fixed dark rectangle. `Background`, `Fog`, lights and
  textures are not drawn.
- Text uses the SDK's default metrics without a glyph atlas. Glyph quads are
  shaded as geometry; this tool does not rasterize font outlines.
- The projector skips line and point meshes. It drops a triangle if any vertex
  is closer than 0.02 units in front of the camera.
- No hidden-surface removal beyond a per-facet painter's sort. Interpenetrating
  geometry can show sort artefacts; this is a technical-illustration renderer,
  not a z-buffer.
- Geospatial conversion uses the session's built-in projection. See
  [geospatial ownership](../subsystems/geospatial.md#world-ownership-and-migration).

## Layout

```
main.cpp            arg parsing + orchestration (parse → camera → frames → SVG)
x3d2svg.hpp         the reusable, unit-tested core: Vec3 math, Camera (scene or
                    view-all fit), triangle projection + flat shading, SVG emit
tests/project_test.cpp   projection unit tests (ctest x3d_x3d2svg_project)
assets/smoke.x3d    the gate scene (box + sphere + cone, one bound Viewpoint)
```

## Related

- [Examples](index.md)
