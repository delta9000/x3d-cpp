---
title: Python C API binding
summary: How the x3d_c package loads the C library, guards its handles and callbacks, and gives access to every C function.
tags: [reference, subsystem, python, c-api]
updated: 2026-12-29
related:
  - ../python-api.md
  - ../../how-to/use-x3d-cpp-from-python.md
  - ../c-api/index.md
---

# Python C API binding

The `x3d_c` package in `adapters/c_api/python` runs the [C API](../c-api/index.md) in a
Python process with the standard library's `ctypes`. It needs Python 3.10 or later on a
64-bit platform. The [Python API](../python-api.md) lists its classes and methods, and
[Use x3d-cpp from Python](../../how-to/use-x3d-cpp-from-python.md) installs it.

## Loading the library

`Library(path)` loads that file. `Library()` loads the one the `X3D_C_LIBRARY`
environment variable names, else the one inside the package, else the `x3d_c` library the
system loader finds. Only the [prebuilt wheels](../../how-to/get-the-tools.md) have a library
inside; `scripts/package_tools.py` makes them. The loader
does not search a custom install prefix, so pass the full path (for example
`<prefix>/lib/libx3d_c.so`) or set the variable to it.

| Failure | Raises |
|---|---|
| The library, or one it depends on, cannot be loaded | `OSError` naming the file and `X3D_C_LIBRARY` |
| `x3d_abi_version()` differs from the package's `X3D_C_API_VERSION` | `ImportError`, before any other function is bound |
| A struct has another size or layout than the recorded ABI | `ImportError` when the package is imported |

A library of an older C ABI minor lacks the newer functions. Reaching one raises
`AttributeError`. Calls supported by older libraries still raise `X3DError` on failure.
Before minor 29, the library supplies no parse error line, so `X3DError.line` is `None`.

## Lifetime and threads

- `close()` releases a handle, a `with` block closes it on exit, and the finalizer of a
  collected one releases it on whichever thread collects it. Closing twice is harmless.
- Any thread may use a session or tileset, one at a time. A call that meets another
  thread's call raises `X3DError` with `Status.BUSY`, and so does `close()` while one runs.
- On successful session close the binding releases all registered callbacks.
  A retained `Listener` can then be removed harmlessly. A failed close leaves
  the callbacks installed.
- Using a closed handle, or a node of a closed session, raises `RuntimeError`.
- What a method returns is a Python copy and outlives the tick and the session. A `Node`
  does not: it needs its session.

Resolvers, listeners and callback options run on the thread inside the call that triggers
them. `ctypes` cannot carry an exception through C, so the first one is kept, later
callbacks of that call fail at once, and the call raises it when the native function
returns.

## Calling any C function

`library.native` is the loaded `ctypes.CDLL` with every function of `x3d_c.h` declared,
and `x3d_c.abi` has every struct with members, callback type and constant under its C name. Pass
`scene.handle` where a function takes an `x3d_session *`. A type that C only declares, such as
`x3d_mesh` or `x3d_delta`, is not in `abi`: make a `ctypes.c_void_p()` and pass `byref` of it where
the function gives one. A pointer to a list of structs is one too; `ctypes.cast` it to
`POINTER(abi.x3d_pick_step)`.

```python
import ctypes
from x3d_c import Library, abi

library = Library()
with library.load_string("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>") as scene:
    scene.tick(0)
    box = abi.x3d_bounds()
    status = library.native.x3d_session_visible_bounds(scene.handle, ctypes.byref(box))
    if status:
        raise RuntimeError(library.native.x3d_last_error().decode())
    print(box.min[:], box.max[:])
```

These raw calls return the C status instead of raising, and nothing stops another thread
from closing the handle during one.

These parts of the C API have no method of their own:

| Area | C functions |
|---|---|
| Documents | Editing, profile and version checks, resource urls (`x3d_doc_*` with `doc.handle`) |
| Drawing | Glyph atlases, packed and external geometry, GPU skinning, particles, volumes, splats, shaders, generated textures, shadows and projectors, environment lights, outlines, bounding boxes, visible items, movies |
| Navigation | Mouse and analog navigation, speed and mode (`x3d_session_nav_*`, `x3d_session_set_nav_*`), viewpoint groups, `x3d_fit_camera`, view offsets |
| Host settings and state | Browser options, rendering properties, descriptions, font libraries, physics and H-Anim state, DIS |
| Input and control | Touches, text input (`x3d_session_string_key`), room frames |
| Problems | The Anchor and room diagnostics |

## Generated declarations

`adapters/c_api/python/generate.py` writes `x3d_c/_layout.py` from the C header and the
recorded ABI layout. Run it after changing the header.

## Verification

| Test | Checks |
|---|---|
| `x3d_c_python` (CTest) | A snapshot and 100 deltas per scene against a C reader, field values, every feature area, callbacks, layout drift, calls that race `close()` and handles left open at interpreter exit |
| `x3d_c_python_examples` (CTest) | The example programs, and the program in [Use x3d-cpp from Python](../../how-to/use-x3d-cpp-from-python.md) with its printed output |
| `x3d_c_python_x3drc` (CTest) | A session controlled over X3DRC while Python ticks it |
| `tests/test_python_binding_docs.py` (pytest) | Docstrings, and the names and signatures on the [Python API](../python-api.md) page |
