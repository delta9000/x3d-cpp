---
title: "ADR-0124: QuickJS is the default ECMAScript engine"
summary: quickjs-ng is vendored and runs Scripts in every default build; Duktape is an opt-in ES5 engine.
tags: [adr, ecmascript, quickjs, duktape, script]
updated: 2026-12-23
related:
  - 0013-js-engine-choice.md
  - 0022-scriptengine-second-backend-swap-test.md
  - 0048-script-node-handles.md
  - 0111-page-engine-scripts.md
  - ../../reference/subsystems/system-script.md
---

# ADR-0124: QuickJS is the default ECMAScript engine

## Status

Accepted. Supersedes [ADR-0013](0013-js-engine-choice.md).

## Context

ADR-0013 chose Duktape 2.7.0 because it was a vendored drop-in and X3D corpus
scripts fit ES5.1. Since then:

- QuickJS (quickjs-ng) became the second engine behind the same `ScriptEngine`
  seam ([ADR-0022](0022-scriptengine-second-backend-swap-test.md)), with the
  same node handles, call budget and per-script memory cap
  ([ADR-0048](0048-script-node-handles.md)). `x3d_quickjs_swap` checks that
  both engines give the same traces.
- The WebAssembly build already runs Scripts on QuickJS
  ([ADR-0111](0111-page-engine-scripts.md)), so native and browser builds ran
  different engines.
- Authors write current JavaScript (`let`, `const`, arrow functions, classes,
  template strings). Duktape rejects these as syntax errors.
- QuickJS was fetched at configure time, so a default build could not use it
  offline.

Measured on 2026-12-15 (4-core container, both engines and backends at `-O2`,
one Script per tick, mean of 50 ticks):

| Script body | Duktape | QuickJS |
|---|---|---|
| 200,000-iteration numeric loop | 21.5 ms | 6.8 ms |
| 20,000 `SFVec3f` add and multiply | 220 ms | 72 ms |
| 5,000-element `MFVec3f` build | 7.6 ms | 3.1 ms |
| 20,000 string appends | 40.2 ms | 1.9 ms |

Static archive text and data, engine plus backend: QuickJS 1.68 MB, Duktape
1.08 MB.

## Decision

- quickjs-ng 0.15.1 is vendored in `runtime/script/vendor/quickjs/`, with local
  changes for the call budget ([ADR-0048](0048-script-node-handles.md)).
  `X3D_CPP_BUILD_QUICKJS` defaults to ON and needs no network.
- QuickJS runs Scripts in `x3d sim`, `x3d validate`, `x3d_scene_run`,
  `x3drc-serve`, the Script fuzz harness and the C ABI (`X3D_C_API_SCRIPT_ENGINE`
  `AUTO` picks QuickJS first). It installs as `x3d_cpp::quickjs` with
  `QuickJsBackend.hpp`.
- Duktape stays as an opt-in ES5 engine: `X3D_CPP_BUILD_DUKTAPE` (OFF by
  default, renamed from `X3D_CPP_BUILD_SCRIPT`) builds it, its tests and the
  swap test. It installs as `x3d_cpp::duktape`, and the C ABI selects it with
  `X3D_C_API_SCRIPT_ENGINE=DUKTAPE`. The `ci-backends` and `full` presets turn
  it on, so CI keeps running both engines.
- Writes to a component or element of a peer node's field value
  (`node.translation.x = 5`, `node.children[0] = n`) were Duktape-only. QuickJS
  now does the same through a Proxy `set` trap.

## Consequences

- One engine runs Scripts in native and browser builds, and scripts may use
  ES2023 syntax.
- Default builds compile about 0.6 MB more engine code.
- `x3d_cpp::ecmascript` is now `x3d_cpp::duktape`, the C ABI engine value
  `ECMASCRIPT` is now `DUKTAPE`, and `x3d_build_info.script_engine` names Duktape
  `"duktape"`.
- A quickjs-ng update replaces the vendored files and the version in `NOTICE`, and
  carries the local changes over.

## Related

- [Script execution](../../reference/subsystems/system-script.md)
