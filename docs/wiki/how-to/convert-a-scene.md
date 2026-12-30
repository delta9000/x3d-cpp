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
writer omitted, or pass `--fail-on-loss` to get exit code 4 when there is any and
`--report loss.json` to get the [list as JSON](../reference/subsystems/cli-suite.md#loss-report). See the [VRML97 mapping table](../reference/subsystems/codecs-writers.md#vrml97-down-conversion)
for the conversion rules.

To send VRML97 text to stdout, specify the format without an output path.

```sh
x3d convert scene.x3d -f vrml97
```

Use `x3d convert scene.x3d -o scene.x3dv` for X3D ClassicVRML. The
[CLI reference](../reference/subsystems/cli-suite.md#convert) lists the
other output extensions and flags.

## When it stops with an error

| Message | Do |
|---|---|
| `failed to parse 'scene.x3d': ...` | Fix the scene at the line and column the message names |
| `conversion would lose ...` (exit code 4) | Correct the misspelt node or field, or pass `--allow-lossy` to write the file without that content |
| `cannot tell the output format from ...` | Use one of the extensions the message lists, or pass `-f` |

A `warning:` line does not stop the conversion, and neither does a `note:` that an
Inline still names a `.wrl` file. Convert that file too and change the url if your viewer
reads no VRML97. `x3d validate scene.x3d` lists
every problem in the scene at once.
