---
title: "Lesson 2: Transforms"
summary: Move, turn and scale shapes with Transform, and nest one Transform in another so children follow their parent.
tags: [tutorial, x3d, browser, transform]
updated: 2026-12-23
related:
  - 01-shapes.md
  - 03-geometry.md
hide: [toc]
---

# Lesson 2: Transforms

A `Transform` places its children: it moves, turns and scales everything inside
it. Three shapes start in a row; you will lift, turn and squash them, then give
one a moon.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/02-transforms.json" title="Lesson 2 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## Transform fields

| Field | Value | Default |
|---|---|---|
| `translation` | x y z in metres | `0 0 0` |
| `rotation` | axis x y z, then an angle in radians | `0 0 1 0` |
| `scale` | a factor along x, y and z | `1 1 1` |
| `center` | the point rotation and scale act about | `0 0 0` |

Angles are radians: 90° is 1.5708, 180° is 3.1416. A positive angle turns
counter-clockwise when the axis points at you.

## Order and nesting

A Transform scales first, then rotates, then translates. A Transform inside
another works in its parent's space: the inner one moves relative to the outer,
and moving the outer one carries the inner one with it. This is how a moon
follows its planet, a wheel its car, or a hand its arm.

```xml
<Transform translation="0 2 0">      <!-- the planet, 2 m up -->
  <Shape>…</Shape>
  <Transform translation="3 0 0">    <!-- its moon, 3 m to the planet's right -->
    <Shape>…</Shape>
  </Transform>
</Transform>
```

`Group` is a Transform without the transform: it only gathers children.

Next: [Lesson 3: Your own geometry](03-geometry.md).
