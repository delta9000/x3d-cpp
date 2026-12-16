---
title: "ADR-0113: Reference shadow maps"
summary: "The reference renderer uses single-sample depth maps, a one-texel normal offset and a 3 x 3 percentage-closer filter per light at the shaded position."
tags: [adr, lighting, rendering, shadows]
updated: 2026-12-14
related:
  - 0027-reference-lighting-evaluator.md
  - 0028-shadow-visibility-seam.md
  - ../../reference/examples/cpu-raster.md
  - ../../reference/spec-models/index.md
---

# ADR-0113: Reference shadow maps

## Status

Accepted

## Context

ISO/IEC 19775-1 §17.2.2.8 and §17.3.1 specify how obstruction changes
a light's contribution. They allow variation in how a renderer determines
obstruction. A ray through the receiver and a depth test at a texel centre
can disagree near an edge. Comparing images across renderers therefore
requires a common sampling rule.

## Decision

The reference renderer draws a depth map for each shadowing light before
shading the view. This fixes the visibility input to
[ADR-0027](0027-reference-lighting-evaluator.md) in the renderer. The SDK
supplies the extracted geometry, scope and light fields.

### Participants

- Process active DirectionalLight, PointLight and SpotLight placements in
  extraction order. Skip `shadows FALSE`, nonpositive `shadowIntensity`,
  empty caster sets and invalid projections. Allocate up to 48 depth layers
  per view, enough for eight point lights. Skip a light whose complete map
  cannot fit. Skipped lights retain their unshadowed contribution.
- A view uses only the placements in its layer or RenderedTexture scene.
  Apply §17.2.1.2 scope (`lightApplies`) to both casters and receivers,
  including the full path to a reused group. Generated cube views omit
  placements sampling that cube. Rebuild maps for each view and frame.
  Off-camera geometry can cast. Viewport and layout scissor leave the
  light's view unchanged.
- Draw both sides of visible, in-scope triangle meshes with `castShadow TRUE`
  (the Shape default). Use the colour pass's world transforms, deformed
  skin positions and expanded particles, including camera-facing sprites.
  Respect ClipPlane, FillProperties coverage and the glyph atlas in the
  light pass. Use the built-in material for MASK discard at the light
  texel centre, including texture and vertex alpha. OPAQUE writes depth
  regardless of alpha. BLEND and AUTO classified as blended by
  `MaterialDesc::blended` never write shadow depth.
- Every fragment using built-in Phong or physical lighting receives,
  including blended surfaces, lit lines and points, and shapes with
  `castShadow FALSE`. Lines and points do not cast. Splats and volumes
  do neither. Unlit and author fragment programs have no shadow lookup.
  The headlight and EnvironmentLight have no maps. Texture projectors
  retain their separate §42 ray test.

### Light views

Each layer is a 1024 × 1024 single-sample `depth32float` image. Use
column vectors and binary32 matrices. A view looking along unit vector
`d` has rows `s = normalize(d × up)`, `s × d`, `−d` after subtracting
the view origin. For directional and single-view spot lights use +Y up,
or +X if `abs(d.y) > 0.99`. View-space distance along the axis is
`t = −z`.

| Light | Frame and clip coordinates (x, y, z, w) |
|---|---|
| Directional | Centre the view on the world-axis bounding box of all finite, in-scope mesh positions, including non-casters and excluding volumes and splats. Look along the world light direction. Let `r` be half the box diagonal times 65/64. Use `(x/r, y/r, 0.5 + t/(2r), 1)`. |
| Point | Subtract `worldLocation` and apply the linear part of `worldToFalloff`. Use six 90° square perspective views in this frame with `k = 1`. |
| Spot | Use the point light frame. Below a `cutOffAngle` of 1.4 radians look along the normalized transformed world direction with `k = 1/tan(cutOffAngle)`. At or above 1.4 use the point light cube. The spot factor still limits illumination to the cone. |

