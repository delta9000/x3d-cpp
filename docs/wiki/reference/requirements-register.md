---
title: Requirements register
summary: The normative sentences of ISO/IEC 19775-1 version 4.0 counted per clause, and which spec models, scenes and findings cite each clause.
tags: [reference, conformance, testing]
updated: 2026-12-08
related:
  - spec-models.md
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
spec model rule's `clause`, a `§` number in a scene's `spec` list or an
expectation's `why`, or a finding's `clause`. Scene YAML is parsed before
matching, including JSON-form YAML and escaped section signs.
`tests/test_requirements_register.py` checks that every clause in the register
is a clause of the standard and that the counting rules hold.

## Reading the report

| Line | Means |
|---|---|
| A spec model rule cites the clause | Random cases are checked against an executable reading of the clause ([Spec models](spec-models.md)) |
| A scene cites the clause | At least one hand-written assertion derived from the clause ([Scene suite](scene-suite.md)) |
| Neither, but a finding | The clause is known to the register of findings, open or closed, and has no test |
| Nothing cites the clause | No test and no finding names the clause |

A citation is evidence that a test looks at the clause, not that it covers
every sentence of it. Counting sentences per clause makes the shares
comparable: a clause with six requirements weighs six times one with one.


## Coverage sweep

The sweep used the integration snapshot at `9762c420` and the unchanged
register of 700 sentences in 304 clauses. Each sentence in the table is
weighted by whether its **clause** has a model or scene citation.

| Report | Clauses cited | Sentences in those clauses |
|---|---:|---:|
| Before the sweep | 222 | 582 |
| Existing evidence with YAML citations decoded | 228 | 591 |
| With the new models and scene | 235 | 609 |

Decoding scene YAML recovers existing shader assertions, including the
Matrix3VertexAttribute, Matrix4VertexAttribute, ProgramShader and ShaderProgram
scenes. Their assertions include defaults, value readback and field events.
The new [pixel models](spec-models.md#pngtextureformats) add rendering evidence
for PNG texture channels and opacity (§18.2.2, §34.2.3), shader sources and
fallback (§31.4.6, §31.4.8, §31.2.2.6), and shader uniform, lighting and
texture binding (§31.2.2.5, §31.2.3.2, §18.2.5). The inline language protocols
scene asserts that ECMAScript source preserves a line terminator after
either supported prefix (§9.2.3).

### Residual clauses

The final `report -v` lists 69 clauses with 91 sentences that lack a model or
scene citation. Four clauses with nine sentences have findings. The remainder
below includes those finding-only clauses.

| Clause family | Clauses | Sentences | Scope |
|---|---:|---:|---|
| Component names | 36 | 36 | Component name clauses specify the identifier used in COMPONENT statements. |
| Standards structure and registration | 4 | 10 | §§4.5.1, 4.5.2 and 4.10 define component construction and registration. §27.3.3 leaves control-point interpretation to each concrete node definition. |
| Documents and validation | 8 | 18 | PROTO type-name uniqueness, data encodings, file conformance, the profile/component union and header statements (§§4.4.4.1, 4.6.3, 4.8, 6.2.1 and 7.2.5.1–4). |
| Runtime, language bindings and host capabilities | 21 | 27 | Object and SAI contracts, component and profile support, sensor and geometry semantics, resources, asynchronous scripts, shaders, particles and volume interaction. |

The 45 sentences in the document and behaviour groups remain candidates
for validator checks, runtime tests or host acceptance tests. Examples
include profile/component union semantics (§4.6.3), terrain following
(§23.2.4), array-field operations (§5.2.2), audio encoding formats (§16.2.6),
asynchronous scripts (§29.2.7) and shader capability handling (§31.2.4).
Some have unit or host tests outside the register's scene and model inputs.

Cited clauses can still contain uncovered requirements. The texture evidence
here exercises PNG, and the shader cases check invalid-program fallback in
the selected renderers. Profile claims require the applicable media formats,
capabilities and language bindings. The findings also retain recorded
compatibility deviations, including `LAY-ORDINAL-BASE`.
