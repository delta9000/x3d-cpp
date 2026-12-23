---
title: "ADR-0048: Script SFNode Handles Are Table Ids, Resolved to Owning References"
summary: A script engine never holds a C++ node pointer. Each backend interns nodes into a per-script NodeHandleTable (weak_ptr slots) and gives the engine an unforgeable integer id, stored in a Duktape hidden symbol or a QuickJS class opaque. Resolving an id yields the node's real owning shared_ptr, or null for an unknown id or a destroyed node. This replaces raw pointers split into forgeable JS numbers and rebuilt as no-op-deleter shared_ptrs.
tags: [adr, script, sai, memory-safety, security]
updated: 2026-09-25
related:
  - ../../reference/subsystems/system-script.md
  - 0013-js-engine-choice.md
  - 0014-dynamic-field-foundation.md
  - 0022-scriptengine-second-backend-swap-test.md
---

# ADR-0048: Script SFNode Handles Are Table Ids, Resolved to Owning References

## Status

Accepted

## Context

A script sees an `SFNode` as a JS object. Before this decision, both backends put
the raw `X3DNode*` on that object and turned it back into an `SFNode` on the way
out as `SFNode(ptr, [](X3DNode *) {})`, a `shared_ptr` with a no-op deleter. That
caused three defects:

1. **Forgeable handles (QuickJS).** QuickJS has no hidden property keys, so the
   pointer was stored as two ordinary number properties (`"\xff" "x3dNodeLo"` /
   `"…Hi"`). A script could copy them onto a plain object, or edit them, and the
   runtime would dereference the result. Test T15b reproduced this against the
   old code: the forged copy added a live route. Script source comes from
   document content, so this let a hostile X3D file aim the runtime at an
   arbitrary address.
2. **Dangling references.** An `SFNode` a script wrote into a field (for example
   `children`) was a non-owning alias. When the real owner dropped the node, the
   scene graph held a dangling pointer. The alias also had its own control block,
   so `weak_ptr`s taken from it never tracked the real object.
3. **Nothing checked liveness.** A handle to a node the scene had since dropped
   was dereferenced anyway.

The X3D ECMAScript binding (ISO/IEC 19777-1) treats an `SFNode` value as a node
*reference*. When a script routes a node into `children`, that is the same
sharing a DEF/USE produces. So the fix follows the standard: a script-produced
`SFNode` must be an owning reference.

## Decision

- `runtime/script/NodeHandleTable.hpp` holds one table per script, owned by that
  script's `SaiContext` (`nodeHandles()`). `intern(SFNode)` returns a stable
  `uint32_t` id per live node, and each slot holds a `weak_ptr`. A dead slot at a
  recycled address gets a fresh id, so an old handle never aliases a new node.
  `resolve(id)` returns the owning `shared_ptr`. It returns null for an unknown
  id or a destroyed node.
- **Duktape** stores the id under a `\xff`-prefixed key. That is a Duktape hidden
  symbol, which ECMAScript code cannot read, enumerate or create. The
  `SaiContext*` lives in the global stash, which is also unreachable from script.
- **QuickJS** registers a native `X3DNode` class per runtime and stores the id in
  the object's opaque slot. `JS_GetOpaque(v, classId)` checks the class, so a
  plain object never resolves.
- `Browser.addRoute` / `deleteRoute` receive the resolved node. A null node is
  `INVALID_NODE`, and `addRoute` also validates fields, direction and type, as
  in the Script/SAI subsystem page.
- The route callbacks coerce their string arguments first, hold every C++ object
  in an inner scope, and call `duk_error` only after that scope has unwound. When
  Duktape still raised errors by longjmp, each rejected call otherwise leaked a
  node reference (LeakSanitizer caught this).

### Engine error containment (amended 2026-09-25)

Reading a value back from a script can run script code: a global accessor,
`toJSON`, getters, a Proxy trap. In Duktape a throw there happened outside any
`duk_pcall`, so the fatal handler ran and aborted the host process. Any document
with a Script could crash the embedder. Test T15f reproduced this.

- Duktape is compiled as C++ with `DUK_USE_CPP_EXCEPTIONS` (a local change in
  `duk_config.h`, applied only to C++ compiles). Script errors are C++
  exceptions, so they unwind the backend's frames with destructors run. On MSVC
  both Duktape targets build with `/EHs`, because the API is `extern "C"` and now
  throws.
- Every Duktape entry runs under `duk_safe_call` through `protectedRun` /
  `callGlobal`: install, seeding, readback, handler dispatch, `prepareEvents`,
  `initialize`, `eventsProcessed`, `shutdown`. The global lookup is included,
  because a script can make a handler name a throwing accessor.
- A throw during readback drops that one field's event for that callback. It is
  logged, and the script keeps running.
- QuickJS never aborted, but it ignored the pending exception and emitted
  whatever the conversion had half-read. Its readback now drops the field and
  clears the exception, and seeding clears an exception from a throwing setter.
  T15f runs the same five hostile cases against both engines.

### Call budget (amended 2026-09-25)

A handler, or a script's top level, that never returns used to hang the host.
Script source comes from the document, so this is the same exposure as above.

- `ScriptEngine::setCallBudget()` sets the wall-clock budget. The default is
  `kDefaultCallBudget` (2 s), and zero disables it.
