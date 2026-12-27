---
title: Script execution
summary: Script node runtime contract — ScriptSystem lifecycle, the SaiContext surface, the ScriptEngine seam, its Duktape and QuickJS backends, and their limits.
tags: [subsystem, script, ecmascript, duktape, quickjs, dynamic-fields]
updated: 2026-12-27
related:
  - ../../explanation/architecture.md
  - ../script-api.md
  - ../../how-to/run-scripts-in-your-host.md
  - routes.md
  - ../seam-matrix.md
  - ../../explanation/decisions/0013-js-engine-choice.md
  - ../../explanation/decisions/0124-quickjs-default-engine.md
  - ../../explanation/decisions/0014-dynamic-field-foundation.md
  - ../../explanation/decisions/0022-scriptengine-second-backend-swap-test.md
  - ../../explanation/decisions/0097-script-engine-per-url-entry.md
  - ../../explanation/decisions/0107-directoutput-writes-are-input-events.md
  - ../../explanation/decisions/0048-script-node-handles.md
  - ../../explanation/decisions/0057-scene-owned-author-fields.md
---

# Script execution

## Purpose

The Script runtime makes `Script` nodes execute. It runs the ISO/IEC 19775-1
§29.2 lifecycle (load, initialize, prepareEvents, invoke, eventsProcessed,
shutdown), enforces the `directOutput` and `mustEvaluate` gates, and gives each
script an in-process `SaiContext`, its only channel back into the scene.

`SaiContext` is the Script-backend API: the runtime's implementation of the
Scene Access Interface services a Script calls (ISO/IEC 19775-2). Hosts do not use it;
they use the [SDK facade](sdk-facade.md) or the [C API](../c-api/index.md), and other processes
use [X3DRC](../x3drc.md).

What script code sees (the `Browser` object, field-type objects, node handles)
is in the [Script ECMAScript API](../script-api.md). Wiring scripts into a host
is in [Run Scripts in your host](../../how-to/run-scripts-in-your-host.md).

## Key files

