---
title: Draw a picture of a scene
summary: Use `x3d render` to see a scene without a window, from any viewpoint, at any time and after a click.
tags: [how-to, cli, rendering]
updated: 2026-12-29
related:
  - ../reference/subsystems/cli-suite.md
  - ../reference/examples/cpu-raster.md
  - view-a-scene-live.md
---

# Draw a picture of a scene

`x3d render` writes a PNG and needs no display or GPU, so it works in a script,
in CI and for an agent. Save this as `button.x3d`:

```xml
<X3D profile="Immersive" version="4.0">
  <Scene>
    <Viewpoint DEF="Front" description="The front" position="0 0 6"/>
    <Viewpoint DEF="Back" position="0 0 6" orientation="0 1 0 3.14159"/>
    <Transform DEF="Pad">
      <TouchSensor DEF="Button"/>
      <Shape>
        <Appearance><Material DEF="Paint" diffuseColor="1 0 0"/></Appearance>
        <Box/>
      </Shape>
    </Transform>
    <TimeSensor DEF="Fade" startTime="-10"/>
    <ColorInterpolator DEF="Mix" key="0 1" keyValue="1 0 0 0 1 0"/>
    <ROUTE fromNode="Button" fromField="touchTime" toNode="Fade" toField="startTime"/>
    <ROUTE fromNode="Fade" fromField="fraction_changed" toNode="Mix" toField="set_fraction"/>
    <ROUTE fromNode="Mix" fromField="value_changed" toNode="Paint" toField="diffuseColor"/>
  </Scene>
</X3D>
```

## 1. Look at it

```sh
x3d render button.x3d -o front.png
```

```text
front.png: 640x480 at 0 s, from Viewpoint Front 'The front'; 1 of 1 shape in view, covering 17.5% of the picture
```

Choose another view with `--viewpoint Back`, `--from "4 3 5" --to "0 0 0"`,
`--frame Pad`, which backs away until that node fills the picture, or `--fit`,
which does the same for the whole scene.

## 2. Find out why a picture is empty

```sh
x3d render button.x3d -o back.png --viewpoint Back
```

```text
back.png: 640x480 at 0 s, from Viewpoint Back; 0 of 1 shape in view, covering 0.0% of the picture
empty picture: the one shape is behind the camera
empty picture: the camera is at 0 0 6 looking along 0 0 1; the shapes lie between -1 -1 -1 and 1 1 1
```

The exit code is 3, so a script can test for it. The
[reference](../reference/subsystems/cli-suite.md#pictures) lists every reason.

## 3. Click, then look

Put the click in a scenario, `press.txt`:

```text
at 0.1 click Button
```

```sh
x3d render button.x3d -o pressed.png --scenario press.txt --time 2
```

```text
click Button at 0.500 0.500: Button
pressed.png: 640x480 at 2 s, from Viewpoint Front 'The front'; 1 of 1 shape in view, covering 17.5% of the picture
```

The box in `pressed.png` is green. Without the click it stays red. `x3d run button.x3d press.txt` plays the same
scenario and prints every event of the click. `x3d run --help` lists the other
input a scenario can hold.

To click what you see in a picture rather than a named node, give its position:
`at 0.1 click 0.5 0.5` presses the middle. A click always goes through the view
the scene itself has, not one chosen with an option.