With a host camera, tighten the directional receiver box against the
eye's depth and side planes before computing its centre and radius.
Keep the full scope diagonal times 65/64 as the depth half-span around
that centre so off-screen geometry can cast into the visible area.
An infinite far plane imposes no constraint.

For perspective views the far distance is the extracted radius, the near
distance `n` is radius/4096 and `a = 4096/4095`. The clip vector is
`(k x, k y, a t − a n, t)`. The scaled falloff frame keeps the map aligned
with the radius and spot angle under nonuniform ancestor scale. A zero
extent, radius, single-view direction or cone angle gives no map.

Cube layers look along −Z, +Z, +X, −X, +Y, −Y in that order.
Use +Y up except on +Y and −Y, which use +Z and −Z respectively.
The first face containing the receiver wins, so Z wins ties over X
and X over Y. Each face is sampled independently.

### Depth and lookup

1. Transform a caster with `projection × (lightView × model)`. Clip to
   `0 ≤ z ≤ w` and `−w ≤ x,y ≤ w` before dividing by positive `w`.
   Test coverage at texel centres with the colour pass's 1/16-pixel
   vertex snapping (nearest, ties away from zero in bottom-up raster
   coordinates) and top-left rule. Interpolate `z/w` linearly from
   unsnapped screen positions.
2. Clear to 1 and keep the minimum depth using LESS. Add
   `max(abs(∂depth/∂x), abs(∂depth/∂y))` in texel units before clamping
   to [0, 1]. This is a slope scale of 1 with zero constant raster bias.
   Both renderers keep this forward convention for the light maps.
   [Camera depth](0119-reverse-z.md) runs in the opposite direction.
3. Transform the fragment's eye position with
   `projection × (lightView × inverse(cameraView))`. Reject faces outside
   the same closed clip volume or with nonpositive `w`. A receiver
   outside all faces is unshadowed. This rule leaves the light's
   ordinary attenuation, radius and cone tests intact.
4. On the selected face, let `texel = 2w / (1024 × length(row₀))`, where
   `row₀` is the first row of the face's 3 × 3 eye-to-clip linear part.
   If the fragment's geometric eye normal has length in (0.5, 2), move
   the eye position `texel` along it and transform again. A result with
   nonpositive `w` is unshadowed. The face does not change.
5. For divided coordinates `(X,Y,Z)`, the centre texel is
   `floor(1024 × (0.5 + X/2, 0.5 − Y/2))` from the top left, clamped
   to [0, 1023]. Compare the 3 × 3 block around it, clamping each index
   to the map edge. A texel occludes exactly when
   `Z − 2⁻²⁰ > storedDepth`; equality is lit. The occlusion is the
   number of occluding texels divided by 9.
6. At 1× and 4× MSAA, triangles use the interpolated pixel centre once
   per shaded primitive, including pixels covered only off-centre.
   All passing samples share that result. Coverage, colour-pass depth,
   blending and resolve keep their usual sample rules.

Multiply **only that light's** contribution (ambient, diffuse and
specular) by `1 − clamp(shadowIntensity, 0, 1) × occlusion` before
summing lights. Emission, alpha and
other lights are independent. Physical lighting applies the factor in
linear space before display encoding.

## Consequences

A GPU can use a depth texture array, slope-scaled depth bias and nine
texel loads per lookup. The fixed resolution bounds retained depth storage
at 192 MiB per view. Silhouettes blend over three texels in nine steps
instead of stepping in single texels. Slope bias and the normal offset
remove self-shadowing on curved and grazing receivers, and can separate
a shadow from a shallow contact by about one texel. Geometry closer than a positional light's near plane
cannot cast into that face.

## Related

- [CPU rasterizer](../../reference/examples/cpu-raster.md)
- [Pixel models](../../reference/spec-models/pixels.md)
- [ADR-0028, shadow visibility](0028-shadow-visibility-seam.md)
