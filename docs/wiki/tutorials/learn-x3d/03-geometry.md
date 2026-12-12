---
title: "Lesson 3: Your own geometry"
summary: Build a pyramid face by face with IndexedFaceSet, Coordinate and Color.
tags: [tutorial, x3d, browser, geometry]
updated: 2026-12-12
related:
  - 02-transforms.md
  - 04-appearance.md
hide: [toc]
---

# Lesson 3: Your own geometry

Boxes and spheres only go so far. `IndexedFaceSet` builds any shape from a list
of points and a list of faces. The pyramid in the editor is missing its floor.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/03-geometry.json" title="Lesson 3 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## Points and faces

| Part | Holds |
|---|---|
| `<Coordinate point="…">` | The corners, three numbers each. They are numbered from 0 in order |
| `coordIndex` | Faces as lists of corner numbers, each face ended by `-1` |
| `<Color color="…">` | Colours, used per corner or, with `colorPerVertex="false"`, per face |

The pyramid's corners are numbered like this:

| Number | Point | Where |
|---|---|---|
| 0 | `-1 0 -1` | back left |
| 1 | `1 0 -1` | back right |
| 2 | `1 0 1` | front right |
| 3 | `-1 0 1` | front left |
| 4 | `0 1.5 0` | apex |

## Which side is the front

A face's corners go counter-clockwise when you look at its front. By default
(`solid="true"`) only the front is drawn, so a face listed in the wrong order
disappears. The floor, `0 1 2 3`, runs counter-clockwise seen from below.
Set `solid="false"` to draw both sides of every face.

Next: [Lesson 4: Materials and textures](04-appearance.md).