- Each public entry into script code gets its own budget: `load` (the top
  level), `initialize`, one `invoke`, `prepareEvents`, `eventsProcessed` and
  `shutdown`. The budget covers reading the call's outputs back.
- Duktape builds with `DUK_USE_INTERRUPT_COUNTER` and `DUK_USE_EXEC_TIMEOUT_CHECK`
  (local `duk_config.h` changes). The heap udata is the script's `CallDeadline`.
  Once the deadline passes, Duktape raises a `RangeError` and keeps raising it
  until the deadline is disarmed, so a `try`/`catch` loop cannot outlast it.
- QuickJS uses `JS_SetInterruptHandler` on the script's runtime, which raises
  an uncatchable "interrupted" error.
- Both engines poll that check from bytecode, so one built-in call over an
  array-like that claims a huge `length`, or a loop of slow built-ins on long
  strings, ran for minutes or without end. The vendored sources now poll inside
  the built-in loops and charge long string, BigInt and enumeration work to the
  poll counter (amended 2026-12-23).
- An interrupted call is a script error: it is logged, and the script stays
  loaded. A load whose top level times out fails. T15g covers a plain infinite
  loop, a catch-and-continue loop, unbounded recursion (stopped by each
  engine's own recursion limit) and a top-level loop against both engines.
- Within its budget a script could still allocate gigabytes, so
  `ScriptEngine::setMemoryLimit()` caps script heaps. The default is
  `kDefaultMemoryLimit` (256 MiB), and zero disables it.
    - Duktape allocates through a counting allocator per script. Each block
    carries a size header, and the counts live in the heap udata `HeapState`
    alongside the deadline. Past the cap an allocation fails, Duktape collects
    garbage and retries, then raises "alloc failed".
    - QuickJS gives each script its own `JSRuntime` and uses
    `JS_SetMemoryLimit` on it, so the cap is per script as in Duktape
    (amended 2026-11-15; until then one shared runtime capped all scripts
    together, so one script could use up the others' budget).
    - `ScriptEngine::setTotalMemoryLimit()` (default 1 GiB) caps the sum over
    all of one engine's scripts, so the number of Script nodes in a document
    does not multiply the bound (amended 2026-11-15). Duktape's counting
    allocator and QuickJS's allocator functions (`JS_NewRuntime2`) charge
    every block to the engine's account as well as to the script's.
    - Either way the out-of-memory error is contained like any script error.
    - What a script writes to a field, and the nodes it creates, live outside
    both heaps. `NativeMemory` counts them for the whole scene, 512 MiB by
    default, and refuses the write or creation that passes it (amended
    2026-12-23).
    T15h stops an allocate-forever handler at a 16 MiB cap (peak process RSS
    28 MB) well inside a 10 s budget, and the script keeps working.

## Consequences

- A script can no longer fabricate a node reference. The worst it can do is name
  a node it was given.
- Script-held handles do not keep nodes alive. A pending cascade event or a
  field value does, as it should.
- The table grows with the number of distinct nodes a script has seen over its
  lifetime (one `weak_ptr` plus one map entry each). For realistic scripts this
  is small. A long-running script that touches an unbounded stream of distinct
  nodes would need slot recycling, which is not implemented.
- Tests that passed stack nodes through `SFNode(&node, [](X3DNode *) {})`
  relied on the old borrowed-pointer semantics. They now use `make_shared`.
- A script can no longer crash the host through a throwing accessor, `toJSON`
  or Proxy (see "Engine error containment"), or hang it or exhaust memory with
  a runaway loop (see "Call budget"). Native stack depth is bounded by each
  engine's own recursion limits (T15g).

## Amendment (2026-11-11): field access on handles

A handle now exposes the node's fields as properties (`node.translation`,
`node.set_scale = v`), as ISO/IEC 19777-1 specifies for SFNode. The id scheme
above is unchanged. In Duktape the handle is a Proxy whose target carries the
hidden id; hidden-symbol keys bypass Proxy traps, so the id stays unreachable
and `extractNode` reads it through the Proxy. In QuickJS the `X3DNode` class
gains exotic `get_property`/`set_property` hooks. Both route through
`SaiContext::getField`/`setField`, so the `directOutput` gate still decides
every cross-node write.

## Amendment (2026-12-23): one object per node

Every reference to a node was a new engine object, so `a == b` was false for two
references to one node. Each engine now keeps the object it made for a handle id
and returns it again. QuickJS holds it weakly: a class finalizer removes the
entry. Duktape has no weak references, so its table holds the Proxy and drops
the entries of destroyed nodes in amortized sweeps.

## Related

- [Script / SAI Runtime subsystem](../../reference/subsystems/system-script.md)
- [ADR-0014: Dynamic Field Foundation](0014-dynamic-field-foundation.md): the
  author-field store, whose raw-pointer keying was fixed in the same change
- Tests: `runtime/script/tests/ecmascript_backend_test.cpp` and
  `quickjs_backend_test.cpp` (T15b, T15c, T15d, T15f, T15g, T15h)
- [ADR-0013: ECMAScript Engine Choice for Script/SAI](0013-js-engine-choice.md)
- [ADR-0022: Second ScriptEngine Backend (QuickJS) + Behavioral Swap-Test as the Genericity Proof](0022-scriptengine-second-backend-swap-test.md)
