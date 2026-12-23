---
title: "ADR-0132: Copied nodes share large field values until a write"
summary: Copies of a node share one allocation per large field value until one of them writes it.
tags: [adr, codegen, performance, memory]
updated: 2026-12-23
related:
  - 0045-shared-mesh-instancing.md
  - 0049-zero-copy-field-reads.md
  - ../../reference/subsystems/generated-bindings.md
  - ../../reference/subsystems/proto-expand.md
---

# ADR-0132: Copied nodes share large field values until a write

## Status

Accepted

## Context

Every PROTO instance and repeated Inline is a full copy of its nodes, because
a ROUTE, Script or host may change any one of them. The extractor already
builds one mesh for equal geometry, so what remained per instance was the
source data: 0.9 MB for each instance of a 29,000-point IndexedFaceSet. Few
instances ever change that data.

## Decision

- Generated classes store MF data fields and SFImage as
  `x3d::core::SharedField<T>`: a shared pointer to the value, null when empty.
- Cloning a node calls `share<Name>(source)` for these fields, which copies the
  pointer. A setter writes in place when the node is the only owner and
  otherwise allocates a new value, so no write reaches another node.
- Getters still return `const T&` and setters take the same types. MFNode is
  excluded, since each copy needs its own children. MFEnum and scalar fields
  are excluded because their values are small.
- A borrowed value (`getX()`, `FieldInfo::view`, `fieldPtr`) is valid until its
  field is written. ADR-0049 let it read the new value.
- `maxClonedFieldBytes` still charges the full size of each copy. It limits how
  much a small document can expand into, and a write or a consumer that
  rebuilds per node can still need that much.

## Alternatives

| Alternative | Why not |
|---|---|
| Share the attribute nodes and clone on write | Node identity is visible to ROUTEs, Scripts and hosts |
| Make `MFVec3f` and the other MF types copy-on-write | Changes the type of every field value in the C++ API |
| Drop the source data after building the mesh | Picking, collision, export and field reads need it |

## Consequences

| 400 instances, loaded | Before | After |
|---|---|---|
| IndexedFaceSet, 6,400 points | 99 MB | 21 MB |
| IndexedFaceSet, 28,900 points | 380 MB | 29 MB |
| Inline of the 6,400-point set | 99 MB | 24 MB |

- Equal content is found faster: `GeometryContent` hashes each shared value
  once per snapshot. The 28,900-point scene parses in 11 ms (was 174) and
  extracts in 8 ms (was 189).
- An authored field costs one more small allocation, and a read one more
  indirection.
- Sanitizer builds define `X3D_CPP_MOVE_WRITTEN_FIELDS`, which moves the value
  on every write, so AddressSanitizer reports code that reads a borrowed value
  after a write.

## Related

- [ADR-0045: Shared Mesh Storage — Make GeomId's Instancing Contract Structural](0045-shared-mesh-instancing.md)
- [ADR-0049: Zero-Copy Field Reads](0049-zero-copy-field-reads.md)
- [Generated bindings](../../reference/subsystems/generated-bindings.md)
- [PROTO and EXTERNPROTO expansion](../../reference/subsystems/proto-expand.md)
