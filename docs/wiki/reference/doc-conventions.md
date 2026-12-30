---
title: Documentation conventions
summary: Choose a page's purpose, write for its reader, and follow the documentation build and review rules.
tags: [reference, conventions, meta]
updated: 2026-12-29
related:
  - subsystems/_template.md
  - ../explanation/decisions/0000-template.md
---

# Documentation conventions

The main documentation lives in `docs/wiki/`, organised by
[Diataxis](https://diataxis.fr/). Each page serves one reader need: learning,
completing a task, looking up a contract, or understanding a design.

`mkdocs build --strict` (`mise run docs-build`) rejects broken internal page
and heading links, pages omitted from navigation, and frontmatter that is
invalid or incomplete. The prose conventions below require review.

## Where a page goes

| Directory | Reader need | What to include |
|---|---|---|
| `tutorials/` | Learn by building something that works | A clear starting point, one guided sequence, and observable checkpoints; choose a path for the learner |
| `how-to/` | Complete one named task | Prerequisites, actions, and a completion check for a reader who knows the basics; link to reference for detailed rules |
| `reference/` | Look up exact behavior | Contracts, parameters, defaults, limits, and errors; use short examples when they clarify a rule |
| `reference/subsystems/` | Look up one subsystem's contract | The [subsystem template](subsystems/_template.md) |
| `reference/examples/` | Find an example program's capabilities and options | What it covers, how to build it, and its options |
| `explanation/` | Understand how and why a design works | Concepts, relationships, tradeoffs, and diagrams; link to separate procedures for tasks |
| `explanation/decisions/` | Understand one binding design decision | The [ADR template](../explanation/decisions/0000-template.md) |

Choose the page kind by what the reader needs to do, then choose the format
that makes the material clear. Use tables to compare cases, numbered steps
for a sequence, and paragraphs to develop an explanation.

When adding or revising a page:

- New material goes into the matching directory and the `mkdocs.yml` nav. The
  build lists it on the [section's landing page](#landing-pages).
- Keep authoritative behavior and detailed contracts in reference, and link
  to them from tutorials, how-to guides, and explanation.
- If a page takes on a second purpose, split that material into a linked page.
  A short example that clarifies the current purpose can stay.
- Keep tutorials and how-to guides usable from their stated starting point.
  Name required files, tools, and working directories before using them.
- Verify commands by running them. Show the result readers should check, using
  actual output when it helps them recognise success.

## What stays outside the tree

| Location | Holds | Rule |
|---|---|---|
| `README.md`, `CONTRIBUTING.md` | The pitch, a quick start and links | Pointers into the tree; no reference material |
| READMEs under `examples/` and `adapters/` | What the directory is and one command | Short pointers into the tree |
| READMEs under `examples/*/assets/` | Asset provenance, licensing and the recipe that regenerates the assets | Stay with the assets; how to run an example goes in `reference/examples/` |
| `README.generator.md` | The PyPI package description for `x3d-cpp-gen` | Packaged metadata; keep self-contained |
| `docs/conformance/` | The findings register, the profile table and the Script SAI service register (`sai-services.yaml`) | Edit the YAML; `model.json`, `reference/nodes/`, `reference/conformance-status.md`, `reference/errata.md` and `reference/spec-models/rules.md` are rendered by the wiki build and not committed |
| `CHANGELOG.md` | Release notes | Filled from `changelog.d/` at a release |
| `changelog.d/` | One file per change with its [changelog entries](#changelog-entries) | |

The old dated specs and plans (`docs/superpowers/`, `docs/plans/`,
`sai/docs/plans/`) were removed from the tree. Cite one as a GitHub link
pinned to commit `db23737`, as the ADRs do. Don't recreate them.

## Changelog entries

A notable change adds `changelog.d/<topic>.md`. Entries in one shared file made
every open pull request conflict after each merge. The file holds one or more of
the headings `### Added`, `### Changed`, `### Deprecated`, `### Removed`,
`### Fixed` and `### Security`, each with a bullet list:

```markdown
### Fixed

- XML: CR LF in Script text reads as LF.
```

`python3 scripts/changelog.py fold` moves the entries into the `[Unreleased]`
section of `CHANGELOG.md`, above its `####` area headings, and deletes the files.
Move each entry under its area afterwards.

Write an entry for someone who uses the SDK, the tools or the C ABI:

- Say what they can do now, must change, or no longer see go wrong, in one to
  three lines. Reasons, measurements and test names belong in the pull request
  and the reference page.
- Use the names that exist after the change.
- Leave out changes to tests, CI and internal structure.
- When a later change replaces an entry that is not released yet, edit that entry.

## Frontmatter

Every page starts with this block. All fields are required, and the block must
be valid YAML: quote a `title` or `summary` that contains a colon.

```yaml
---
title: "Human-readable page title"
summary: "One sentence on what this page covers."
tags: [tag1, tag2]          # lowercase, hyphenated
updated: YYYY-MM-DD         # date the content last changed
related:                    # paths relative to this file; may be []
  - ../explanation/architecture.md
---
```

| Field | Rule |
|---|---|
| `title` | Matches the `# H1` that follows the frontmatter |
| `summary` | One short sentence describing what the reader can learn or do on the page. Landing pages show it beside the page's link |
| `tags` | Search ranks a match on a tag below one on the title and above one on the text. Lowercase and hyphenated; include the page kind (`tutorial`, `how-to`, `reference`, `explanation`, `adr`, `subsystem`) |
| `updated` | The date the content changed, not the git date |
| `related` | Pages a reader should also visit. The build adds each one the text does not link to the page's Related section |

Generated pages (`reference/nodes/`, `reference/conformance-status.md`,
`reference/errata.md` and
`reference/spec-models/rules.md`) carry no
`updated` field; every wiki build renders them from their sources.

Write a `## Related` list by hand only when a link needs an explanation.

## Links

| Target | Write it as |
|---|---|
| Another page in `docs/wiki/` | A relative Markdown link with the `.md` extension, resolvable from the file's own location |
| A repository file outside `docs/wiki/` that the reader needs to open (source, registers, READMEs) | A GitHub `blob/main/` link, or `tree/main/` for a directory; pin a commit when the text describes a historical revision |
| A repository path used in a command or mentioned without a need to open it | An inline-code path |
| A removed spec or plan | A GitHub link pinned to commit `db23737` |

Do not use absolute or site-root-relative paths (`/architecture/`) or relative
links outside `docs/wiki/`: they do not resolve in the built site. External
GitHub URLs are not checked by MkDocs; verify their targets when adding them.
Check incoming anchors before renaming a heading.

## Nav

The `nav:` section of `mkdocs.yml` is the single source of truth for
navigation. A page omitted from nav raises a warning, which fails a strict
build. Two sections are filled from their directories, so their pages need no
nav entry: the decision records and the node reference.

To add a page:

1. Create the `.md` file in the matching directory.
2. Add it to the matching `nav:` section in `mkdocs.yml`.
3. Run `mise run docs-build`.

### Landing pages

Each section has an `index.md`, listed first in its nav section without a
title. `scripts/mkdocs_hooks.py` replaces these comments when it builds the
wiki:

| Comment | Becomes |
|---|---|
| `<!-- section-pages -->` | A table of the section's pages with their summaries, one per nav group |
| `<!-- decision-table -->` | Every decision record with its status |

Groups nested below another landing page are listed on that page only.

### Markdown and llms.txt

The build publishes the Markdown of each page beside its web page, at
`<path>.md`, and lists the pages by nav group in
[llms.txt](https://delta9000.github.io/x3d-cpp/llms.txt), the index that
[llmstxt.org](https://llmstxt.org/) describes. The page's `summary` is its line
there. Node pages and decision records are reached from their index pages.

## Commands in pages

`scripts/doc_ctest_gate.py` checks documented `ctest ... -R <pattern>` commands
whose pattern contains `x3d_` against the CTest registrations in the CMake
sources. Doctest case names are not CTest targets; to select a case, run the
test binary with `--test-case`.

## C++ examples in reference pages

Put the code of a C++ SDK example in
`include/x3d/tests/sdk_reference_examples_test.cpp`, between two marker
comments, and include it by file and section name:

```cpp
// ;--8<-- [start:frame-loop]
session->tick(now);
// ;--8<-- [end:frame-loop]
```

The page names the file and the section inside a `cpp` fence:

```text
;--8<-- "include/x3d/tests/sdk_reference_examples_test.cpp:frame-loop"
```

The `x3d_sdk_reference_examples` CTest compiles and runs it, so an API change
that breaks the example fails the gate. `mise run docs-build` fails on a missing
file or section. Signature listings stay in the page.

## ADRs

Number ADRs sequentially (`0001-`, `0002-`) with a short hyphenated slug. The
`## Status` section starts with Accepted, Proposed, Superseded or Deprecated,
and a superseded record continues with `by [ADR-NNNN](NNNN-slug.md)`, or `in
part by` when some of it still holds. The
[decision table](../explanation/decisions/index.md) shows that status.
Write one only when you make a binding design decision. Behavior goes in
subsystem pages, not ADRs.

## Subsystem pages

The slug is the subsystem's canonical name (for example `cli-suite`,
`event-cascade`, `extract`). Add the page to the
[source map](source-map.md#subsystem-sources) too.

## Accuracy

Every factual claim (file path, function name, API, behavior) must be
verifiable against the current code or a linked specification. No invented
APIs or paths.
