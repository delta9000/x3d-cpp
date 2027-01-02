---
title: Architecture
summary: How x3d-cpp fits together, from the generated nodes to the programs that draw and control a scene.
tags: [explanation, architecture]
updated: 2026-12-25
related:
  - tick-model.md
  - seams.md
  - x3drc.md
  - external-script-hosts.md
---

# Architecture

x3d-cpp loads X3D scenes, runs their behaviour and describes what to draw. It does
not draw. The program that embeds it, called the host, supplies time, input and files
and renders the result.

```mermaid
flowchart TB
    FILES["X3D, VRML and JSON files<br/>glTF, BVH, splats"] --> READ["Readers and importers"]
    UOM["X3D 4.1 object model"] --> GEN["Python generator"] --> NODES["Generated nodes and reflection"]
    NODES --> DOC
    READ --> DOC["Document"]
    DOC --> WRITE["Writers"]
    DOC --> CTX["Execution context:<br/>Systems and events"]
    CTX --> EXTRACT["Extraction:<br/>snapshot and deltas"]
    EXTRACT --> CPP["C++ SDK"]
    EXTRACT --> CABI["C ABI"]
    CPP --> INTREE["Hosts built in this source tree"]
    CABI --> OUT["All other hosts: desktop browser,<br/>web viewer, Rust, Python"]
    CTX <--> X3DRC["X3DRC server"] <--> CLIENTS["Programs in other processes"]
    BACK["Backends and host callbacks:<br/>files, images, fonts, scripts, sound, physics"] -.-> CTX
    BACK -.-> EXTRACT
```

## From file to picture

| Stage | What it does | Details |
|---|---|---|
| Generated nodes | A Python generator reads the X3D 4.1 object model and writes one C++ class per node, with reflection and a factory. The output is committed and never edited by hand | [Generator](../reference/subsystems/generator.md), [Generated bindings](../reference/subsystems/generated-bindings.md) |
| Document | Readers for XML, ClassicVRML, VRML97 and JSON build one document of nodes, DEF names, ROUTEs and prototypes. Writers save it in any of those encodings | [Readers](../reference/subsystems/parse-readers.md), [Writers](../reference/subsystems/codecs-writers.md), [Mesh import](../reference/subsystems/asset-import.md) |
| Execution | `X3DExecutionContext` holds the running scene. Each tick runs the Systems (timers, sensors, animation, scripts, physics, sound), delivers events along ROUTEs, then updates transforms and bounds | [Tick model](tick-model.md), [Execution context](../reference/subsystems/execution-context.md), [Event cascade](../reference/subsystems/event-cascade.md) |
| Extraction | `SceneExtractor` lists everything to draw once, then only the changes after each tick. Shapes that use the same geometry share one mesh | [Extraction pipeline](../reference/subsystems/extract.md) |
| Host | Uploads and draws, and owns the window, threads and clock | [Native host contract](../reference/native-host-contract.md) |

`RuntimeSession` holds a document, its context and its extractor together, and is the
usual way in.

## Ways to use the runtime

| Program | Interface | Why |
|---|---|---|
| C++ code built in this source tree | [C++ SDK](../reference/subsystems/sdk-facade.md), `include/x3d/` | Full access to typed nodes. Not installed, and no binary compatibility |
| Any other host: C, Rust, Python, a browser through WebAssembly | [C ABI](../reference/c-api/index.md), `adapters/c_api` | One versioned interface that `cmake --install` provides |
| A program in another process or language | [X3DRC](x3drc.md), `adapters/x3drc` | Reads, watches and changes a running scene under access rules |
| Shell scripts and CI | [The `x3d` command](../reference/subsystems/cli-suite.md) | Validates, converts, imports and simulates files |

The C++ runtime defines the behaviour, and the C ABI only passes data in and out
([ADR-0122](decisions/0122-api-roles.md)). A Java Script program runs in its own
process and joins the event cascade over the same wire as X3DRC
([External Script hosts](external-script-hosts.md)).

The [desktop browser](../reference/desktop-browser.md) in `apps/browser` is a program for
users, built on the C ABI and the wgpu renderer. The repository also holds example
renderers, which are starting points and not products: a CPU rasterizer that serves as the reference picture, WebGPU and WebGL2 for browsers,
wgpu for native programs, OpenGL and SVG
([Examples](../reference/examples/index.md)).

## What stays outside the core

The runtime has no renderer, starts no thread and reads no clock. Files, images,
fonts, script engines and physics engines reach it through callbacks and interfaces,
and the implementations in this repository are optional libraries. The exceptions are
the default file resolvers, which open local files under the scene's directory
([Seams, ports and backends](seams.md)).

Scenes and assets are treated as hostile input: size, depth, time and file paths are
limited while loading and running
([Parse readers](../reference/subsystems/parse-readers.md)).

Extensions that are not X3D live in `runtime/ext/`, are off by default, and are
never included by core code ([ADR-0001](decisions/0001-ext-firewall.md)).

## Runtime layers

Each directory under `runtime/` belongs to one layer, and a file includes only
its own layer or lower ones:

| Layer, low to high | Directories |
|---|---|
| base | `math` |
| document | the `runtime/` root, `codecs`, `parse`, `dis` |
| geometry | `geometry`: mesh building, bounds, NURBS, text layout and the render item types |
| scene | `scene` |
| behavior | `events`, `hanim`, `physics`, `sound`, `script` |
| extract | `extract` |
| backends | `io`, `import` |
| tools | `validate`, `ext`, and the public umbrella `include/x3d` |

`scripts/layers.json` holds this order, the files that belong to another layer
than their directory, and the includes still to remove.
[Quality gates](../reference/gates.md#runtime-layers) describes the check.

## How behaviour is checked

| Check | Question it answers |
|---|---|
| [Golden files](../how-to/regenerate-goldens.md) | Did the generated code change? |
| [Spec models](../reference/spec-models/index.md) | Does the runtime do what a clause of the standard says, on random scenes? |
| [Scene suite](../reference/scene-suite.md) | Do whole scenes behave as the standard's text predicts? |
| [Pixel models](../reference/spec-models/pixels.md) | Do the renderers produce the colours the lighting equations give? |
| Findings register, `docs/conformance/findings.yaml` | Which gaps are known? |

## Floating-point reproducibility

x86-64, arm64 and MSVC builds give the same numbers
([ADR-0128](decisions/0128-portable-floating-point.md)). Optional backends have their
own arithmetic, so tests that compare them allow tolerances.
