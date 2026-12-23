---
title: "ADR-0062: ClassicVRML prototype metadata comments"
summary: ClassicVRML files keep prototype appinfo and documentation in a versioned comment.
tags: [adr, codecs, proto, metadata]
updated: 2026-12-23
related:
  - ../../reference/subsystems/codecs-writers.md
  - ../../reference/subsystems/parse-readers.md
---

# ADR-0062: ClassicVRML prototype metadata comments

## Status

Accepted

## Context

XML and JSON can store `appinfo` and `documentation` on prototypes and their
interface fields. The
[ClassicVRML grammar](https://www.web3d.org/documents/specifications/19776-2/V3.3/Part02/grammar.html)
cannot, so converting to ClassicVRML lost them.

## Decision

Write one comment line before the declaration or field:

```text
# x3d-cpp:proto-metadata-v1 ["appinfo text", "documentation URL or text"]
PROTO Example [
# x3d-cpp:proto-metadata-v1 ["field description", ""]
  inputOutput SFFloat value 0
] { Group {} }
```

- The payload is a JSON array of exactly two strings, so quotes and line breaks
  stay on one line. Two empty strings write no comment.
- The last such comment before a declaration belongs to it. Only prototype
  declarations and their fields read it.
- An unknown version or malformed payload is ignored.

The ClassicVRML `META` statement holds only a name and a content. The other
attributes of an XML `meta` go in a comment of the same kind before it:

```text
# x3d-cpp:meta-attributes-v1 {"lang": "en", "scheme": "W3CDTF"}
META "modified" "2026-01-31"
```

- The payload is a JSON object with a string for each of `dir`, `http-equiv`,
  `lang` and `scheme` the `meta` has. A `meta` with none has no comment.

## Consequences

- Prototype metadata and `meta` attributes survive a trip through ClassicVRML.
- Other readers see an ordinary comment. A tool that strips comments loses the
  metadata.

## Related

- [Codec writers](../../reference/subsystems/codecs-writers.md)
- [Parse readers](../../reference/subsystems/parse-readers.md)
