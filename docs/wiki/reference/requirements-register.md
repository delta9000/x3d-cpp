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
| `requirements_register.py audit` | Check obligation records and test references, then count dispositions and linked sentence candidates | Nothing |
| `requirements_register.py audit --complete` | Require a full reviewed disposition inventory for every chapter, annex and legacy sentence candidate | Nothing |
| `requirements_register.py audit --unmapped` | Also list every unlinked historical sentence hash by clause | Nothing |
| `requirements_register.py audit --spec DIR` | Also report clauses where a local Markdown recount differs from the historical count | A local Part01 Markdown copy |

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

## Conformance waves

| Wave | Acceptance criterion | Evidence and remaining work |
|---|---|---|
| 1. Inventory | Assign each residual requirement to document validation, SDK behavior, host acceptance, bindings, or standards metadata. Link evidence at the assertion or test level. | The residual inventory above is the starting point. The generated profile table tests cover the seven profile definitions. The `proto_shadow_*` native cases exercise built-in PROTO name collisions in XML, ClassicVRML, and JSON. The SAI service register maps Script service evidence outside the scene report. Verify the component identifiers and standards-only obligations against the reference tables and published editions. |
| 2. Document and SDK behavior | Reproduce each missing or incorrect behavior, then test the rule through the public reader, validator or runner. | Validation now checks the root profile and component levels against all resolved Inline declarations, including nested and empty child scenes (§7.2.5.3). A lower explicit component level preserves the profile level (§4.6.3). `WalkTerrain` checks grounded height, climbable steps and obstacles (§23.2.4). Unresolved and disabled Inlines need separate coverage. Header organization, encoding validity and the remaining runtime rules still require individual dispositions. |
| 3. Host and bindings | Run acceptance for a named configuration with the selected profile, codecs, renderer, audio, resource protocols and script engines. Include required capacities and capability rejection. | `AudioClipTimeline` exercises mono and stereo, 8-bit and 16-bit PCM WAV through the offline runner (§16.2.6) and checks readback of the 30-second duration from Full profile table F.3. `ShaderProgramSources` checks GLSL execution with the CPU reference renderer (§31.2.4.3). Complete-host capability tests, media and capacity minima, and binding editions remain open. The [host audit](x3d4-requirements-audit.md#capacity-and-resource-acceptance-suite) lists the acceptance inputs. |
| 4. Requirement-level review | Give each counted requirement its own evidence or gap and include applicable annex obligations in the profile claim. | The shader audit below is the first clause-level breakdown. Extend it through the rest of the register before quantifying specification compliance. Keep compatibility decisions in the findings register. |

With the three models above, the report covers **614 sentences in 238
cited clauses**. Sixty-six clauses with 86 sentences still have no model or
scene citation. Forty of those sentences are in the document and behavior
groups. Coverage through native validation tests is tracked separately from
these counts.

### Individual obligation inventory

`docs/conformance/obligations.yaml` is the working inventory. An entry has a
stable ID, a source locator, the responsible surface and a disposition. Use
`clause@hash` for an item from the historical sentence count. Use a clause or
annex section followed by a named prose or table item for additional entries.
An entry with an official locator can list equivalent historical sentence hashes
in its `legacy` field as `clause@hash` references. Check each sentence against
the entry before linking it. The audit validates and counts those references.
Split independent duties into separate entries, sharing a sentence locator
where appropriate. Use a short paraphrase and record the evidence scope.

| Disposition | Meaning |
|---|---|
| `verified` | The assertion supports the scoped requirement in the configuration described by the entry. |
| `partial` | The cited assertion reaches part of the behavior. The entry describes what remains. |
| `gap` | The entry needs implementation, evidence, or a host acceptance test. |
| `deviation` | A finding records the behavior that differs from the standard. |
| `informative` | The source was reviewed. It supplies context or an example of another obligation. |
| `external` | The obligation applies to a standards publisher or another party outside the implementation claim. |

Evidence uses `model:Name.rule`, `native:Test name`,
`scene:Component/scene:observed-target`, `reference:component:clause:name`,
or `reference:profile:Name`. Profile evidence compares the published annex
component levels with the generated X3D 4.0 definitions used in validation.
Component evidence checks the published name against the Full profile table
and the generated runtime node-component table. `audit` checks that the references
exist. Record a verified disposition after reviewing and running its evidence
in the stated configuration. The gate checks references during incremental
work. The completion gate checks the chapter and annex review sign-offs from
`docs/conformance/obligation-reviews.yaml` against the official source hashes.
A sign-off records review completeness. The status of each implementation
obligation remains in the inventory.

The [published Part 1 contents](https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/Architecture.html)
defines the review queue. The official HTML inventory covers all 42 chapters and
14 annexes. Its manifest, `docs/conformance/requirements-sources.json`, pins the
source hashes and lists the counts of review units for each page. The HTML stays
outside the repository. Use `scripts/requirements_inventory.py DIR --check`
to check a local copy or `--show 31` to print the review queue for one chapter.
Paragraphs and lists, grammar blocks, and table rows are review units. A unit
can be informative or contain several obligations. The source manifest retains
Annex M under its announced letter even where its headings print L.

| Source | Review scope |
|---|---|
| Clauses 1–3 | Record the claim boundary, applicable references and definitions that constrain observable semantics. |
| Clauses 4–6 | Review the entire text, including prose without “shall”, field types, and file, generator and browser requirements. |
| Clauses 7–42 | Review behavior, grammars, defaults, support levels and prerequisites. Also read each normative table and the conditions attached to it. |
| Annexes A–F, H and M | Review profile requirements, tables and limits, including the published MPEG-4 interactive profile in Annex D. |
| Annexes I–K | Review the language-specific shader contracts and apply them to configurations with the relevant language support. |
| Annexes G, L and Z | Review for applicability. G and L are informative, and the edition content in Z informs the scope. |

The original Markdown extraction reproduces the historical count of 700
candidates in 304 clauses. A later Markdown copy expanded some tables and
yielded 704 candidates in 306 clauses, with differences in §§4.5.3, 13.4,
31.2.2.2 and 41.5. The official HTML supplies the table context for the review.
For example, the level 2 IndexedFaceSet table constrains both the count of
distinct face vertices and repeated indices. The historical count also includes
the inputOutput example in §31.2.4.2, which the inventory marks informative.
Run `requirements_register.py audit --complete` for the current disposition
counts. All 56 official sources have pinned review sign-offs, and the register
links all 700 historical candidates. Partial and gap entries retain the remaining
implementation or evidence needed for a conformance claim.
