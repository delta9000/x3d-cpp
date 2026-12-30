---
title: Add a C API call
summary: Declare, export, implement, test and document a new C ABI function or struct member.
tags: [how-to, c-api, contributing]
updated: 2026-12-29
related:
  - ../reference/c-api/index.md
  - ../reference/c-api/calling-rules.md
  - ../reference/subsystems/python-c-api.md
  - ../reference/subsystems/rust-crate.md
  - verify-a-change.md
---

# Add a C API call

The adapter in `adapters/c_api/` only converts arguments and results. Put the
feature in `runtime/` first, with its own test, and reach it from the adapter
([ADR-0122](../explanation/decisions/0122-api-roles.md)).

## 1. Declare it

In `adapters/c_api/include/x3d/x3d_c.h`:

1. Raise `X3D_C_API_MINOR` by one. All additions of one pull request share a
   minor. A removed or changed function or member needs a
   [new major](../reference/c-api/index.md#versions) instead.
2. Declare the function beside its relatives, starting with `X3D_C_API` in the
   first column, because the checks find it that way. It returns `x3d_status` and
   writes its results through pointers, after the inputs.
3. State in the comment what the call does, who frees a result and how long a
   borrowed one lasts, and the statuses that the
   [calling rules](../reference/c-api/calling-rules.md#status-codes) do not
   already give.

```c
/* The time of the last tick, in the host's seconds. ERR_NOT_FOUND before the first. */
X3D_C_API x3d_status x3d_session_last_tick(const x3d_session *session, double *out);
```

A struct follows one of the [growth rules](../reference/c-api/index.md#struct-growth).
New members go at the end. A struct that the library fills is passed with its size
as the last argument, `x3d_contact_data *out, size_t contact_size`. The constants
of a new enumeration share a [prefix of their own](../reference/c-api/index.md#constants).

## 2. Export it

Add the name to the `global` list of `adapters/c_api/x3d_c.map`.

## 3. Implement it

Define the function in the file of `adapters/c_api/src/` that has its relatives,
inside `extern "C"`. A new file goes in `src/sources.cmake`. The helpers are in
`src/c_api_internal.hpp`:

```cpp
x3d_status x3d_session_last_tick(const x3d_session *pointer, double *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &context = checkedSession(pointer).runtime->context();
    require(context.tickGeneration() != 0, X3D_ERR_NOT_FOUND, "the session has not ticked");
    result = context.now();
  });
}
```

| Helper | Use |
|---|---|
| `boundary` | Wraps every body. Turns exceptions into a status and `x3d_last_error()` text |
| `output(out)` | Rejects NULL and clears the result, so a failed call leaves none behind |
| `fill(out, size, fn)` | Replaces `boundary` and `output` for a struct passed with its size |
| `checkedSession(pointer)` | Rejects NULL, a failed session, another thread's call in progress and a forbidden callback |
| `checkedItem(session, id)` | A live item, or `X3D_ERR_NOT_FOUND` |
| `require(condition, status, message)` | Fails the call |
| `SessionOperation` | For a call that advances or edits the session and could leave it half done |

## 4. Test it

Add a `TEST_CASE` to the matching suite in `adapters/c_api/tests/` that checks
the value and each documented failure. A new suite file goes in the list in
`cmake/x3d/tests.cmake`. The sweep in `c_api_every_call_test.cpp` calls every
exported function with NULL and zero arguments, on a failed session and from
callbacks, without an entry for yours.

## 5. Update the records and the bindings

```sh
uv run python scripts/c_abi_layout.py --update
uv run python adapters/c_api/python/generate.py
```

The first records the functions and struct layouts and refuses a breaking change
without a new major. The second writes the Python declarations. Commit both
outputs. The Rust crate's `x3d::sys` and the browser bindings are generated in
their builds. A method in the Python package or the Rust crate is optional: add
one when hosts in that language will use the call often, and list it on
[the package's page](../reference/python-api.md) or
[the crate's](../reference/subsystems/rust-crate.md#coverage).

## 6. Document it

| Page | Add |
|---|---|
| The page of its area in `docs/wiki/reference/c-api/` | The call by name, with its contract |
| [Minors of major 7](../reference/c-api/index.md#minors-of-major-7) | A row for the new minor |
| [Host feature coverage](../reference/c-api/index.md#host-feature-coverage) | The C entry, for a new feature. Drop its row from [the C++-only list](../reference/c-api/index.md#c-sdk-features-without-a-c-entry-point) if it had one |
| `changelog.d/<topic>.md` | An [entry](../reference/doc-conventions.md#changelog-entries) that names the call and the minor |

## 7. Check it

```sh
uv run pytest tests/test_c_api_exports.py tests/test_c_api_layout.py tests/test_python_binding_docs.py
cmake --preset dev
cmake --build --preset dev --target x3d_c x3d_c_api_doctest x3d_c_api_test x3d_c_api_threads x3d_c_header_test
ctest --preset dev -R '^x3d_c_(api|header|python)' --output-on-failure
```

The Python tests run in seconds and name what is missing: an export, a layout
record, a generated declaration, a mention in the reference or the row of the
minor. Configure again after changing `x3d_c.map`, as above, because the export
list and the sweep's list are made from it. For a change to the crate, also run
`mise run rust-check`.
