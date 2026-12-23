---
title: "ADR-0008: Canonicalize Source-Provenance Handling"
summary: Canonical XML depends on scene content alone. It resolves includes against the input path and records no path, time or author.
tags: [adr, canonicalize, source-provenance, base-url]
updated: 2026-12-23
related:
  - 0010-differential-gate-regression.md
  - ../architecture.md
  - ../../reference/subsystems/canonical-xml.md
  - ../../reference/subsystems/cli-suite.md
---

# ADR-0008: Canonicalize Source-Provenance Handling

## Status

Accepted (2026-06-20). Amended 2026-11-05: the two XML writers share graph
construction.

## Context

`x3d canonicalize` writes the X3D Canonical Form, used for comparison,
deduplication and signatures. Two needs pull apart. Relative Inline and
EXTERNPROTO urls resolve only against the input's directory, and the output
must not change when the file moves.

## Decision

- Parsing goes through `parseFile`, which derives the base URL from the input
  path. Canonicalizing twice therefore starts from the same scene.
- The output contains no source path, timestamp or other provenance.
- `CanonicalXmlWriter` and `XmlWriter` are separate public writers with their
  own header, quoting, escaping and number rules. They share graph construction
  in `runtime/codecs/XmlGraphBuilder.cpp`, and an `XmlGraphPolicy` selects value
  formatting, child order and attribute order.
- Idempotence, `canon(canon(x)) == canon(x)`, is a hard gate. Agreement with
  X3DJSAIL fixtures is a recorded baseline
  ([ADR-0010](0010-differential-gate-regression.md)).

## Consequences

**Positive:**

- The same scene gives the same bytes wherever it is stored.
- A fix to DEF/USE, PROTO or default-value handling reaches both writers.

**Trade-offs / costs:**

- Canonicalizing reads the files a scene includes, which can surprise a caller
  who expects a purely textual step.
- The canonical form exists for XML output only. Every encoding is accepted as
  input.
- Regenerating the X3DJSAIL fixtures needs JDK 25. The gate itself needs no
  Java.

## Related

- [Architecture](../architecture.md)
- [Canonical XML](../../reference/subsystems/canonical-xml.md)
- [CLI suite](../../reference/subsystems/cli-suite.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-20-x3d-canonicalize-design.md)
