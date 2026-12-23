---
title: Add a pixel model
summary: State the colours a renderer must draw for a scene, run the statement against the CPU renderer and settle each difference.
tags: [how-to, testing, conformance, spec-models, rendering]
updated: 2026-12-23
related:
  - add-a-spec-model.md
  - ../reference/spec-models/pixels.md
  - ../reference/examples/cpu-raster.md
---

# Add a pixel model

A pixel model states what a renderer draws for a scene. What the models check is
in [Pixel models](../reference/spec-models/pixels.md). Write yours from the
clause, without reading a renderer's shading code, as for
[any spec model](add-a-spec-model.md#write-the-model).

## Write the model

1. Add a class deriving from `PixelModel` to a module of pixel models under
   `tests/spec_models/`, and list it in the module's `MODELS`. Declare `covers` (node to fields) and `rules`.
2. Write `configure(rng)` and `scene()`. Use geometry whose visible point on a
   pixel's ray has a closed form, such as one planar face.
3. Write `pixels()`, the sampled pixels, and `colour(x, y, broken=None)`: the
   colour the equations give the fragment on the ray through the pixel's
   centre. Return `None` where the clause gives no single colour: an edge
   pixel, a fragment on a discontinuity, an undefined term.
4. For every rule, make `colour(x, y, broken=rule)` return what a renderer
   that gets that rule wrong would draw. A pixel is counted for a rule only
   when that colour differs, and the self-check needs it.
5. Write `simpler()`: copies of the case with one feature removed, which
   shrinking tries in turn.
6. Add a check with colours worked out by hand from the equations to the
   matching `tests/_spec_pixel_*.py` module. Import the test in
   `tests/test_spec_pixel_models.py` for pytest collection.
7. Check the node reference with `mise run docs`, as for a behaviour model.

## Run and settle

The renderer is the [headless CPU rasterizer](../reference/examples/cpu-raster.md):

```sh
mise run cpuraster
uv run python scripts/spec_oracle.py run --renderer build-cpuraster/examples/cpu_raster/x3d_cpu_raster --models <Model> --seeds 200 --repro /tmp/repro
uv run python scripts/spec_oracle.py selfcheck --renderer build-cpuraster/examples/cpu_raster/x3d_cpu_raster --models <Model>
```

A difference prints the rules whose falsified colour the image shows, which
names the rule the renderer departs from. Settle it with the
[verdict table](add-a-spec-model.md#run-and-settle); a renderer fix goes in `examples/cpu_raster/`, an extraction fix in
`runtime/extract/` and `runtime/geometry/`.
