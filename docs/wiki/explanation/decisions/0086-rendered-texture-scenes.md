---
title: "ADR-0086: A RenderedTexture's children are a separate scene in the render feed"
summary: "A RenderedTexture's children are extracted as their own scene, which the renderer draws into the texture on a schedule the runtime sets."
tags: [adr, rendered-texture, render-feed, consumer, x3d-4.1]
updated: 2026-12-23
related:
  - 0060-generated-cube-maps-local-frame.md
  - ../../reference/subsystems/extract-textures.md
  - ../../reference/subsystems/extract.md
---

# ADR-0086: A RenderedTexture's children are a separate scene in the render feed

## Status

Accepted (2026-12-02)

## Context

X3D 4.1 adds RenderedTexture (ISO/IEC 19775-1 v4.1 §18.4.7): a 2D texture
drawn at run time from the scene graph in its own `children` field, seen
through a Viewpoint among those children (else the bound Viewpoint), with an
optional Background and Fog there. `singleFrame`, `updateInterval` and
`enabled` decide when it is drawn; `url`, `replaceImage` and `maxNumberFrames`
let it save the images to files, and `isActive` reports that output.

The node sits in an Appearance, so every generic walk that follows all SFNode
and MFNode fields (render, light, LocalFog, pick and binding) reached the
children through the Shape that uses the texture. Their geometry would have been
drawn and picked at that Shape's position, their lights would have lit the main
scene, and their Viewpoint could have become the bound one. The 2026-11-08 UOM
also omits `children` and `enabled`; they are added as cited field additions
(`errata.py`).

## Decision

1. **A ref the consumer draws.** `matsys::refOf` maps RenderedTexture to
   `TextureRef::Source::Rendered` (appended to the enum) carrying
   `TextureRef::rendered` (node, width, height, depthMap). The SDK draws nothing,
   as for GeneratedCubeMapTexture (ADR-0060).
2. **The children are their own scene.** `rendered::isSceneField` marks
   RenderedTexture.`children`; the render, light, LocalFog, pick and binding
   walks do not follow it. `SceneExtractor` walks each RenderedTexture found in
   the scene (`rendered::collect`, nested ones included) as an extra root, on
   paths that start with the texture node, whose frame is the origin of the
   children. Those placements carry `RenderItem::renderedTexture`; lights,
   LocalFogs and projectors apply only within the scene they are in.
3. **Bindables there serve the texture.** The first X3DViewpointNode,
   X3DBackgroundNode, Fog and NavigationInfo among the children give
   `RenderedTextureDesc` its camera, background, fog and headlight. They never
   join a binding stack. Without a Viewpoint the texture is seen through the
   navigation layer's bound one (§18.4.7); without a Background it clears to
   transparent black; without a NavigationInfo the headlight is on.
4. **The schedule is a runtime System.** `RenderedTextureSystem` (attached by
   `attachStandardRuntime`) decides per tick whether the texture is drawn and
   whether that image may be saved, and sends `isActive`; a field write other
   than `isActive` re-arms a single frame and starts a new output series.
   `SceneExtractor::renderedTextures()` reads that decision. Without the System,
   an enabled texture draws every frame and offers no output.
5. **The host writes files.** `RenderedTextureDesc::output` names the candidate
   urls (numbered when `replaceImage` is FALSE) relative to the node's base
   url. Whether to write is the host's file-permission policy; the reference
   renderers draw the texture and do not write files.

## Consequences

- Consumers that draw every item must skip items with `renderedTexture` set
  (the reference renderers, x3d2svg and the glTF writer do).
  `sceneWorldBounds()` and `lights()` cover the main scene only;
  `lights(renderedTexture)` returns a texture scene's lights.
- A RenderedTexture is listed once however many Shapes use it, and nested
  textures come before the textures whose scenes use them, so drawing in list
  order makes every image available before it is sampled.
- Behaviour systems still reach the children (forEachNode), so animation,
  sensors other than pointing sensors, and ROUTEs inside a texture's scene run
  as anywhere else. Pointing sensors there cannot be picked, because the scene
  is not placed in the world.
- A Viewpoint in the texture's scene is placed by its Transform ancestors only;
  a Billboard or Layout frame above it is not applied.

## Related

- [ADR-0060: Generated Cube Maps and the Local Cube Frame](0060-generated-cube-maps-local-frame.md)
- [Texture, material and light extraction](../../reference/subsystems/extract-textures.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
