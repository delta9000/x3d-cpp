---
title: "ADR-0070: Deferred Inline loader ancestry"
summary: An Inline that loads later still knows which files led to it, so files that include each other stop.
tags: [adr, inline, assets, runtime]
updated: 2026-12-25
related:
  - ../../reference/subsystems/parse-readers.md
  - ../../reference/subsystems/inline-expand.md
---

# ADR-0070: Deferred Inline loader ancestry

## Status

Accepted

## Context

While parsing, the asset loaders remember the chain of open urls and refuse a file
that includes itself. An Inline that loads later starts a new request without that
chain, so a file with a deferred Inline of itself added another copy of the scene
every tick.

## Decision

Each deferred Inline of a fetched document keeps its own loader
(`Scene::deferredInlineResolvers`). The loader holds the loading rules and the urls
that led to that node. It takes precedence over the session's resolver.

An Inline refused as a cycle is recorded with its urls in `Scene::refusedInlines`. A
running session does not ask for it again until its url or `load` changes. This covers
the local file loaders, whose Inlines keep no loader of their own.

The chain belongs to one path through the files. Two Inlines of one file, or a file
loaded again, are independent.

## Consequences

- Cycles through deferred Inlines stop, within one file or across several.
- A loaded scene keeps its loader and what the loader refers to.
- A host's own resolver has to detect cycles itself and throw `InlineCycleError`. The
  runtime cannot know which file it chose.

## Alternatives rejected

- **One set of visited urls per session.** It would refuse a legitimate second use
  of a file.
- **A limit on the number of loads.** It delays the growth and restricts large
  scenes.

## Related

- [Parse readers](../../reference/subsystems/parse-readers.md)
- [Inline expansion](../../reference/subsystems/inline-expand.md)