| File / directory | Role |
|---|---|
| `runtime/script/ScriptSystem.hpp` | `System` that drives one or more engines and picks one per Script from its url; owns per-script state (SAI surface, handle, deferred events, url and refresh state) |
| `runtime/script/ScriptEngine.hpp` | Abstract backend seam; `ScriptHandle` is an opaque `uint64_t`, 0 is invalid |
| `runtime/script/SaiContext.hpp` | In-process SAI surface bound to one Script node |
| `runtime/script/NativeMemory.hpp`, `.cpp` | Counts the field values, nodes and names Scripts make the host hold, against one limit for the scene |
| `runtime/script/NodeHandleTable.hpp` | Per-script table that maps SFNode handle ids to nodes |
| `runtime/script/ProtoDeclarations.hpp`, `.cpp` | `proto_declarations`: list, edit and load PROTO and EXTERNPROTO declarations and make instances of them |
| `runtime/script/FieldTypesPrelude.hpp` | ES5.1 source both backends run at load ([start-up](#start-up)): the ISO/IEC 19777-1 field-type constructors and prototypes, plus `SFQuaternion`/`MFQuaternion` for X3D 4.1 (x, y, z, w, with the vector methods; 19777-1 defines no quaternion object yet), the matrix objects and the scalar and `SFNode` constructors ([Script API](../script-api.md#field-type-objects)) |
| `runtime/script/DeterministicDate.hpp` | QuickJS shim that routes `Date()` to the context clock; Duktape does the same through its `DUK_USE_DATE_GET_NOW` hook |
| `runtime/script/QuickJsBackend.hpp`, `.cpp` | QuickJS engine (the default), one runtime per script; the header hides QuickJS behind a pImpl |
| `runtime/script/EcmaScriptBackend.hpp`, `.cpp` | Duktape 2.7.0 engine (ES5, opt-in), one heap per script; the header hides Duktape behind a pImpl |
| `runtime/script/EcmaScriptMarshal.hpp` | Duktape value marshalling and per-heap state; private to the backend and its tests, not installed |
| `runtime/script/vendor/quickjs/` | Vendored quickjs-ng 0.15.1, with local changes marked `x3d-cpp` that let the call budget stop built-in functions |
| `runtime/script/vendor/duktape/` | Vendored Duktape 2.7.0, with local changes marked `x3d-cpp`: the call budget, and a property read that honours a Proxy in the prototype chain, as the MF arrays need |
| `runtime/script/tests/MockScriptEngine.hpp` | Recording engine for language-free lifecycle tests |

## Build targets

| Target | Option | Default | Installed |
|---|---|---|---|
| Seam, `ScriptSystem`, `SaiContext` | part of `x3d_cpp::sdk` | always | yes |
| `x3d_cpp::quickjs` (QuickJS; in-tree also `x3d_quickjs`) | `X3D_CPP_BUILD_QUICKJS` | ON | yes, with `QuickJsBackend.hpp` (no QuickJS headers) |
| `x3d_cpp::duktape` (Duktape; in-tree also `x3d_ecmascript_backend`) | `X3D_CPP_BUILD_DUKTAPE` | OFF | yes, with `EcmaScriptBackend.hpp` (no Duktape headers) |

The in-tree hosts (`x3d sim`, `x3d validate`, `x3d_scene_run`, `x3drc-serve`)
run Scripts on QuickJS ([ADR-0124](../../explanation/decisions/0124-quickjs-default-engine.md)).
Duktape is an ES5 engine for embedders that want it.

A `RuntimeSession` attaches a `ScriptSystem` when
[`SessionOptions::scripts`](../runtime-session.md#scripts-in-a-session) names an
engine. The C ABI embeds one engine chosen at build time; see
[C API](../c-api/index.md).

A C++ host links `x3d_cpp::quickjs` (or `x3d_cpp::duktape`) for a bundled
engine, or supplies its own `ScriptEngine`. The `x3d_embed_script` test builds
`examples/embed_minimal/script.cpp` that way.

## Interfaces and seams

### ScriptSystem

| Member | Contract |
|---|---|
| `ScriptSystem(engine, browserName, browserVersion, resolver = nullptr)` | `browserName` and `browserVersion` answer `Browser.getName()` and `getVersion()`. A null resolver becomes the IO-free null resolver |
| `setResolverWithBase(resolver, baseUrl)` | Fetches url entries and `createX3DFromURL` documents through a contextual resolver instead: each request carries the Script's recorded source base (`Scene::nodeBaseUrls`, see `setScene`), else `baseUrl`. Takes precedence over the plain resolver |
| `setScene(scene)` | The running scene: `Browser.currentScene`, and each Script's source base. Borrowed; null (the default) gives no `currentScene` |
| `setWorldUrl(url)` | `Browser.getWorldURL()` and `currentScene.worldURL` |
| `acceptBrowserRequests(accept)`, `takeBrowserRequests()` | Queue `Browser.loadURL` and `replaceWorld` as `BrowserRequest`s (`BrowserHooks.hpp`) for the host to take after the tick; until accepted those calls throw. At most `kMaxQueued` (256) wait per tick, each with at most `kMaxRequestBytes` (1 MiB) of text |
| `addEngine(engine)` | Registers a further language engine, before the first `attach`. See [Engine selection](#engine-selection) |
| `engineFor(script)` | The engine running the script; null while it is not loaded |
| `setSceneFactory(SaiContext::SceneFactory)` | Parser behind `Browser.createX3DFromString` and `createVrmlFromString` for every script, enrolled now or later. Without one those calls throw |
| `setProtoResolver(ProtoDeclarationResolver)` | Fetches the EXTERNPROTOs Scripts load or make instances of. Without one those loads fail. `RuntimeSession`, `x3d sim` and `x3drc-serve` set it |
| `setTickBudget(milliseconds)`, `tickBudget()` | The time all Scripts together run in one tick; 0 is no limit. See [Time of one tick](#time-of-one-tick) |
| `setResourceLimits(SaiContext::ResourceLimits)` | Must be called before the first `attach` |
| `setNativeMemoryLimit(bytes)`, `nativeMemory()` | The cap on what Scripts make the host hold, and its account. See [Limits](#limits) |
| `attach(node, ctx)` | Enrolls a Script node; loads and initializes it if `load` is TRUE (§29.2.3) |
| `deliverInputEvent(script, eventName, value, type, timestamp)` | Delivers one `inputOnly` event: invokes now when `mustEvaluate` is TRUE, otherwise queues it for the eventsProcessed flush |
| `setUrl(script, newUrl, ctx)` | Shuts the script down, swaps the url, reloads and initializes (§29.2.3). A `url` or `set_url` event on an enrolled Script runs it through a field-write listener, so the old program's shutdown() and the new one's initialize() run at that event's timestamp (§29.2.2). It retires the old program through `ScriptEngine::retire`, which the Duktape and QuickJS backends implement by sending the outputs shutdown() wrote as events (§29.2.3). A Script's program is replaced at most `kMaxReloads` (8) times per tick, so a program that sets its own url as it starts cannot reload without end; a later change waits for the next tick |
| `saiFor(script)`, `handleFor(script)` | The script's `SaiContext` and engine handle |
| `forEachScript(f)` | Calls `f(script, sai)` for each enrolled Script in enrolment order; `f` must not run script code or change the scene |
| `decodeInlineSource(url)` (static) | Body of the first `ecmascript:`, `javascript:` or `vrmlscript:` entry |
| `scriptSource(script)` (static) | `Script.sourceCode` if set, otherwise `decodeInlineSource(url)` |
| `shutdown()` | Unloads every script while the context is alive. An engine that throws does not stop the rest. A Script that a shutdown() adds or gives a new url to does not start |

### When a TransformSensor sees a Script output

A host queues one input per tick to move a Transform from x = 0 to 1, 2 and
3 metres, then ticks once without an input. The Transform stays inside the
sensor throughout. Its final x values are 1, 2, 3, 3 in all four cases.

| Where the Script writes the routed translation | Sensor x at the end of each tick |
|---|---|
| Input handler, default `mustEvaluate="false"` | 0, 1, 2, 3 |
| Input handler, `mustEvaluate="true"` | 1, 2, 3, 3 |
| `eventsProcessed()`, either setting | 0, 1, 2, 3 |

For same-tick sensing, set `mustEvaluate="true"` on the driving Script
and publish the pose directly in the input handler. This works when the input
arrives before the [sensor pass](execution-context.md#what-one-tick-does).
An input received in a post-cascade hook is already too late for that pass.
For a downstream consumer that needs the commanded pose immediately, route
the driver's output to it directly. Use the sensor to check the resolved pose.

### Engine selection

A Script's url is a preference list (§29.2.8; [ADR-0097](../../explanation/decisions/0097-script-engine-per-url-entry.md)). `ScriptSystem` offers each
entry, in order, to its engines in registration order. The first engine that
loads the entry runs the Script; when none does, the next entry is tried.
`Script.sourceCode` goes to the first engine that accepts and loads it.

| `ScriptEngine::urlUse(entry)` | ScriptSystem does |
|---|---|
| `Skip` | Offers the entry to the next engine |
| `Direct` | Passes the entry as the program: inline schemes (`ecmascript:`, `javascript:`, `vrmlscript:`) decoded, others as written |
| `Fetch` | Fetches the entry once through the resolver. `Ready` bytes go to each fetching engine whose `acceptsSource` takes them; `Pending` retries the same entry on a later tick; `Failed` moves on |

An entry gives way to the next when no engine takes it, its fetch fails, its
program fails to load, or its engine is unavailable (an external host that
does not start). An engine loads through `loadFromUrl(node, source, sai,
urlEntry)`, which defaults to `load`.

| Engine | `urlUse` | `acceptsSource` |
|---|---|---|
| `ScriptEngine` default | `Direct` for inline schemes, otherwise `Fetch` | anything |
| Duktape, QuickJS | `Skip` for Java entries (`java:`, `.class`, `.jar`), otherwise the default | anything but a Java class file |
| `x3drc::ProxyScriptEngine` ([external Script hosts](../../explanation/external-script-hosts.md)), language `java` | `Direct` for `java:`, `Fetch` for `.class`, otherwise `Skip` | a class file (`0xCAFEBABE`) or a `java:` name |
| `x3drc::ProxyScriptEngine`, language `ecmascript` | As Duktape and QuickJS | As Duktape and QuickJS |

`isInlineScriptUrl`, `isJavaScriptUrl` and `isJavaClassFile` in
`ScriptEngine.hpp` are the classifiers these use.

`ScriptSystem::attachTo(sys, scene, ctx)` registers the system and then enrolls the
scene's Scripts in scene order, so the nodes an `initialize()` adds are enrolled too and a
Script an earlier `initialize()` removed never starts. It then drains the events the
`initialize()` calls sent, and runs eventsProcessed for any Script they reached, in a cascade
of their own before the first tick (§29.2.3: they have timestamps less than any other event of
the Script). `X3DExecutionContext::processBeforeNow` stamps that cascade, and the handlers'
timestamp argument, one representable step before `now()`, so a first tick at `now()` itself
is still later. `RuntimeSession`, `x3d sim` and `x3drc-serve` use it. `X3DExecutionContext::addScriptSystem(sys)`, which it calls, registers
the system and wires three hooks:

| Hook | Runs | Does |
|---|---|---|
| `update(now, ctx)` | Each tick, ahead of every other system | Once per tick: measures `currentFrameRate` and `currentSpeed` from the tick interval and the viewer position, retries pending loads and `createX3DFromURL` fetches. Then prepareEvents for every loaded script, once per tick, including a tick at the same time as the last (§29.2.5) |
| `runEventsProcessed(ctx)` | After the cascade drains | Flushes deferred inputs, then eventsProcessed at most once per script that received an event (§29.2.4). Repeats while a pass delivers events, so an event one script's eventsProcessed sends reaches a lazy script in the same tick |
| `onAuthorInput(...)` | On each event that reaches a Script author field | `inputOnly`: runs the handler through `deliverInputEvent`. `inputOutput`: refreshes the script global through `ScriptEngine::updateField`, then runs `set_<field>` through `deliverInputEvent`. The script's own write to the field runs nothing |

Hosts must not forward author inputs to `deliverInputEvent` themselves; the
handler would run twice.

### SaiContext

| Member | Contract |
|---|---|
| `getField(node, field)` | Always permitted (§29.4.1) |
| `setField(node, field, value)` | Own field: posted as a cascade event, so ROUTEs fan out. Another node: requires `directOutput`; held weakly, coalesced per field, and posted as an input event by `commitDirectWrites`, which `ScriptSystem` calls when each script function returns, so the node's handlers, another Script's function and ROUTEs from the field fire (ADR-0107). An unknown, outputOnly or mistyped write is dropped, as is one to a scene node or a node this script created that is destroyed before the commit; any other node's lifetime is the caller's. Falls back to the author-field store for declared fields. The `setField(SFNode, ...)` overload takes the owner from the caller |
| `addRoute(from, fromField, to, toField)` | Requires `directOutput`. Validated like a document ROUTE: throws `std::invalid_argument` on a null node, an unknown field, a non-output source, a non-input sink or a type mismatch. Passes each endpoint's owner to `X3DExecutionContext::addRoute`, so a ROUTE to a created node ends with that node |
| `deleteRoute(...)` | Requires `directOutput`; rejects null nodes |
| `fieldInfo(node, field)` | Field type for marshalling; resolves author fields and `set_`/`_changed` aliases |
| `createX3DFromString(text, lenient = false)` | Forwards to the scene factory. Throws `INVALID_X3D` for text with `SceneTextFactory::Content::problems`; `lenient`, which `createX3DFromURL` passes, logs them instead. Keeps the created roots alive for the script's lifetime. The text's EXTERNPROTOs load through the `setProtoResolver` resolver; those that fail are logged. Its ROUTEs, author fields and PROTO bodies join the running scene through [`adoptFragment`](event-cascade.md#key-files) |
| `holdDeclaration(declaration)`, `createInstance(id)`, `loadDeclaration(id)`, `declarationState(id)` | Number a PROTO or EXTERNPROTO declaration for the script; make an instance, start a load and read the load state by that number. Expansion stops at the deadline of the script call that asked |
| `retainCreated(nodes)` | Keeps nodes the script made (`createNode`) alive for its lifetime, charged to the created-root quota |
| `browserHooks()`, `mayWrite(node)` | The scene, world url, speed, url-fetch and world-request hooks `ScriptSystem` set; whether a write to `node` passes the `directOutput` gate |
| `getName()`, `getVersion()`, `currentTime()`, `currentFrameRate()`, `print(text)` | The `Browser` object's data |
| `printError(text)` | Logs an engine error on a line of its own |
| `log()`, `logTruncated()` | Captured `print` output and script errors, and whether they hit the log cap |
| `nodeHandles()` | The script's `NodeHandleTable` |

Both engines expose mutable components and indices on a peer node's inputOutput
field value. For example, `target.translation.x = 5` and
`target.children[0] = replacement` write through the direct-output queue.
An assignment merges with earlier writes in the same callback, even if it
uses another lookup or an alias for the field. A fresh read of the target
field sees the committed value until the callback returns.

The `Browser` services beyond these (`currentScene`, `createNode`,
`createX3DFromURL`, `loadURL`, `replaceWorld`, the property forms) are one op
table, `runtime/script/BrowserServices.cpp`, that both engines expose through
a single native and an ES5 prelude; the script-side surface is in
[Script ECMAScript API](../script-api.md). The DEF, IMPORT and EXPORT table services
read and edit `Scene::defs`, `imports` and `exports` through `runtime/SceneNames.hpp`
(`scene_names`), and the route list, supported profiles, encoding and document metadata
through `runtime/script/SceneInfo.hpp` (`scene_info`); the [Java Script host](../script-host-wire.md#java-api)
uses both. Node type names, abstract types and the `X3DConstants` names come from
`runtime/script/NodeTypes.hpp` (`node_types`). An IMPORT update rewires through `wireInlineImports`. `ScriptSystem::setDocument`
gives the scripts the document (`RuntimeSession`, `x3d sim` and `x3drc-serve` set it).

A write or route call that `directOutput` forbids throws `std::logic_error`,
the safest response to the "result is UNDEFINED" clause of §29.4.1.

### ScriptEngine

Implement these to add a language backend:

```cpp
virtual ScriptHandle load(X3DNode &scriptNode, const std::string &source,
                          SaiContext &sai) = 0;
virtual void initialize(ScriptHandle handle) = 0;
virtual void shutdown(ScriptHandle handle) = 0;
virtual void retire(ScriptHandle handle);  // default: shutdown(handle)
virtual void prepareEvents(ScriptHandle handle, double now) = 0;
virtual void invoke(ScriptHandle handle, const std::string &eventName,
                    const std::any &value, X3DFieldType type,
                    double timestamp) = 0;
virtual void eventsProcessed(ScriptHandle handle, double timestamp) = 0;
virtual void updateField(ScriptHandle handle, const std::string &name,
                         const std::any &value, X3DFieldType type) {}
// Engine selection; defaults suit a ScriptSystem with one engine.
virtual UrlUse urlUse(std::string_view entry) const;
virtual bool acceptsSource(std::string_view source) const;  // default: true
virtual ScriptHandle loadFromUrl(X3DNode &scriptNode, const std::string &source,
                                 SaiContext &sai, const std::string &urlEntry);
// Compile without running; the first syntax error, or "" (default: no check).
virtual std::string syntaxError(std::string_view source);
```

`syntaxError` compiles in a heap of its own under the engine's memory limit and
runs nothing. The Duktape backend uses `duk_pcompile_lstring` and QuickJS
`JS_EVAL_FLAG_COMPILE_ONLY`. `scriptSyntaxErrors(scene, engine)` (in
`ScriptSystem.hpp`) checks every Script program in a scene, `sourceCode` or
inline url entry, and returns one `Script 'DEF': message (line N)` per failure (with
` url[i]` for a url entry), and the line, that of the Script in the file, as a number; `x3d validate` reports them as `syntax` errors
([CLI suite](cli-suite.md#validation)) and `x3d_doc_validate` as
`X3D_DIAGNOSTIC_CATEGORY_SCRIPT` ([C API](../c-api/index.md)).

Values cross the seam as `std::any` holding the runtime's own field types plus
an `X3DFieldType` tag; no language objects cross it. SFString and MFString
values keep their byte length, embedded NULs included.

An engine is single-threaded: all calls on one instance, for any of its
scripts, come from one thread at a time (see
[Tick model](../../explanation/tick-model.md)).
QuickJS stops runaway recursion with a `RangeError` at its stack limit: 1 MiB, or
three quarters of the stack left on the entering thread when that is smaller
(512 KiB secondary threads on macOS, for one). The limit is measured again
whenever a different thread enters the runtime ([ADR-0125](../../explanation/decisions/0125-caller-synchronized-sessions.md)).

SFImage pixels a script writes convert as ECMAScript's ToUint32 does, so a
pixel built with bitwise operators, such as `(0xFF << 24) | 0x11`, keeps its
bits although JavaScript holds it as a negative number.

`EcmaScriptBackend::pushValue` and `toValue` are public static marshalling
functions for unit tests.

### Seam points

| Seam | Contract |
|---|---|
| Author fields | Readers capture `<field>` declarations into `Scene::authorFields` ([ADR-0057](../../explanation/decisions/0057-scene-owned-author-fields.md)). `SaiContext` and both engines read and write through the context's store; there is no global store. Engines seed `initializeOnly` and `inputOutput` values into globals before `initialize()`. After every function they ran, and after an `updateField`, they read back only the `outputOnly` and `inputOutput` globals, posting changes as cascade events at the active timestamp; the fields the script assigned are sent in the order of their first assignment in that function, and the fields it changed only in place (`out.x = 1`) follow in declaration order (`FieldWriteOrder.hpp`); an `initializeOnly` global is never read again, so its getters do not run and an in-place change to it stays in the script. A callback the script does not define (`prepareEvents`, `eventsProcessed`, a handler) reads nothing back. A field declared without a value (and every `outputOnly` field before its first assignment) reads as its type's default (`fieldTypeDefault`: `""`, `0`, `[]`, SFTime `-1`, SFRotation `0 0 1 0`, identity matrices, `null` SFNode); the default itself is never emitted as an event. An unassigned `outputOnly` global is compared with what that program last emitted, so a reloaded program does not re-send its defaults over values an earlier program emitted |
| Node-valued author defaults | XML, JSON and ClassicVRML readers keep SFNode and MFNode defaults with DEF/USE identity; all writers emit them |
| `Script.sourceCode` | Readers store CDATA and JSON source members here; `scriptSource()` prefers it over the url. An inline `ecmascript:`/`javascript:` url body stays in the url (no reader copies it here), so a later `set_url` replaces the program |
| External url fetch | Url entries an engine fetches go through the `extract::AssetResolver` given to `ScriptSystem`, in preference order: `Ready` bytes go to the engines that accept them, `Pending` retries on a later tick (the last event of each field sent to the Script meanwhile runs once the program has started), `Failed` or a program that fails to load tries the next entry ([Engine selection](#engine-selection)). Requests use `AssetKind::Script`. The default resolver does no I/O; `x3d sim` passes `io::file::makeFileResolver()`. When every entry fails, the Script's log gets one `Script.url: no entry could be loaded: ...` line, which marks an entry every engine skips `(no engine in this host runs it)`; a url change starts over |
| `autoRefresh` | A loaded script with `autoRefresh > 0` reloads and reinitializes on that interval (§29.2.3) until `autoRefreshTimeLimit` has passed since the load that opened the window (0 = no limit). A Script loaded before the first tick opens its window at that tick |
| `load` at run time | TRUE starts an unloaded Script at the first URL, even after a failed or cancelled fetch. For a running program it reopens the refresh window. FALSE stops pending retries and refreshes. A loaded program keeps running. |
| Scene factory | `SaiContext::SceneFactory` accepts a factory taking `(text, Budget)` or `(text, Budget, ModelCapabilities)`; one made with `SceneTextFactory::withNames` also takes the `References` of the text. `codec::makeStringSceneFactory()` uses the containing document's capabilities when installed in a Script. `createX3DFromString` passes the deadline of the outermost script call in progress (`ScriptEngine::callBudget()` from its start, also for top-level code and for `createX3DFromURL` parsing, where the time the host takes to fetch does not count), so native parsing stops with the call budget |
| Node handles | Scripts hold table ids, never pointers. An id resolves to the node's owning `shared_ptr`; a dropped or unknown id resolves to null ([ADR-0048](../../explanation/decisions/0048-script-node-handles.md)) |

### Start-up

Each Script has a heap of its own, so each one pays for the constructors and `Browser` members it starts with.

| Part | When it is made |
|---|---|
| Bytecode of the preludes (`FieldTypesPrelude.hpp`, `kBrowserPrelude`, the QuickJS Date shim) | Compiled at the first load of a Script in the process, in a runtime without the Script limits. Each Script then loads the bytes into its own heap. The external host gets the source text ([script host wire](../script-host-wire.md)) |
| `Browser`, exceptions, `print` and the other globals | At load |
| A field type (`SFVec3f`, `MFColor`, ...): constructor, prototype and functions | At its first use, by the script or by a value the runtime passes to it. Until then its global is an accessor. This runs inside the call that needs it, under that call's budget and the heap cap; if it fails, the next use tries again |

The prelude captures `Array` and `Proxy` at load. A Script can replace either global or freeze `Object.prototype` before its first field constructor runs. This also applies when a handler receives the first value of a type from the runtime.

A small Script that uses one or two field types holds about 0.3 MB on QuickJS (64-bit Linux).

### Limits

| Limit | Set with | Default | On breach |
|---|---|---|---|
| Time per call into script code (load, initialize, one invoke, prepareEvents, eventsProcessed, shutdown) | `ScriptEngine::setCallBudget()` | 2 s | Interrupted and logged as a script error; the script stays loaded. A load whose top level times out fails. Covers the inside of the engines' built-in functions; one that works through tens of megabytes in a single call can run about a second over |
| Time of one Script's event functions together in one tick | The same value as the time per call | 2 s | The Script's other events [wait for the next tick](#time-of-one-tick), and its log says so once |
| Time of all Scripts together in one tick | `ScriptSystem::setTickBudget()`, `ScriptOptions::tickBudget` | None | The rest of their work [waits for the next tick](#time-of-one-tick) |
| Heap per script | `ScriptEngine::setMemoryLimit()` | 256 MiB | The allocation fails and becomes a contained out-of-memory error. One script at its cap leaves the others their full budget |
| Heaps of all one engine's scripts together | `ScriptEngine::setTotalMemoryLimit()` | 1 GiB | The same, in whichever script allocates past it. Takes effect at once; `totalMemoryUsed()` reports the sum |
| Elements converted from a script value to one MF field (or pixels to one SFImage, or pixels across all images of one MFImage) | `ScriptEngine::kMaxMFLength` (constant) | 2^22 | A `RangeError` in the script; the field gets no event. A script sets `length` for free, and the converted value lives outside the heap cap |
| Text converted from a script value to one MFString | `ScriptEngine::kMaxMFStringBytes` (constant) | 64 MiB | A `RangeError` in the script. Elements that share one string in the script are separate copies in the field |
| Field values Scripts write, nodes they create, and DEF, IMPORT, EXPORT and `<meta>` names they add, over the whole scene | `ScriptSystem::setNativeMemoryLimit()` | 512 MiB | The write or creation throws a catchable error; an output field gets no event and the log names it |
| Captured `print` log | `ResourceLimits::logBytes` | 1 MiB | Keeps the prefix; `logTruncated()` turns true |
| Scene source text, per tick | `ResourceLimits::sceneSourceBytes` | 16 MiB | Scene creation throws a catchable error |
| Scene factory calls, per tick | `ResourceLimits::sceneCalls` | 4096 | Same; failed calls still count |
| Retained created roots, PROTO instances included | `ResourceLimits::createdRoots` | 65536 | Same |
| PROTO and EXTERNPROTO declarations a script has read | `ResourceLimits::heldDeclarations` | 4096 | The read throws a catchable error |

A zero call budget, memory limit or total memory limit disables it. A zero resource limit is a
zero quota. Resource limits are per `SaiContext` and survive reloads. Source text
and factory calls start again at each tick; the others never reset. They are
separate from heap limits and do not account for parser expansion or route
creation.

The native memory account charges a field for the last value a Script wrote to it, at
its size in memory when over 256 bytes, and 1 KiB for each node of a created
scene or instance, plus the length of the text a scene was created from. The
charge ends when a smaller value replaces the value, when the node is destroyed, or, for created nodes, when the Script that made them
unloads. It covers Scripts of every engine, Java and the browser's own included. A write
the host or a ROUTE makes is not charged.

#### Time of one tick

The event functions of one Script get one call budget together in each tick.
Its other events wait for the next tick, in order, and at most 1024 of them
(`kMaxCarried`) are kept. A Script can send itself events without end, for example when each
event adds a new TimeSensor with a ROUTE back to the Script: the limit of one event per
field and timestamp (§4.4.8.3) applies to each new node separately. A zero call budget disables
this limit too.

`ScriptSystem::setTickBudget` limits the time of all Scripts of one tick
together. No call starts once the time is used, so a tick runs over by one call
at most (a load is two, the program and `initialize()`). The rest waits:

| Waiting | Later |
|---|---|
| Events | Run first in the next tick, with their own timestamps and in order for each Script. A Script keeps its latest 1024 (`kMaxCarried`) and logs once when older ones are dropped |
| `eventsProcessed()` | Runs once the Script's waiting events have run |
| `prepareEvents()` | Skipped for this tick |
| Loads, reloads and url changes | The next tick with time left |

The next tick starts with the first Script that had to wait, so each gets its
turn. The first Script to wait logs that the time ran out, once for a session.
Until the first tick the limit is the larger of the tick and call budgets, so
that a world's Scripts can start together. Each entry of a `url` that is tried gets
a call budget of its own. What the engine sets up before the program runs does not count
towards the call budget.

#### Errors

Script errors (a throw in a handler, a syntax error at load, a call-budget
interrupt, an out-of-memory error) go to the script's `SaiContext` log as one
line, `<where> error: <message>`, in both engines, starting a new line when
`print` output without a final line break came before it (`SaiContext::printError`);
a host reads them with `RuntimeSession::scripts()->saiFor(script)->log()`, and a
C host with `x3d_session_script_log`. They share the `print`
cap, so a handler that fails every tick stops adding to the log once it is
full. Neither engine writes to stderr.

Every Duktape entry runs under `duk_safe_call` with C++ exceptions, so a script
error during marshalling (a throwing getter, `toJSON`, Proxy trap or global
accessor) cannot abort the host. A throw during readback drops that field's
event for that callback and is logged; QuickJS readback likewise drops the
field on a pending exception. An `outputOnly` assignment whose readback threw
stays pending for the next readback, which the next callback makes even if the script does not
define it. Native callbacks never let a C++ exception
cross the engine's C frames: after the execution context retires, node handles
read as `null` and the clock as 0. The QuickJS backend keeps its field-type
prototypes and output field slots in native context state, out of script reach.

A handler may enroll or detach Scripts (`createX3DFromString` plus insertion, a
`directOutput` write): ScriptSystem walks its list by index and defers erasing a
detached entry until the walk ends, and an entry's deferred events are taken as
a batch, so events a handler defers run in the next pass.

A scene edit a Script makes (`removeRootNode`, `addRootNode`) can drain the
cascade before its function returns. A function never starts inside another
of the same Script:

| While a Script's function, initialize() or top-level code runs | ScriptSystem does |
|---|---|
| An event reaches one of its inputs, `mustEvaluate` TRUE or not | Queues it for the eventsProcessed flush |
| An event reaches one of its inputOutput fields | Queues the variable update and the `set_` call together |
| Its node leaves the scene | Shuts it down when the outermost call returns |
| Its `url` changes | Replaces the program when the outermost call returns |
| A nested engine call happens anyway | Runs under the outer call's deadline (both backends) |

A `directOutput` write to a scene node or a node the script created is held
weakly until the function returns: if the function destroyed the node
meanwhile, the write is dropped. A ROUTE
`addRoute` makes to a node outside the scene (one the script created) is
tracked through that node's owner and dropped once the node is destroyed
([execution context](execution-context.md#host-retained-nodes)).

## How it is tested

| CTest target | Covers |
|---|---|
| `x3d_script_system` | §29.2 lifecycle and event ordering with `MockScriptEngine` |
| `x3d_sai_context` | `SaiContext` field access, gates and route validation |
| `x3d_quickjs_backend` | QuickJS marshalling, Browser object, field types, node fields, limits |
| `x3d_script_author_runtime` | Author-field seeding, readback, routed outputs and peer field element writes |
| `x3d_session_scripts` | `SessionOptions::scripts`: inert without an engine, ROUTEs, the scene factory, pending fetches, and Scripts in a late Inline fetched against its base |
| `x3d_script_corpus_e2e` | Corpus scripts through the full runtime |
| `x3d_browser_services` | Browser services on every built engine |
| `x3d_ecmascript_backend`, `x3d_ecmascript_corpus_smoke` | Duktape backend and corpus scripts (`X3D_CPP_BUILD_DUKTAPE`) |
| `x3d_quickjs_swap` | The same scripts on both engines give the same traces ([ADR-0022](../../explanation/decisions/0022-scriptengine-second-backend-swap-test.md)); built with `X3D_CPP_BUILD_DUKTAPE` |

Script conformance gaps are tracked as `SCRIPT-*` entries in
`docs/conformance/findings.yaml`.

### Measuring packed MFVec3f output

Run the manual benchmark in a Release build with QuickJS and tests enabled.

```sh
cmake -S . -B build-mf -G Ninja -DCMAKE_BUILD_TYPE=Release -DX3D_CPP_BUILD_TESTS=ON
cmake --build build-mf -j4 --target x3d_mfvec3f_bench x3d_mfvec3f_bench_test
build-mf/x3d_mfvec3f_bench_test
build-mf/x3d_mfvec3f_bench
```

Both executables use a private build of QuickJS with a prototype in
`runtime/script/tests/PackedOutput.inc`. Hosts and the CLI retain the ordinary
Script API. Each CSV row reports one representation and size over 30 frames
after five warmups. Both paths use the existing assignment, event and native
memory accounting code.

The prototype accepts a fixed, unshared, attached `Float32Array` as an
`outputOnly` MFVec3f value. It copies only the view's finite xyz triples,
including an empty view, up to `ScriptEngine::kMaxMFLength` vectors.
Raw buffers, other typed arrays, DataView, partial triples and invalid
values fail readback for that field. The next callback can recover. The JS
view stays live for in-place mutations and the native copy owns its data.
The test compares output order, repeated assignments, changes through aliases,
inputOutput fields and recovery against ordinary object arrays.

| Case | Timed work |
|---|---|
| `transfer` | Assign the same prebuilt array each frame, read it back and process the event |
| `allocate` | Construct and populate a new array inside each callback, then do the same transfer |
| `scene` | Update z in place, assign the array, ROUTE to `Coordinate.point` on a TriangleSet, run `RuntimeSession::tick` and extract `delta()` |
| `rebuild` | Same scene, constructing every vertex afresh each frame |

CPU and elapsed milliseconds are per frame. Live bytes cover the engine's
charged heap after the run. Payload bytes count one native vector, excluding
additional copies in event delivery and extraction. The benchmark checks every
component outside the timer, including the extracted mesh in the scene case.
It excludes startup, file I/O and rendering.

On Linux x86-64 with GCC 14.2 and a Xeon Platinum 8573C, the median of
five runs gave these per-frame CPU times in milliseconds. Each pair lists
ordinary objects first and packed floats second.

| Vertices | Transfer | Allocate | Scene with reuse | Scene with rebuild |
|---:|---:|---:|---:|---:|
| 1,023 | 0.033 / 0.012 | 1.341 / 0.521 | 0.190 / 0.201 | 1.435 / 0.604 |
| 12,288 | 0.487 / 0.143 | 16.27 / 7.04 | 1.88 / 2.18 | 17.39 / 6.41 |
| 49,152 | 2.025 / 0.651 | 64.36 / 22.44 | 7.19 / 8.30 | 69.10 / 25.30 |

At 49,152 vertices the reused scene held 7,567,632 / 883,872 live JS
bytes and copied a 589,824-byte native payload in either case. Packed data
cut conversion and construction costs. Reusing ordinary vectors gave the
lowest median frame time at every size when only z changed. The ranges
overlap (6.98–8.59 / 8.07–10.11 ms at the largest size). Keep this a
benchmark experiment. These results alone do not justify a new Script API.

## Related specs and ADRs

- ISO/IEC 19775-1 §29 (Script component) and §4.4.8.3 (event model);
  ISO/IEC 19777-1 (ECMAScript binding).
- [Script ECMAScript API](../script-api.md)
- [Run Scripts in your host](../../how-to/run-scripts-in-your-host.md)
- [ADR-0013: ECMAScript engine choice](../../explanation/decisions/0013-js-engine-choice.md)
- [ADR-0124: QuickJS is the default ECMAScript engine](../../explanation/decisions/0124-quickjs-default-engine.md)
- [ADR-0014: Dynamic field foundation](../../explanation/decisions/0014-dynamic-field-foundation.md)
- [ADR-0022: Second ScriptEngine backend and swap test](../../explanation/decisions/0022-scriptengine-second-backend-swap-test.md)
- [ADR-0097: One ScriptSystem picks a Script's engine per url entry](../../explanation/decisions/0097-script-engine-per-url-entry.md)
- [ADR-0107: directOutput writes are input events](../../explanation/decisions/0107-directoutput-writes-are-input-events.md)
- [ADR-0048: Script node handles](../../explanation/decisions/0048-script-node-handles.md)
- [ADR-0057: Scene-owned author fields](../../explanation/decisions/0057-scene-owned-author-fields.md)
- [Routes subsystem](routes.md)
- [Seam matrix](../seam-matrix.md)
- [Architecture](../../explanation/architecture.md)
