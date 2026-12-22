---
title: Python C API binding
summary: Load a scene in Python, drive its clock, read render changes and supply resource bytes.
tags: [reference, subsystem, python, c-api]
updated: 2026-12-21
related:
  - ../c-api/index.md
---

# Python C API binding

The `x3d_c` package embeds the [C API](../c-api/index.md) in a Python process using
the standard library's `ctypes`. It requires Python 3.10 or later and a shared
library matching the recorded 64-bit ABI. From the repository root, install
the package into an active virtual environment with
`uv pip install ./adapters/c_api/python`.

`Library()` loads the library named by `X3D_C_LIBRARY` or searches for the
installed `x3d_c` library. Pass a path to `Library(path)` to select a particular
build. A library installed under a custom prefix is not on the loader's
search path, so set `X3D_C_LIBRARY` to its full path (for example
`<prefix>/lib/libx3d_c.so`); a load failure raises `OSError` naming that
variable. The system loader must also be able to locate its shared dependencies.
The binding checks `x3d_abi_version()` against `X3D_C_API_VERSION` before
binding session functions. A mismatch raises `ImportError`.

## Sessions

Use `with library.load_file(path) as scene:` or
`with library.load_string(source) as scene:`. Any thread may use a session or
tileset, one at a time; a call that meets another thread's call raises
`X3DError` with `X3D_ERR_BUSY`. A context manager releases the native session
on exit, `scene.close()` releases it explicitly, and a collected session is
released by its finalizer on whichever thread collects it.

| Call | Result |
| --- | --- |
| `load_file(path, resolver=None)` | Loads the document and initial Inline and EXTERNPROTO files from disk, relative to the document. The resolver handles subsequent session requests. |
| `load_string(source, base_dir=None, resolver=None)` | Accepts UTF-8 text or exact bytes and detects XML, Classic or JSON. Relative URLs resolve from `base_dir`, which defaults to the current directory. The resolver handles load-time and session requests. |
| `scene.tick(now_seconds)` | Advances the session to the supplied absolute time and delivers queued writes. |
| `scene.set_views(views)` | Register [host views](../c-api/views.md#multiple-views) before ticking, as `View` records: a column-major `world_to_clip` tuple, an optional `ViewEye`, the pixel size and `zero_to_one` for a 0 to w clip depth. An empty list clears them. |
| `scene.pick_pixel(view, x, y)` | Return the nearest hit through a registered view in lower-left pixels, or `None`. |
| `scene.pick(origin, direction, view=None)` | Return the nearest hit along a world ray, or `None`. |
| `scene.snapshot(view=None)` | Starts a new placement ID baseline. Its `added` tuple lists the current placements. |
| `scene.delta(view=None)` | Returns changes since the last extraction. The first delta starts a baseline. Apply removals before additions, since IDs can be reused. |
| `scene.item_transform(item)` | Copies the placement’s column-major world matrix from the latest snapshot or delta into a tuple of 16 floats. |
| `scene.item_mesh(item)` | Copies the placement's mesh into a `Mesh`: flat `array('f')` streams (`positions`, `normals`, `texcoords` set 0, `colors`, `tangents`, `fog_depths`; `None` when absent), `indices` as `array('I')`, and the topology and winding flags. |
| `scene.item_material(item)` | Copies the placement's front material into a `Material` with every `x3d_material_data` member; fixed arrays become tuples. |
| `scene.get_field(def_name, field)` | Reads the named node's field into a Python value. |
| `scene.set_field(def_name, field, value)` | Looks up the field's C type and queues a write to an inputOutput field. |

`view` is the index of a registered view; `None` is the tracked viewer.

Snapshot and delta return `RenderChanges`. ID tuples cover `added`, `removed`,
`updated_transform`, `updated_geometry`, `updated_skin_pose` and
`updated_material`. Boolean flags cover camera, background, fog and light
changes. A true `truncated` flag marks a partial extraction. All values are
Python-owned and remain readable after another tick or session closure.

Numeric and boolean scalar fields use Python numbers and booleans. Strings
and enum tokens use `str`, including embedded NULs in string values. Vectors,
rotations, quaternions, colours and matrices use tuples in X3D component order.
An MF value is a tuple of elements, possibly empty. Writes accept sequences
with the same shape. SFImage values are `Image(width, height, components,
pixels)` named tuples with `bytes` pixels; a write whose pixel length is not
`width * height * components` raises `ValueError`. SFNode and MFNode values
have no C field payload.

A failed native call raises `X3DError`. Its `status` attribute holds the C
status code and its message comes from `x3d_last_error()`.

## Calling any C function

`library.native` is the loaded `ctypes.CDLL` with every function in
`x3d_c.h` declared: `adapters/c_api/python/generate.py` writes the argument
and result types into `x3d_c/_layout.py` from the header, and a pytest checks
that the committed file matches. Pass `scene.handle` where a function takes an
`x3d_session *`. A library of an older C ABI minor lacks the newer functions;
reaching one raises `AttributeError`.
These raw calls return the C status instead of raising.

## Resource callbacks

Pass a callable as the `resolver` keyword argument. It receives a resolved,
fragment-free URL string and a `ResourceKind` on the session thread. Return
`bytes` for a ready resource, `None` to try the next candidate or
`x3d_c.PENDING` for an outstanding request. A pending Inline is retried on
later ticks. A pending load-time EXTERNPROTO raises `X3DError` with status 16
and the caller can retry the load after its bytes arrive. Exceptions raised by
the callback propagate to the Python caller after the native call returns.

## Example and verification

From the repository root, run
`python adapters/c_api/python/examples/move_box.py` with the package and C
library installed. The example takes a snapshot, moves its box, and prints the
changed placement ID and the translation `(2.0, 0.0, 0.0)`.
[Read the example](https://github.com/delta9000/x3d-cpp/blob/main/adapters/c_api/python/examples/move_box.py).

The `x3d_c_python` behavior test compares a snapshot and 100 deltas per scene
with a C reader. It also checks field values, resource callbacks, layout
drift and handles left open at interpreter exit. Run `python adapters/c_api/python/generate.py` to regenerate the bound
structs from the C header's field types and the ABI layout JSON.
