---
title: "Lesson 4: Materials and textures"
summary: Make surfaces shine and fade, wrap an image around a box, tile it, and try a physically based metal.
tags: [tutorial, x3d, browser, material, texture]
updated: 2026-12-12
related:
  - 03-geometry.md
  - 05-lights-and-views.md
hide: [toc]
---

# Lesson 4: Materials and textures

`Appearance` decides how a surface looks. This lesson works with its three most
used parts: the material, an image texture, and a texture transform.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/04-appearance.json" title="Lesson 4 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## Material

| Field | Effect | Default |
|---|---|---|
| `diffuseColor` | The surface colour under light | `0.8 0.8 0.8` |
| `specularColor` | The colour of highlights | `0 0 0` (none) |
| `shininess` | 0 gives wide, soft highlights; 1 small, sharp ones | `0.2` |
| `emissiveColor` | Light the surface gives off itself; lit even in the dark | `0 0 0` |
| `transparency` | 0 solid to 1 invisible | `0` |

`PhysicalMaterial` describes a surface the way modern renderers and glTF do:
`baseColor`, `metallic` (0 for plastic or wood, 1 for metal) and `roughness`
(0 mirror-smooth to 1 matte).

## Textures

`ImageTexture` wraps an image around the geometry; `url` names the file,
relative to the scene. With a texture, `diffuseColor` multiplies the image, so
white shows it as it is. Each primitive has a fixed way of wrapping: a box puts
the whole image on each face.

`TextureTransform` moves the image across the surface before it is drawn:
`scale="3 3"` repeats it three times in each direction, `rotation` turns it and
`translation` slides it.

Next: [Lesson 5: Lights, viewpoints and the sky](05-lights-and-views.md).
