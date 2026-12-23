---
title: x3d-cpp documentation
summary: Entry point to the tutorials, how-to guides, reference and explanation for the runtime SDK.
tags: [index]
updated: 2026-12-16
related: []
---

# x3d-cpp documentation

x3d-cpp is a headless C++20 X3D runtime SDK. It parses a scene, advances its
behavior, and hands meshes, materials, lights and cameras to your renderer. The
node bindings are generated from the X3D 4.1 Unified Object Model.

Choose a starting point for your work:

| You want to | Go to |
|---|---|
| Learn X3D itself, in the browser | [Learn X3D in the browser](tutorials/learn-x3d/index.md) |
| Try the runtime without writing code | [Tour the x3d command line](tutorials/cli-tour.md) |
| Embed the runtime in a C program | [Use x3d-cpp from C](how-to/use-x3d-cpp-from-c.md) |
| Write a first C++ host | [Load, run and extract your first scene](tutorials/first-scene.md) |
| Add the runtime to an existing application | [Integrate a native host](how-to/integrate-a-native-host.md) |
| Look up session methods and option defaults | [RuntimeSession and SessionOptions](reference/runtime-session.md) |
| Understand the runtime's layers | [Architecture](explanation/architecture.md) |
| Control a running scene from another process | [Watch and change a running scene](tutorials/x3drc-first-session.md) |

Browse the sections below for learning tutorials, task guides, exact reference
material and explanations of the design.

## Tutorials

- [Learn X3D in the browser](tutorials/learn-x3d/index.md): eleven lessons with a live editor
- [Load, run and extract your first scene](tutorials/first-scene.md)
- [Tour the x3d command line](tutorials/cli-tour.md)
- [Watch and change a running scene](tutorials/x3drc-first-session.md)

## How-to guides

Embed the runtime:

- [Build, embed and install x3d-cpp](how-to/build-and-install.md)
- [Integrate a native host](how-to/integrate-a-native-host.md)
- [Use x3d-cpp from C](how-to/use-x3d-cpp-from-c.md)
- [Supply resources through the seams](how-to/supply-resources.md)
- [Register a native extension node](how-to/register-an-extension-node.md)
- [Add a behavior System](how-to/add-a-behavior-system.md)
- [Drive the context and extractor directly](how-to/use-the-low-level-api.md)
- [Build a scene in code](how-to/build-a-scene-in-code.md)
- [Convert a scene](how-to/convert-a-scene.md)
- [Import a model](how-to/import-a-model.md)
- [Measure tick phases](how-to/measure-tick-phases.md)

Control a running scene (X3DRC):

- [Serve a scene over X3DRC](how-to/x3drc-serve-a-scene.md)
- [Write an X3DRC policy](how-to/x3drc-write-a-policy.md)
- [Drive a scene from Python](how-to/x3drc-python-client.md)
- [Connect an MCP agent](how-to/x3drc-mcp-agent.md)
- [Use the browser console](how-to/x3drc-browser-console.md)
- [Embed the X3DRC server](how-to/x3drc-embed-the-server.md)
- [Run Java Scripts](how-to/run-java-scripts.md)

Work on x3d-cpp:

- [Verify a change](how-to/verify-a-change.md)
- [Regenerate the golden bindings](how-to/regenerate-goldens.md)
- [Add a scene to the suite](how-to/add-a-scene-to-the-suite.md)
- [Add a spec model](how-to/add-a-spec-model.md)
- [Add a CLI command](how-to/add-a-cli-command.md)
- [Audit a requirement](how-to/audit-a-requirement.md)
- [Report a bug with a scene](how-to/report-a-bug.md)

## Reference

Using the SDK:

