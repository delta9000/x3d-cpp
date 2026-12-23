---
title: Embed the X3DRC server
summary: "Serve X3DRC from your own host loop: construct a Server over your RuntimeSession, open transports, and tick through the server."
tags: [how-to, x3drc, embedding, host]
updated: 2026-12-16
related:
  - ../reference/subsystems/x3drc-server.md
  - x3drc-write-a-policy.md
  - integrate-a-native-host.md
  - ../explanation/x3drc.md
---

# Embed the X3DRC server

When your program already loads and ticks a scene (a renderer, a simulator, a kiosk), let
other programs control it by adding the X3DRC server to that loop. The server is a component
you own and tick; it does not start a clock or take over your thread. Its C++ interface is
in [X3DRC server](../reference/subsystems/x3drc-server.md).

For a C host, use [the two session calls](../reference/c-api/sessions.md#x3drc)
and keep calling `x3d_session_tick`. The steps below are for C++ hosts.

## 1. Link the target

The `x3drc` target is built in the x3d-cpp tree with `X3D_CPP_BUILD_X3DRC=ON` (on in the
`dev`, `ci`, `san` and `install` presets). Turn it on before you add x3d-cpp to your build, and link it:

```cmake
set(X3D_CPP_BUILD_X3DRC ON)
add_subdirectory(path/to/x3d-cpp x3d_cpp EXCLUDE_FROM_ALL)
target_link_libraries(my_host PRIVATE x3drc x3d_cpp::sdk)
```

The adapter is POSIX only.

## 2. Replace `session.tick` with `server.tick`

Construct the server over your `RuntimeSession`, open a transport, and call
`server.tick(now)` where you called `session->tick(now)`. Between ticks, `waitForWork`
sleeps until a message arrives or the next tick is due.

```cpp
#include <x3d/sdk.hpp>
#include "x3drc/server.hpp"
#include "x3drc/transport.hpp"

#include <chrono>

int main(int argc, char **argv) {
  auto loaded = x3d::sdk::loadFile(argv[1]);
  if (!loaded.ok()) return 1;
  auto session = x3d::sdk::RuntimeSession::create(std::move(loaded.document));

  auto policy = x3d::x3drc::Policy::load(argv[2]);
  x3d::x3drc::ServerOptions options;
  options.policy = policy;
  x3d::x3drc::Server server(*session, options);

  x3d::x3drc::WebSocketOptions listen;
  listen.port = 8766;
  x3d::x3drc::WebSocketListener ws(server, policy, listen);

  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  const auto period = std::chrono::milliseconds(16);
  auto nextTick = start;
  for (;;) {
    server.waitForWork(nextTick);
    const auto now = Clock::now();
    if (now >= nextTick) {
      server.tick(std::chrono::duration<double>(now - start).count());
      nextTick += period;
      // render, extract deltas, and so on, as before
    }
  }
}
```

`server.tick` handles pending messages, runs one runtime tick carrying at most one queued
submission, then sends that tick's frames and statuses. Everything you did after
`session->tick` (extracting a delta, rendering) stays where it was. A host that waits on its
own events instead of `waitForWork` calls `server.service()` between ticks so reads and
subscriptions are answered promptly.

## 3. Keep the runtime on one thread

The server and the runtime belong to the thread that ticks them. The WebSocket and stdio
transports run their own IO threads and reach the server only through its queues. Do not
call the server or the session from another thread.

## 4. Add what you need

| Want | Do |
|---|---|
| An audit trail | `options.audit = [](const std::string &line) { ... };` |
| Different budgets | Set fields of `options.limits` (see [Limits](../reference/x3drc.md#limits)) |
| A stdio session | `x3d::x3drc::StdioTransport io(server, x3d::x3drc::Role::Operator);` and stop when `io.finished()` |
| The browser console | Load `adapters/x3drc/console/index.html` into `listen.consolePage` |
| A non-loopback interface | `listen.host = "0.0.0.0"; listen.allowRemote = true;` behind a TLS proxy |
| To know a write failed mid-tick | `server.faulted()` and `server.faultReason()`; after a fault the server refuses writes and subscriptions |

An exception from a tick that carried no submission is rethrown to your loop, as it would be
from `session->tick`.

## Check it works

Run the host on a scene and policy, then connect from Python:

```python
from x3drc.client import Client
with Client.websocket("ws://127.0.0.1:8766/x3drc", token="op-secret") as c:
    print(c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.2}]).wait()["ops"])
```

```text
['applied']
```

## Related

- [X3DRC server](../reference/subsystems/x3drc-server.md)
- [Integrate a native host](integrate-a-native-host.md)
- [Write an X3DRC policy](x3drc-write-a-policy.md)
- [Why X3DRC: the tick model](../explanation/x3drc.md#the-tick-model)
