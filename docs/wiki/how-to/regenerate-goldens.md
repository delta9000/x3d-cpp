---
title: Regenerate the golden bindings
summary: Regenerate committed bindings after an intentional generator change.
tags: [how-to, golden]
updated: 2026-12-25
related:
  - ../reference/gates.md
  - ../explanation/decisions/0005-golden-files-in-git.md
---

# Regenerate the golden bindings

Regenerate the committed output after editing the generator's templates,
emitters, or input model. The [golden gate](../reference/gates.md#generated-bindings)
compares it with a fresh run;
[ADR-0005](../explanation/decisions/0005-golden-files-in-git.md) says why it is committed.

## Regenerate and review

From the checkout, regenerate. `uv run`, which the task uses, installs the pinned
formatter:

```sh
mise run gen
git status --short
git diff -- generated_cpp_bindings/ '*.gen.inc'
```

`gen` writes the bindings, the profile tables in `runtime/validate/` and the
field-default table in `runtime/codecs/tests/`. Review the changed files and any
new generated sources that `git status` lists. Include the intended
generated output with the generator change. Check that the golden comparison
passes:

```sh
mise run golden
```

## Diagnose drift

If the comparison reports drift, check the input model and generator diff.
Verify that your formatter matches the pin in `pyproject.toml`:

```sh
uv run clang-format --version
```

`CLANG_FORMAT` overrides it: unset the variable, or name an executable of the
pinned version, before regenerating.

For CLI and canonical corpus baselines, see the
[corpus regression gate](../reference/gates.md#corpus-regressions).
