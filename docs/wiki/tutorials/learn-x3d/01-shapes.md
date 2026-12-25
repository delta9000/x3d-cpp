---
title: "Lesson 1: Shapes"
summary: Read an X3D file, then change a Box, its colour, and add a Cone and some Text in the live editor.
tags: [tutorial, x3d, browser, geometry, material]
updated: 2026-12-25
related:
  - index.md
  - 02-transforms.md
hide: [toc]
---

# Lesson 1: Shapes

An X3D world is a tree of nodes written as XML elements. This lesson starts with
the smallest useful world, one blue box, and ends with three shapes and a label.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/01-shapes.json" title="Lesson 1 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## The file

| Element | Role |
|---|---|
| `<X3D profile="Immersive" version="4.0">` | The document. The profile names the set of nodes the world uses; Immersive covers every lesson in this series |
| `<Scene>` | Holds the world's nodes |
| `<Viewpoint>` | Where the camera starts. `position="4 3 6"` puts it up, to the right and in front of the origin; `orientation` turns it to look back at the origin. Without an `orientation` a camera looks towards −Z |
| `<Shape>` | One visible object: an appearance and a geometry |

X3D is right-handed and measured in metres: +X points right, +Y up, and +Z out
of the screen towards you.

## Shape, Appearance, geometry

A `Shape` holds one geometry node and one `Appearance`. The `Appearance` holds a
`Material`, which sets how the surface takes light.

| Geometry node | Main fields |
|---|---|
| `Box` | `size`: width, height, depth |
| `Sphere` | `radius` |
| `Cone` | `bottomRadius`, `height` |
| `Cylinder` | `radius`, `height` |
| `Text` | `string`: one or more quoted strings; a `FontStyle` child sets `size` and `justify` |

Colours are three numbers from 0 to 1 for red, green and blue: `1 0 0` is red,
`1 1 1` white. `DEF="Paint"` gives a node a name; later lessons use names to
reach nodes, and the exercises use them to check your work.

A field you leave out takes its default value: `<Box/>` is a 2 m cube, and
`<Sphere/>` has a radius of 1.

## Try it

Work through the exercises under the editor. Shapes you add sit at the origin,
inside one another; the next lesson moves them apart.

If the status chip turns red, read the report under the view. A misspelt
element name is a warning (the node is kept but ignored); a tag left open stops
the file parsing. The margin marks the line each message names; press the
message to go there.

Next: [Lesson 2: Transforms](02-transforms.md).
