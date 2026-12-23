---
title: "Lesson 7: Sensors and interaction"
summary: Start an animation with a click, light a lamp on hover and drag a box with TouchSensor and PlaneSensor.
tags: [tutorial, x3d, browser, sensors, interaction, events]
updated: 2026-12-23
related:
  - 06-animation.md
  - 08-prototypes.md
hide: [toc]
---

# Lesson 7: Sensors and interaction

A pointing-device sensor turns what the user does with the mouse, pen or finger
into events. You will make a ball jump on a click, light a lamp while the
pointer is over it, and make a box draggable.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/07-interaction.json" title="Lesson 7 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## Which geometry a sensor watches

A sensor watches all the geometry in its parent group, its siblings and their
children. Put a `TouchSensor` in the same Transform or Group as the shape it
belongs to. While the pointer is over a sensor's geometry, the sensor takes
the drag instead of the camera.

A finger is a pointer that is over something only while it touches the screen:
press the geometry to see `isOver`.

## Sensors

| Node | Sends | When |
|---|---|---|
| `TouchSensor` | `isOver` (SFBool) | the pointer moves onto or off the geometry |
| | `isActive` (SFBool) | the button goes down or up over it |
| | `touchTime` (SFTime) | the button is released over it: a click |
| `PlaneSensor` | `translation_changed` (SFVec3f) | while dragging, the point in its local X-Y plane |
| `CylinderSensor`, `SphereSensor` | `rotation_changed` | while dragging, a turn about Y or about the centre |

## Starting a clock

A `TimeSensor` without `loop` runs one cycle from its `startTime`. Routing
`touchTime` to `set_startTime` starts that cycle at the moment of the click.

## Dragging

A drag sensor reports positions in its own coordinate system. If it sat inside
the Transform it moves, the ground would shift under it as it dragged. Put the
sensor beside the Transform, in a Group that holds both. Its `offset` is where
the next drag starts from: set it to the Transform's starting translation, and
leave `autoOffset` on so each drag carries on from the last.

```xml
<Group>
  <PlaneSensor DEF="Drag" offset="2 0 0"/>
  <Transform DEF="Slider" translation="2 0 0">…</Transform>
</Group>
```

Next: [Lesson 8: Prototypes](08-prototypes.md).
