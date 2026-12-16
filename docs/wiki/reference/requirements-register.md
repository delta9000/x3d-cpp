---
title: Requirements register
summary: The normative sentences of ISO/IEC 19775-1 version 4.0 counted per clause, and which spec models, scenes and findings cite each clause.
tags: [reference, conformance, testing]
updated: 2026-12-08
related:
  - spec-models/index.md
  - scene-suite.md
  - x3d4-requirements-audit.md
---

# Requirements register

`docs/conformance/requirements.json` lists, for each numbered clause of
ISO/IEC 19775-1:2023 Part 1 that has normative text, the sentences that say
"shall". `scripts/requirements_register.py report` sets them against the
evidence in the repository: the spec model rules, the scene expectation files
and the findings that cite the clause. It shows which requirements the tests
reach and which they do not; it does not show that a cited requirement holds.

## The register

| Key | Holds |
|---|---|
| `standard` | The edition counted |
| `method` | How a sentence is counted (below) |
| `sentences` | The number of counted sentences |
| `clauses` | Clause number -> the first 12 hex digits of each counted sentence's SHA-256, in document order |

A counted sentence contains the word "shall" and lies in clauses 4 to 6 or a
component clause. NOTE paragraphs and code blocks are informative and are not
counted. The register holds no text of the standard: a recount from a later
copy shows which sentences changed by their hashes, and the clause titles come
from `tests/scenes/spec-clauses.json`.

## Commands

| Command | Does | Needs |
|---|---|---|
| `requirements_register.py count --spec DIR` | Recounts from the standard's Part 1 chapters in Markdown (`concepts.md`, `conformance.md`, `fieldTypes.md`, `components/*.md`) and rewrites the register | A local copy of the standard |
| `requirements_register.py report` | Prints the shares of sentences whose clause a model, a scene, or only a finding cites, and the 20 largest clauses nothing tests | Nothing |
| `requirements_register.py report -v` | The same, listing every such clause | Nothing |

A clause counts as cited when a citation names it or one of its subclauses: a
spec model rule's `clause`, a `§` number anywhere in a scene's expectation file,
or a finding's `clause`. `tests/test_requirements_register.py` checks that every
clause in the register is a clause of the standard and that the counting rules
hold, without a copy of the standard.

## Reading the report

| Line | Means |
|---|---|
| A spec model rule cites the clause | Random cases are checked against an executable reading of the clause ([Spec models](spec-models/index.md)) |
| A scene cites the clause | At least one hand-written assertion derived from the clause ([Scene suite](scene-suite.md)) |
| Neither, but a finding | The clause is known to the register of findings, open or closed, and has no test |
| Nothing cites the clause | No test and no finding names the clause |

A citation is evidence that a test looks at the clause, not that it covers
every sentence of it. Counting sentences per clause makes the shares
comparable: a clause with six requirements weighs six times one with one.
