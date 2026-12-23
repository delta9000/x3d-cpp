---
title: External Script hosts
summary: How a Script program can run in another process (a Java VM) or a browser Worker and still take part in the event cascade, over the X3DRC wire.
tags: [explanation, script, x3drc, java, wasm]
updated: 2026-12-23
related:
  - tick-model.md
  - ../reference/x3drc.md
  - ../reference/subsystems/x3drc-server.md
  - decisions/0094-x3drc-control-protocol.md
  - decisions/0111-page-engine-scripts.md
---

# External Script hosts

A Script node whose program is Java (`url "Spinner.class"`) needs a JVM. Linking one into the
runtime would make every host carry it, so the program runs in a separate process and the
runtime talks to it over the X3DRC wire. This page explains how that works without breaking
Script timing and what the tests in `adapters/x3drc` show. [Run Java Scripts](../how-to/run-java-scripts.md)
covers using it.

The code is `ProxyScriptEngine` (`adapters/x3drc/include/x3drc/script_host.hpp`) and two hosts:

| Host | Language | Runs |
|---|---|---|
| `adapters/x3drc/java/`, built into `x3drc-script-host.jar` | `java` | Script classes written against `org.web3d.x3d.sai`; `x3d sim` and `x3drc-serve` use it under `--java` |
| `adapters/x3drc/ecmascript/ecmascript_host.js` | `ecmascript` | ECMAScript Script programs (ISO/IEC 19777-1) in whatever JavaScript engine loads it: in browser Workers for the page-engine build ([ADR-0111](decisions/0111-page-engine-scripts.md), [Browser viewer](../reference/examples/web.md#scripts-on-the-page-engine)), and under Node (`node_host.js`, a parity tool, not a sandbox) |

The host wire is outside the X3DRC 0.1 contract.

## Why a plain X3DRC client is not enough

An X3DRC 0.1 client sees a Script's input in an `events.frame` after the tick settles, and its
`update.submit` is applied at the start of a later tick. A Script written that way breaks these
rules of ISO/IEC 19775-1 §29.2:

| Rule | What a 0.1 client does instead |
|---|---|
| Outputs carry the timestamp of the event that caused them | They carry the next tick's timestamp |
| A chain Sensor → Script → Interpolator → … settles in one cascade | Each external Script in the chain adds a tick of lag |
| `eventsProcessed` runs after the last input of the cascade, and its outputs join that cascade | It runs a tick late |
| A handler can read and write the scene in the middle of the event | Reads see the end of the previous tick |

## How it works

`ProxyScriptEngine` is an ordinary `runtime::ScriptEngine`, so `ScriptSystem`, the cascade and
`SaiContext` are unchanged. Each engine call becomes a request to the host, and the engine
blocks inside the cascade until the reply arrives.

```mermaid
sequenceDiagram
  participant C as Cascade (runtime thread)
  participant P as ProxyScriptEngine
  participant H as Java host
  C->>P: invoke(set_in, value, t)
  P->>H: script.invoke {field, value, time: t}
  H->>P: sai.getField {call, at: "$n-4-1", field}
  P->>C: SaiContext::getField (live value)
  P-->>H: {value}
  H-->>P: {outputs: [{field: "out", value}]}
  P->>C: SaiContext::setField(self, out) at t
  C->>C: ROUTEs fan out at t
```

| Piece | Behaviour |
|---|---|
| Engine choice | A `ScriptSystem` can hold `ProxyScriptEngine` next to QuickJS or Duktape. Each Script runs on the engine that loads the first usable entry of its url, so `url ["Spinner.class" "ecmascript:…"]` runs Java where a JVM starts and ECMAScript where none does, and the reverse order prefers ECMAScript. The proxy takes `java:` and `.class` entries only (`.jar` entries fall through to the next). See [Engine selection](../reference/subsystems/system-script.md#engine-selection). |
| Start | The engine starts the host on the first `load` through a `ScriptHostLink`: by default a child process (argv from `ScriptHostOptions::command`) over a socket pair on its stdin and stdout, inheriting stderr and no other descriptor; or the link `ScriptHostOptions::link` makes, such as the C ABI's `x3d_script_host` callbacks. The host sends `session.hello` with `want: ["script.host"]` first. With `hostPerScript` each Script gets its own host. When the host does not start, the reason goes to the log of the Script being loaded. |
| ECMAScript | The runtime sends the program as `source` with the preludes the in-process engines evaluate (`ecmascript.fieldTypes`, `browserPrelude`, `dateShim`, `clockName`), the Browser ops table (`ecmascript.ops`) and a default value per field type, so the host evaluates the same prelude text as QuickJS. Calls carry `now` and `frameRate` for `Browser.currentTime` and the Date shim. The host follows `QuickJsBackend.cpp`: author fields are globals, outputOnly fields remember assignments, and readback emits fields whose value changed. An SFNode's field value written element by element writes back as the in-process engines do (`sai.getField` with `pending`). |
| Framing, values, addresses | X3DRC 0.1: one JSON-RPC 2.0 message per line, the strict value codec over `FieldValue`, the address grammar. Node values travel as `{"$ref": "n-<slot>-<generation>"}`, from the runtime's `NodeId`. |
| Code | For a `.class` url the runtime fetches the bytes through the `ScriptSystem`'s asset resolver and sends them in `script.load`. The host defines the class in a loader of its own for that Script; every other class it needs comes back through `sai.loadClass`, resolved next to the Script's url by the same resolver. The host checks that the class implements `X3DScriptImplementation` before any of its code runs. `java:Name` names a class on the host's own classpath. |
| Outputs | The host keeps one output per field, the last value written, in first-write order. The runtime posts them through `SaiContext::setField(self, …)`, so they enter the current cascade at the request's timestamp. A Script reads its own fields locally, so it sees its own writes. |
| Self-writes | The runtime accepts writes to the Script's own outputOnly and inputOutput author fields only, as in-process script code can; never `directOutput`, `url`, `load` or `mustEvaluate`. |
| Nested calls | While a request is outstanding the host may send `sai.*` requests naming that request (`call`) and its script. They run against that Script's `SaiContext` at once, so a read sees the cascade as it is. The directOutput gate applies. A request that names any other call gets `not_in_callback`. |
| Re-entrancy | Both sides serve requests while they wait for a response, so a nested write that changes another Script's `url` (shutdown, load and initialize inside the outer call) nests instead of deadlocking. Engine calls nest at most `maxCallDepth` (16) deep. |
| Hooks | `script.load` returns the hooks to call. Java: `initialize` and `eventsProcessed` always (the Java interface has no optional methods), `prepareEvents` when the class implements `X3DPerFrameObserverScript`. ECMAScript: `initialize`, and `prepareEvents` and `eventsProcessed` when the program defines them; any later result may carry a changed `hooks` list. `script.shutdown` always goes to the host, which drops the instance. |
| Threads | The host serves everything on one thread. A Browser or field call from any other thread, or outside an event, throws `InvalidOperationTimingException`. |
| Host stdin and stdout | The Java host keeps stdin and stdout for the wire: it points `System.out` at stderr, and `System.in` is empty. |

## Java API

The host implements `org.web3d.x3d.sai` with the names and signatures of the Xj3D javadoc of that
package. `X3DFieldTypes` uses Xj3D's numbers, so classes compiled against Xj3D (which inline the
constants) see the same values; SFVec4f/4d, MFVec4f/4d and the matrix types, which Xj3D lacks, are
numbered from 33. The `x3drc_java_docs` build target writes the Javadoc of the package to
`build/x3drc-javadoc/`.

| Area | Provided |
|---|---|
| Lifecycle | `X3DScriptImplementation` (`setBrowser`, `setFields`, `initialize`, `eventsProcessed`, `shutdown`), `X3DPerFrameObserverScript.prepareEvents` |
| Events | `X3DField.addX3DEventListener` on the Script's own fields and on any readable field of another node (`sai.watch`: the listener runs as the runtime delivers each event to that field, at its timestamp, and its writes join that cascade); `X3DFieldEvent` (`getSource`, `getTime`, `getData`) |
| Fields | Every X3D field type: SF and MF Bool, Int32, Float, Double, Time, String, Node, Vec2f/3f/4f, Vec2d/3d/4d, Color, ColorRGBA, Rotation, Matrix3f/3d/4f/4d, Image. `SFImage` and `MFImage` also read and write `java.awt.image` images (rows top to bottom; X3D stores them bottom to top) |
| Nodes | `getNodeName`, `getField`, `getFieldDefinitions` (author fields included), `getMetadata`/`setMetadata` (the `metadata` field), `realize`/`isRealized`, `dispose` (drops the handle; the node stays); `X3DScriptNode` for the Script itself, the same object wherever the scene names it |
| Browser | `getName`, `getVersion`, `getCurrentSpeed`, `getCurrentFrameRate`, descriptions, `print`, `println`, `getSupportedProfiles`, `getProfile`, `getSupportedComponents`, `getComponentInfo`, `createScene`, `createX3DFromString`, `createX3DFromStream`, `importDocument` (the DOM node serialized as XML), `createX3DFromURL(url, node, event)`, `loadURL` (parameters become `key=value` strings), `replaceWorld` (the scene's root nodes), `first`/`last`/`next`/`previousViewpoint` with and without a layer, `getBrowserProperties` |
| Execution context and scene | `getSpecificationVersion`, `getEncoding` (from the world url's extension), `getProfile`, `getComponents`, `getWorldURL`, `getRoutes`, `addRoute`, `removeRoute`, `getNamedNodes`, `getNamedNode`, `updateNamedNode`, `removeNamedNode`, `getImportedNode`, `updateImportedNode`, `removeImportedNode`, `getRootNodes`, `addRootNode`, `removeRootNode`, `createNode`, metadata (`addMetaData`, `getMetaData`, `removeMetaData`), exports (`getExportedNode(s)`, `updateExportedNode`, `removeExportedNode`), PROTO and EXTERNPROTO declarations (names, field definitions, urls, load state, `updateProtoDeclaration`, `removeProtoDeclaration` and their EXTERNPROTO forms), `createProto`, `createInstance`, `loadNow` |
| Exceptions | All unchecked, under `X3DException`: `InvalidFieldException`, `InvalidNodeException`, `InvalidFieldValueException`, `InvalidWritableFieldException`, `InvalidRouteException`, `InvalidOperationTimingException`, `InvalidURLException`, `NotSupportedException` |

Changes to the scene's tables (named nodes, imports, exports, metadata, root nodes) and writes to
other nodes need `directOutput TRUE`, as `addRootNode` does for ECMAScript.

| Interpretation | Reason |
|---|---|
| `createX3DFromURL(String[])` throws `NotSupportedException` | It returns the scene, so it would block the cascade on a fetch; the runtime never does. The three-argument form fetches through the runtime and sends the root nodes to an MFNode input. |
| `createProto` and `createInstance` throw `InvalidNodeException` while an EXTERNPROTO is not loaded, and start the load; `loadNow` returns at once | The runtime never blocks a cascade on a fetch. `getLoadState` on a later tick gives the outcome. |
| Every node handle implements `X3DProtoInstance` | One class serves all nodes. `getNodeName` gives an instance's PROTO name. |
| `getNodeType` and `X3DProtoInstance.getImplementationTypes` throw `NotSupportedException`; nodes have no per-type Java interfaces | The binding has no node type constant table. `getNodeName` and `getFieldDefinitions` describe a node. |
| `getRenderingProperties` is empty | The runtime does not render. |
| Profile and component titles are their names; `getProviderURL` is empty | The runtime keeps no other text for them. |
| A scene from `createX3DFromString`, `createX3DFromStream` or `importDocument` holds the text's root nodes, DEF names and PROTO declarations; its `getRoutes` is empty and its `getProfile` is null | The text's ROUTEs work, but this object does not list them, and it keeps no IMPORT/EXPORT or header (as for ECMAScript). Inline and EXTERNPROTO urls are not fetched while the text is read, so `fileParent` has no use. Names, declarations, exports and metadata added to the scene stay with it. |
| `getRoutes` names fields by their canonical names (`translation`, not `translation_changed`) | The event graph stores ROUTEs that way. |
| A flat `MFImage` edit (`append(int)`, `set1Value(int, int)`, …) must leave whole images | The field holds whole images only; an edit that leaves part of one throws `InvalidFieldValueException`. |
| `getEncoding` comes from the world url's extension; `JSON_ENCODING` (128) is added | The runtime does not keep the encoding a world was read from; Xj3D's constants predate JSON. |

## Wire

All of these are additions to X3DRC; none are in 0.1.

| Direction | Message | Params | Result |
|---|---|---|---|
| host → runtime | `session.hello` | 0.1 hello with `want: ["script.host"]`, `scriptHost: {languages}` | 0.1 hello result with `role: "scriptHost"`, `granted: ["script.host"]` |
| runtime → host | `script.load` | `script`, `language`, `url`, `directOutput`, `mustEvaluate`, `browser: {name, version}`, `fields: [{name, type, access, value?, default}]`, and one of `classBytes` (base64), `className`, `source`; ECMAScript adds `ecmascript: {fieldTypes, browserPrelude, dateShim, clockName, ops, defaults}`, `now` and `frameRate` | `{hooks}` |
| runtime → host | `script.initialize`, `script.prepareEvents`, `script.eventsProcessed` | `script`, `time`; ECMAScript adds `now`, `frameRate` | `{outputs: [{field, value}], hooks?}` |
| runtime → host | `script.invoke` | `script`, `field`, `value`, `time`; ECMAScript adds `type`, `now`, `frameRate` | `{outputs, hooks?}` |
| runtime → host | `script.shutdown` | `script`, `time` on a url change | `{outputs}`, posted on a url change |
| runtime → host | `script.fieldChanged` (notification) | `script`, `field`, `value` | — |
| host → runtime | `sai.getNode` | `script`, `call`, `at` | `{node, type}` |
| host → runtime | `sai.fieldInfo` | `script`, `call`, `at`, `field` | `{name, type, access}` |
| host → runtime | `sai.getField` | `script`, `call`, `at`, `field`, optional `pending` (the value the Script's pending writes give) | `{type, value, name, access, self}` |
| host → runtime | `sai.setField` | `script`, `call`, `at`, `field`, `value` | `{}` |
| host → runtime | `sai.addRoute`, `sai.deleteRoute` | `script`, `call`, `from: {at, field}`, `to: {at, field}`, optional `canonical` | `{from: {at, field}, to: {at, field}}` with canonical endpoint identities if requested, otherwise `{}` |
| host → runtime | `sai.print` | `script`, `call`, `message` | `{}` |
| runtime → host | `script.notify` | `script`, `watch`, `time` | `{outputs}` |
| host → runtime | `sai.watch` | `script`, `call`, `at`, `field` (readable) | `{watch}`; at most `maxWatchesPerScript` (1024) per Script |
| host → runtime | `sai.unwatch` | `script`, `call`, `watch` | `{}` |
| host → runtime | `sai.browser` | `script`, `call`, `op`, `args` | `{value}`; see below |
| host → runtime | `sai.loadClass` (Java only) | `script`, `call`, `path` (relative to the Script's url, `[A-Za-z0-9_$./]`, ending `.class`; `..` segments only at the start and never above the url's own directories) | `{bytes}` (base64), fetched as a Script asset |

`at` is `"$self"`, a node handle `"$n-…"`, or a DEF name in the root scene. A Script may name
only handles the runtime gave it (field values, events, `sai.getNode` results), in `at` and in
`{"$ref"}` values; any other handle gets `stale_handle`. Inline-qualified names are refused. Script ids are `s-1`, `s-2`, … per engine.

`sai.browser` runs one Browser or scene service. The ops shared with ECMAScript
(`runtime::browser`, `runtime/script/BrowserServices.hpp`) take `args` in their field types; the
rest are the host's own. The host's DEF, IMPORT and EXPORT ops and ECMAScript's share
`runtime/SceneNames.hpp`; its route list, profiles and metadata edits share `runtime/script/SceneInfo.hpp`.

| `op` | `args` | `value` |
|---|---|---|
| `currentSpeed`, `currentFrameRate`, `worldURL`, `rootNodes` | none | number, string, node array |
| `getNamedNode`, `createNode` | name | node |
| `addRootNode`, `removeRootNode` | node | null (directOutput) |
| `createX3DFromString` | text | node array |
| `created.names`, `created.nodes` | none | the DEF names in the last `createX3DFromString` text; their nodes, in the same order |
| `roots.set` | node array | null (directOutput) |
| `createX3DFromURL` | urls, node, MFNode input | null |
| `loadURL` | urls, parameters | null |
| `replaceWorld` | node array | null |
| `routes` | none | `[{from: {node, field}, to: {node, field}}]` |
| `fieldDefinitions` | address (`at`) | `[{name, type, access}]` |
| `namedNodes`, `exportedNodes` | none | sorted names |
| `exportedNode`, `importedNode` | name | node |
| `updateNamedNode` | name, node | null (directOutput) |
| `removeNamedNode`, `removeExportedNode`, `removeImportedNode`, `removeMetaData` | name | null (directOutput) |
| `updateExportedNode` | DEF name, exported name | null (directOutput) |
| `updateImportedNode` | exported name, local name, Inline | null (directOutput); the Inline must be loaded and have a DEF name |
| `addMetaData` | name, content | null (directOutput) |
| `document` | none | `{version, profile, components: [{name, level}], meta: [[name, content]]}` |
| `profiles` | none | `[{name, components}]`, the seven profiles |
| `protos` | external | the scene's PROTO (FALSE) or EXTERNPROTO (TRUE) declarations, as ids that hold for the Script's lifetime |
| `protos.set` | external, ids | null (directOutput) |
| `protos.update` | name, id | null (directOutput) |
| `protos.remove` | name, external | null (directOutput) |
| `created.protos` | none | the declarations of the last `createX3DFromString` text, as ids; ask before `created.nodes`, which forgets them |
| `proto.name`, `proto.external`, `proto.fields`, `proto.urls`, `proto.state` | id | its name; whether it is an EXTERNPROTO; its fields as name, access type, type triples; its urls; the `X3DConstants` name of its load state |
| `proto.load` | id | null |
| `proto.create` | id | a new instance |
| `node.same` | node, node | whether they are one node |
| `node.name`, `node.types`, `node.fields` | node | its type name; its `X3DConstants` names; its fields as name, access type, type triples |
| `node.xml`, `node.vrml` | node | its text |
| `constants` | none | every `X3DConstants` name; a constant's value is its position, from 1 |
| `url.fetch` | urls | node array, or an `URL_UNAVAILABLE` error |
| `url.load` | urls | a number; the call `createX3DFromURL callback` follows with it |
| `url.loaded`, `url.roots` | none | within that call: whether a url loaded, and its root nodes |
| `viewpoint` | layer (-1 for the navigation layer), `first`/`last`/`next`/`previous` | null; binds that viewpoint among those a user may select |

| Code | `data.kind` | When |
|---|---|---|
| -32012 | `denied` | directOutput FALSE and a write to another node, a route edit or a change to the scene's tables; an Inline-qualified name |
| -32013 | `not_found` | Unknown node, field, script or class |
| -32014 | `stale_handle` | A node handle or reference that no longer names a live node |
| -32015 | `invalid_value` | The value does not decode as the field's type (non-finite numbers included) |
| -32016 | `type_mismatch` | A ROUTE between fields of different types |
| -32017 | `access` | A write to one of the Script's own fields other than its outputs |
| -32022 | `resource_limit` | More than `maxNestedPerCall` nested requests in one call, or `maxWatchesPerScript` listeners |
| -32025 | `not_in_callback` | A `sai.*` request whose `call` is not waiting, or names another script |
| -32030 | `script_error` | The program threw; the runtime logs it and the cascade goes on |

## Failure modes

| Failure | Result |
|---|---|
| The program throws | Error response; logged with the Script's DEF name, and from Java with the source lines in the Script's own code and up to five exceptions of the cause chain; the Script keeps getting events |
| No reply within `callBudget()` (default 2 s) | That call fails and the cascade goes on. The host is busy: calls fail at once (the event is dropped, counted in `stats().dropped`) until its late reply arrives and is discarded. |
| Busy for longer than `hangLimit` (default 10 s) | Killed, then restarted. With `hangLimit` 0 a call that overruns kills its host at once (its event is dropped) and the Script restarts at the next timestamp; the browser and C ABI hosts work this way. |
| The host exits or crashes | Logged with the exit status. Restarted at the next timestamp, not inside the cascade it died in. |
| Restart | A new process; every Script of the engine is loaded and initialized again, so their state is lost. At most `maxRestarts` (3) per `restartWindow` (60 s); then the host stays down and its Scripts are inert. |
| The host stops reading | Writes are non-blocking with the call's deadline. A message that could not be sent whole kills the host. |
| The host never stops sending | The call's deadline is checked after every message, and draining a busy host reads at most 1024 messages per call. |
| A line over `maxMessageBytes` | Treated as a crash |
| A line that is not JSON | Parse-error response; the call it arrived in fails; the host stays up |
| `script.load` | Gets `startBudget` (default 15 s) for JVM start and class loading. It blocks the cascade when a url change loads a Script mid-tick. |

A call that overruns, a host that ends or stops reading, and a spent restart allowance each add a
line to the affected Script's own log (`SaiContext::log()`), so a page or tool that shows what
Scripts print also shows why one stopped.

By default one host serves every Script of one engine, so a crash restarts them all, and Scripts
in one JVM are not isolated from each other. `hostPerScript` gives each Script its own host (a
process or a Worker each), so a kill or a crash takes that Script alone.

## What the tests show

`x3drc_ecmascript_host_test` (built when CMake finds Node) runs the shared engine cases Duktape
and QuickJS pass against `node_host.js`, minus the heap caps and non-finite outputs, plus a
per-Script isolation case and a runaway Script that is killed and restarted while its neighbour
keeps running. `x3d_c_script_host_test` runs Scripts through `x3d_script_host` callbacks
that forward to the same host. `X3D_SCENE_RUN_SCRIPT_HOST="node adapters/x3drc/ecmascript/node_host.js"`
makes `x3d_scene_run` (the scene suite and the spec models) run Scripts on it instead of
Duktape: on 2026-12-10 the suite's 16 Script scenes passed and ScriptEvents and
ScriptNodeElements gave 0 differing cases of 1,000 each, as on Duktape. The browser checks are in
[Browser viewer](../reference/examples/web.md#scripts-on-the-page-engine).

### Java

`x3drc_script_host_test` (23 cases, ctest label `java`) runs a real JVM per world. It is built only
when CMake finds Java 17 or newer; `-DX3D_CPP_X3DRC_REQUIRE_JAVA=ON` makes a missing JDK a configure
error.

`x3drc_java_hosts` (label `java`) runs `x3d sim` and `x3drc-serve` on a scene whose Script lists
`Bump.class` before an ECMAScript fallback: with `--java` the Java class runs, without it, or with
no `java` on `PATH`, the fallback does, and `--java-classpath` serves a `java:` entry. It also runs
the example in `examples/java_script/`. `x3drc_java_docs` (label `java`) runs `javadoc` with every
check on, so a public member of `org.web3d.x3d.sai` without a complete comment fails it. The
GitHub `cpp` job runs all three with the runner's JDK 17; `mise run build-java` runs them locally.

| Test | Shows |
|---|---|
| Chain | `Source → Adder (JVM) → Doubler (JVM) → Sink` settles in one `tick(1.5)`, with mustEvaluate FALSE (deferred flush) and TRUE (invoked during ROUTE processing): Sink holds `((1+1), 2, 3) × 2`, both Scripts saw `time = 1.5`, and Adder's `eventsProcessed` output landed in the same tick. |
| Nested calls | Both mustEvaluate modes. A handler reads `Probe.translation` and sees the value written earlier in the same cascade. With directOutput FALSE its write to another node and `addRoute` throw `InvalidWritableFieldException` and a missing node `InvalidNodeException`; with TRUE the write lands and the new ROUTE carries the next tick's event. Setting its own `directOutput` is refused either way. `println` reaches the Script's log. |
| Outputs | Two writes to one output deliver one event with the last value; a NaN output is refused with a log line and the JVM, and another Script on it, carry on. |
| Unsent outputs, stdin, identity | An output never sent reads as its type's default; a bad MF index throws `ArrayIndexOutOfBoundsException`; `System.in` is at its end and the wire goes on; an SFNode holding the Script equals the Script. |
| Class loading | `pkg/Spinner.class`, which the host's classpath lacks, loads through the resolver, and its helper `util.Vec` and inner class arrive by `sai.loadClass`. `java:pkg.Spinner` does not load. A class that is not a Script is refused before its static initializer (which would halt the JVM) runs. |
| Slow handler | A 600 ms handler with a 200 ms budget: the tick takes 200 ms, the next event is dropped at once, and once the late reply arrives the host answers again without a restart. |
| Hung host | A 30 s handler with a 400 ms hangLimit: the host is killed, restarted and its Script reloaded on a later tick. |
| Crash | `Runtime.halt(3)` mid-event: the tick finishes in about 8 ms with "exited with status 3" logged. The next timestamp restarts the host and the Script works again with fresh state; after `maxRestarts` the host stays down and events drop at once. |
| Wire abuse | A nested write naming a finished call is refused; a non-JSON line fails only that call; a Browser call from another thread throws `InvalidOperationTimingException`; a host that floods requests and stops reading is killed within its budget. |
| url change | `shutdown()` runs and its output lands. |
| Browser and scene services | One handler calls each Browser, execution-context and scene service and checks the result against the scene (profiles, components, routes, field definitions, PROTO and EXTERNPROTO declarations, named, imported and exported nodes, metadata, root nodes, scene creation from text, a stream and a DOM node, an `SFImage` read and written through `java.awt.image`, matrix, `MFVec4f` and `MFImage` fields, the next viewpoint bound). With directOutput FALSE the reads still work and every change to the scene's tables throws `InvalidWritableFieldException`. |
| Listeners on other nodes | A listener on `Probe.translation` copies each event to an output that reaches a ROUTE in the same tick; after `removeX3DEventListener` it hears nothing. |
| Engine choice | With a JVM, Java-first urls run on Java, ECMAScript-first on QuickJS; an ECMAScript entry that fails to compile, a missing `.class`, an unknown `java:` class and a file neither engine takes each give way to the next entry. A url change moves a Script from Java to ECMAScript. Without a JVM (a host command that does not exist) every Script with an ECMAScript entry runs on QuickJS, a Java-only Script stays inert, and ticks cost nothing extra. |
| Latency | Below. |

## Latency

Measured by the latency case in a Release build on a 4-core cloud container, JDK 21, 5000 ticks
per row. One event per tick goes `Probe → Echo (JVM) → Sink`; the `reads` rows add nested
`Probe.translation` reads inside the handler.

| Row | Invoke round trip mean | p50 | p99 | Round trips per tick | Whole tick |
|---|---|---|---|---|---|
| ROUTE instead of the Script | – | – | – | 0 | 4 µs |
| Script loaded, no events | – | – | – | 0 | 4 µs |
| 0 nested reads | 58 µs | 55 µs | 110 µs | 2 | 140 µs |
| 1 nested read | 110 µs | 105 µs | 215 µs | 2 | 190 µs |

Each event costs two round trips: `X3DScriptImplementation` always has `eventsProcessed`, so the
Java host lists it in `hooks` and the runtime calls it after every event batch. A nested read costs about one more round trip. About 30 µs of each tick is spent outside
the calls, in JSON encoding and decoding and the field writes. Single events above 1 ms (the
max column, not shown) occur a few times per 5000 and come from scheduling and JVM pauses.

In a dev (`-O0`) build the whole tick is 310 to 390 µs; the extra time is unoptimized runtime
code, not the wire.
