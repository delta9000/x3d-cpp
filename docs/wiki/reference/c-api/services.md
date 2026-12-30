---
title: "C API: physics, H-Anim, audio and Scripts"
summary: "Enable and query rigid-body physics, H-Anim tables, mass and IK, pull audio, and run Scripts on the linked engine or an embedder's host through the C ABI."
tags: [reference, c-api, sdk]
updated: 2026-12-29
related:
  - index.md
  - ../subsystems/physics.md
  - ../subsystems/hanim.md
  - ../subsystems/sound.md
  - ../subsystems/system-script.md
  - ../script-host-wire.md
---

# C API: physics, H-Anim, audio and Scripts

## Rigid-body physics

With `X3D_CPP_BUILD_PHYSICS=ON`, sessions attach Jolt by default.
`x3d_session_tick` advances rigid bodies, joints and collision sensors using
a fixed-step clock. Set `x3d_session_options.disable_physics`
to a nonzero value to disable physics for that session. Zero, an older
`struct_size` that ends before the field, or omitted options keep the default.

| `x3d_session_options` member | Default | Meaning |
|---|---|---|
| `physics_fixed_step` | 1/60 | Seconds of one step, at most 1 |
| `physics_max_substeps` | 16 | The most steps one tick takes; time past them is dropped |
| `physics_max_frame` | 0.25 | The longest elapsed time, in seconds, one tick integrates |
| `physics_max_bodies` | 1024 | Bodies one RigidBodyCollection holds, at most 400,000. A body past it is dropped |
| `physics_worker_threads` | 0 | Jolt worker threads, at most 256. Results with 0 do not depend on the machine; with N they are repeatable only for the same N |

A negative or non-finite time, or a count past its maximum, is
`X3D_ERR_ARGUMENT`.

`x3d_build_info.physics_backend` is `"jolt"` when the library includes Jolt and
NULL otherwise. A build without physics ignores `disable_physics`. The browser
WebAssembly build includes Jolt and runs it on the page's thread.

`x3d_session_body_state` reads a RigidBody's engine state in world coordinates:
position, axis-angle orientation, linear and angular velocity, and `awake` (0
while the engine has put it to sleep).

| Error | When |
|---|---|
| `X3D_ERR_TYPE` | The node is not a RigidBody |
| `X3D_ERR_NOT_FOUND` | The engine does not simulate the body: no backend, physics disabled, not in an enabled collection, disabled or dropped |

