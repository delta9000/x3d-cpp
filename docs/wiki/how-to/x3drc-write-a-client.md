---
title: Write your own X3DRC client
summary: Talk to an X3DRC server from any language, first with raw JSON lines over stdio, then with a short JavaScript client over WebSocket.
tags: [how-to, x3drc, client, json-rpc, javascript]
updated: 2026-12-24
related:
  - ../reference/x3drc.md
  - ../tutorials/x3drc-first-session.md
  - x3drc-python-client.md
  - x3drc-serve-a-scene.md
---

# Write your own X3DRC client

X3DRC is JSON-RPC 2.0, one message per line on stdio or one per message on a WebSocket, so a
client needs only a JSON library and one of those two. In Python, use the
[ready-made client](x3drc-python-client.md). The commands here use the `lamp.x3d` and
`policy.json` files from the [tutorial](../tutorials/x3drc-first-session.md#2-write-a-scene-and-a-policy).

## 1. See the messages

Over stdio the server needs no token, so you can type a session by hand. Save this as
`session.txt`:

```text
{"jsonrpc":"2.0","id":1,"method":"session.hello","params":{"protocol":{"min":"0.1","max":"0.2"}}}
{"jsonrpc":"2.0","id":2,"method":"scene.query","params":{"exposed":true}}
{"jsonrpc":"2.0","id":3,"method":"scene.read","params":{"fields":["Lamp#intensity"]}}
{"jsonrpc":"2.0","id":4,"method":"update.submit","params":{"ops":[{"op":"set","at":"Lamp#intensity","value":0.3}]}}
{"jsonrpc":"2.0","id":5,"method":"update.submit","params":{"ops":[{"op":"set","at":"Lamp#intensity","value":7}]}}
```

Send it, and keep stdin open for a second so that the write reaches a tick:

```sh
(cat session.txt; sleep 1) | build/x3drc-serve lamp.x3d --policy policy.json --stdio
```

The replies, with the hello result shortened:

```text
{"jsonrpc":"2.0","id":1,"result":{"protocol":"0.2","role":"operator","granted":["events.subscribe","scene.read","update.submit"], …}}
{"jsonrpc":"2.0","id":2,"result":{"nodes":[{"h":"n-1","path":"Lamp","type":"PointLight"},{"h":"n-2","path":"Spinner","type":"Transform"}],"next":null}}
{"jsonrpc":"2.0","id":3,"result":{"world":"w-3f8c12a97d40be65","tick":1,"time":3.98e-07,"fields":[{"value":0.8}]}}
{"jsonrpc":"2.0","id":4,"result":{"submission":"u-1","state":"accepted"}}
{"jsonrpc":"2.0","id":5,"error":{"code":-32015,"message":"intensity is outside [0,1]","data":{"kind":"invalid_value","pointer":"","range":[0,1],"op":0}}}
{"jsonrpc":"2.0","method":"update.status","params":{"submission":"u-1","state":"submitted","tick":2}}
{"jsonrpc":"2.0","method":"update.status","params":{"submission":"u-1","state":"processed","world":"w-3f8c12a97d40be65","tick":2,"time":0.016843859,"ops":["applied"]}}
```

A line with an `id` answers your request with that id. A line with a `method` is a
notification the server sent on its own.

## 2. Connect over WebSocket

Serve the scene in one terminal:

```sh
build/x3drc-serve lamp.x3d --policy policy.json --listen 127.0.0.1:8765
```

Save this as `client.mjs`. It runs unchanged in Node 22 or newer, which has a built-in
`WebSocket`:

```js
const ws = new WebSocket("ws://127.0.0.1:8765/x3drc", "x3drc.0");
const waiting = new Map();            // request id -> [resolve, reject]
let nextId = 1;

function call(method, params) {
  const id = nextId++;
  ws.send(JSON.stringify({ jsonrpc: "2.0", id, method, params }));
  return new Promise((resolve, reject) => waiting.set(id, [resolve, reject]));
}

ws.onmessage = ({ data }) => {
  const msg = JSON.parse(data);
  if (msg.method) return console.log(msg.method, JSON.stringify(msg.params));
  const [resolve, reject] = waiting.get(msg.id);
  waiting.delete(msg.id);
  if (msg.error) reject(new Error(msg.error.message)); else resolve(msg.result);
};
ws.onclose = ({ code, reason }) => console.log("closed", code, reason);

await new Promise((resolve) => { ws.onopen = resolve; });
const hello = await call("session.hello", {
  protocol: { min: "0.1", max: "0.2" },
  auth: { token: "op-secret" },
  client: { name: "first-client", version: "1" },
});
console.log("role", hello.role);

const { nodes } = await call("scene.query", { type: "PointLight" });
await call("events.subscribe", { select: [{ at: "Lamp#intensity" }] });
await call("update.submit", { ops: [{ op: "set", at: `$${nodes[0].h}#intensity`, value: 0.3 }] });
setTimeout(() => call("session.close"), 500);
```

```sh
node client.mjs
```

```text
role operator
update.status {"submission":"u-1","state":"submitted","tick":72}
events.frame {"world":"w-3f8c12a97d40be65","tick":72,"time":1.183,"changes":[{"sub":"o-1","h":"n-1","field":"intensity","value":0.3}]}
update.status {"submission":"u-1","state":"processed","world":"w-3f8c12a97d40be65","tick":72,"time":1.183,"ops":["applied"]}
closed 1000 session.close
```

In a web page the same code works once the policy lists the page's origin
([Allow browsers and host names](x3drc-write-a-policy.md#5-allow-browsers-and-host-names)).

## 3. Get these right

| Rule | Why |
|---|---|
| Ask for the WebSocket subprotocol `x3drc.0` | The server refuses the upgrade without it |
| Send `session.hello` first, within 5 seconds | Any other request gets `not_initialized`, and a silent connection is closed with 4001 |
| Match replies by `id`, and expect notifications between a request and its reply | Frames arrive whenever the scene ticks |
| Wait for a terminal `update.status` before you call a write done | `accepted` means queued. `processed`, `failed` and `cancelled` are final |
| Send one submission with many ops rather than many submissions | The server applies one submission per tick |
| Branch on `error.data.kind`, not on `message` | Kinds are stable, messages are not |
| Keep reading | A client that stops reading loses frames, then the connection (4008) |

## Related

- [X3DRC 0.2 wire protocol](../reference/x3drc.md), with the [message registry](../reference/x3drc-registry.yaml) in JSON Schema for generated clients
- [Serve a scene over X3DRC](x3drc-serve-a-scene.md)
- [Drive a scene from Python](x3drc-python-client.md)
- `adapters/x3drc/console/index.html`, a larger JavaScript client
