---
title: "ADR-0039: Generated Bindings Live in x3d::core + x3d::nodes"
summary: "Generated value types live in x3d::core and node classes in x3d::nodes, with matching header directories."
tags: [adr, api, namespace, generated, bindings, packaging, header-layout]
updated: 2026-12-23
related:
  - ../../reference/subsystems/generated-bindings.md
  - ../../reference/subsystems/generator.md
  - ../../reference/subsystems/sdk-facade.md
  - 0005-golden-files-in-git.md
  - 0006-compiled-static-lib.md
---

# ADR-0039: Generated Bindings Live in x3d::core + x3d::nodes

## Status

Accepted (2026-06-27). Amended 2026-12-06: no header contains
`using namespace`.

## Context

Every generated class was in the global namespace, about 685 names with matching
include-guard macros. An embedder could collide with names such as `Transform` or
`Group`.

## Decision

| Namespace | Headers | Contents |
|---|---|---|
| `x3d::core` | `x3d/core/` | `SF*` and `MF*` types, enums, reflection types |
| `x3d::nodes` | `x3d/nodes/` | `X3DNode`, abstract and concrete nodes, the factory |

- Value types are used far more widely than nodes and are not nodes, so they get a
  namespace of their own.
- There are no compatibility aliases in the global namespace.
- A header names each core type it uses. The generator emits those declarations
  (`src/x3d_cpp_gen/emit/core_names.py`), and hand-written headers take theirs
  from `runtime/CoreTypes.hpp`. A type added by a later standard therefore cannot
  appear in another namespace unannounced.
- `.cpp` files may use `using namespace x3d::core;`. Node types are always
  qualified, or reached through an alias.
- `x3d::sdk` re-exports both namespaces.

X3D type names, parsing and writing did not change.

## Consequences

- The SDK adds one name, `x3d`, to a consumer's global namespace.
- Code written against the old names had to be updated.
- `namespace_taxonomy_test` pins where the types live.

## Related

- [Generated bindings](../../reference/subsystems/generated-bindings.md)
- [Generator](../../reference/subsystems/generator.md)
- [SDK façade](../../reference/subsystems/sdk-facade.md)
- [ADR-0005: Golden files](0005-golden-files-in-git.md)
- [ADR-0006: Compiled static library](0006-compiled-static-lib.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-27-namespace-generated-bindings-design.md)