| Page | Contents |
|---|---|
| [SDK capabilities](reference/capabilities.md) | What the SDK covers, one row per capability |
| [C API](reference/c-api/index.md) | C99 functions by area (documents, sessions, views, render feed, 3D Tiles, physics, audio and Scripts), field layouts, ownership and status codes |
| [Runtime session and options](reference/runtime-session.md) | Session API, configuration defaults and callback precedence |
| [Native host contract](reference/native-host-contract.md) | Session, mutation, delta, lifetime and resource rules |
| [Seam matrix](reference/seam-matrix.md) | Interfaces, implementations and contract tests |
| [API stability](reference/api-stability.md) | What 0.x releases promise |
| [Script ECMAScript API](reference/script-api.md) | What code in a Script node can call |
| [Node reference](reference/nodes/index.md) | Every X3D node's fields, defaults, findings and scene coverage. Rendered by the wiki build (`mise run docs`), not stored in the repository |
| [Errata and deviations](reference/errata.md) | UOM corrections and where the runtime departs from the standard. Rendered by the wiki build, not stored in the repository |
| [X3DRC 0.1 wire protocol](reference/x3drc.md) | Controlling a running scene from another process |
| [x3drc-serve](reference/x3drc-serve.md) | The standalone X3DRC server's options, limits and exit codes |
| [X3DRC Python client and MCP adapter](reference/x3drc-python.md) | The `x3drc` package API and the agent tools |
| [Examples](reference/examples/index.md) | Every example program and what it shows |

Subsystem pages describe one part of the runtime each; the navigation groups
them by layer, and the [source map](reference/source-map.md#subsystem-sources)
lists them with their code paths.

Working on x3d-cpp:

| Page | Contents |
|---|---|
| [Build and mise tasks](reference/build-and-tasks.md) | Presets, targets, options and tooling |
| [Gate system](reference/gates.md) | What each verification gate checks |
| [Scene suite](reference/scene-suite.md) | End-to-end behaviour scenes, their assertion format and checks |
| [Spec models](reference/spec-models/index.md) | Executable clause readings checked against the runtime and renderers over generated inputs; behaviour, geometry and pixel model pages, and the [rules](reference/spec-models/rules.md) rendered from the models by the wiki build |
| [Source map](reference/source-map.md) | Where to look for an answer, and each subsystem's code |
| [X3D 4.0 requirements audit](reference/x3d4-requirements-audit.md) | Normative obligations and host acceptance scope |
| [Documentation conventions](reference/doc-conventions.md) | Where pages go and how they are written |

The [findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml)
owns conformance status; the [node reference](reference/nodes/index.md)
shows it per component, node and field, and the [errata page](reference/errata.md)
lists UOM corrections and deliberate deviations. The wiki build renders both
from the register and the UOM: they are on the
[published wiki](https://delta9000.github.io/x3d-cpp/reference/nodes/), not in
the repository. `mise run docs` serves them locally, and
`uv run python scripts/conformance_view.py generate` writes them into the
checkout.

## Explanation

- [Architecture](explanation/architecture.md)
- [The tick model](explanation/tick-model.md)
- [Why X3DRC](explanation/x3drc.md)
- [External Script hosts](explanation/external-script-hosts.md)
- [C ABI design](explanation/decisions/0089-c-api-abi.md)
- [Seams, ports and backends](explanation/seams.md)
- [ADR-0087 · Analyser snapshots and Convolver impulse responses](explanation/decisions/0087-audio-analysis-and-convolution.md)
- [ADR-0129: Serve X3DRC on a live C session](explanation/decisions/0129-x3drc-c-sessions.md)
- [ADR-0130: Adapt foreign geometry in the C host](explanation/decisions/0130-host-geometry-adaptation.md)
- [ADR-0131: C ABI 7 keeps one form of each call and structs that grow](explanation/decisions/0131-c-abi-7.md)
- [ADR-0132: Copied nodes share large field values until a write](explanation/decisions/0132-shared-field-storage.md)
- Decision records (ADRs) under `explanation/decisions/`, listed in the
  navigation. New ones start from the
  [ADR template](explanation/decisions/0000-template.md).
- [ADR-0088: Constrained triangulation for NURBS trims](explanation/decisions/0088-nurbs-trim-triangulation.md)
