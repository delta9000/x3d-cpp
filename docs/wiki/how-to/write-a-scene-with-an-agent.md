---
title: Write a scene with an agent
summary: The check loop and the X3D rules an AI agent needs to write a scene that works, with the x3d command line alone.
tags: [how-to, cli, agent, authoring, validate]
updated: 2027-01-02
related:
  - draw-a-picture-of-a-scene.md
  - x3drc-mcp-agent.md
  - ../reference/subsystems/cli-suite.md
  - ../reference/subsystems/validation.md
---

# Write a scene with an agent

An agent, or a person, can write a scene as text and find out whether it works from the `x3d` command
alone. No window, browser or GPU is needed. Give the agent this page, the
[node reference](../reference/nodes/index.md) and the `x3d` binary, which
is [ready to download](get-the-tools.md). To change a scene that is already
running, [connect an MCP agent](x3drc-mcp-agent.md) instead.

## 1. Write the scene

Save this as `lamp.x3d`. A click on its button turns the lamp blue, and the next one turns it back.
It has a mistake that is easy to make:

```xml
<X3D profile="Immersive" version="4.0">
  <Scene>
    <Viewpoint DEF="Front" description="Front" position="0 0 6"/>
    <Shape>
      <Appearance><Material DEF="Glow" diffuseColor="1 0.8 0.3"/></Appearance>
      <Sphere/>
    </Shape>
    <Transform translation="0 -1.6 0">
      <TouchSensor DEF="Button" description="Press me"/>
      <Shape>
        <Appearance><Material diffuseColor="0.8 0.1 0.1"/></Appearance>
        <Box size="1 0.4 1"/>
      </Shape>
    </Transform>
    <Script DEF="Switcher">
      <field name="pressed" type="SFTime" accessType="inputOnly"/>
      <field name="blue" type="SFBool" accessType="initializeOnly" value="false"/>
      <field name="color" type="SFColor" accessType="outputOnly"/>
      <![CDATA[ecmascript:
        function onPressed(time) {
          blue = !blue;
          color = blue ? new SFColor(0, 0, 1) : new SFColor(1, 0.8, 0.3);
        }
      ]]>
    </Script>
    <ROUTE fromNode="Button" fromField="touchTime" toNode="Switcher" toField="pressed"/>
    <ROUTE fromNode="Switcher" fromField="color" toNode="Glow" toField="diffuseColor"/>
  </Scene>
</X3D>
```

## 2. Validate it, and read the hints

```sh
x3d validate lamp.x3d
```

The report ends with:

```text
Hints (valid, but probably not what you meant):
  Script input 'pressed' has no function of the same name, so its events do nothing; the program has onPressed() (DEF 'Switcher', line 15)
```

Diagnostics are mistakes in the text, and make the exit code 3. Hints name what is valid but has no
effect, and do not. Clear both: rename `onPressed` to `pressed`. `--json` gives the same report with
`diagnostics` and `hints` as lists.

## 3. Look at it

```sh
x3d render lamp.x3d -o front.png
```

```text
front.png: 640x480 at 0 s, from Viewpoint Front 'Front'; 2 of 2 shapes in view, covering 11.1% of the picture
```

Read the picture, not only the report. An empty one exits 3 and says why.
[Draw a picture of a scene](draw-a-picture-of-a-scene.md) has the other views, such as
`--viewpoint`, `--from` with `--to`, and `--frame NODE` for one object. Look from the side as
well, where shapes that float or stand in each other show:

```sh
x3d render lamp.x3d -o side.png --from "6 0 0"
```

## 4. Use it

Put what a visitor does in a scenario, `press.txt`:

```text
at 0.5 click Button
```

Then draw the moment after, and list the events:

```sh
x3d render lamp.x3d -o pressed.png --scenario press.txt --time 1
x3d run lamp.x3d press.txt
```

The sphere in `pressed.png` is blue. In the output of `run`, `touchTime` of `Button` and `color` of
`Switcher` have a value just after the click. When a chain stops halfway, the last field with an event is where to look.
`x3d run --help` lists the other input: keys, drags, moving the viewer and sending an event to a field.

## Rules that a scene often breaks

| Subject | Rule |
|---|---|
| Units | Metres, seconds, and radians for every angle: 90° is 1.5708 |
| Axes | Y is up. A Viewpoint without `orientation` looks along -Z, so it belongs at positive Z |
| Origin | Box, Sphere, Cylinder and Cone are centred on their own origin; a Cylinder and a Cone stand along Y. To rest a Box of height 1 on the ground, move it up 0.5 |
| Uniform scale | Three numbers: `scale="2 2 2"` |
| Colours | 0 to 1 per channel, not 0 to 255 |
| Shapes | A shape is lit only with a Material in an Appearance. Without one it is plain white |
| Winding | Vertices run counter-clockwise seen from the front. The back is not drawn unless `solid="false"` |
| Coplanar faces | Two faces in one plane flicker. Leave a gap of a millimetre |
| String lists | Quotes inside the attribute: `string='"First line" "Second line"'`, `url='"wood.png"'` |
| DEF and USE | A DEF comes before every ROUTE that names it, and before every USE unless the file declares 4.1 |
| Sensors | A TouchSensor or drag sensor reacts to the shapes in the node that holds it. Put both in one Transform |
| Running clock | `loop="true"` on a TimeSensor that runs always. For one that starts on a click, route `touchTime` to `startTime` and give it a `startTime` of minus its `cycleInterval`, such as `startTime="-2"`; with the default 0 it also plays once when `x3d` starts the scene |
| Full turn | An OrientationInterpolator takes the short way round. Give a key every quarter turn: `key="0 0.25 0.5 0.75 1"` |
| Script inputs | The function has the name of the `inputOnly` field. Assigning to an `outputOnly` field sends it |
| Particles | Gravity and wind move only particles with a `mass`; the emitter's default is 0 |
| Viewer position | `viewer` in a scenario and `--move` in `x3d sim` are relative to the bound Viewpoint |

## Look up a node

`docs/wiki/reference/nodes/<Component>/<Node>.md` lists each field with its type, default and allowed
values, and what x3d-cpp leaves out. The build writes these pages:
`uv run python scripts/conformance_view.py generate`. The [lessons](../tutorials/learn-x3d/index.md)
have a small working scene for each subject, in `docs/wiki/tutorials/learn-x3d/scenes/`.
