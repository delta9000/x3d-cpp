---
title: "ADR-0097: One ScriptSystem picks a Script's engine per url entry"
summary: A ScriptSystem can hold several engines and tries them per url entry, in the order the author wrote.
tags: [adr, script, engines]
updated: 2026-12-23
related:
  - 0022-scriptengine-second-backend-swap-test.md
  - ../external-script-hosts.md
  - ../../reference/subsystems/system-script.md
---

# ADR-0097: One ScriptSystem picks a Script's engine per url entry

## Status

Accepted (2026-12-04)

## Context

A `ScriptSystem` drove one engine and enrolled every Script node. A second language (Java, run
in an external host) meant a second `ScriptSystem`, and both would load every Script. Authors
list alternatives in a Script's url (ISO/IEC 19775-1 §29.2.8), for example a Java class and an
ECMAScript fallback, and expect a browser without Java to run the fallback.

## Decision

- A `ScriptSystem` holds one or more engines: the constructor's, then each `addEngine` in
  order, all before the first Script is enrolled.
- The url is walked in order. Each entry is offered to the engines in registration order through
  `ScriptEngine::urlUse` (`Skip`, `Fetch`, `Direct`). A fetched entry is fetched once, and its
  bytes go to each fetching engine whose `acceptsSource` takes them. `Script.sourceCode` goes to
  the first engine that accepts and loads it.
- The first engine whose load succeeds runs the Script for its lifetime; every later call for it
  goes to that engine. A url change or refresh walks the list again and may pick another engine.
- An entry gives way to the next when no engine takes it, its fetch fails, its program fails to
  load, or its engine is unavailable. A Pending fetch retries the same entry on a later tick.
- The defaults (`Direct` for inline schemes, `Fetch` otherwise, any source) keep a one-engine
  system as before. Duktape and QuickJS skip Java entries and class files; the external Java
  engine takes only `java:` and `.class` entries.

## Consequences

- A host adds languages by registering engines on one `ScriptSystem`; nothing else in the
  cascade changes.
- A program that fails to compile now falls through to the next url entry instead of leaving
  the Script inert while a later entry could run.
- Classification is by url form and content (`isJavaScriptUrl`, `isJavaClassFile`); the
  resolver reports no MIME type, so a file whose name and bytes do not identify its language
  goes to the first engine that fetches it.

## Related

- [ADR-0022: Second ScriptEngine Backend (QuickJS) + Behavioral Swap-Test as the Genericity Proof](0022-scriptengine-second-backend-swap-test.md)
- [External Script hosts](../external-script-hosts.md)
- [Script execution](../../reference/subsystems/system-script.md)
