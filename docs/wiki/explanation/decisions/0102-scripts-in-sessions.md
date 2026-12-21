---
title: "ADR-0102: Scripts in sessions and the C ABI"
summary: SessionOptions::scripts attaches a ScriptSystem that runs every Script node, including those in later Inlines, and fetches url entries through the session's contextual asset resolver; the C library embeds one engine chosen at build time and turns it on with x3d_session_options.scripts.
tags: [adr, script, runtime-session, c-api, wasm]
updated: 2026-12-05
related:
  - ../../reference/runtime-session.md
  - ../../reference/subsystems/system-script.md
  - ../../reference/c-api/index.md
  - 0097-script-engine-per-url-entry.md
  - 0101-pending-inline-content.md
---

# ADR-0102: Scripts in sessions and the C ABI

## Status

Accepted

## Context

`RuntimeSession` had no Script support. Every host that wanted Scripts built a
`ScriptSystem`, registered it, walked the scene to attach each Script node and
chose a resolver; `x3d sim`, the scene suite runner and the X3DRC server each
did this by hand. Scripts in an Inline that loaded after the session was
created were never attached unless the host noticed them. The C ABI offered no
way to run Scripts at all, so a WebAssembly host could not run any scene with
a Script.

## Decision

| Piece | Behaviour |
|---|---|
| `SessionOptions::scripts` | `ScriptOptions`: engines in preference order, Browser name and version, an optional resolver and scene factory. With an engine, `create` attaches one `ScriptSystem` after every other system and enrolls each Script node; `scripts()` returns it. Its prepareEvents still runs ahead of every other system (§29.2.5) |
| Late Inlines | Scripts that an Inline brings in later are offered to the `ScriptSystem` like any other system's nodes |
| Fetching | Url entries use `AssetKind::Script`. Without `scripts.resolver` the system uses the session's `assetResolverWithBase`, passing each Script's recorded source base so a Script in `sub/child.x3d` fetches relative to `sub/`. `Pending` retries on a later tick |
| C ABI | The library embeds at most one engine, picked by `X3D_C_API_SCRIPT_ENGINE` (`AUTO`, `QUICKJS`, `DUKTAPE`, `NONE`). `x3d_session_options.scripts` turns it on; `x3d_build_info.script_engine` names it; Script fetches reach the resource handler as `X3D_RESOURCE_SCRIPT`. Requesting scripts from a library with no engine returns `X3D_ERR_UNSUPPORTED` |

Scripts attach last so the order in which the other systems see the first
tick is the same with and without Scripts.

## Consequences

- A host gets Scripts with one option instead of six calls; `x3d sim` and the
  scene suite runner use it.
- The X3DRC server keeps its own `ScriptSystem`, because its Java engine needs
  the session's scene before the session exists.
- One engine per C library keeps the ABI free of engine selection. A
  WebAssembly build links QuickJS, which compiles to wasm without platform
  code; native builds also default to QuickJS since
  [ADR-0124](0124-quickjs-default-engine.md).
- A host that needs `ScriptSystem::setResourceLimits` still builds its own
  system, since limits must be set before the first attach.

## Related

- [RuntimeSession and SessionOptions](../../reference/runtime-session.md#scripts-in-a-session)
- [Script execution](../../reference/subsystems/system-script.md)
- [C API](../../reference/c-api/services.md#scripts)
- [ADR-0097: One ScriptSystem picks a Script's engine per url entry](0097-script-engine-per-url-entry.md)
- [ADR-0101: Pending Inline content](0101-pending-inline-content.md)
