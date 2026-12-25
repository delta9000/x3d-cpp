---
title: Convert a scene
summary: Write an X3D or VRML97 scene in the format your viewer needs.
tags: [how-to, cli, convert, vrml97, x3dv, classicvrml, json]
updated: 2026-12-25
related:
  - ../reference/subsystems/cli-suite.md
  - ../reference/subsystems/codecs-writers.md
---

# Convert a scene

Run `x3d` from a shell where it is on your PATH. The examples assume
`scene.x3d` is in the current directory. Input format is detected automatically.

To write a VRML97 file for a VRML97 viewer, give the output path a `.wrl`
extension.

```sh
x3d convert scene.x3d scene.wrl
head -n 1 scene.wrl
```

The first line is `#VRML V2.0 utf8`. Check stderr for any content the
writer omitted. See the [VRML97 mapping table](../reference/subsystems/codecs-writers.md#vrml97-down-conversion)
for the conversion rules.

To send VRML97 text to stdout, specify the format without an output path.

```sh
x3d convert scene.x3d -f vrml97
```

Use `x3d convert scene.x3d -o scene.x3dv` for X3D ClassicVRML. The
[CLI reference](../reference/subsystems/cli-suite.md#convert) lists the
other output extensions and flags.
