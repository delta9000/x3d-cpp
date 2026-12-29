---
title: "Lesson 6: Animation with ROUTEs"
summary: Connect a TimeSensor through interpolators to Transforms and Materials with ROUTEs to animate a world.
tags: [tutorial, x3d, browser, animation, events]
updated: 2026-12-23
related:
  - 05-lights-and-views.md
  - 07-interaction.md
hide: [toc]
---

# Lesson 6: Animation with ROUTEs

Nodes in X3D talk by sending events along ROUTEs: an output field of one node
feeds an input field of another. Animation is a chain of three nodes, a clock,
an interpolator and a target, joined by two ROUTEs. The nodes are already in
the editor; nothing moves until you wire them.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/06-animation.json" title="Lesson 6 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## The chain

| Node | Sends | Driven by |
|---|---|---|
| `TimeSensor` | `fraction_changed`, 0 to 1 over each `cycleInterval` seconds; with `loop="true"` it starts again | the passing of time |
| `PositionInterpolator` | `value_changed`: the point along `keyValue` for the fraction it received | `set_fraction` |
| `OrientationInterpolator` | a rotation | `set_fraction` |
| `ColorInterpolator` | a colour | `set_fraction` |
| `ScalarInterpolator` | a number | `set_fraction` |

An interpolator holds matching lists: `key` (fractions) and `keyValue` (one
value per key). Between keys it blends the two neighbours.

An `OrientationInterpolator` turns the short way round from one key to the next,
so a full spin needs keys less than half a turn apart. `Spin` has one every
quarter turn.

## Writing a ROUTE

```xml
<ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Path" toField="set_fraction"/>
```

Both ends name a node by its `DEF` and a field. The types must match: a
position goes to an SFVec3f field such as `translation`, a colour to an SFColor
field such as `diffuseColor`. `set_translation` is the input of an
inputOutput field `translation`, and `translation_changed` its output; for
inputOutput fields the bare name works too.

A ROUTE goes after both nodes it names. One that comes too early, names a
missing node or joins two different types is an error in the report.

Next: [Lesson 7: Sensors and interaction](07-interaction.md).
