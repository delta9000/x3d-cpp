---
title: "ADR-0111: Scripts on the page's JavaScript engine run in Workers behind the script-host wire"
summary: "The browser build can run Scripts on the page's own engine, each in a sandboxed Worker."
tags: [adr, script, wasm, security, x3drc, c-api]
updated: 2026-12-23
related:
  - ../external-script-hosts.md
  - ../../reference/examples/web.md
  - ../../reference/c-api/index.md
  - 0102-scripts-in-sessions.md
---

# ADR-0111: Scripts on the page's JavaScript engine run in Workers behind the script-host wire

## Status

Accepted

## Context

The browser build compiles QuickJS into the wasm module to run Script nodes,
although the page already has a faster JavaScript engine. Scene Scripts are
untrusted input, so a Script must not reach the page: its DOM, cookies,
storage, network, globals or the wasm memory. Evaluating a Script in the page's
own realm, or in a ShadowRealm, gives it all of those or most of them.

The runtime calls a Script synchronously inside the event cascade. The Java
host ([External Script hosts](../external-script-hosts.md)) already runs
Scripts in another process behind `ProxyScriptEngine`, with call budgets,
kill-and-restart, and a runtime that validates every request from the host.

## Decision

1. **Same wire, new language.** `ProxyScriptEngine` takes language
   `"ecmascript"`. `adapters/x3drc/ecmascript/ecmascript_host.js` implements
   the ECMAScript binding against the wire, following `QuickJsBackend.cpp`,
   and evaluates the field-type, Browser and Date preludes the runtime sends,
   so every engine runs the same prelude text.
2. **A link seam.** `ScriptHostLink` (open, write and read with deadlines,
   close with kill) carries the wire. The POSIX child process is one link; an
   embedder's callbacks are the other (`x3d_script_host` in the C ABI). The
   seam exists because the browser needs the second.
3. **One Worker per Script.** `hostPerScript` gives each Script its own host,
   so one Script's state never meets another's, and a kill takes one Script.
   `hangLimit` 0 kills a host whose call overruns its budget at once; the
   Script reloads at the next timestamp with its state lost.
4. **The Worker is the sandbox.** Each Worker is served with
   `default-src 'none'; script-src blob:; worker-src 'none'`, refuses to run
   when `eval` works (no CSP in force), and deletes every global that is not an
   ECMAScript built-in before a Script runs, so storage, messaging, timers,
   `Atomics` and `SharedArrayBuffer` are gone. The wire travels through a
   `SharedArrayBuffer` per link; the page spins on it with the call's deadline.
   The shell calls captured built-ins through `Reflect.apply`, so a Script
   that patches prototypes never receives the shared buffer.
5. **QuickJS is the reference.** The QuickJS build stays the default. The
   page-engine build (`x3d_viewer_pagejs`) must give the same field traces on
   the suite's Script scenes, and the Node host must pass the shared engine
   cases, the suite's Script scenes and the Script spec models.

## Consequences

- The page-engine wasm is 412 KB smaller (194 KB gzip), and compute-heavy
  Scripts run 5 to 6 times faster. Each event costs two to three times as
  much as on QuickJS, because every call is a round trip to a Worker
  ([Evidence](#evidence)).
- The page must be cross-origin isolated (COOP and COEP) for
  `SharedArrayBuffer`, and the server must send the Worker's CSP.
- A browser cannot cap a Worker's heap. A Script that allocates without bound
  ends the renderer process, so the tab crashes. QuickJS caps its heap and
  contains the same Script. This build trades that containment for speed and
  size; it is not an escape.
- After a call overruns, the Script restarts with its state lost; QuickJS
  keeps a Script's state after an interrupted call.
- Non-finite outputs are refused by the strict X3DRC codec, where the
  in-process engines pass NaN and the infinities through.

## Evidence

`mise run web-scripts` (`examples/web/script-sandbox/`) checked on 2026-12-10,
in Playwright's headless Chromium on a 4-core container:

| Check | Result |
|---|---|
| 52 page globals, `eval`, `Function` and the async, generator and function constructors, string timers, globals left on the prototype chain, `Function.caller`, `Error.prepareStackTrace` call sites | All absent or blocked; `Date.now()` is the scene clock |
| Patched `TypedArray`, `Array` iterator, `String.indexOf`, `JSON.stringify` and `Object.prototype` | No shared buffer or loader reached the Script |
| Worker served without its CSP | Refused to run Scripts |
| `for (;;) {}` with a 300 ms budget | Tick returned after 303 ms; the other Script kept counting; the Script restarted at the next timestamp |
| A Script that allocates without bound | The tab crashed: Chromium ends the renderer process when a Worker exhausts its heap, even under `--js-flags=--max-old-space-size=512`. QuickJS caps its heap and contains this |
| Field traces of the suite's 15 Scripting scenes and the `scripts` and `portals` worlds, 41 ticks each | 25,666 values, all bit-identical to the QuickJS build; with Scripts off, 369 of the `scripts` world's values differ |

| Timing (4-core container, headless Chromium; two runs) | QuickJS build | Page engine |
|---|---|---|
| Tick with no Script | 18 to 42 µs | – |
| Tick with one Script event and one output | 40 to 79 µs | 112 to 177 µs |
| Script with a 2-million-iteration math loop | 323 to 354 ms | 59 to 64 ms |
| Load of a one-Script world | 3 to 31 ms | 12 to 69 ms |

| Size | Raw | gzip |
|---|---|---|
| `x3d_viewer.wasm` (QuickJS) | 5,371,051 B | 1,879,703 B |
| `x3d_viewer_pagejs.wasm` | 4,959,368 B | 1,686,008 B |

The page engine also loads `x3d-script-worker.js` (36 KB). Not checked:
Firefox and Safari, other hardware, worlds with hundreds
of Scripts (one Worker each), and Scripts that use `Browser.createX3DFromURL`
or `loadURL`, which the traces do not reach.

## Related

- [Browser viewer](../../reference/examples/web.md)
- [C API](../../reference/c-api/index.md)
- [ADR-0102: Scripts in sessions and the C ABI](0102-scripts-in-sessions.md)
