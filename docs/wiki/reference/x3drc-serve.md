---
title: x3drc-serve
summary: "Command-line reference for x3drc-serve, the standalone X3DRC server: options, limits, signals, Script engines, output and exit codes."
tags: [reference, x3drc, cli, server]
updated: 2026-12-30
related:
  - x3drc.md
  - subsystems/x3drc-server.md
  - ../how-to/x3drc-serve-a-scene.md
---

# x3drc-serve

```text
x3drc-serve SCENE [options]
```

Loads `SCENE`, ticks it at a fixed rate on one thread, and serves [X3DRC 0.2](x3drc.md) over
WebSocket, stdio or both. Source: `adapters/x3drc/tools/x3drc_serve.cpp`; built as
`build/x3drc-serve` by the `x3drc_serve` target when `X3D_CPP_BUILD_X3DRC` is on, and [installed](../how-to/build-and-install.md#install-the-c-library-and-the-tools) as `bin/x3drc-serve`.
Task guide: [Serve a scene over X3DRC](../how-to/x3drc-serve-a-scene.md).

## Options

At least one of `--listen` and `--stdio` is required. A value follows its option
as `--rate 30` or `--rate=30`, and `--` ends the options.

| Option | Default | Effect |
|---|---|---|
| `--policy FILE` | No tokens, nothing exposed; with `--listen` a note says no client can log in | [Policy](x3drc.md#roles-and-policy) file (JSON) |
| `--listen HOST:PORT` | Off | WebSocket at `ws://HOST:PORT/x3drc`. Port 0 picks a free port; anything but 0 to 65535 is an error. `[::1]:PORT` for IPv6 |
| `--allow-remote` | Off | Allow a non-loopback `--listen` host |
| `--stdio` | Off | One session on stdin and stdout; the server exits when stdin closes |
| `--stdio-role ROLE` | The policy's `stdio`, else `operator` | Role of the stdio session |
| `--rate HZ` | 60 | Ticks per second, from 0.001 to 1000 |
| `--paused` | Off | Start with the clock stopped |
| `--audit FILE` | Off | Append the audit log to `FILE`; `-` writes it to stderr with an `x3drc ` prefix |
| `--console FILE` | Off | Serve `FILE` at `http://HOST:PORT/` and allow its origin |
| `--java` | Off | Add the Java Script engine ([Run Java Scripts](../how-to/run-java-scripts.md)); needs a build with a JDK 17+ |
| `--java-classpath CP` | Empty | Classes and jars for `java:` url entries, `:`-separated (`;` on Windows); implies `--java` |
| `--limit NAME=VALUE` | See below | Override one server limit; repeatable |
| `--help`, `-h` | | Print usage on stdout and exit 0 |

## Limits

`--limit` accepts these names. Values are non-negative decimal integers (bytes, counts or
milliseconds); a sign or a suffix is an error.

| Name | Default | Wire name ([Limits](x3drc.md#limits)) |
|---|---|---|
| `maxMessageBytes` | 1048576 | `maxMessageBytes` |
| `maxQueuedSubmits` | 16 | `maxQueuedSubmits` |
| `maxQueuedSubmitBytes` | 4194304 | `maxQueuedSubmitBytes` |
| `maxOps` | 1024 | `maxOps` |
| `maxSelectedFields` | 512 | `maxSelectedFields` |
| `maxSessions` | 16 | sessions per server |
| `softOutgoingBytes` | 4194304 | outgoing queue, soft |
| `hardOutgoingBytes` | 16777216 | outgoing queue, hard |
| `preHelloBytes` | 65536 | bytes before hello |
| `maxInboundBytes` | 8388608 | received, not yet serviced |
| `helloTimeoutMs` | 5000 | time before hello |
| `queryPageMax` | 500 | `queryPageMax` |
| `maxEdits` | 64 | `maxEdits` |
| `maxEditTextBytes` | 262144 | `maxEditTextBytes` |
| `maxEditNodes` | 2000 | `maxEditNodes` |
| `maxEditPlacements` | 20000 | `maxEditPlacements` |
| `maxClientNodes` | 50000 | `maxClientNodes` |
| `maxClientBytes` | 67108864 | `maxClientBytes` |
| `maxClientRoutes` | 4096 | `maxClientRoutes` |
| `maxClientPlacements` | 100000 | `maxClientPlacements` |
| `maxPictureSide` | 1024, from 1 to 8192 | `maxPictureSide` |
| `serviceBudgetMs` | 4 | how long to go on answering requests before returning to the clock |

## Pictures and the pointer

| Topic | Behaviour |
|---|---|
| Pictures | [`view.render`](x3drc.md#pictures-and-clicks) draws with the CPU renderer, on the thread that ticks: a large picture of a heavy scene delays the next tick |
| Pointer | The pointing-device sensors and Anchors run, and only `pointer.click` moves the pointer |
| An Anchor that is clicked | Binds a `#Viewpoint` of the scene. Any other url is written to stderr and not loaded |
| Inlines | Loaded with the scene as `x3d render` loads them, glTF, BVH and splat files included. A later change of `load` or `url` loads nothing |
| Files | Textures and other assets are read from the scene's directory and below |

## Clock

| Behaviour | Detail |
|---|---|
| Scene time | Starts at 0 and advances with the wall clock only while the server is not paused |
| Tick schedule | One tick per period; a late tick does not trigger catch-up ticks |
| `SIGUSR1`; Ctrl+Break on Windows | Toggles pause |
| `SIGINT`, `SIGTERM`; Ctrl+C or a closed console on Windows | Stop after the current iteration; exit 0 |
| A tick that throws | Prints `the world faulted: …` to stderr; the server keeps serving reads |

## Scripts

| Build | Engines |
|---|---|
| With the QuickJS backend (the default) | QuickJS for ECMAScript url entries |
| With a JDK, under `--java` | Also the Java engine, which reads Script url files under the scene's directory |

Each Script runs on the engine that loads the first usable entry of its url
([Engine selection](subsystems/system-script.md#engine-selection)). Relative urls resolve
against the scene's directory.

## Output

| Stream | Content |
|---|---|
| stderr | `listening on ws://HOST:PORT/x3drc`, `console at http://HOST:PORT/`, a note when the policy exposes nothing to its observers and operators, the [scene warnings](subsystems/cli-suite.md#commands) of `x3d run`, errors, Java host messages, and the audit log under `--audit -` |
| stdout | Under `--stdio`, the protocol; the usage under `--help`; otherwise nothing |

## Exit codes

They mean the same as those of the [`x3d` command](subsystems/cli-suite.md#commands).

| Code | When |
|---|---|
| 0 | Stopped by a signal, stdin closed under `--stdio`, or `--help` |
| 1 | Usage error: bad options, a `--listen` that is not `HOST:PORT`, or `--java` in a build without the Java host |
| 2 | The scene failed to load, a policy error, a `--console` or `--audit` file that cannot be opened, or a transport that could not start (for example the port is in use, or `--listen` names another interface without `--allow-remote`) |
