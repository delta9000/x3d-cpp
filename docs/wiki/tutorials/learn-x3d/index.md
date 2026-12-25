---
title: Learn X3D in the browser
summary: Eleven lessons that teach X3D by editing scenes in a live editor beside the running world, from a first shape to Scripts, Inlines and animated characters.
tags: [tutorial, x3d, browser, playground]
updated: 2026-12-25
related:
  - 01-shapes.md
  - ../../reference/examples/web.md
---

# Learn X3D in the browser

These lessons teach X3D, the ISO standard for 3D worlds on the web, by changing
real scenes. Each lesson page holds a live editor: the X3D source beside the
running world. Every edit reloads the world within a moment, and the exercises
under the editor tick themselves off as the world meets them. On a phone the
world is on top, with Code and Exercises tabs under it.

You need a browser with WebGPU and nothing else: a recent Chrome, Edge or
Safari, or Firefox on Windows or macOS. The world runs on the x3d-cpp runtime compiled to WebAssembly and
draws with WebGPU. Where the browser has no WebGPU, the view says so and the
editor and its report still work.

## How the editor works

| Part | What it does |
|---|---|
| Source pane | The scene in the XML encoding. Your edits are kept in the browser, per lesson. Tab indents; Esc then Tab leaves the editor |
| View | Drag to orbit, scroll to zoom, right-drag to pan, Page Down for the next viewpoint. On a touch screen one finger orbits and two fingers zoom and pan. View all brings the whole world back into sight |
| Status chip | Valid, or the count of errors and warnings. A scene that does not parse leaves the last good world running |
| Report | Each error or warning, and each file that did not load. A message that names a line marks it in the margin; press the message to go there |
| Console | What the world's Scripts print with `Browser.print`, and the errors they raise |
| Exercises | The lesson's tasks, each with a hint. A task that is done stays ticked while you go on editing |
| Solution | Shows a finished scene without ticking anything; My version brings yours back |
| Reset | Goes back to the starting scene and clears the ticks. Undo reset, until your next edit, brings both back |
| Open in a window | The same lesson in a full-size tab |

## Lessons

| Lesson | You will learn |
|---|---|
| [1. Shapes](01-shapes.md) | The X3D file, `Shape`, geometry nodes, `Material`, `Text` |
| [2. Transforms](02-transforms.md) | Moving, turning and scaling, and nesting one Transform in another |
| [3. Your own geometry](03-geometry.md) | `IndexedFaceSet`: points, faces, winding and colour per face |
| [4. Materials and textures](04-appearance.md) | Shine, transparency, image textures, `TextureTransform`, `PhysicalMaterial` |
| [5. Lights, viewpoints and the sky](05-lights-and-views.md) | The headlight, light nodes, several viewpoints, `Background` |
| [6. Animation with ROUTEs](06-animation.md) | `TimeSensor`, interpolators and ROUTEs: the event model |
| [7. Sensors and interaction](07-interaction.md) | `TouchSensor`, `PlaneSensor`, and starting animations on a click |
| [8. Prototypes](08-prototypes.md) | Your own node types with `ProtoDeclare` and `ProtoInstance` |
| [9. Scripts](09-scripts.md) | ECMAScript in a `Script` node: fields, event functions, `initialize` |
| [10. Inlines and reuse](10-inlines.md) | `DEF`/`USE`, `Inline`, and `IMPORT`/`EXPORT` between files |
| [11. Characters with H-Anim](11-characters.md) | Humanoid joints, segments and sites, `HAnimMotion`, and a skinned figure walking |

The playground without a lesson is an editor with one box in it:
<a href="../../viewer/playground.html" target="_blank" rel="noopener">open the X3D playground</a>.

To run the lessons from a checkout, build the site with the viewer
([emsdk](../../how-to/view-a-scene-live.md#1-build-the-viewer-and-the-tool) needed)
and open <http://localhost:8000/tutorials/learn-x3d/>. `mise run docs` alone
serves the pages without the editors.

```sh
mise run pages-site
python3 -m http.server -d _site
```

## Related

- [Browser viewer](../../reference/examples/web.md): the playground page, its modules and how the lessons are tested.
