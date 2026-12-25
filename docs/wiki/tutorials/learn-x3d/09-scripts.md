---
title: "Lesson 9: Scripts"
summary: Write ECMAScript in a Script node to count clicks, pick random colours, greet the user and build your own interpolator.
tags: [tutorial, x3d, browser, script, ecmascript]
updated: 2026-12-12
related:
  - 08-prototypes.md
  - 10-inlines.md
hide: [toc]
---

# Lesson 9: Scripts

When interpolators and sensors are not enough, a `Script` node runs code.
The editor's `Counter` script counts clicks on the box and writes the count
into a Text node. Click the box and watch the console under the report.

<iframe class="x3d-playground" src="../../../viewer/playground.html?lesson=../tutorials/learn-x3d/scenes/09-scripts.json" title="Lesson 9 editor" loading="lazy" style="width:100%;height:640px;border:1px solid #2c2f35;border-radius:8px"></iframe>

## A Script's fields

A Script declares its fields like a prototype interface, and its code sits in a
CDATA section that starts with `ecmascript:`.

| Field kind | In the code |
|---|---|
| `inputOnly` | A function of the same name runs on each event: `function touched(value, time)` |
| `outputOnly` | Assign to it to send an event: `label = new MFString('hi');` |
| `initializeOnly` | A variable that keeps its value between calls |
| `inputOutput` | A variable: an event that arrives updates it, and assigning to it sends an event |

`initialize()` runs once when the world loads, before any event arrives.

## Values

Fields hold X3D values, made with constructors named after their types:
`new SFColor(r, g, b)`, `new SFVec3f(x, y, z)`, `new SFRotation(x, y, z, angle)`,
`new MFString('a', 'b')`. Numbers (SFFloat, SFInt32, SFTime) and SFBool are
plain JavaScript values.

## The console and errors

`Browser.println(text)` writes a line to the console under the view. A function
that throws, such as one that calls something undefined, writes the error
there too and the world keeps running. A Script that does not compile is an
error in the report, with the engine's message.

Next: [Lesson 10: Inlines and reuse](10-inlines.md).
