---
title: "ADR-0108: Cube maps are fixed to the world axes"
summary: "Every cube map reads Figure 34.1's axes as world axes; the lookup direction is the generator's vector, else authored 3D coordinates, else the reflection vector, then the 3D texture transform; generated cubes are drawn along the world axes."
tags: [adr, cube-map, environment-texture, render-feed, consumer]
updated: 2026-12-07
related:
  - 0060-generated-cube-maps-local-frame.md
  - 0059-cube-map-images-through-texture-decode.md
  - ../../reference/subsystems/extract-textures.md
  - ../../reference/c-api/index.md
---

# ADR-0108: Cube maps are fixed to the world axes

## Status

Accepted. Supersedes the local cube frame of
[ADR-0060](0060-generated-cube-maps-local-frame.md) and its rule for where a
generated cube is drawn from; its descriptor and NEXT_FRAME_ONLY rules stand.

## Context

§34.2.4 says a cube map is indexed by "a direction vector from the local
origin" and §34.2.2 names CAMERASPACEREFLECTIONVECTOR as the usual generator
without making it a default. It does not say which frame the Figure 34.1 axes
belong to.

ADR-0060 fixed each cube to its geometry's local frame. That made a static
environment turn with the object that reflects it: a rotating teapot spun its
own sky. It also left three things undefined: authored TextureCoordinate3D/4D
directions, TextureTransform3D on the direction, and a generated cube shared by
two Shapes placed differently, which ADR-0060 drew along the first Shape's axes
and so showed the wrong faces to the second.

## Decision

- **Frame.** The Figure 34.1 axes of every cube map (composed, image or
  generated) are the world axes.
- **Lookup direction** (`extract::cubeLookupDirection`), first that applies:
  1. The geometry's TextureCoordinateGenerator vector. Eye-space modes
     (CAMERASPACENORMAL, CAMERASPACEPOSITION, CAMERASPACEREFLECTIONVECTOR,
     COORD-EYE, NOISE-EYE, SPHERE-REFLECT) are carried to world by the inverse
     view rotation. Object-space modes are used as they are.
  2. The authored TextureCoordinate3D or TextureCoordinate4D (s, t, r)
     (`MeshData::texcoords3`), used as it is, so the texture turns with the
     geometry as authored coordinates do on a 2D texture.
  3. The camera-space reflection vector carried to world.

  `TextureRef::texture3DMatrix` (TextureTransform3D or
  TextureTransformMatrix3D, now set for `Source::Cube` refs) applies last.
- **Generated cubes.** `SceneExtractor::generatedCubeMaps()` lists each sampled
  GeneratedCubeMapTexture with its world origin, its users and whether to draw
  it this frame. The origin is that of the first EnvironmentLight using the
  cube, else the local origin of its first user placement (lowest
  `RenderItemId`). The consumer draws the six faces along the world axes,
  without the users.
- **EnvironmentLight.** A generated cube is sampled with world directions. A
  composed or image cube keeps the light's environment frame (`rotation`).

## Consequences

**Positive:**

- A static environment stays put while objects turn or the camera moves.
- A generated cube shared by several Shapes shows each of them the right
  faces, and the faces drawn for an EnvironmentLight and for a Shape agree.
- Authored 3D coordinates and 3D texture transforms index cube maps.
- The C feed carries all of it: `x3d_session_generated_cube_maps` and
  `x3d_mesh_texcoord_set3_at`.

**Trade-offs / costs:**

- A scene that relied on the local frame (a cube rotated with its Transform)
  now needs a TextureTransform3D or authored coordinates to turn the cube.
- A generated cube is drawn from one origin, so Shapes far from it reflect the
  surroundings as seen from there.

## Related

- [ADR-0060: Generated Cube Maps and the Local Cube Frame](0060-generated-cube-maps-local-frame.md)
- [ADR-0059: Cube-Map Images Through the Texture Decode Seam](0059-cube-map-images-through-texture-decode.md)
- [Texture, Material, and Light Extraction](../../reference/subsystems/extract-textures.md)
