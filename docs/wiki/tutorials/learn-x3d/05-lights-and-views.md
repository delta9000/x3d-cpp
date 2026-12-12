---
title: "Lesson 5: Lights, viewpoints and the sky"
summary: Turn off the headlight, light a scene with directional and point lights, add viewpoints and colour the sky.
tags: [tutorial, x3d, browser, lighting, viewpoint, background]
updated: 2026-12-12
related:
  - 04-appearance.md
  - 06-animation.md
hide: [toc]
---

# Lesson 5: Lights, viewpoints and the sky

Every world so far has been lit by the headlight, a light attached to the
camera. Here you switch it off, light the scene yourself, add a second camera
position and change the sky.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/05-lights-and-views.json" title="Lesson 5 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## Lights

| Node | Shines | Main fields |
|---|---|---|
| `DirectionalLight` | Parallel rays from far away, like the sun | `direction`, `color`, `intensity` |
| `PointLight` | Every way from one point, like a bulb | `location`, `radius`, `attenuation` |
| `SpotLight` | A cone from one point | `location`, `direction`, `cutOffAngle`, `beamWidth` |

`NavigationInfo` holds `headlight`, and also `type`, the ways the user may move:
`"EXAMINE"` orbits the world, `"WALK"` and `"FLY"` move through it.

## Viewpoints and the background

A world may hold many `Viewpoint`s. The first one in the file is where the user
starts; Page Down and Page Up step through the rest in the view, and the
playground lists them by `description`. `orientation` is a rotation, like a
Transform's: with none, a viewpoint looks along −Z.

`Background` paints what lies beyond all geometry: `skyColor` and `groundColor`
as one colour, or as bands with `skyAngle` and `groundAngle`, or six images.

Next: [Lesson 6: Animation with ROUTEs](06-animation.md).
