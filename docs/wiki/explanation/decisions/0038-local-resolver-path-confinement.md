---
title: "ADR-0038: Default Local Resolver Confines Includes to the Source Subtree"
summary: "The default file resolvers open only files under the scene's directory, or under a wider root that a trusted caller names."
tags: [adr, security, path-traversal, ssrf, inline, externproto, resolver, dos]
updated: 2026-12-23
related:
  - ../../reference/subsystems/parse-readers.md
  - ../../reference/subsystems/inline-expand.md
  - ../../reference/subsystems/system-asset-io.md
  - 0016-cycle-breaker.md
---

# ADR-0038: Default Local Resolver Confines Includes to the Source Subtree

## Status

Accepted (2026-06-27)

## Context

Inline and EXTERNPROTO urls come from the file, which may be hostile. The default
resolvers joined the url to the scene's directory as text. A url of
`../../../../etc/passwd` opened that file, and two spellings of one path got past
the check for files that include each other.

## Decision

`confineLocalIncludePath` (`runtime/parse/PathConfine.hpp`) handles every local
url:

1. Accept a relative path or a `file:` URI with an empty host or `localhost`.
   Reject bare absolute paths.
2. Resolve `.`, `..` and symbolic links to a canonical path. A relative path that
   names no file is percent-decoded once (`my%20box.glb` names `my box.glb`), except
   when it holds an encoded separator or NUL.
3. Reject the path if it lies outside the root. The resolver then tries the next
   url.

The canonical path is also the key for detecting include cycles, so spelling no
longer matters.

**The root is the top-level file's directory by default.** Some trusted archives
share prototypes through `../`, so `parseFile` and `parseDocument` also take a
wider `confineRoot`. Nested files keep the outermost root.

## Consequences

**Positive:**

- Loading a scene cannot read files outside the root, even through a symbolic
  link.
- Archives with shared libraries work when the caller names their root.

**Trade-offs / costs:**

- Scenes that reach outside their own directory do not resolve by default.
- The rule covers only the default file resolvers. A host's own resolver does its
  own checks.
- The root is held per thread, so a resolver that parses on another thread has to
  pass it on.

## Related

- [Parse readers](../../reference/subsystems/parse-readers.md)
- [Inline expansion](../../reference/subsystems/inline-expand.md)
- [Asset resolution](../../reference/subsystems/system-asset-io.md)
- [ADR-0016: Cycle breaker](0016-cycle-breaker.md)
