---
title: "ADR-0036: Codec Round-Trip Fidelity Properties and Fault-Injected Oracles"
summary: Round-trip tests check that DEF, USE, ROUTE and placement survive, and each check is shown to fail on a damaged file.
tags: [adr, codecs, testing, roundtrip, fidelity]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/codecs-writers.md
---

# ADR-0036: Codec Round-Trip Fidelity Properties and Fault-Injected Oracles

## Status

Accepted (2026-06-26)

## Context

XML, JSON and ClassicVRML files all parse to one document and can be written back.
Comparing the second conversion with the first is a weak test: a writer that always
drops the same thing passes. Two real bugs got through it. A node lost its authored
`containerField`, and some enumeration values were dropped.

A random round-trip test then looked clean for the wrong reason. It accepted a
surviving DEF as proof that the USE of the same name survived, so it could not
fail.

## Decision

**A round trip preserves these properties**, within one encoding and across XML,
JSON, ClassicVRML and back:

| Property | Meaning |
|---|---|
| DEF | Every DEF in the scene survives. Names inside a PROTO body are local to it |
| USE | A USE is still the same shared node, neither copied nor dropped |
| ROUTE | Both nodes and both fields of every ROUTE survive |
| Placement | A node stays in the container field its author chose |
| Fixed point | Converting again changes nothing. Necessary, never sufficient |

`roundtrip_test.cpp` pins them and parses the file at every step, so readers are
tested as well as writers.

**Every check is shown to fail.** Expected values come from the authored input,
never from converter output. Each check is run once on output with the matching part
removed, and has to fail there. A random test also reports how much it checked.

## Consequences

- Reader and writer regressions are caught in every encoding.
- Random testing finds new cases. Each find becomes a fixed test, and no gate
  depends on the random run.

## Related

- [Architecture](../architecture.md)
- [Codec writers](../../reference/subsystems/codecs-writers.md)
