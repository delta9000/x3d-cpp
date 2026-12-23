---
title: "ADR-0119: Reverse Z for reference cameras"
summary: "CPU and WebGPU camera passes share a zero-to-one reverse depth range and an infinite perspective projection for unlimited views."
tags: [adr, rendering, webgpu]
updated: 2026-12-23
related:
  - 0113-reference-shadow-maps.md
  - ../../reference/examples/cpu-raster.md
  - ../../reference/examples/webgpu.md
  - ../../reference/c-api/index.md
---

# ADR-0119: Reverse Z for reference cameras

## Status

Accepted

## Context

ISO/IEC 19775-1 §23.4.4 gives `NavigationInfo.visibilityLimit` zero the
meaning unlimited. A finite fallback can cut off distant geometry. In a
forward perspective projection, distant surfaces also compete for the few
binary32 values just below 1. At 10 km, with a 0.1 m near plane, surfaces
one centimetre apart can map to the same depth.

## Decision

The CPU rasterizer defines the camera depth convention for the browser WebGPU
and native wgpu hosts. Each layer, RenderedTexture and generated cube face uses its own
camera. Take positive Viewpoint distances first, then half the avatar radius
and a positive visibility limit. The extracted camera resolves those choices.
`farLimited` (C ABI `far_limited`) distinguishes a finite limit from the
numeric fallback in `farPlane`.

### Projection

Use column vectors, eye distance `d = −z_eye`, near distance `n > 0` and
finite far distance `f > n`. Retain the X3D field of view along the shorter
viewport side. With horizontal and vertical scales `sx` and `sy`, the
unlimited perspective matrix is

```text
| sx   0   0   0 |
|  0  sy   0   0 |
|  0   0   0   n |
|  0   0  -1   0 |
```

| Camera | Clip z | Clip w | Stored depth |
|---|---|---|---|
| Unlimited perspective | `n` | `d` | `n / d` |
| Finite perspective | `n (f − d) / (f − n)` | `d` | `n (f − d) / (d (f − n))` |
| Orthographic | `(f − d) / (f − n)` | 1 | `(f − d) / (f − n)` |

Evaluate the reverse depth row directly in the projection. Subtracting a
rounded forward depth from 1 would lose the separation at distance.
Orthographic depth is affine and needs a finite span. For an unlimited
orthographic camera take twice the greater of the near distance and the
deepest distance of the view's world bounding box in eye space. This puts
the back of the box inside the depth range. An empty view keeps the feed's
finite fallback.

The 3D Tiles selector defaults to `−w ≤ z ≤ w` and also accepts `0 ≤ z ≤ w`.
The browser tile example uses the default and converts WebGPU clip depth to `2z − w` before applying the view matrix.
The far half-space of an unlimited camera then reduces to `2n ≥ 0`.
The near and side planes still reject out-of-view content.

### Off-axis walls

For a rectangular wall, Kooima's generalized perspective uses the normalized
lower and left edges as right and up. Their cross product points toward the
eye. `offAxisView` expresses the world in this eye-centred basis.
`offAxisProjection` scales by twice the perpendicular eye distance divided
by each wall dimension. The skew terms are the sums of the eye-relative
edge coordinates divided by their differences. `reverseOffAxisProjection`
preserves both terms and uses the same depth row as `reverseProjection`.
Multiply projection by view for each eye and wall.

### Clipping, sampling and ties

1. Clip in homogeneous coordinates before dividing by positive `w`.
   The near half-space is `w − z ≥ 0`, the far half-space is `z ≥ 0`, and
   `−w ≤ x,y ≤ w`. Intersect a crossing edge at `a / (a − b)` for signed
   endpoint distances `a,b`. Interpolate clip coordinates and varyings
   there. A vertex on the near plane is inside, including when one endpoint
   lies behind the eye. The CPU clips depth before division and uses the
   viewport to clip side coverage within a guard band. This keeps a shared
   edge identical when only one triangle crosses a depth plane.
2. Test coverage with the CPU rasterizer's 1/16-pixel snapping and top-left
   rule. Compute vertex and splat depth as `z * (1 / w)` with a rounded
   binary32 reciprocal. At each covered sample interpolate the vertex depths
   affinely in unsnapped screen coordinates. For barycentric weights
   `b0,b1,b2`, use `Z0 + b1 (Z1 − Z0) + b2 (Z2 − Z0)` to preserve a
   constant plane. Perspective-correct material inputs use the pixel centre.
3. Clear each layer's depth samples to 0 within its viewport. A binary32
   sample passes only when its depth is strictly greater than the stored
   value. The first opaque writer wins a tie. Depth zero ties the clear,
   including at an exact finite far plane. Discarded fragments leave depth
   untouched. Blended surfaces and splats test without writing. A splat
   tests its centre depth against each sample. Layout clipping restricts
   coverage and ScreenGroup geometry uses the layer's depth test.
4. A volume ray starts at depth 1 and ends at sample 0's depth. An
   unprojected endpoint with homogeneous `w = 0` is a direction. In that
   case the volume box supplies the end of the ray.

### Other depth images

RenderedTexture `depthMap` publishes linear grey `(d − n) / (f − n)`,
clamped to [0, 1], with empty pixels white. An unlimited perspective
capture recovers `d = n / Z` for positive depth `Z` and uses the same
scene bound as an unlimited orthographic camera for the white distance.
That distance only scales the output image. The projection stays infinite.

Light views retain [ADR-0113](0113-reference-shadow-maps.md). Their bounds
come from the light radius or caster and receiver extents. Their finite
forward projection, clear of 1, LESS test, positive slope bias and receiver
comparison form one independent convention.

## Consequences

The floating-point spacing near zero now follows the reciprocal distance
of perspective geometry. The CPU and WebGPU renderers can compare opaque
surfaces and splats in a single depth range at 1× and 4× MSAA. Orthographic
depth precision still depends on the extent of the scene. The SDK's shared
GL projection helpers keep their existing clip convention.

## Related

- [Headless CPU rasterizer](../../reference/examples/cpu-raster.md)
- [WebGPU renderer](../../reference/examples/webgpu.md)
- [C API](../../reference/c-api/index.md)