To keep a model on a body, add ROUTEs from the body's `position` and
`orientation` to a Transform's `translation` and `rotation`, in the file or with
`x3d_session_add_route`; no per-frame copying is needed
([Drawing a body](../subsystems/physics.md#drawing-a-body)). See
[Physics](../subsystems/physics.md).

### Contacts

With `x3d_session_options.report_contacts` nonzero, `x3d_session_contact_count` and
`x3d_session_contact_at` list the pairs of CollidableShapes that touched or parted in the last
tick. They need no CollisionSensor in the scene. Without the option, or without physics, both are
`X3D_ERR_UNSUPPORTED`.

```c
size_t count = 0;
x3d_session_tick(session, now);
x3d_session_contact_count(session, &count);
for (size_t i = 0; i < count; ++i) {
  x3d_contact_data hit;
  if (x3d_session_contact_at(session, i, &hit, sizeof hit) != X3D_OK) break;
  if (hit.phase != X3D_CONTACT_PHASE_BEGAN) continue;
  if (hit.bodies[0] != drone && hit.bodies[1] != drone) continue;
  const int other = hit.bodies[0] == drone ? 1 : 0;
  if (hit.approach_speed > 3.0f) damage(hit.shapes[other], hit.impulse);
}
```

| `x3d_contact_data` member | Meaning |
|---|---|
| `bodies`, `shapes` | The RigidBody (NULL for a shape no body holds, such as scenery) and the CollidableShape of each side. A handle from `x3d_session_find_def` compares equal to the one here |
| `phase` | `X3D_CONTACT_PHASE_BEGAN`, `_TOUCHING`, or `_ENDED` in the one tick after the pair parted |
| `point`, `normal`, `depth` | The strongest contact, in world coordinates; the normal points from `bodies[0]` to `bodies[1]` |
| `impulse` | Newton seconds along the normal, summed over the tick's steps. Divide by the time stepped for a mean force |
| `approach_speed` | Metres per second at which they closed before the contact stopped them |

The list lasts until the next tick. A node that has left the scene since it was hit keeps its
entry, and its handle reports `X3D_ERR_DETACHED`. See
[Contacts for the host](../subsystems/physics-contacts.md#contacts-for-the-host) for how a pair is counted.

## H-Anim

| Function | Behavior |
|---|---|
| `x3d_hanim_name_count`, `x3d_hanim_name_at` | The HAnim 2.0 standard names (`X3D_HANIM_JOINTS`, `_SEGMENTS`, `_SITES`): name, parent in the full hierarchy and first level of articulation, in static storage. A Site name appends `_pt`, `_tip` or `_view`. |
| `x3d_session_hanim_mass` | §26.3.4 combined mass, centre of mass and inertia tensor (symmetric 3×3, about the centre, world axes) of an HAnimHumanoid's `segments`, each placed by its first-path world transform as of the last tick (`humanoidMassProperties`). `X3D_ERR_TYPE` for another node. |
| `x3d_session_hanim_ik` | §26.3.3 stiffness-weighted CCD (`solveJointChainIK` with the scene's frame above the first joint): rotations that move an effector in the tip joint's frame toward a world target, root first, 4 floats each. The host writes them to the joints' `rotation`. `iterations` <= 0 uses 16 (at most 256); a negative `tolerance` uses 1e-4. A chain of more than 4096 joints is `X3D_ERR_LIMIT`; an empty chain or a non-finite point is `X3D_ERR_ARGUMENT`. |

`X3D_DIAGNOSTIC_CATEGORY_HANIM` from `x3d_doc_validate` reports names and hierarchy
against the same tables. See [H-Anim](../subsystems/hanim.md).

## Audio

Set `x3d_session_options.enable_audio` to a nonzero value to attach the built-in
DSP backend. The default is off, including for options structs that end before
this field. An audio-enabled tick updates the sound graph and listener pose.
Audio samples are computed only when the host calls
`x3d_session_render_audio(session, out, frames, channels, sample_rate)`.

| Parameter or result | Contract |
|---|---|
| `out` | Caller-owned storage for at least `frames * channels` floats, interleaved by frame. Stereo is left then right. |
| `frames`, `channels`, `sample_rate` | 1 to 16,384 frames, 1 to 32 channels, and a finite rate greater than zero and at most 384,000 Hz. |
| `X3D_OK` | Renders every Sound, SpatialSound and AudioDestination and adds them, as `SoundSystem::renderMix` does. The sum is not limited and can pass 1. With no destination, fills the buffer with zeros. |
| `X3D_ERR_ARGUMENT` | A required pointer is NULL, or a frame count, channel count or rate is out of range. |
| `X3D_ERR_UNSUPPORTED` | Audio was disabled at session creation. |

`x3d_session_options.max_voices` bounds how many Sound and SpatialSound nodes play
at once, ranked as §16.2.2 gives (`SoundSystem::setMaxVoices`). 0 plays all.

Each pull advances DSP state, including oscillator phase, even when several
pulls use the same scene timestamp. `x3d_session_tick` advances the scene clock
and delivers queued events. Spatialization follows the destination's graph and
the current scene listener. Output uses the SDK's speaker mixing rules for
mono, stereo, quad and 5.1 and discrete mixing for other widths. Output lanes
beyond the destination's channel capacity are silent. See
[Sound](../subsystems/sound.md) for listener selection and mixing.

The adapter resolves audio URLs against the session's document directory. It
fetches WAV bytes through `resource_handler` with `X3D_RESOURCE_KIND_AUDIO`, or from
the local file system when no handler is set. A library built with
`X3D_CPP_BUILD_MPG123` also decodes MP3. A MovieTexture sounds once the host has
given it a [movie](render-feed.md#movies).

A MicrophoneSource or StreamAudioSource sounds as `x3d_session_options.audio_input_handler`
(minor 17) says. It runs during the pull, once for each source that is enabled, active and on
the way to an output, and writes one or two channels at the pull's rate. Without it, and where
it returns another count, the source is silent. The library opens no device: the host captures
the sound and asks the user. A StreamAudioDestination has no C call.

## DIS

A library built with `X3D_CPP_BUILD_DIS` (`X3D_FEATURE_DIS`) lets the
[DIS nodes](../subsystems/dis.md) exchange PDUs over UDP, at the addresses that
`x3d_session_options.dis_handler` (minor 17) allows. Without a handler every DIS node is
standalone.

| Call | Behavior |
|---|---|
| `dis_handler` | Runs inside a tick, for each node whose combination of address, port and relay is not open yet. Nonzero opens it, for every node there. 0 leaves this node without a network. |
| `x3d_session_dis_reopen` | Closes every address, and the next tick asks about each again. A host calls it when its user has answered, or takes an answer back. Writers send CreateEntity again. |

An address can be a name, which the tick then looks up.

## Scripts

The library embeds at most one script engine, chosen when it is built with the
CMake cache variable `X3D_C_API_SCRIPT_ENGINE`:

| Value | Engine |
|---|---|
| `AUTO` (default) | QuickJS when `X3D_CPP_BUILD_QUICKJS` is on (the default), else Duktape when `X3D_CPP_BUILD_DUKTAPE` is on, else none |
| `QUICKJS` | QuickJS; requires `X3D_CPP_BUILD_QUICKJS` |
| `DUKTAPE` | Duktape (ES5); requires `X3D_CPP_BUILD_DUKTAPE` |
| `NONE` | No engine |

`x3d_build_info.script_engine` is `"quickjs"`, `"duktape"` or NULL. With
`x3d_session_options.scripts` nonzero the session runs every Script node,
including those in Inlines loaded later, and `Browser.createX3DFromString`
parses with the SDK's string scene factory. External Script urls go to the
`resource_handler` as `X3D_RESOURCE_KIND_SCRIPT`, or are read from the document's
directory without a handler. Without an engine, `scripts` makes
`x3d_session_create` return `X3D_ERR_UNSUPPORTED`. Engines are in
[Script execution](../subsystems/system-script.md).

| `x3d_session_options` member | Default | Meaning |
|---|---|---|
| `script_call_budget_ms` | 2000 | Wall-clock time of one call into script code. A call past it is interrupted and logged as a script error. One Script's event functions together get the same time in one tick |
| `script_tick_budget_ms` | None | Time of all Scripts together in one tick (minor 10). The rest of their work [waits for the next tick](../subsystems/system-script.md#time-of-one-tick). Also applies to a `script_host` |
| `script_memory_bytes` | 256 MiB | Heap of one Script |
| `script_total_memory_bytes` | 1 GiB | Heaps of all Scripts together |
| `browser_name`, `browser_version` | `x3d-cpp`, `4.1` | `Browser.getName()` and `getVersion()` |

`UINT32_MAX` or `UINT64_MAX` removes a limit. The limits apply to the linked
engine; a `script_host` has its own `call_budget_ms`.

`x3d_session_script_log(session, &buffer)` returns what the session's Scripts
wrote since the previous call: `Browser.print` output and the errors their
programs raised while loading or handling events, one `NAME: line` per line,
`NAME` being the Script's DEF name or `Script`. An engine error always starts a
line of its own. Each Script logs at most 1 MiB over its lifetime. Reading does not make
room, and output past the bound is dropped. The buffer is empty when nothing was written; free it
with `x3d_buffer_free`.

### The Browser object

A session and its Scripts share these values (minor 10). What a Script sees is in the
[Script API](../script-api.md#browser-object).

| Function | Behavior |
|---|---|
| `x3d_session_description`, `x3d_session_set_description` | The world's description, for a window title. Either side sets it; over 64 KiB is `X3D_ERR_LIMIT` |
| `x3d_session_set_rendering_properties` | Replaces what `Browser.getRenderingProperties` returns. `x3d_session_options.rendering_properties` sets it before the Scripts start |
| `x3d_session_set_browser_option` | Declares that the host honours an option of ISO/IEC 19775-1 Table 9.2, and sets it. Scripts can change only such options. `x3d_session_options.browser_options` declares them before the Scripts start. `X3D_ERR_ARGUMENT` for a name or value the table lacks |
| `x3d_session_browser_option` | The value now, which a Script may have changed. `X3D_ERR_NOT_FOUND` for an option the host has not declared |

The runtime itself honours two options, which every host has:

| Option | Effect |
|---|---|
| `EnableInlineViewpoints` (`TRUE`) | With `FALSE` the viewpoint list leaves out the viewpoints of Inlines |
| `PrimitiveQuality` (`Medium`) | `Low` halves and `High` doubles the faces of a Sphere, Cone and Cylinder in each direction. The next delta reports their meshes as changed geometry |

The renderer has to act on the others. The
[desktop browser](../desktop-browser.md#browser-options) shows what each can mean.

### Script hosts

With `scripts` set and `script_host` non-NULL, the session runs Scripts on an
ECMAScript host the embedder reaches instead of the linked engine: the
[script-host wire](../script-host-wire.md) (language
`ecmascript`, one host per Script) travels through the callbacks. The browser
build uses it to run Scripts in Workers ([ADR-0111](../../explanation/decisions/0111-page-engine-scripts.md)).
It needs a library built with X3DRC (`X3D_CPP_BUILD_X3DRC`) or the web build's
`x3d_viewer_pagejs`; otherwise `x3d_session_create` returns
`X3D_ERR_UNSUPPORTED`. The struct is copied; `user` must outlive the session.

| `x3d_script_host` member | Meaning |
|---|---|
| `struct_size` | `sizeof(x3d_script_host)` the caller was built with |
| `open(user, &link)` | Start a host and name it in `link`; nonzero when it cannot start |
| `write(user, link, data, size, timeout_ms)` | Send all of `data`: `X3D_SCRIPT_IO_OK`, `TIMEOUT` (nothing sent), `BROKEN` (part sent) or `CLOSED` |
| `read(user, link, buffer, capacity, &size, timeout_ms)` | Copy at most `capacity` bytes that arrive within the timeout; `OK` with `size` > 0, or `TIMEOUT`, `BROKEN`, `CLOSED` |
| `close(user, link, kill)` | End the host; `kill` when it may be stuck in a call |
| `user` | Passed to every callback |
| `call_budget_ms` | A call that runs longer ends its host; the Script loads and initializes again at the next timestamp, state lost, at most 3 times a minute. 0: 2000 |

A negative timeout waits without limit. The callbacks run inside
`x3d_session_create`, `x3d_session_tick` and
`x3d_session_destroy` on the calling thread; a session call from one returns
`X3D_ERR_BUSY`.

Script world requests reach the host through two more options:

| Option | Effect |
|---|---|
| `world_url` | Copied. A matching `#DEF` selects the startup Viewpoint even with scripts disabled. A missing or ineligible name uses the normal default. Also supplies `Browser.getWorldURL()`. NULL means empty. |
| `browser_handler`, `browser_user` | Called inside `x3d_session_tick`, once per `Browser.loadURL` or `replaceWorld`, in call order, after the tick's cascade. NULL: those calls throw in script code |

| `x3d_browser_request` member | Meaning |
|---|---|
| `kind` | `X3D_BROWSER_LOAD_URL` or `X3D_BROWSER_REPLACE_WORLD` |
| `script` | The calling Script's handle, NULL unless it has a DEF name |
| `urls`, `parameters` | `LOAD_URL`: the url list in preference order and its parameters |
| `base_url` | Directory of the document that authored the Script |
| `world` | `REPLACE_WORLD`: pass to `x3d_world_document` during the callback. Else NULL |

`x3d_world_document(world, &doc)` returns the requested nodes as a new
document that shares no node with the session, keeping Script and PROTO
interface field values; ROUTEs are not carried. It keeps the session's load
limits and `extensions`. Its Inline and EXTERNPROTO urls load through
`resource_handler`, else the local file system, against `base_url`. Make the next session from it after the tick returns; the callback
must not destroy the session it runs in.

## Related

- [C API](index.md)
- [Physics](../subsystems/physics.md), [H-Anim](../subsystems/hanim.md), [Sound](../subsystems/sound.md) and [Script execution](../subsystems/system-script.md)
- [Script host wire](../script-host-wire.md)
