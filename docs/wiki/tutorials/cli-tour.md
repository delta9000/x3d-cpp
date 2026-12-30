---
title: Tour the x3d command line
summary: Convert, validate, simulate, drive, export, canonicalize and import one small scene with the x3d tool, without writing code.
tags: [tutorial, cli, getting-started]
updated: 2026-12-30
related:
  - ../reference/subsystems/cli-suite.md
  - first-scene.md
  - first-scene-c.md
---

# Tour the x3d command line

In this tutorial you take one small animated scene through the `x3d` tool:
convert it to another encoding, validate it, watch its behavior run, drive it
with input, export its geometry, write its canonical form, and import the
exported model back. You write no code.

You need the `x3d` tool. The quickest way is to [download a development
build](../how-to/get-the-tools.md) and put its `bin` folder on your `PATH`; then
go to [step 1](#1-write-the-scene).

To build it yourself, you need an x3d-cpp checkout, and a C++20 compiler, a C compiler, CMake 3.21 or
later, Ninja and `git` to build it. If you already ran the
[install](../how-to/build-and-install.md#install-the-c-library-and-the-tools),
run this in the checkout to put the tool on your `PATH`:

```sh
export PATH="$PWD/install/bin:$PATH"
```

Otherwise build the tool in the checkout, which takes about four minutes on four
cores, and put it on your `PATH`:

```sh
cmake --preset dev
cmake --build --preset dev --target x3d_cli
export PATH="$PWD/build:$PATH"
```

`PATH` changes only in this shell, so keep using it. `x3d --help` lists the
subcommands.

## 1. Write the scene

Make a working directory outside the checkout:

```sh
mkdir ~/x3d-tour
cd ~/x3d-tour
```

Save this as `spin.x3d` in it. The `TimeSensor` is a clock that repeats every
four seconds, the `OrientationInterpolator` turns the clock's fraction into a
rotation, and the two `ROUTE`s connect them to the box's `Transform`:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <Transform DEF="Spin">
      <Shape>
        <Appearance><Material diffuseColor="0.8 0.2 0.2"/></Appearance>
        <Box size="2 1 1"/>
      </Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="4" loop="true"/>
    <OrientationInterpolator DEF="Turn" key="0 0.5 1"
        keyValue="0 1 0 0  0 1 0 3.14159  0 1 0 6.28318"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Turn" toField="set_fraction"/>
    <ROUTE fromNode="Turn" fromField="value_changed" toNode="Spin" toField="rotation"/>
  </Scene>
</X3D>
```

## 2. Convert it to ClassicVRML

```sh
x3d convert spin.x3d -o spin.x3dv -f vrml
```

The command prints nothing on success. Open `spin.x3dv`:

```text
#X3D V4.0 utf8
PROFILE Interchange

DEF Spin Transform {
  children [
    Shape {
      appearance Appearance {
        material Material {
          diffuseColor 0.8 0.2 0.2
        }
      }
      geometry Box {
        size 2 1 1
      }
    }
  ]
}

DEF Clock TimeSensor {
  cycleInterval 4
  loop TRUE
}

DEF Turn OrientationInterpolator {
  key [ 0 0.5 1 ]
  keyValue [ 0 1 0 0 0 1 0 3.14159 0 1 0 6.28318 ]
}

ROUTE Clock.fraction_changed TO Turn.set_fraction
ROUTE Turn.value_changed TO Spin.rotation
```

It is the same scene in another encoding. `-f xml` and `-f json` select the
other two writers.

## 3. Validate it

```sh
x3d validate spin.x3d
```

```text
file:          spin.x3d
declared:      Interchange 4.0
profile fit:   Interchange
version fit:   3.0
valid:         yes

No diagnostics found.
```

Now break it. Copy the file to `broken.x3d` and change `toNode="Spin"` in the
last ROUTE to `toNode="Spinn"`. Validate the copy:

```sh
x3d validate broken.x3d
```

```text
file:          broken.x3d
declared:      Interchange 4.0
profile fit:   Interchange
version fit:   3.0
valid:         no

[route]
  error: ROUTE Turn.value_changed TO Spinn.rotation: no node is DEF'd as 'Spinn' (line 14)

Total: 1 diagnostic(s)
```

The exit status is 3 when there are diagnostics and 0 when there are none, so
a script can branch on it. `version fit` is the lowest X3D version whose nodes
and fields cover the scene; this one would also be valid as X3D 3.0. Add
`--json` for structured output.

## 4. Run the behavior

`sim` advances the scene's clock in steps called ticks and prints the fields
that changed. Run four ticks at two ticks per second and watch one field:

```sh
x3d sim spin.x3d --fps 2 --ticks 4 --watch Spin.rotation
```

```text
tick 0 (t=0.0000):
  Spin.rotation = 0 1 0 0
tick 1 (t=0.5000):
  Spin.rotation = 0 1 0 0.7853975
tick 2 (t=1.0000):
  Spin.rotation = 0 1 0 1.570795
tick 3 (t=1.5000):
  Spin.rotation = 0 1 0 2.3561926
```

The box turns by an eighth of a turn every half second, which matches the
four-second cycle. Leave out `--watch` to see every changed field, including
the TimeSensor outputs that drive the turn.

## 5. Drive it with input

`run` plays a scenario of timed input against the scene: pointer rays, button
presses, keys, viewer moves, or events sent straight to a field. Save this as
`stop.txt`. It switches the clock off at one second:

```text
fps 2
ticks 4
watch Spin.rotation
at 1 send Clock.enabled false
```

```sh
x3d run spin.x3d stop.txt
```

```text
{
  "scriptEngine": true, "scripts": 0, "physics": true,
  "routes": {"bound": 2, "rejected": 0},
  "initial": {"Spin.rotation": "0 0 1 0"},
  "ticks": [
    {"tick": 0, "t": 0.000000, "events": [["Clock.isActive", "true"], ["Clock.cycleCount", "0"], ["Clock.cycleTime", "0"], ["Clock.elapsedTime", "0"], ["Clock.time", "0"], ["Clock.fraction_changed", "0"], ["Turn.set_fraction", "0"], ["Turn.value_changed", "0 1 0 0"], ["Spin.rotation", "0 1 0 0"]], "changes": [["Spin.rotation", "0 1 0 0"]], "delta": [1, 0, 0, 0, 0, 0]},
    {"tick": 1, "t": 0.500000, "events": [["Clock.elapsedTime", "0.5"], ["Clock.time", "0.5"], ["Clock.fraction_changed", "0.125"], ["Turn.set_fraction", "0.125"], ["Turn.value_changed", "0 1 0 0.7853975"], ["Spin.rotation", "0 1 0 0.7853975"]], "changes": [["Spin.rotation", "0 1 0 0.7853975"]], "delta": [0, 0, 1, 0, 0, 0]},
    {"tick": 2, "t": 1.000000, "events": [["Clock.elapsedTime", "1"], ["Clock.time", "1"], ["Clock.fraction_changed", "0.25"], ["Turn.set_fraction", "0.25"], ["Turn.value_changed", "0 1 0 1.570795"], ["Spin.rotation", "0 1 0 1.570795"], ["Clock.enabled", "false"], ["Clock.isActive", "false"]], "changes": [["Spin.rotation", "0 1 0 1.570795"]], "delta": [0, 0, 1, 0, 0, 0]},
    {"tick": 3, "t": 1.500000, "events": [], "changes": [], "delta": [0, 0, 0, 0, 0, 0]}
  ],
  "feeds": [
  ]
}
```

`physics` is `false` if you built the tool yourself without `-DX3D_CPP_BUILD_PHYSICS=ON`. Read each
line of `ticks` from left to right:

- `events` lists every value delivered in that tick, in order: here the clock's
  outputs, then the interpolator's, then the box's rotation.
- `changes` lists the watched fields that changed.
- `delta` counts what a renderer would have to update: items added, items
  removed, then changed transforms, geometry, materials and skin poses. Tick 0
  adds the box, and ticks 1 and 2 move it.

At tick 2 the clock turns off, and at tick 3 nothing happens: the box has
stopped at a quarter turn. `feeds` stays empty because the scenario has no
`feed` line. `x3d run --help` lists every scenario line, including `click` for
pressing a TouchSensor by name.

## 6. Export the geometry

```sh
x3d extract spin.x3d -o spin.stl
```

```text
extract: 12 triangle(s) written to 'spin.stl'
```

A box is 12 triangles. The extension of the output file picks the format. STL
holds only triangles; name a `.glb` file and the glTF export keeps the material
and the animation too:

```sh
x3d extract spin.x3d -o spin.glb
```

```text
note: 1 Material(s) exported as metallic-roughness (specular and ambient colour lost): Material
extract: 1 node(s), 1 mesh(es), 1 material(s), 0 texture(s), 0 light(s), 0 camera(s), 1 animation(s), 12 triangle(s) written to 'spin.glb'
```

A `note:` names what the format cannot hold as it was. Open `spin.glb` in any glTF
viewer to see the box turn.

## 7. Write the canonical form

```sh
x3d canonicalize spin.x3d -o spin.canon.x3d
```

The command prints nothing on success. `spin.canon.x3d` is the same scene in X3D
Canonical Form, with a fixed DOCTYPE, single-quoted attributes and a fixed
attribute order. Two files that describe the same scene in different layouts
have the same canonical form, so you can compare them with `diff`. Here is the
line for the box:

```xml
        <Box containerField='geometry' size='2 1 1'/>
```

## 8. Import the model back

`import` goes the other way: it reads a mesh model and writes X3D. Feed it the
glTF file from step 6:

```sh
x3d import spin.glb -o back.x3d --stats
```

```text
backend: gltf
profile: Immersive
transforms: 2
shapes: 1
materials: 1
textures: 0 nodes, 0 files (0 reused, 0 re-encoded, 0 packed)
viewpoints: 0
lights: 0
humanoids: 0 (0 joints)
animations: 1 (1 interpolators, 2 routes)
```

`back.x3d` holds the box, its material and the turn, written the way glTF stores
them: the `Box` is now an `IndexedTriangleSet`, the `Material` a
`PhysicalMaterial`, and an extra `Transform` carries the animation. The
TimeSensor, the interpolator and the two ROUTEs are back.
`x3d import --list-backends` shows which model formats your build reads.

## What you did

You converted, validated, simulated, drove, exported, canonicalized and
imported a scene with seven subcommands. `x3d render` draws
[a picture of it](../how-to/draw-a-picture-of-a-scene.md). `x3d view` shows it
in the browser on Linux and macOS. The downloaded tools have the page it needs; from a checkout,
you build that page first.

## Next steps

- [CLI suite](../reference/subsystems/cli-suite.md) lists every option, the
  diagnostic categories and the loss rules for `convert`.
- [View a scene while you edit it](../how-to/view-a-scene-live.md) sets up
  `x3d view`, which reloads the page on every save.
- [Load, run and extract your first scene](first-scene.md) runs the same scene
  from a C++ program, and [Run your first scene from C](first-scene-c.md) from a
  C program.
- [Add a CLI command](../how-to/add-a-cli-command.md) shows how to add another.
