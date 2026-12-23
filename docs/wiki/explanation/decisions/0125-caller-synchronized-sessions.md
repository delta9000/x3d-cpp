---
title: "ADR-0125: Sessions are caller-synchronized, not thread-bound"
summary: "A session, tileset or document may be used from any thread as long as one thread uses it at a time; the adapter stops comparing thread identities."
tags: [adr, c-api, sdk, threading]
updated: 2026-12-16
related:
  - 0089-c-api-abi.md
  - 0122-api-roles.md
  - ../../reference/c-api/index.md
  - ../../reference/native-host-contract.md
---

# ADR-0125: Sessions are caller-synchronized, not thread-bound

## Status

Accepted; implemented. The adapter keeps an in-call gate per session and
tileset instead of a thread identity, and the QuickJS backend moves each
Script runtime's stack limit when the calling thread changes.

## Context

The C adapter records `std::this_thread::get_id()` when it creates a session
or a tileset and returns `X3D_ERR_THREAD` to every call from another thread,
`x3d_session_destroy` included. A session whose creating thread has exited
can never be destroyed.

The [native host contract](../../reference/native-host-contract.md) tells a
host to prepare a replacement session and swap it in at a frame boundary. A
render loop that must not stall prepares it on a loader thread, which the
adapter forbids. The hosts this boundary serves hit the rule in three places.

| Host | Need |
|---|---|
| Native wgpu and CAVE hosts (Rust) | Load and create on a loader thread, then tick and extract on the frame thread. A Rust wrapper can be `Send` only if any thread may use and drop the session. |
| Python (`ctypes`) | A finalizer runs on whichever thread collects the object. |
| Audio | `x3d_session_render_audio` is pulled from the device's callback thread. |

Nothing in the runtime needs a fixed thread. Its thread-local state is
per-call scopes and lookup caches, none of which outlives a call with meaning,
and the C++ rule is already "one thread drives the context
and extractor". QuickJS records the stack top of the thread that last entered
it and offers `JS_UpdateStackTop` for a move. Jolt and Duktape need only
exclusive access.

Two rules were considered.

| Rule | Why not |
|---|---|
| Keep thread identity and add `x3d_session_adopt_thread` | The host must still call it at every hand-over, and a finalizer or an audio callback has no natural place to do so. |
| Internal locking | A lock per call costs every single-threaded host, and callbacks that re-enter would need a recursive one. |

## Decision

A session, tileset or document is externally synchronized: any thread may
call it, and the host guarantees that one thread at a time does. This is the
rule Rust expresses as `Send` and not `Sync`.

1. The adapter stops comparing thread identities. `X3D_ERR_THREAD` is removed.
2. The adapter keeps an atomic in-call flag for each session and tileset. A
   call that finds another call in progress returns `X3D_ERR_BUSY`, from
   another thread as it does from a callback. The check is a diagnostic and
   not a lock.
3. A backend that tracks its thread is told when the calling thread changes.
   The adapter and `RuntimeSession` do this at entry (QuickJS:
   `JS_UpdateStackTop`), so a host calls nothing extra.
4. Callbacks run on the thread that is inside the call that triggers them.
5. `x3d_session_destroy` and `x3d_tileset_destroy` work from any thread while
   no call is in progress.
6. `x3d_last_error` stays thread-local. `x3d_cancel_request` and
   `x3d_cancel_reset` stay callable from any thread at any time.
7. Audio keeps the one-thread-at-a-time rule. A host that pulls audio on a
   device thread serializes the pull with its ticks.

## Consequences

**Positive:**

- A host builds a session on a loader thread and swaps it in between frames.
- Rust wrappers are `Send`, and Python finalizers can release a session.
- A session whose creating thread has exited can be destroyed.
- The C and C++ surfaces state the same rule.

**Trade-offs / costs:**

- Two threads that race into a session are a host bug. The in-call flag
  reports most such races and cannot report all of them.
- A sanitizer job runs the adapter tests with a session handed between
  threads, Scripts and physics enabled.
- Audio on a device thread shares the session's exclusion with the frame
  thread until audio rendering reads from a snapshot of its own.

## Related

- [ADR-0089: Version the C ABI independently of the C++ SDK](0089-c-api-abi.md)
- [ADR-0122: The C++ runtime is canonical and the C ABI is the host boundary](0122-api-roles.md)
- [C API: calling rules](../../reference/c-api/calling-rules.md#threads)
